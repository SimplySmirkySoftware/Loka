#include "PictWriter.hpp"
#include <cstring>
namespace pictgen
{
  namespace
  {
    bool triple(const unsigned char *p, unsigned left)
    {
      return left >= 3 && p[0] == p[1] && p[1] == p[2];
    }
    unsigned pack(const unsigned char *src, unsigned left, unsigned char *out)
    {
      unsigned size = 0;
      while (left)
      {
        unsigned n = 1;
        if (triple(src, left))
        {
          while (n < left && n < 128 && src[n] == src[0])
            ++n;
          out[size++] = static_cast<unsigned char>(257 - n);
          out[size++] = *src;
        }
        else
        {
          while (n < left && n < 128 && !triple(src + n, left - n))
            ++n;
          out[size++] = static_cast<unsigned char>(n - 1);
          std::memcpy(out + size, src, n);
          size += n;
        }
        left -= n;
        src += n;
      }
      return size;
    }
  } // namespace
  PictWriter::PictWriter(FILE *file, unsigned width, unsigned height)
      : file_(file),
        width_(width),
        height_(height),
        stride_(bitmapStride(width))
  {
  }
  bool PictWriter::word(unsigned n)
  {
    return std::fputc((n >> 8) & 255, file_) != EOF && std::fputc(n & 255, file_) != EOF;
  }
  bool PictWriter::frame()
  {
    return word(0) && word(0) && word(height_) && word(width_);
  }
  bool PictWriter::begin()
  {
    const unsigned char header[512] = {0};
    return std::fwrite(header, 1, sizeof(header), file_) == sizeof(header) && word(0) && frame() && word(0x11)
           && word(0x2ff) && word(0xc00) && word(0xfffe) && word(0) && word(72) && word(0) && word(72) && word(0)
           && frame() && word(0) && word(0) && word(1) && word(10) && frame() && word(stride_ < 8 ? 0x90 : 0x98)
           && word(stride_) && frame() && frame() && frame() && word(0);
  }
  bool PictWriter::row(const unsigned char *bitmap)
  {
    if (stride_ < 8)
      return std::fwrite(bitmap, 1, stride_, file_) == stride_;
    // Each packet consumes at least one input byte and adds at most one header.
    unsigned char encoded[2 * 512];
    if (stride_ > sizeof(encoded) / 2)
      return false;
    const unsigned size = pack(bitmap, stride_, encoded);
    if (stride_ <= 250 ? size > 255 || std::fputc(size, file_) == EOF : !word(size))
      return false;
    return std::fwrite(encoded, 1, size, file_) == size;
  }
  bool PictWriter::end()
  {
    const long offset = std::ftell(file_);
    if (offset < 512 || ((offset & 1) && std::fputc(0, file_) == EOF) || !word(255))
      return false;
    const long length = offset - 512 + (offset & 1) + 2;
    return std::fseek(file_, 512, SEEK_SET) == 0 && word(length <= 32767 ? static_cast<unsigned>(length) : 0);
  }
} // namespace pictgen
