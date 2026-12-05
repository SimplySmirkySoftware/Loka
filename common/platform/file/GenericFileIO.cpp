// Byte-path implementation of the file open seam. Win32 supplies its own in
// win32/src/platform/Win32FileIO.cpp, mirroring how GenericString.cpp and
// Win32String.cpp split the platform string seam.
#if !defined(_WIN32)

#include "platform/file/FileIO.hpp"

#include <string>
#include <unistd.h>
#ifdef __EMSCRIPTEN__
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <sys/stat.h>
#include "platform/file/AppLocation.hpp"
#endif

#include "platform/StringUTF8.hpp"

namespace loka
{
  namespace platform
  {
    namespace file
    {
      std::FILE *OpenRead(const loka::core::String &path)
      {
        std::string bytes;
        if (!loka::platform::CollectUtf8(path, bytes))
          return 0;
        if (bytes.empty())
          return 0;
        return std::fopen(bytes.c_str(), "rb");
      }

#if !defined(LOKA_RETRO68)
      ReadResult ReadBytes(const FileHandle &file,
                           loka::core::resource::Blob &out,
                           const ReadCapacity *capacity)
      {
        return ReadBytes(file.displayPath, out, capacity);
      }

      PrepareResult PrepareTextDocumentDestination(const FileHandle &)
      {
        // No metadata precreation on this rail; OpenWriteTruncate owns creation.
        return PREPARE_OK;
      }

#ifdef __EMSCRIPTEN__
      // Check the actual destination, including relative paths and symlinks.
      // A new file has no realpath yet; resolve its existing parent instead.
      static bool WritableWebPath(std::string &path)
      {
        char resolved[PATH_MAX];
        struct stat entry;
        if (lstat(path.c_str(), &entry) == 0)
        {
          if (!realpath(path.c_str(), resolved))
            return false; // Includes dangling symlinks.
          path = resolved;
        }
        else
        {
          if (errno != ENOENT)
            return false;
          const std::size_t slash = path.rfind('/');
          const std::string parent = slash == std::string::npos ? "." : path.substr(0, slash + 1);
          if (!realpath(parent.c_str(), resolved))
            return false;
          path = std::string(resolved) + "/" + path.substr(slash == std::string::npos ? 0 : slash + 1);
        }
        const std::size_t start = path.find_first_not_of('/');
        return start != std::string::npos && path.substr(start, path.find('/', start) - start) != WebPackageRoot + 1;
      }
#endif

      std::FILE *OpenWriteTruncate(const FileHandle &file)
      {
        std::string bytes;
        if (!loka::platform::CollectUtf8(file.displayPath, bytes))
          return 0;
        if (bytes.empty())
          return 0;
#ifdef __EMSCRIPTEN__
        if (!WritableWebPath(bytes))
          return 0;
#endif
        return std::fopen(bytes.c_str(), "wb");
      }

      bool FlushWrite(std::FILE *stream, const FileHandle &)
      {
        if (stream == 0 || std::fflush(stream) != 0)
          return false;
        const int descriptor = fileno(stream);
        return descriptor >= 0 && fsync(descriptor) == 0;
      }
#endif
    } // namespace file
  } // namespace platform
} // namespace loka

#endif // !_WIN32
