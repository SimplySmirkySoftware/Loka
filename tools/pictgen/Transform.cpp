#include "Transform.hpp"
#include <algorithm>
#include <cstring>
namespace pictgen
{
  namespace
  {
    unsigned white(unsigned c, unsigned a)
    {
      return (c * a + 255 * (255 - a) + 127) / 255;
    }
  } // namespace
  unsigned char luminance(unsigned r, unsigned g, unsigned b, unsigned a)
  {
    return static_cast<unsigned char>((77 * white(r, a) + 150 * white(g, a) + 29 * white(b, a) + 128) >> 8);
  }

  Transform::Transform(FILE *out, unsigned sw, unsigned sh, unsigned dw, unsigned dh)
      : writer_(out, dw, dh),
        sw_(sw),
        sh_(sh),
        dw_(dw),
        dh_(dh),
        targetY_(0),
        horizontal_(dw),
        vertical_(dw),
        errors_(3 * (dw + 4)),
        bitmap_(bitmapStride(dw))
  {
  }
  bool Transform::begin()
  {
    return horizontal_.data() && vertical_.data() && errors_.data() && bitmap_.data() && writer_.begin();
  }
  bool Transform::row(unsigned y, const unsigned char *gray)
  {
    for (unsigned x = 0; x < dw_; ++x)
    {
      uint64_t sum = 0;
      const unsigned end = (x + 1) * sw_;
      for (unsigned pos = x * sw_; pos < end;)
      {
        const unsigned i = pos / dw_;
        const unsigned next = std::min(end, (i + 1) * dw_);
        sum += static_cast<uint64_t>(gray[i]) * (next - pos);
        pos = next;
      }
      horizontal_.data()[x] = sum;
    }
    const unsigned end = (y + 1) * dh_;
    for (unsigned pos = y * dh_; pos < end;)
    {
      const unsigned boundary = (targetY_ + 1) * sh_;
      const unsigned next = std::min(end, boundary);
      for (unsigned x = 0; x < dw_; ++x)
        vertical_.data()[x] += horizontal_.data()[x] * (next - pos);
      if (next == boundary && !emit())
        return false;
      pos = next;
    }
    return true;
  }
  bool Transform::emit()
  {
    const unsigned pitch = dw_ + 4;
    // Side gutters discard error beyond either edge without touching another row.
    int *current = errors_.data() + (targetY_ % 3) * pitch + 1;
    int *next = errors_.data() + ((targetY_ + 1) % 3) * pitch + 1;
    int *after = errors_.data() + ((targetY_ + 2) % 3) * pitch + 1;
    const unsigned area = sw_ * sh_;
    std::memset(bitmap_.data(), 0, bitmapStride(dw_));
    for (unsigned x = 0; x < dw_; ++x)
    {
      const int gray = static_cast<int>((vertical_.data()[x] + area / 2) / area);
      vertical_.data()[x] = 0;
      const int old = std::max(0, std::min(255, gray + current[x]));
      const bool black = old < 128;
      if (black)
        bitmap_.data()[x / 8] |= static_cast<unsigned char>(128 >> (x % 8));
      const int error = black ? old / 8 : -((255 - old) / 8);
      current[x + 1] += error;
      current[x + 2] += error;
      next[static_cast<int>(x) - 1] += error;
      next[x] += error;
      next[x + 1] += error;
      after[x] += error;
    }
    std::memset(current - 1, 0, pitch * sizeof(int));
    ++targetY_;
    return writer_.row(bitmap_.data());
  }
} // namespace pictgen
