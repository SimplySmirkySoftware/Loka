#include "Publisher.hpp"
#include <cstdlib>
#include <cstring>
#include <unistd.h>
namespace pictgen
{
  // Deliberate twin of tools/docgen/main.cpp::replaceFile. Factor the
  // sibling-temp publisher into tools/common if a third tool needs it.
  FILE *Publisher::create()
  {
    const char *slash = std::strrchr(destination_, '/');
    const size_t prefix = slash ? static_cast<size_t>(slash - destination_) + 1 : 0;
    static const char suffix[] = ".lokapictgen-XXXXXX";
    if (prefix > static_cast<size_t>(-1) - sizeof(suffix))
      return 0;
    char *name = static_cast<char *>(std::malloc(prefix + sizeof(suffix)));
    if (!name)
      return 0;
    std::memcpy(name, destination_, prefix);
    std::memcpy(name + prefix, suffix, sizeof(suffix));
    const int fd = mkstemp(name);
    if (fd < 0)
    {
      std::free(name);
      return 0;
    }
    temporary_ = name;
    stream_ = fdopen(fd, "wb");
    if (!stream_)
      close(fd);
    return stream_;
  }
  Publisher::~Publisher()
  {
    if (stream_)
      std::fclose(stream_);
    if (temporary_)
      std::remove(temporary_);
    std::free(temporary_);
  }
  bool Publisher::commit()
  {
    const int closed = std::fclose(stream_);
    stream_ = 0;
    if (closed || std::rename(temporary_, destination_))
      return false;
    std::free(temporary_);
    temporary_ = 0;
    return true;
  }
} // namespace pictgen
