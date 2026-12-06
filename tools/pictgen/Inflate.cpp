#include "Inflate.hpp"
#include <cstring>

namespace pictgen
{
  namespace
  {
    class Bits
    {
      CompressedBytes &source_;
      unsigned buffer_, count_;

    public:
      explicit Bits(CompressedBytes &source)
          : source_(source),
            buffer_(0),
            count_(0)
      {
      }
      bool read(unsigned width, unsigned &value)
      {
        while (count_ < width)
        {
          const int b = source_.next();
          if (b < 0)
            return false;
          buffer_ |= static_cast<unsigned>(b) << count_;
          count_ += 8;
        }
        value = buffer_ & ((1U << width) - 1);
        buffer_ >>= width;
        count_ -= width;
        return true;
      }
      void align()
      {
        count_ = buffer_ = 0;
      }
    };

    /** Canonical codes in symbol order within each length. */
    class Tree
    {
      unsigned counts_[16], symbols_[288];

    public:
      bool build(const unsigned *lengths, unsigned size, bool requireComplete)
      {
        std::memset(counts_, 0, sizeof(counts_));
        for (unsigned i = 0; i < size; ++i)
          ++counts_[lengths[i]];
        int space = 1;
        unsigned offsets[16] = {0};
        for (unsigned len = 1; len <= 15; ++len)
        {
          space = space * 2 - static_cast<int>(counts_[len]);
          if (space < 0)
            return false;
          if (len < 15)
            offsets[len + 1] = offsets[len] + counts_[len];
        }
        // A data alphabet may be a singleton of length one. A missing
        // distance alphabet is legal until a match asks to decode from it.
        if (space && (requireComplete || (counts_[0] != size && !(counts_[1] == 1 && counts_[0] + 1 == size))))
          return false;
        for (unsigned i = 0; i < size; ++i)
          if (lengths[i])
            symbols_[offsets[lengths[i]]++] = i;
        return true;
      }
      bool decode(Bits &bits, unsigned &symbol) const
      {
        unsigned code = 0, first = 0, index = 0;
        for (unsigned length = 1; length <= 15; ++length)
        {
          unsigned bit;
          if (!bits.read(1, bit))
            return false;
          code = 2 * code + bit;
          if (code - first < counts_[length])
          {
            symbol = symbols_[index + code - first];
            return true;
          }
          index += counts_[length];
          first = 2 * (first + counts_[length]);
        }
        return false;
      }
    };

    bool tables(Bits &bits, bool fixed, Tree &literal, Tree &distance)
    {
      unsigned lengths[288 + 32];
      if (fixed)
      {
        for (unsigned i = 0; i < 288; ++i)
          lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        for (unsigned i = 288; i < 320; ++i)
          lengths[i] = 5;
        return literal.build(lengths, 288, true) && distance.build(lengths + 288, 32, true);
      }
      unsigned nl, nd, nc;
      if (!bits.read(5, nl) || nl > 29 || !bits.read(5, nd) || !bits.read(4, nc))
        return false;
      nl += 257;
      ++nd;
      nc += 4;
      static const unsigned order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
      unsigned codes[19] = {0};
      for (unsigned i = 0; i < nc; ++i)
        if (!bits.read(3, codes[order[i]]))
          return false;
      Tree alphabet;
      if (!alphabet.build(codes, 19, true))
        return false;
      unsigned used = 0;
      while (used < nl + nd)
      {
        unsigned s;
        if (!alphabet.decode(bits, s))
          return false;
        if (s < 16)
          lengths[used++] = s;
        else
        {
          if (s == 16 && !used)
            return false;
          unsigned repeat;
          if (!bits.read(s == 16 ? 2 : s == 17 ? 3 : 7, repeat))
            return false;
          repeat += s == 18 ? 11 : 3;
          if (repeat > nl + nd - used)
            return false;
          const unsigned length = s == 16 ? lengths[used - 1] : 0;
          while (repeat--)
            lengths[used++] = length;
        }
      }
      return lengths[256] && literal.build(lengths, nl, false) && distance.build(lengths + nl, nd, false);
    }

    class History
    {
      FilteredBytes &sink_;
      const unsigned long extent_;
      const unsigned window_;
      unsigned char bytes_[32768];
      unsigned long produced_;
      unsigned a_, b_;

    public:
      History(FilteredBytes &sink, unsigned long extent, unsigned window)
          : sink_(sink),
            extent_(extent),
            window_(window),
            produced_(0),
            a_(1),
            b_(0)
      {
      }
      bool fits(unsigned length) const
      {
        return length <= extent_ - produced_;
      }
      bool put(unsigned char byte)
      {
        if (!sink_.put(byte))
          return false;
        bytes_[produced_++ & 32767] = byte;
        a_ += byte;
        if (a_ >= 65521)
          a_ -= 65521;
        b_ += a_;
        if (b_ >= 65521)
          b_ -= 65521;
        return true;
      }
      bool match(unsigned distance, unsigned length)
      {
        if (distance > window_ || distance > produced_ || !fits(length))
          return false;
        while (length--)
          if (!put(bytes_[(produced_ - distance) & 32767]))
            return false;
        return true;
      }
      bool complete(unsigned checksum) const
      {
        return produced_ == extent_ && checksum == ((b_ << 16) | a_);
      }
    };

    bool block(Bits &bits, unsigned type, History &history)
    {
      if (!type)
      {
        bits.align();
        unsigned length, inverse;
        if (!bits.read(16, length) || !bits.read(16, inverse) || (length ^ inverse) != 65535 || !history.fits(length))
          return false;
        while (length--)
        {
          unsigned b;
          if (!bits.read(8, b) || !history.put(static_cast<unsigned char>(b)))
            return false;
        }
        return true;
      }
      Tree literal, distance;
      if (type == 3 || !tables(bits, type == 1, literal, distance))
        return false;
      for (;;)
      {
        unsigned s;
        if (!literal.decode(bits, s))
          return false;
        if (s < 256)
        {
          if (!history.fits(1) || !history.put(static_cast<unsigned char>(s)))
            return false;
          continue;
        }
        if (s == 256)
          return true;
        if (s > 285)
          return false;
        static const unsigned base[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                        31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        const unsigned index = s - 257;
        unsigned extra, d;
        if (!bits.read(index < 8 || index == 28 ? 0 : index / 4 - 1, extra) || !distance.decode(bits, d) || d >= 30)
          return false;
        const unsigned length = base[index] + extra;
        const unsigned shift = d < 4 ? 0 : d / 2 - 1;
        const unsigned start = d < 4 ? d + 1 : ((2 + (d & 1)) << shift) + 1;
        if (!bits.read(shift, extra) || !history.match(start + extra, length))
          return false;
      }
    }
  } // namespace

  bool inflate(CompressedBytes &source, FilteredBytes &sink, unsigned long extent)
  {
    const int cmf = source.next();
    const int flg = source.next();
    if (cmf < 0 || flg < 0 || (cmf & 15) != 8 || cmf > 0x78 || (flg & 32) || (cmf * 256 + flg) % 31)
      return false;
    History history(sink, extent, 1U << (8 + (cmf >> 4)));
    Bits bits(source);
    unsigned last, type;
    do
    {
      if (!bits.read(1, last) || !bits.read(2, type) || !block(bits, type, history))
        return false;
    } while (!last);
    bits.align();
    unsigned checksum = 0;
    for (int i = 0; i < 4; ++i)
    {
      unsigned byte;
      if (!bits.read(8, byte))
        return false;
      checksum = (checksum << 8) | byte;
    }
    return history.complete(checksum);
  }
} // namespace pictgen
