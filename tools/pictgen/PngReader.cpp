#include "PngReader.hpp"
#include "Inflate.hpp"
#include "Transform.hpp"
#include "core/resource/lrpk/LrpkFormat.hpp"
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace pictgen
{
  namespace
  {
    typedef loka::core::resource::lrpk::Crc32 Crc;
    typedef unsigned char Byte;
    typedef char RequiredPixelArithmetic[(CHAR_BIT == 8 && UINT_MAX >= 0xffffffffUL && sizeof(uint64_t) >= 8) ? 1 : -1];
    unsigned big(const Byte *p, unsigned length)
    {
      unsigned value = 0;
      while (length--)
        value = (value << 8) | *p++;
      return value;
    }

    class Chunks : public CompressedBytes
    {
      FILE *file_;
      unsigned long available_;
      unsigned remaining_;
      Byte name_[4];
      Crc crc_;
      bool read(Byte *out, unsigned n)
      {
        if (n > available_ || std::fread(out, 1, n, file_) != n)
          return false;
        available_ -= n;
        return true;
      }

    public:
      Chunks(FILE *file, unsigned long size)
          : file_(file),
            available_(size),
            remaining_(0)
      {
      }
      bool first()
      {
        static const Byte signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
        Byte bytes[8];
        return read(bytes, 8) && !std::memcmp(bytes, signature, 8) && header();
      }
      bool header()
      {
        Byte size[4];
        if (!read(size, 4) || !read(name_, 4) || available_ < 4)
          return false;
        for (unsigned i = 0; i < 4; ++i)
          if (!(name_[i] >= 'A' && name_[i] <= 'Z') && !(name_[i] >= 'a' && name_[i] <= 'z'))
            return false;
        remaining_ = big(size, 4);
        crc_ = Crc();
        crc_.update(name_, 4);
        return remaining_ <= available_ - 4;
      }
      unsigned size() const
      {
        return remaining_;
      }
      bool is(const char *s) const
      {
        return !std::memcmp(name_, s, 4);
      }
      bool ancillary() const
      {
        return (name_[0] & 32) != 0;
      }
      bool take(Byte *p, unsigned n)
      {
        if (n > remaining_ || !read(p, n))
          return false;
        crc_.update(p, n);
        remaining_ -= n;
        return true;
      }
      bool finish()
      {
        Byte bytes[4096];
        while (remaining_)
          if (!take(bytes, std::min<unsigned>(remaining_, sizeof(bytes))))
            return false;
        return read(bytes, 4) && big(bytes, 4) == crc_.value();
      }
      bool end() const
      {
        return !available_ && std::fgetc(file_) == EOF && !std::ferror(file_);
      }
      int next()
      {
        while (is("IDAT"))
        {
          Byte byte;
          if (remaining_)
            return take(&byte, 1) ? byte : -1;
          if (!finish() || !header())
            return -1;
        }
        return -1;
      }
      bool afterData()
      {
        // Drain padding in the IDAT containing the Adler checksum and verify its CRC.
        do
        {
          if (!finish() || !header())
            return false;
        } while (is("IDAT") && !remaining_);
        return !is("IDAT");
      }
    };

    struct Image
    {
      unsigned width, height, type, depth, channels;
      unsigned entries, key[3];
      Byte palette[768], alpha[256];
      bool transparent;
      Image()
          : entries(0),
            transparent(false)
      {
        std::memset(alpha, 255, sizeof(alpha));
      }
      bool header(Chunks &chunks)
      {
        Byte h[13];
        if (!chunks.is("IHDR") || chunks.size() != 13 || !chunks.take(h, 13))
          return false;
        width = big(h, 4);
        height = big(h + 4, 4);
        depth = h[8];
        type = h[9];
        if (!width || !height || width > 8192 || height > 8192 || h[10] || h[11] || h[12])
          return false;
        switch (type)
        {
        case 0:
        case 3:
          channels = 1;
          break;
        case 2:
          channels = 3;
          break;
        case 4:
          channels = 2;
          break;
        case 6:
          channels = 4;
          break;
        default:
          return false;
        }
        return depth == 8 || (depth == 16 && type != 3)
               || ((type == 0 || type == 3) && (depth == 1 || depth == 2 || depth == 4));
      }
      bool readPalette(Chunks &c)
      {
        const unsigned n = c.size();
        if (entries || transparent || type == 0 || type == 4 || !n || n % 3 || n > 768
            || (type == 3 && n / 3 > (1U << depth)))
          return false;
        entries = n / 3;
        return c.take(palette, n);
      }
      bool transparency(Chunks &c)
      {
        if (transparent)
          return false;
        transparent = true;
        if (type == 3)
          return entries && c.size() <= entries && c.take(alpha, c.size());
        const unsigned n = type == 0 ? 1 : type == 2 ? 3 : 0;
        Byte bytes[6];
        if (!n || c.size() != 2 * n || !c.take(bytes, 2 * n))
          return false;
        for (unsigned i = 0; i < n; ++i)
        {
          key[i] = big(bytes + 2 * i, 2);
          if (key[i] >= (1U << depth))
            return false;
        }
        return true;
      }
      unsigned reduce(unsigned v) const
      {
        return depth == 16 ? v >> 8 : depth == 8 ? v : v * 255 / ((1U << depth) - 1);
      }
      bool grayRow(const Byte *raw, Byte *gray) const
      {
        for (unsigned x = 0; x < width; ++x)
        {
          unsigned s[4];
          for (unsigned k = 0; k < channels; ++k)
          {
            const unsigned i = x * channels + k;
            if (depth >= 8)
              s[k] = big(raw + i * (depth / 8), depth / 8);
            else
              s[k] = (raw[i * depth / 8] >> (8 - depth - (i * depth) % 8)) & ((1U << depth) - 1);
          }
          if (type == 3)
          {
            const unsigned p = s[0];
            if (p >= entries)
              return false;
            gray[x] = luminance(palette[3 * p], palette[3 * p + 1], palette[3 * p + 2], alpha[p]);
          }
          else
          {
            const bool rgb = type == 2 || type == 6;
            unsigned a = 255;
            if (type == 4 || type == 6)
              a = reduce(s[channels - 1]);
            else if (transparent && s[0] == key[0] && (!rgb || (s[1] == key[1] && s[2] == key[2])))
              a = 0;
            const unsigned r = reduce(s[0]);
            gray[x] = luminance(r, rgb ? reduce(s[1]) : r, rgb ? reduce(s[2]) : r, a);
          }
        }
        return true;
      }
    };

    int paeth(int left, int up, int corner)
    {
      const int p = left + up - corner;
      const int a = std::abs(p - left), b = std::abs(p - up), c = std::abs(p - corner);
      return a <= b && a <= c ? left : b <= c ? up : corner;
    }

    class Scanlines : public FilteredBytes
    {
      const Image &image_;
      Transform &transform_;
      const unsigned stride_, width_;
      Row<Byte> rows_, gray_;
      unsigned y_, position_, filter_;

    public:
      Scanlines(const Image &image, Transform &transform)
          : image_(image),
            transform_(transform),
            stride_((image.channels * image.depth + 7) / 8),
            width_((image.width * image.channels * image.depth + 7) / 8),
            rows_(2 * width_),
            gray_(image.width),
            y_(0),
            position_(0),
            filter_(0)
      {
      }
      bool ready()
      {
        return rows_.data() && gray_.data();
      }
      unsigned long extent() const
      {
        return static_cast<unsigned long>(width_ + 1) * image_.height;
      }
      bool put(Byte byte)
      {
        if (!position_)
        {
          filter_ = byte;
          ++position_;
          return filter_ <= 4;
        }
        Byte *row = rows_.data() + (y_ % 2) * width_;
        row[position_++ - 1] = byte;
        if (position_ <= width_)
          return true;
        const Byte *prev = rows_.data() + ((y_ + 1) % 2) * width_;
        for (unsigned i = 0; i < width_; ++i)
        {
          const int left = i >= stride_ ? row[i - stride_] : 0;
          const int up = prev[i];
          int add = 0;
          switch (filter_)
          {
          case 1:
            add = left;
            break;
          case 2:
            add = up;
            break;
          case 3:
            add = (left + up) / 2;
            break;
          case 4:
            add = paeth(left, up, i >= stride_ ? prev[i - stride_] : 0);
            break;
          }
          row[i] = static_cast<Byte>(row[i] + add);
        }
        position_ = 0;
        return image_.grayRow(row, gray_.data()) && transform_.row(y_++, gray_.data());
      }
    };

    /** PNG Table 7 placement for metadata whose payload we skip. */
    class AncillaryOrder
    {
      enum Placement
      {
        BeforePalette,
        BeforeRaster,
        AfterPalette,
        Anywhere
      };
      struct Rule
      {
        const char *name;
        Placement placement;
      };
      unsigned seen_;
      static const unsigned background = 0;

    public:
      AncillaryOrder()
          : seen_(0)
      {
      }
      bool beforePalette() const
      {
        return !(seen_ & (1U << background));
      }
      bool accept(Chunks &c, const Image &image, bool after)
      {
        if (!c.ancillary() || c.is("acTL") || c.is("fcTL") || c.is("fdAT"))
          return false;
        if (c.is("sPLT"))
          return !after;
        static const Rule rules[] = {{"bKGD", AfterPalette},
                                     {"hIST", AfterPalette},
                                     {"gAMA", BeforePalette},
                                     {"sRGB", BeforePalette},
                                     {"iCCP", BeforePalette},
                                     {"sBIT", BeforePalette},
                                     {"cHRM", BeforePalette},
                                     {"cICP", BeforePalette},
                                     {"mDCV", BeforePalette},
                                     {"cLLI", BeforePalette},
                                     {"eXIf", BeforeRaster},
                                     {"pHYs", BeforeRaster},
                                     {"tIME", Anywhere}};
        for (unsigned i = 0; i < sizeof(rules) / sizeof(*rules); ++i)
          if (c.is(rules[i].name))
          {
            const Placement place = rules[i].placement;
            if ((seen_ & (1U << i)) || (after && place != Anywhere) || (place == BeforePalette && image.entries)
                || (place == AfterPalette && !image.entries && (image.type == 3 || c.is("hIST"))))
              return false;
            seen_ |= 1U << i;
            break;
          }
        return true;
      }
    };
  } // namespace

  const char *PngReader::open(const char *source, const char *destination)
  {
    file_ = std::fopen(source, "rb");
    struct stat input, output;
    if (!file_ || fstat(fileno(file_), &input))
      return "cannot open input";
    if (!stat(destination, &output))
    {
      if (input.st_dev == output.st_dev && input.st_ino == output.st_ino)
        return "input and output name the same file";
    }
    else if (errno != ENOENT)
      return "cannot inspect destination";
    if (input.st_size < 0 || input.st_size > 64L * 1024 * 1024)
      return "input exceeds 64 MiB";
    size_ = static_cast<unsigned long>(input.st_size);
    return 0;
  }
  const char *PngReader::convert(FILE *out, unsigned width, unsigned height)
  {
    Chunks c(file_, size_);
    Image image;
    if (!c.first() || !image.header(c) || !c.finish() || !c.header())
      return "invalid or unsupported PNG header";
    if (!width)
    {
      width = image.width;
      height = image.height;
    }
    if (width > 4096 || height > 4096)
      return "output exceeds 4096 pixels per dimension";
    AncillaryOrder order;
    while (!c.is("IDAT"))
    {
      const bool ok = c.is("PLTE")   ? order.beforePalette() && image.readPalette(c)
                      : c.is("tRNS") ? image.transparency(c)
                                     : order.accept(c, image, false);
      if (!ok || !c.finish() || !c.header())
        return "invalid PNG chunk before IDAT";
    }
    if (image.type == 3 && !image.entries)
      return "indexed PNG needs a palette";
    Transform transform(out, image.width, image.height, width, height);
    Scanlines rows(image, transform);
    if (!rows.ready() || !transform.begin())
      return "cannot allocate rows or start picture";
    if (!inflate(c, rows, rows.extent()) || !c.afterData())
      return "invalid compressed image or failed row write";
    while (!c.is("IEND"))
      if (c.is("tRNS") || !order.accept(c, image, true) || !c.finish() || !c.header())
        return "invalid PNG chunk after IDAT";
    if (c.size() || !c.finish() || !c.end())
      return "invalid PNG end";
    return transform.end() ? 0 : "cannot finish picture";
  }
} // namespace pictgen
