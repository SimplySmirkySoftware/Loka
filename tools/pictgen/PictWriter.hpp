#ifndef PICTGEN_PICTWRITER_HPP
#define PICTGEN_PICTWRITER_HPP
#include <cstdio>
namespace pictgen
{
  /** Writes complete bitmap rows to the publisher's seekable stream. */
  class PictWriter
  {
    FILE *file_;
    const unsigned width_, height_, stride_;
    bool word(unsigned n);
    bool frame();

  public:
    PictWriter(FILE *file, unsigned width, unsigned height);
    bool begin();
    bool row(const unsigned char *bitmap);
    bool end();
  };
  inline unsigned bitmapStride(unsigned width)
  {
    return 2 * ((width + 15) / 16);
  }
} // namespace pictgen
#endif
