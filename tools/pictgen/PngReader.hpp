#ifndef PICTGEN_PNGREADER_HPP
#define PICTGEN_PNGREADER_HPP
#include <cstdio>
namespace pictgen
{
  /** Owns the opened input whose identity and size were admitted. */
  class PngReader
  {
    FILE *file_;
    unsigned long size_;
    PngReader(const PngReader &);
    PngReader &operator=(const PngReader &);

  public:
    PngReader()
        : file_(0),
          size_(0)
    {
    }
    ~PngReader()
    {
      if (file_)
        std::fclose(file_);
    }
    const char *open(const char *source, const char *destination);
    const char *convert(FILE *out, unsigned width, unsigned height);
  };
} // namespace pictgen
#endif
