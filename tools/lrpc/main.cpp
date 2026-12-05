// lrpc - the LRPK package compiler (pack stage).
//
// A host tool, and only a host tool. #185's cross-configure ruling keeps it
// out of the target builds entirely: it is configured natively once into
// `build/host/`, and a cross configure consumes the artifact through
// `LOKA_LRPC`. That is what lets the legacy macOS box, whose gcc-4.0 cannot
// compile modern C++, take part by consuming artifacts only.

#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <cwchar>
#include <string>
#include <sys/stat.h>
#include <vector>

#if defined(_WIN32)
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#else
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "lrpc/LrpkWriter.hpp"
#include "lrpc/HostFile.hpp"
#include "lrpc/LrpkStager.hpp"
#include "lrpc/PackManifest.hpp"
#include "lrpc/PictureCatalogHeader.hpp"
#include "lrpc/ResourceHeader.hpp"
#include "lrpc/Utf8Path.hpp"

namespace
{
  using loka::core::resource::lrpk::U32;

#if defined(_WIN32)
  typedef wchar_t NativeChar;
  typedef std::wstring NativePath;
#define LRPC_NATIVE_TEXT(value) L##value
#else
  typedef char NativeChar;
  typedef std::string NativePath;
#define LRPC_NATIVE_TEXT(value) value
#endif

  int Fail(const char *message)
  {
    std::fprintf(stderr, "lrpc: %s\n", message);
    return 1;
  }

  int FailAt(const NativeChar *message, const NativePath &where)
  {
#if defined(_WIN32)
    std::fwprintf(stderr, L"lrpc: %ls: %ls\n", message, where.c_str());
#else
    std::fprintf(stderr, "lrpc: %s: %s\n", message, where.c_str());
#endif
    return 1;
  }

  bool ParseNativeU32(const NativePath &text, std::size_t &out)
  {
    if (text.empty() || text.size() > 10)
    {
      return false;
    }
    U32 value = 0;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
      const NativeChar c = text[i];
      if (c < LRPC_NATIVE_TEXT('0') || c > LRPC_NATIVE_TEXT('9'))
      {
        return false;
      }
      const U32 digit = static_cast<U32>(c - LRPC_NATIVE_TEXT('0'));
      if (value > (0xFFFFFFFFu - digit) / 10u)
      {
        return false;
      }
      value = value * 10u + digit;
    }
    out = static_cast<std::size_t>(value);
    return true;
  }

  int RemoveFile(const NativePath &path)
  {
#if defined(_WIN32)
    return _wremove(path.c_str());
#else
    return std::remove(path.c_str());
#endif
  }

  int RenameFile(const NativePath &from, const NativePath &to)
  {
#if defined(_WIN32)
    return _wrename(from.c_str(), to.c_str());
#else
    return std::rename(from.c_str(), to.c_str());
#endif
  }

  /** Creates a file that did not exist, and fails if anything is already
      there -- including a dangling symlink, which is the case that made this
      necessary. `fopen("wb")` follows such a link and writes through it, so a
      staging path planted as `pkg.tmp -> pkg` had the tool create `pkg` behind
      its own guard and then rename the link over it, leaving a self-referential
      symlink where the package should be, reported as success.

      Creating exclusively removes the whole class rather than that instance:
      the staging file is one this run made, so it cannot be an alias for
      anything. Once created, this helper also owns failure cleanup so callers
      cannot strand a partial file after a write or close failure. */
  bool WriteNewFile(const NativePath &path,
                    const unsigned char *bytes,
                    std::size_t length)
  {
#if defined(_WIN32)
    const int fd = _wopen(path.c_str(),
                          _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY,
                          _S_IREAD | _S_IWRITE);
#else
    const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
#endif
    if (fd < 0)
    {
      return false;
    }
    bool ok = true;
    std::size_t written = 0;
    while (ok && written < length)
    {
#if defined(_WIN32)
      const std::size_t remaining = length - written;
      const unsigned int requested =
          remaining > static_cast<std::size_t>(0x7FFFFFFFu)
              ? 0x7FFFFFFFu
              : static_cast<unsigned int>(remaining);
      const int got = _write(fd, bytes + written, requested);
#else
      const ssize_t got = write(fd, bytes + written, length - written);
#endif
      if (got <= 0)
      {
        ok = false;
        break;
      }
      written += static_cast<std::size_t>(got);
    }
#if defined(_WIN32)
    if (_close(fd) != 0)
#else
    if (close(fd) != 0)
#endif
    {
      ok = false;
    }
    if (!ok)
    {
      RemoveFile(path);
    }
    return ok;
  }

  /** True when the path exists and is a directory. An output that names one is
      refused: `--stamp stamps/` staged into `stamps/.tmp`, and the cleanup path
      then removed the emptied directory the caller had made. */
  bool PathIsDirectory(const NativePath &path)
  {
#if defined(_WIN32)
    struct _stat info;
    return _wstat(path.c_str(), &info) == 0 && (info.st_mode & _S_IFDIR) != 0;
#else
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
#endif
  }

  /** Removes a stale companion output or proves that no filesystem entry is
      left behind. `lstat` matters on POSIX: a dangling symlink is still an
      entry that a later invocation could follow after its target appears. */
  bool RemoveOutputOrConfirmAbsent(const NativePath &path)
  {
    if (PathIsDirectory(path))
    {
      return false;
    }
    if (RemoveFile(path) == 0)
    {
      return true;
    }
    errno = 0;
#if defined(_WIN32)
    struct _stat info;
    return _wstat(path.c_str(), &info) != 0 && errno == ENOENT;
#else
    struct stat info;
    return lstat(path.c_str(), &info) != 0 && errno == ENOENT;
#endif
  }

  /** #185 §13: pack always rewrites the whole file, so overwriting in place
      can leave a half-written `.LRP` behind. Write beside the target and
      rename. POSIX renames over an existing file atomically; Windows refuses,
      so the fallback removes first -- losing atomicity only where the platform
      never offered it. */
  bool CommitByRename(const NativePath &temporary, const NativePath &target)
  {
#if defined(LOKA_LRPC_TESTING) && !defined(_WIN32)
    // The real multi-output failure happens only when the filesystem refuses a
    // rename after every staging write succeeded. The Linux-only CLI fixture
    // injects that one door; production lrpc never compiles this path.
    const char *refusedPath = std::getenv("LOKA_LRPC_TEST_FAIL_COMMIT_PATH");
    if (refusedPath && target == refusedPath)
    {
      return false;
    }
#endif
    if (RenameFile(temporary, target) == 0)
    {
      return true;
    }
    RemoveFile(target);
    return RenameFile(temporary, target) == 0;
  }

  /** Collapses a path to a comparable spelling: separators unified, `.` and
      empty components dropped, `..` resolved against what precedes it.

      This is lexical only. It settles `./a` against `a`, `a//b` against `a/b`
      and `d/../a` against `a` -- spellings a build script produces on its own,
      which is what made the previous textual compare inadequate. POSIX adds
      filesystem identity below; Windows keeps the wide lexical key. */
  NativePath NormalizeForCompare(const NativePath &path)
  {
    NativePath unified = path;
#if defined(_WIN32)
    // Only where the filesystem agrees. On POSIX a backslash is an ordinary
    // filename character, so folding it here would make `a\b` and `a/b` --
    // two different, legal files -- refuse each other. A false refusal blocks
    // valid work, which is as much a defect as a missed collision.
    for (std::size_t i = 0; i < unified.size(); ++i)
    {
      if (unified[i] == L'\\')
      {
        unified[i] = L'/';
      }
    }
#endif

    // A drive or share prefix is part of the root, not a component. Treating
    // `C:` as one let `C:/../x` pop it and compare unequal to `C:/x` -- the
    // same file, two keys, and an output free to overwrite an input.
    NativePath prefix;
    NativePath rest = unified;
    if (rest.size() >= 2 && rest[1] == LRPC_NATIVE_TEXT(':'))
    {
      prefix = rest.substr(0, 2);
      rest = rest.substr(2);
    }
    const bool rooted = !rest.empty() && rest[0] == LRPC_NATIVE_TEXT('/');

    std::vector<NativePath> parts;
    NativePath part;
    for (std::size_t i = 0; i <= rest.size(); ++i)
    {
      if (i < rest.size() && rest[i] != LRPC_NATIVE_TEXT('/'))
      {
        part.push_back(rest[i]);
        continue;
      }
      if (!part.empty() && part != LRPC_NATIVE_TEXT("."))
      {
        if (part == LRPC_NATIVE_TEXT("..") && !parts.empty() &&
            parts.back() != LRPC_NATIVE_TEXT(".."))
        {
          parts.pop_back();
        }
        else if (part == LRPC_NATIVE_TEXT("..") && (rooted || !prefix.empty()))
        {
          // A root clamps `..`, the way the filesystem does. Keeping the
          // component would leave one file with two keys.
        }
        else
        {
          parts.push_back(part);
        }
      }
      part.clear();
    }

    NativePath result = prefix +
                        (rooted ? LRPC_NATIVE_TEXT("/") : LRPC_NATIVE_TEXT(""));
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
      if (i > 0)
      {
        result += LRPC_NATIVE_TEXT("/");
      }
      result += parts[i];
    }
    return result;
  }

  /** What the host counts as a path separator, in one place. Normalization,
      rootedness and the manifest's base directory all have to agree; when they
      did not, a manifest named `m\file` on POSIX gave the base `m\`, so a
      source `payload` was read from `m\payload` instead. */
  bool IsSeparator(NativeChar c)
  {
#if defined(_WIN32)
    return c == L'/' || c == L'\\';
#else
    return c == '/';
#endif
  }

  /** True when the path already names a place, rather than a place relative to
      wherever the process happens to be. Covers the POSIX root, and on Windows
      a drive-qualified path and a UNC share. */
  bool IsRooted(const NativePath &path)
  {
    if (path.empty())
    {
      return false;
    }
    if (IsSeparator(path[0]))
    {
      return true;
    }
    return path.size() >= 2 && path[1] == LRPC_NATIVE_TEXT(':');
  }

  /** Resolves a path into one namespace so two spellings of a file compare
      equal. A relative and an absolute spelling normalize to different strings
      otherwise, which let `-o sub/data.bin` overwrite the asset the manifest
      names as `data.bin` beside itself.

      Still lexical. Symlinks, hard links and case-insensitive volumes need
      filesystem identity, tracked with the rest of this tool's native path
      handling in #215. If the working directory cannot be read the key falls
      back to the normalized spelling, which is weaker but never wrong in the
      direction of allowing a collision it would otherwise have caught. */
  NativePath AbsoluteKey(const NativePath &path)
  {
    if (IsRooted(path))
    {
      return NormalizeForCompare(path);
    }
    NativeChar buffer[4096];
#if defined(_WIN32)
    if (_wgetcwd(buffer,
                 static_cast<int>(sizeof(buffer) / sizeof(buffer[0]))) == 0)
#else
    if (getcwd(buffer, sizeof(buffer)) == 0)
#endif
    {
      return NormalizeForCompare(path);
    }
    return NormalizeForCompare(NativePath(buffer) + LRPC_NATIVE_TEXT("/") + path);
  }

#if !defined(_WIN32)
  /** Identity of an existing file as the filesystem sees it, so a symlink or a
      hard link cannot present one file under two keys.
    
      Only existing files have one, which is exactly the case that matters: an
      output that does not exist yet cannot already be an input. Returns false
      when the path does not resolve, and the caller falls back to the lexical
      key.
    
      POSIX only. Windows still uses the native wide lexical key underneath;
      filesystem-identity collision hardening is independent of opening every
      user path without loss. */
  bool IdentityKey(const std::string &path, std::string &out)
  {
    struct stat info;
    if (stat(path.c_str(), &info) != 0)
    {
      return false;
    }
    char buffer[64];
    std::sprintf(buffer,
                 "dev:%lu ino:%lu",
                 static_cast<unsigned long>(info.st_dev),
                 static_cast<unsigned long>(info.st_ino));
    out = buffer;
    return true;
  }
#endif

  /** The key a path is compared under: filesystem identity when the file
      exists and the host can report it, the lexical spelling otherwise. */
  NativePath CollisionKey(const NativePath &path)
  {
#if !defined(_WIN32)
    NativePath identity;
    if (IdentityKey(path, identity))
    {
      return identity;
    }
#endif
    return AbsoluteKey(path);
  }

  NativePath DirectoryOf(const NativePath &path)
  {
    const NativePath::size_type slash =
        path.find_last_of(
#if defined(_WIN32)
            L"/\\"
#else
            "/"
#endif
        );
    if (slash == NativePath::npos)
    {
      return NativePath();
    }
    return path.substr(0, slash + 1);
  }

  const NativeChar *ManifestMessage(loka::lrpc::ManifestResult result)
  {
    switch (result)
    {
      case loka::lrpc::MANIFEST_UNKNOWN_DIRECTIVE:
        return LRPC_NATIVE_TEXT("unknown directive (expected 'bag' or 'asset')");
      case loka::lrpc::MANIFEST_BAD_FIELD_COUNT:
        return LRPC_NATIVE_TEXT("wrong field count (bag <name> | asset <id> <kind> <name> <source>)");
      case loka::lrpc::MANIFEST_BAD_ID:
        return LRPC_NATIVE_TEXT("asset id is not a decimal 32-bit number");
      case loka::lrpc::MANIFEST_BAD_KIND:
        return LRPC_NATIVE_TEXT("asset kind is not one of image, string, audio");
      case loka::lrpc::MANIFEST_ASSET_BEFORE_BAG:
        return LRPC_NATIVE_TEXT("asset declared before any bag");
      case loka::lrpc::MANIFEST_DUPLICATE_ID:
        return LRPC_NATIVE_TEXT("asset id declared twice");
      case loka::lrpc::MANIFEST_DUPLICATE_NAME:
        return LRPC_NATIVE_TEXT("symbolic name declared twice");
      case loka::lrpc::MANIFEST_EMBEDDED_NUL:
        return LRPC_NATIVE_TEXT("the manifest contains a NUL byte");
      case loka::lrpc::MANIFEST_DUPLICATE_BAG:
        return LRPC_NATIVE_TEXT("bag name declared twice");
      case loka::lrpc::MANIFEST_EMPTY:
        return LRPC_NATIVE_TEXT("manifest declares no assets");
      case loka::lrpc::MANIFEST_OK:
        break;
    }
    return LRPC_NATIVE_TEXT("manifest is not valid");
  }

  const NativeChar *RequirementMessage(loka::lrpc::RequirementResult result)
  {
    switch (result)
    {
      case loka::lrpc::REQUIREMENTS_UNKNOWN_DIRECTIVE:
        return LRPC_NATIVE_TEXT("unknown requirement (expected 'bag', 'asset', or 'pages')");
      case loka::lrpc::REQUIREMENTS_BAD_FIELD_COUNT:
        return LRPC_NATIVE_TEXT("wrong field count (bag <index> <name> | asset <id> <kind> in <bag-name> | pages <id> count-from bag <index> kinds <kind-list>)");
      case loka::lrpc::REQUIREMENTS_BAD_INDEX:
        return LRPC_NATIVE_TEXT("bag index is not a decimal 32-bit number");
      case loka::lrpc::REQUIREMENTS_BAD_ID:
        return LRPC_NATIVE_TEXT("asset id is not a decimal 32-bit number");
      case loka::lrpc::REQUIREMENTS_BAD_KIND:
        return LRPC_NATIVE_TEXT("asset kind is not one of image, string, audio");
      case loka::lrpc::REQUIREMENTS_BAD_ASSET_FORM:
        return LRPC_NATIVE_TEXT("asset requirement must say 'in <bag-name>'");
      case loka::lrpc::REQUIREMENTS_BAD_PAGES_FORM:
        return LRPC_NATIVE_TEXT("pages requirement must say 'count-from bag <index> kinds <kind-list>'");
      case loka::lrpc::REQUIREMENTS_PAGE_COUNT_REQUIRED:
        return LRPC_NATIVE_TEXT("pages requirement needs --require-pages <N>");
      case loka::lrpc::REQUIREMENTS_EMBEDDED_NUL:
        return LRPC_NATIVE_TEXT("the requirements file contains a NUL byte");
      case loka::lrpc::REQUIREMENTS_EMPTY:
        return LRPC_NATIVE_TEXT("requirements file declares no requirements");
      case loka::lrpc::REQUIREMENTS_CANNOT_READ:
        return LRPC_NATIVE_TEXT("cannot read requirements");
      case loka::lrpc::REQUIREMENTS_OK:
        break;
    }
    return LRPC_NATIVE_TEXT("requirements file is not valid");
  }

  const NativeChar *ResourceHeaderMessage(loka::lrpc::ResourceHeaderResult result)
  {
    switch (result)
    {
      case loka::lrpc::RESOURCE_HEADER_BAD_SYMBOL:
        return LRPC_NATIVE_TEXT("resource name is not a portable C++ symbol path");
      case loka::lrpc::RESOURCE_HEADER_NEEDS_NAMESPACE:
        return LRPC_NATIVE_TEXT("resource name must include a namespace");
      case loka::lrpc::RESOURCE_HEADER_SYMBOL_COLLISION:
        return LRPC_NATIVE_TEXT("resource names collide as a C++ value and namespace");
      case loka::lrpc::RESOURCE_HEADER_RESERVED_SYMBOL:
        return LRPC_NATIVE_TEXT("resource name collides with generated R.hpp vocabulary");
      case loka::lrpc::RESOURCE_HEADER_OK:
        break;
    }
    return LRPC_NATIVE_TEXT("cannot generate resource header");
  }

  const char *BuildMessage(loka::lrpc::Writer::BuildResult result)
  {
    switch (result)
    {
      case loka::lrpc::Writer::BUILD_ASSET_WITHOUT_DEFAULT_ROW:
        return "an asset has no axis-free row";
      case loka::lrpc::Writer::BUILD_ASSET_KIND_MISMATCH:
        return "rows for one id disagree on asset kind";
      case loka::lrpc::Writer::BUILD_BAD_BAG_REFERENCE:
        return "a row names a bag that was never declared";
      case loka::lrpc::Writer::BUILD_TOO_MANY_BAGS:
        return "too many bags for the format";
      case loka::lrpc::Writer::BUILD_BAD_ASSET_KIND:
        return "a row carries an asset kind outside the format's set";
      case loka::lrpc::Writer::BUILD_SIZE_OUT_OF_RANGE:
        return "a payload or total size does not fit a 32-bit field";
      case loka::lrpc::Writer::BUILD_NULL_PAYLOAD:
        return "a non-empty asset was supplied without payload bytes";
      default:
        break;
    }
    return "the package could not be built";
  }

  const char *StagePackageMessage(loka::lrpc::StagePackageResult result)
  {
    switch (result)
    {
      case loka::lrpc::STAGE_PACKAGE_NOT_FIXED_HEAD:
        return "not an LRPK package with a fixed 512-byte HEAD";
      case loka::lrpc::STAGE_PACKAGE_FORM_LENGTH_MISMATCH:
        return "LRPK form length does not match the staged file";
      case loka::lrpc::STAGE_PACKAGE_TRUNCATED_CHUNK_HEADER:
        return "truncated LRPK chunk header";
      case loka::lrpc::STAGE_PACKAGE_TRUNCATED_CHUNK_PAYLOAD:
        return "truncated LRPK chunk payload";
      case loka::lrpc::STAGE_PACKAGE_MISSING_INDEX_OR_DATA:
        return "LRPK is missing INDX or DATA";
      case loka::lrpc::STAGE_PACKAGE_INDEX_TOO_SHORT:
        return "LRPK INDX is too short";
      case loka::lrpc::STAGE_PACKAGE_INDEX_ROW_COUNTS_MISMATCH:
        return "LRPK INDX row counts do not match its size";
      case loka::lrpc::STAGE_PACKAGE_BAG_OUT_OF_RANGE:
        return "requested bag is outside the LRPK bag table";
      case loka::lrpc::STAGE_PACKAGE_INVALID_BAG_PAYLOAD_BOUNDS:
        return "target bag has invalid stored payload bounds";
      case loka::lrpc::STAGE_PACKAGE_CORRUPTION_BYTE_OUT_OF_BOUNDS:
        return "computed corruption byte is outside the target bag payload";
      case loka::lrpc::STAGE_PACKAGE_OK:
        break;
    }
    return "the package could not be staged";
  }

  bool ResolveAssetPath(const NativePath &base,
                        const std::string &utf8Source,
                        NativePath &out)
  {
#if defined(_WIN32)
    std::wstring nativeSource;
    if (!loka::lrpc::Utf8PathToWide(utf8Source, nativeSource))
    {
      return false;
    }
    out = base + nativeSource;
#else
    out = base + utf8Source;
#endif
    return true;
  }

  int FailLine(const NativePath &path, std::size_t line, const NativeChar *message)
  {
#if defined(_WIN32)
    std::fwprintf(stderr, L"lrpc: %ls:%lu: %ls\n", path.c_str(), static_cast<unsigned long>(line), message);
#else
    std::fprintf(stderr, "lrpc: %s:%lu: %s\n", path.c_str(), static_cast<unsigned long>(line), message);
#endif
    return 1;
  }

  int FailRequirementFile(const NativePath &path,
                          std::size_t line,
                          loka::lrpc::RequirementResult result)
  {
    if (result == loka::lrpc::REQUIREMENTS_CANNOT_READ)
    {
      return FailAt(RequirementMessage(result), path);
    }
    return FailLine(path, line, RequirementMessage(result));
  }

  int FailRequirements(
      const NativePath &path,
      const std::vector<loka::lrpc::RequirementViolation> &violations)
  {
    for (std::size_t i = 0; i < violations.size(); ++i)
    {
#if defined(_WIN32)
      std::wstring message;
      if (!loka::lrpc::Utf8PathToWide(violations[i].message, message))
      {
        message = L"requirement failed; diagnostic text is not valid UTF-8";
      }
      std::fwprintf(stderr,
                    L"lrpc: %ls:%lu: %ls\n",
                    path.c_str(),
                    static_cast<unsigned long>(violations[i].line),
                    message.c_str());
#else
      std::fprintf(stderr,
                   "lrpc: %s:%lu: %s\n",
                   path.c_str(),
                   static_cast<unsigned long>(violations[i].line),
                   violations[i].message.c_str());
#endif
    }
    return 1;
  }

  int FailIsDirectory(const NativePath &name)
  {
#if defined(_WIN32)
    std::fwprintf(stderr, L"lrpc: %ls is a directory\n", name.c_str());
#else
    std::fprintf(stderr, "lrpc: %s is a directory\n", name.c_str());
#endif
    return 1;
  }

  int FailWouldOverwrite(const NativePath &output, const NativePath &input)
  {
#if defined(_WIN32)
    std::fwprintf(stderr,
                  L"lrpc: %ls would overwrite the input %ls\n",
                  output.c_str(),
                  input.c_str());
#else
    std::fprintf(stderr,
                 "lrpc: %s would overwrite the input %s\n",
                 output.c_str(),
                 input.c_str());
#endif
    return 1;
  }

  int FailSameFile(const NativePath &left, const NativePath &right)
  {
#if defined(_WIN32)
    std::fwprintf(stderr,
                  L"lrpc: %ls and %ls name the same file\n",
                  left.c_str(),
                  right.c_str());
#else
    std::fprintf(stderr,
                 "lrpc: %s and %s name the same file\n",
                 left.c_str(),
                 right.c_str());
#endif
    return 1;
  }

  int FailStampCommit(const NativePath &stampPath,
                      const NativePath &outputPath,
                      bool stampAbsent)
  {
#if defined(_WIN32)
    std::fwprintf(stderr,
                  L"lrpc: cannot commit stamp: %ls\n"
                  L"lrpc: %ls was written; the stamp file is %ls -- read the "
                  L"stamp from the package rather than trusting a stale one\n",
                  stampPath.c_str(),
                  outputPath.c_str(),
                  stampAbsent ? L"absent" : L"possibly stale and could not be removed");
#else
    std::fprintf(stderr,
                 "lrpc: cannot commit stamp: %s\n"
                 "lrpc: %s was written; the stamp file is %s -- read the stamp "
                 "from the package rather than trusting a stale one\n",
                 stampPath.c_str(),
                 outputPath.c_str(),
                 stampAbsent ? "absent" : "possibly stale and could not be removed");
#endif
    return 1;
  }

  int FailHeaderCommit(const NativePath &headerPath,
                       const NativePath &outputPath,
                       bool headerAbsent)
  {
#if defined(_WIN32)
    std::fwprintf(stderr,
                  L"lrpc: cannot commit resource header: %ls\n"
                  L"lrpc: %ls was written; the header is %ls so the next "
                  L"compile cannot trust an older id space\n",
                  headerPath.c_str(),
                  outputPath.c_str(),
                  headerAbsent ? L"absent" : L"possibly stale and could not be removed");
#else
    std::fprintf(stderr,
                 "lrpc: cannot commit resource header: %s\n"
                 "lrpc: %s was written; the header is %s so the next compile "
                 "cannot trust an older id space\n",
                 headerPath.c_str(),
                 outputPath.c_str(),
                 headerAbsent ? "absent" : "possibly stale and could not be removed");
#endif
    return 1;
  }

  void ReportCompanionStampState(const NativePath &stampPath, bool stampAbsent)
  {
    if (stampPath.empty())
    {
      return;
    }
#if defined(_WIN32)
    std::fwprintf(stderr,
                  L"lrpc: companion stamp %ls is %ls\n",
                  stampPath.c_str(),
                  stampAbsent ? L"absent" : L"possibly stale and could not be removed");
#else
    std::fprintf(stderr,
                 "lrpc: companion stamp %s is %s\n",
                 stampPath.c_str(),
                 stampAbsent ? "absent" : "possibly stale and could not be removed");
#endif
  }

  void PrintSuccess(const NativePath &outputPath,
                    std::size_t packageSize,
                    std::size_t assetCount,
                    std::size_t bagCount,
                    U32 stamp)
  {
#if defined(_WIN32)
    std::wprintf(L"lrpc: %ls (%lu bytes, %lu assets, %lu bags, stamp %lu)\n",
                 outputPath.c_str(),
                 static_cast<unsigned long>(packageSize),
                 static_cast<unsigned long>(assetCount),
                 static_cast<unsigned long>(bagCount),
                 static_cast<unsigned long>(stamp));
#else
    std::printf("lrpc: %s (%lu bytes, %lu assets, %lu bags, stamp %lu)\n",
                outputPath.c_str(),
                static_cast<unsigned long>(packageSize),
                static_cast<unsigned long>(assetCount),
                static_cast<unsigned long>(bagCount),
                static_cast<unsigned long>(stamp));
#endif
  }

  struct PackOutput
  {
    NativePath path;
    const NativeChar *role;
    const NativeChar *stageError;
    const void *bytes;
    std::size_t size;

    NativePath temporary() const
    {
      return path + LRPC_NATIVE_TEXT(".tmp");
    }

    void listPaths(std::vector<NativePath> &paths, std::vector<NativePath> &names) const
    {
      if (!path.empty())
      {
        const NativePath label = LRPC_NATIVE_TEXT("the ") + NativePath(role);
        paths.push_back(path);
        names.push_back(label + LRPC_NATIVE_TEXT(" (") + path + LRPC_NATIVE_TEXT(")"));
        paths.push_back(temporary());
        names.push_back(label + LRPC_NATIVE_TEXT(" staging file (") + temporary() + LRPC_NATIVE_TEXT(")"));
      }
    }

    bool discard() const
    {
      return path.empty() || RemoveOutputOrConfirmAbsent(path);
    }
  };

  void RemoveStagingFiles(const PackOutput *const *begin, const PackOutput *const *end)
  {
    for (; begin != end; ++begin)
    {
      if (!(*begin)->path.empty())
      {
        RemoveFile((*begin)->temporary());
      }
    }
  }

  int Usage()
  {
    std::fprintf(stderr,
                 "usage: lrpc pack <manifest> -o <package> [--header <R.hpp>] [--pictures <Pictures.hpp>] [--stamp "
                 "<file>] [--require <file> --require-pages <N>]\n"
                 "       lrpc stage <package> -o <staged-package> [--corrupt-bag <N>]\n"
                 "\n"
                 "  Packs canonical, package-ready asset records into an LRPK\n"
                 "  package. No format conversion happens here: payload bytes\n"
                 "  are already in the form the target consumes.\n"
                 "\n"
                 "  --header writes the typed C++98 resource symbols and the\n"
                 "  id-space stamp from the same manifest as the package.\n"
                 "  --pictures writes the name-ordered UTF-8 picture catalog.\n"
                 "  Each image must occupy its own bag.\n"
                 "  --stamp writes the derived id-space stamp as one decimal\n"
                 "  line, for the application build to check its header against.\n"
                 "  --require checks the manifest against the app's structural\n"
                 "  package expectations before writing any output. A file\n"
                 "  with a pages rule also requires --require-pages.\n"
                 "\n"
                 "  stage validates and copies an LRPK package. --corrupt-bag\n"
                 "  flips one validated byte in that bag's stored payload.\n");
    return 2;
  }

  int StageCommand(int argc, NativeChar **argv)
  {
    NativePath sourcePath;
    NativePath outputPath;
    std::size_t corruptBag = 0;
    bool hasCorruptBag = false;
    for (int i = 2; i < argc; ++i)
    {
      const NativePath arg = argv[i];
      if (arg == LRPC_NATIVE_TEXT("-o"))
      {
        if (++i >= argc || !outputPath.empty())
        {
          return Usage();
        }
        outputPath = argv[i];
      }
      else if (arg == LRPC_NATIVE_TEXT("--corrupt-bag"))
      {
        if (++i >= argc || hasCorruptBag)
        {
          return Usage();
        }
        const NativePath bagText = argv[i];
        if (!ParseNativeU32(bagText, corruptBag))
        {
          const std::size_t firstDigit =
              !bagText.empty() && bagText[0] == LRPC_NATIVE_TEXT('-') ? 1 : 0;
          bool decimalOutOfRange = firstDigit < bagText.size();
          for (std::size_t c = firstDigit; c < bagText.size(); ++c)
          {
            if (bagText[c] < LRPC_NATIVE_TEXT('0') ||
                bagText[c] > LRPC_NATIVE_TEXT('9'))
            {
              decimalOutOfRange = false;
            }
          }
          if (decimalOutOfRange)
          {
            return Fail(StagePackageMessage(
                loka::lrpc::STAGE_PACKAGE_BAG_OUT_OF_RANGE));
          }
          return Usage();
        }
        hasCorruptBag = true;
      }
      else if (sourcePath.empty())
      {
        sourcePath = arg;
      }
      else
      {
        return Usage();
      }
    }
    if (sourcePath.empty() || outputPath.empty())
    {
      return Usage();
    }

    const NativePath temporary = outputPath + LRPC_NATIVE_TEXT(".tmp");
    const NativePath inputKey = CollisionKey(sourcePath);
    const NativePath outputKey = CollisionKey(outputPath);
    const NativePath temporaryKey = CollisionKey(temporary);
    if (PathIsDirectory(outputPath))
    {
      return FailIsDirectory(outputPath);
    }
    if (PathIsDirectory(temporary))
    {
      return FailIsDirectory(temporary);
    }
    if (outputKey == inputKey)
    {
      return FailWouldOverwrite(outputPath, sourcePath);
    }
    if (temporaryKey == inputKey)
    {
      return FailWouldOverwrite(temporary, sourcePath);
    }
    if (outputKey == temporaryKey)
    {
      return FailSameFile(outputPath, temporary);
    }

    std::vector<unsigned char> source;
    if (!loka::lrpc::ReadWholeFile(sourcePath, source))
    {
      return FailAt(LRPC_NATIVE_TEXT("cannot read package"), sourcePath);
    }
    std::vector<unsigned char> staged;
    loka::lrpc::CorruptionSite site;
    const std::size_t *bag = hasCorruptBag ? &corruptBag : 0;
    const loka::lrpc::StagePackageResult result =
        loka::lrpc::StagePackageBytes(source, bag, staged, site);
    if (result != loka::lrpc::STAGE_PACKAGE_OK)
    {
      return Fail(StagePackageMessage(result));
    }

    if (!WriteNewFile(temporary,
                      staged.empty() ? 0 : &staged[0],
                      staged.size()))
    {
      return FailAt(LRPC_NATIVE_TEXT("cannot create package staging file"),
                    temporary);
    }
    if (!CommitByRename(temporary, outputPath))
    {
      RemoveFile(temporary);
      return FailAt(LRPC_NATIVE_TEXT("cannot commit staged package"), outputPath);
    }
    if (hasCorruptBag)
    {
      std::printf("lrpc: bag %lu payload [%lu, %lu), flipped offset %lu\n",
                  static_cast<unsigned long>(corruptBag),
                  static_cast<unsigned long>(site.payloadStart),
                  static_cast<unsigned long>(site.payloadEnd),
                  static_cast<unsigned long>(site.byteOffset));
    }
    return 0;
  }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t **argv)
#else
int main(int argc, char **argv)
#endif
{
  if (argc < 2)
  {
    return Usage();
  }
  if (NativePath(argv[1]) == LRPC_NATIVE_TEXT("stage"))
  {
    return StageCommand(argc, argv);
  }
  if (NativePath(argv[1]) != LRPC_NATIVE_TEXT("pack"))
  {
    return Usage();
  }

  NativePath manifestPath;
  NativePath outputPath;
  NativePath picturePath;
  NativePath headerPath;
  NativePath stampPath;
  NativePath requirementPath;
  std::size_t requiredPageCount = 0;
  bool hasRequiredPageCount = false;
  for (int i = 2; i < argc; ++i)
  {
    const NativePath arg = argv[i];
    if (arg == LRPC_NATIVE_TEXT("-o"))
    {
      if (++i >= argc)
      {
        return Usage();
      }
      outputPath = argv[i];
    }
    else if (arg == LRPC_NATIVE_TEXT("--stamp"))
    {
      if (++i >= argc)
      {
        return Usage();
      }
      stampPath = argv[i];
    }
    else if (arg == LRPC_NATIVE_TEXT("--header"))
    {
      if (++i >= argc || !headerPath.empty())
      {
        return Usage();
      }
      headerPath = argv[i];
    }
    else if (arg == LRPC_NATIVE_TEXT("--pictures"))
    {
      if (++i >= argc || !picturePath.empty() || !argv[i][0])
      {
        return Usage();
      }
      picturePath = argv[i];
    }
    else if (arg == LRPC_NATIVE_TEXT("--require"))
    {
      if (++i >= argc)
      {
        return Usage();
      }
      requirementPath = argv[i];
    }
    else if (arg == LRPC_NATIVE_TEXT("--require-pages"))
    {
      if (++i >= argc || hasRequiredPageCount
          || !ParseNativeU32(argv[i], requiredPageCount))
      {
        return Usage();
      }
      hasRequiredPageCount = true;
    }
    else if (manifestPath.empty())
    {
      manifestPath = arg;
    }
    else
    {
      return Usage();
    }
  }
  if (manifestPath.empty() || outputPath.empty()
      || (hasRequiredPageCount && requirementPath.empty()))
  {
    return Usage();
  }

  std::vector<unsigned char> manifestBytes;
  if (!loka::lrpc::ReadWholeFile(manifestPath, manifestBytes))
  {
    return FailAt(LRPC_NATIVE_TEXT("cannot read manifest"), manifestPath);
  }

  loka::lrpc::PackManifest manifest;
  std::vector<std::size_t> assetLines;
  std::size_t errorLine = 0;
  const loka::lrpc::ManifestResult parsed =
      loka::lrpc::ParseManifest(manifestBytes.empty() ? "" : reinterpret_cast<const char *>(&manifestBytes[0]),
                                manifestBytes.size(),
                                manifest,
                                errorLine,
                                picturePath.empty() ? 0 : &assetLines);
  if (parsed != loka::lrpc::MANIFEST_OK)
  {
    return FailLine(manifestPath, errorLine, ManifestMessage(parsed));
  }

  const U32 stamp = loka::lrpc::DeriveIdSpaceStamp(manifest);
  std::string resourceHeader;
  if (!headerPath.empty())
  {
    const loka::lrpc::ResourceHeaderResult generated =
        loka::lrpc::GenerateResourceHeader(manifest, resourceHeader);
    if (generated != loka::lrpc::RESOURCE_HEADER_OK)
    {
      return FailAt(ResourceHeaderMessage(generated), manifestPath);
    }
  }

  std::string catalog;
  if (!picturePath.empty())
  {
    std::size_t errorAsset = 0;
    const char *error = loka::lrpc::GeneratePictureCatalogHeader(manifest, catalog, errorAsset);
    if (error)
    {
      const unsigned long line = static_cast<unsigned long>(assetLines[errorAsset]);
#if defined(_WIN32)
      std::fwprintf(stderr, L"lrpc: %ls:%lu: %hs\n", manifestPath.c_str(), line, error);
#else
      std::fprintf(stderr, "lrpc: %s:%lu: %s\n", manifestPath.c_str(), line, error);
#endif
      return 1;
    }
  }

  if (!requirementPath.empty())
  {
    std::vector<loka::lrpc::RequirementViolation> violations;
    const loka::lrpc::RequirementResult loaded =
        loka::lrpc::CheckPackageRequirementsFile(
            requirementPath.c_str(),
            manifest,
            hasRequiredPageCount ? &requiredPageCount : 0,
            violations,
            errorLine);
    if (loaded != loka::lrpc::REQUIREMENTS_OK)
    {
      return FailRequirementFile(requirementPath, errorLine, loaded);
    }
    if (!violations.empty())
    {
      return FailRequirements(requirementPath, violations);
    }
  }

  // Outputs are committed only after every input has been consumed, so one that
  // names an input destroys it, and an output that names another output
  // truncates whichever landed first -- while the command still prints success
  // and exits zero. Refuse before anything is written.
  //
  // The comparison starts lexically and uses filesystem identity where the
  // host seam below provides it. It catches the collision a build script
  // actually produces, which is usually the same variable used twice.
  // What this guard is for, and where it stops.
  //
  // It is not a correctness property of the package. Every input is read into
  // memory before any output is created, so the bytes written are right no
  // matter what the paths turn out to alias. What the guard protects is the
  // author's source files, from a build script that pointed an output at one
  // of them.
  //
  // That is worth catching cheaply and is not worth chasing to the bottom.
  // Path aliasing has no floor -- case-insensitive volumes, Unicode
  // normalisation, bind mounts, a race between the check and the write -- and
  // this is a build tool invoked with paths a build system generated. The line
  // is drawn deliberately at:
  //
  //   * lexical keys resolved into one namespace, so spellings of one path agree
  //   * filesystem identity for files that exist, so links do not present two
  //   * exclusive creation of the staging files, so they cannot be aliases at all
  //
  // and no further. A case beyond that line is a decided limit, not an
  // oversight. On Windows the lexical keys are wide, so this path-width fix
  // does not also need to become filesystem-identity work.
  //
  // Every path the run touches is checked as two complete lists rather than as a
  // handful of pairwise comparisons.
  //
  // The pairwise form was wrong three times in a row -- it compared spellings
  // without a common base, and it knew about the package's staging path but
  // not the stamp's. Each miss let an output silently replace an input and
  // still exit zero. The defect was never the individual comparison; it was
  // that "did I remember every path" lived in the reader's head instead of in
  // one place. So the sets are built once and crossed once, and adding an
  // output later means adding it to a list that is already checked against
  // everything.
  char line[32];
  const int printed = std::sprintf(line, "%lu\n", static_cast<unsigned long>(stamp));
  PackOutput pack = {
      outputPath, LRPC_NATIVE_TEXT("package"), LRPC_NATIVE_TEXT("cannot create package staging file"), 0, 0};
  const PackOutput header = {headerPath,
                             LRPC_NATIVE_TEXT("resource header"),
                             LRPC_NATIVE_TEXT("cannot write resource header"),
                             resourceHeader.data(),
                             resourceHeader.size()};
  const PackOutput pictures = {picturePath,
                               LRPC_NATIVE_TEXT("picture catalog"),
                               LRPC_NATIVE_TEXT("cannot write picture catalog"),
                               catalog.data(),
                               catalog.size()};
  const PackOutput stampFile = {stampPath,
                                LRPC_NATIVE_TEXT("stamp"),
                                LRPC_NATIVE_TEXT("cannot write stamp"),
                                line,
                                static_cast<std::size_t>(printed)};
  const PackOutput *const artifacts[] = {&pack, &header, &pictures, &stampFile};
  const std::size_t count = sizeof(artifacts) / sizeof(artifacts[0]);
  const NativePath base = DirectoryOf(manifestPath);
  std::vector<NativePath> assetPaths(manifest.assets.size());
  for (std::size_t i = 0; i < manifest.assets.size(); ++i)
  {
    if (!ResolveAssetPath(base, manifest.assets[i].source, assetPaths[i]))
    {
      return Fail("asset source is not valid UTF-8");
    }
  }
  {
    std::vector<NativePath> inputs;
    std::vector<NativePath> inputNames;
    inputs.push_back(CollisionKey(manifestPath));
    inputNames.push_back(manifestPath);
    if (!requirementPath.empty())
    {
      inputs.push_back(CollisionKey(requirementPath));
      inputNames.push_back(requirementPath);
    }
    for (std::size_t i = 0; i < manifest.assets.size(); ++i)
    {
      inputs.push_back(CollisionKey(assetPaths[i]));
      inputNames.push_back(assetPaths[i]);
    }

    std::vector<NativePath> outputs;
    std::vector<NativePath> outputPaths;
    std::vector<NativePath> outputNames;
    // Named by role as well as by path: two outputs that collide often share
    // a spelling, and "Z.tmp and Z.tmp name the same file" tells the author
    // nothing about which two things met there.
    for (std::size_t i = 0; i < count; ++i)
    {
      artifacts[i]->listPaths(outputPaths, outputNames);
    }
    for (std::size_t i = 0; i < outputPaths.size(); ++i)
    {
      outputs.push_back(CollisionKey(outputPaths[i]));
    }

    for (std::size_t o = 0; o < outputs.size(); ++o)
    {
      // A directory is not a file this run can replace, and treating it as one
      // is destructive: `--stamp stamps/` staged into `stamps/.tmp`, and the
      // cleanup path then removed the emptied directory the caller had made.
      if (PathIsDirectory(outputPaths[o]))
      {
        return FailIsDirectory(outputNames[o]);
      }
      for (std::size_t i = 0; i < inputs.size(); ++i)
      {
        if (outputs[o] == inputs[i])
        {
          return FailWouldOverwrite(outputNames[o], inputNames[i]);
        }
      }
      for (std::size_t p = o + 1; p < outputs.size(); ++p)
      {
        if (outputs[o] == outputs[p])
        {
          return FailSameFile(outputNames[o], outputNames[p]);
        }
      }
    }
  }

  loka::lrpc::Writer writer;
  for (std::size_t i = 0; i < manifest.bags.size(); ++i)
  {
    writer.addBag();
  }

  // Payloads are held until build() so the writer sees every row before it
  // lays anything out; the alternative would be streaming into a package whose
  // index is not yet decided.
  std::vector<std::vector<unsigned char> > payloads;
  payloads.resize(manifest.assets.size());
  for (std::size_t i = 0; i < manifest.assets.size(); ++i)
  {
    const loka::lrpc::ManifestAsset &asset = manifest.assets[i];
    if (!loka::lrpc::ReadWholeFile(assetPaths[i], payloads[i]))
    {
      return FailAt(LRPC_NATIVE_TEXT("cannot read asset payload"), assetPaths[i]);
    }
    writer.addAsset(loka::lrpc::AssetLayoutKey(asset.source),
                    asset.id,
                    asset.bag,
                    asset.kind,
                    0,
                    payloads[i].empty() ? 0 : &payloads[i][0],
                    payloads[i].size());
  }

  std::vector<unsigned char> package;
  const loka::lrpc::Writer::BuildResult built = writer.build(stamp, package);
  if (built != loka::lrpc::Writer::BUILD_OK)
  {
    return Fail(BuildMessage(built));
  }

  // These artifacts describe one baked-resource space, so none may replace its
  // previous version until every requested replacement is known to be writable.
  // Committing the package first and then failing on a companion destination
  // leaves artifacts from different runs together, which is the state the
  // generated stamp exists to make impossible. AGENTS.md's failure-atomicity
  // policy states the general form: never destroy the old value before its
  // replacement exists.
  pack.bytes = package.empty() ? 0 : &package[0];
  pack.size = package.size();
  if (!stampPath.empty() && printed <= 0)
  {
    return FailAt(stampFile.stageError, stampFile.temporary());
  }
  for (std::size_t i = 0; i < count; ++i)
  {
    const PackOutput &artifact = *artifacts[i];
    if (!artifact.path.empty()
        && !WriteNewFile(artifact.temporary(), static_cast<const unsigned char *>(artifact.bytes), artifact.size))
    {
      RemoveStagingFiles(artifacts, artifacts + i);
      return FailAt(artifact.stageError, artifact.temporary());
    }
  }
  for (std::size_t i = 0; i < count; ++i)
  {
    const PackOutput &output = *artifacts[i];
    if (output.path.empty() || CommitByRename(output.temporary(), output.path))
    {
      continue;
    }
    RemoveStagingFiles(artifacts + i, artifacts + count);
    if (&output == &pack)
    {
      return FailAt(LRPC_NATIVE_TEXT("cannot commit package"), outputPath);
    }

    // Staging removed every failure that can be seen in advance, so reaching
    // here means a final rename failed on its own. Multiple files cannot be
    // renamed atomically, so the remaining choice is which inconsistent state
    // to leave behind -- and a stale stamp beside a new package is the worse
    // one, because it agrees with a package that no longer exists and the
    // build reads it as truth. Removing it leaves the stamp absent instead,
    // which the consuming build cannot mistake for an answer. The package
    // still carries its own stamp in HEAD, so nothing is lost that cannot be
    // read back out of the artifact itself.
    const bool stampAbsent = stampFile.discard();
    if (&output == &stampFile)
    {
      return FailStampCommit(stampPath, outputPath, stampAbsent);
    }

    // Both headers describe the new package. Losing either replacement
    // invalidates the requested pair, even if the first rename succeeded.
    const bool headerAbsent = header.discard();
    const bool picturesAbsent = pictures.discard();
    if (&output == &header)
    {
      FailHeaderCommit(headerPath, outputPath, headerAbsent);
    }
    else
    {
      FailAt(LRPC_NATIVE_TEXT("cannot commit picture catalog"), picturePath);
      if (!headerAbsent)
      {
        FailAt(LRPC_NATIVE_TEXT("cannot remove companion resource header"), headerPath);
      }
    }
    if (!picturesAbsent)
    {
      FailAt(LRPC_NATIVE_TEXT("cannot remove picture catalog"), picturePath);
    }
    ReportCompanionStampState(stampPath, stampAbsent);
    return 1;
  }

  PrintSuccess(outputPath,
               package.size(),
               manifest.assets.size(),
               manifest.bags.size(),
               stamp);
  return 0;
}

#undef LRPC_NATIVE_TEXT
