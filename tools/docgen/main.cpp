#include "CppWriter.hpp"
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
  /** A lowercase letter keeps the name clear of the all-capital macros of the included headers (EOF, NULL). */
  bool className(const char *name)
  {
    if (*name < 'A' || *name > 'Z')
      return false;
    bool lower = false;
    for (++name; *name; ++name)
      if (*name >= 'a' && *name <= 'z')
        lower = true;
      else if (!(*name >= 'A' && *name <= 'Z') && !(*name >= '0' && *name <= '9'))
        return false;
    return lower;
  }

  bool readFile(const char *path, std::string &bytes)
  {
    FILE *file = std::fopen(path, "rb");
    if (!file)
      return false;
    char buf[8192];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), file)) != 0)
      bytes.append(buf, n);
    const bool complete = !std::ferror(file);
    return std::fclose(file) == 0 && complete;
  }

  // Deliberate publisher twin of tools/pictgen/Publisher.cpp.
  /** A unique sibling file belongs to this call until rename publishes it. */
  bool replaceFile(const char *path, const std::string &bytes)
  {
    const std::string destination(path);
    const std::string pattern = destination.substr(0, destination.rfind('/') + 1) + ".lokadocgen-XXXXXX";
    std::vector<char> temporary(pattern.begin(), pattern.end());
    temporary.push_back('\0');
    const int fd = mkstemp(&temporary[0]);
    if (fd < 0)
      return false;
    // mkstemp creates 0600: keep the replaced header's mode, or the umask default for a new one.
    struct stat previous;
    const mode_t mask = umask(0);
    umask(mask);
    fchmod(fd, stat(path, &previous) == 0 ? (previous.st_mode & 0777) : (0666 & ~mask));
    FILE *file = fdopen(fd, "wb");
    if (file)
    {
      const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
      if (std::fclose(file) == 0 && written && std::rename(&temporary[0], path) == 0)
        return true;
    }
    else
      close(fd);
    std::remove(&temporary[0]);
    return false;
  }
} // namespace

int main(int argc, char **argv)
{
  if (argc != 4)
  {
    std::fputs("Usage: LokaDocGen <in.md> <out.hpp> <ClassName>\n", stderr);
    return 1;
  }
  if (!className(argv[3]))
  {
    std::fprintf(stderr, "%s:1: expected a class name matching [A-Z][A-Za-z0-9]* with a lowercase letter\n", argv[1]);
    return 1;
  }
  std::string bytes;
  if (!readFile(argv[1], bytes))
  {
    std::fprintf(stderr, "%s:1: cannot read input\n", argv[1]);
    return 1;
  }
  std::vector<docgen::Block> blocks;
  docgen::Error error;
  if (!docgen::parseMarkdown(bytes, blocks, error))
  {
    std::fprintf(stderr, "%s:%lu: %s\n", argv[1], static_cast<unsigned long>(error.line), error.message.c_str());
    return 1;
  }
  const char *slash = std::strrchr(argv[1], '/');
  if (!replaceFile(argv[2], docgen::writeHeader(blocks, slash ? slash + 1 : argv[1], argv[3])))
  {
    std::fprintf(stderr, "%s:1: cannot publish header\n", argv[2]);
    return 1;
  }
  return 0;
}
