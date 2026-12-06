#ifndef PICTGEN_TRANSFORM_HPP
#define PICTGEN_TRANSFORM_HPP
#include "PictWriter.hpp"
#include "Row.hpp"
#include <stdint.h>
namespace pictgen
{
  unsigned char luminance(unsigned r, unsigned g, unsigned b, unsigned alpha);
  /** Horizontal coverage is reused for every destination row touching a source row. */
  class Transform
  {
    PictWriter writer_;
    const unsigned sw_, sh_, dw_, dh_;
    unsigned targetY_;
    Row<uint64_t> horizontal_;
    Row<uint64_t> vertical_;
    Row<int> errors_;
    Row<unsigned char> bitmap_;
    bool emit();

  public:
    Transform(FILE *out, unsigned sw, unsigned sh, unsigned dw, unsigned dh);
    bool begin();
    bool row(unsigned y, const unsigned char *gray);
    bool end()
    {
      return targetY_ == dh_ && writer_.end();
    }
  };
} // namespace pictgen
#endif
