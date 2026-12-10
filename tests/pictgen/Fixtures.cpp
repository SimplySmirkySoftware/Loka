#include "Fixtures.hpp"
#include "PictParser.hpp"
#include "ToolboxPictAdmission.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cctype>
const char *fixture = "initialization";
void check(bool ok, const char *expression, int line)
{
  if (!ok)
  {
    std::fprintf(stderr, "%s at %d: %s\n", fixture, line, expression);
    std::exit(1);
  }
}
void be(Bytes &b, unsigned long n, unsigned bytes)
{
  while (bytes--)
    b.push_back(static_cast<unsigned char>(n >> (8 * bytes)));
}
Bytes hex(const char *s)
{
  Bytes b;
  while (*s)
  {
    if (std::isspace(*s))
    {
      ++s;
      continue;
    }
    unsigned value;
    CHECK(std::sscanf(s, "%2x", &value) == 1 && s[1]);
    b.push_back(static_cast<unsigned char>(value));
    s += 2;
  }
  return b;
}
void append(Bytes &to, const Bytes &from)
{
  to.insert(to.end(), from.begin(), from.end());
}
void chunk(Bytes &p, const char *name, const Bytes &payload)
{
  be(p, static_cast<unsigned long>(payload.size()), 4);
  const size_t start = p.size();
  p.insert(p.end(), name, name + 4);
  append(p, payload);
  unsigned crc = ~0U;
  for (size_t i = start; i < p.size(); ++i)
  {
    crc ^= p[i];
    for (int k = 0; k < 8; ++k)
      crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0);
  }
  be(p, ~crc, 4);
}
Bytes header(unsigned w, unsigned h, unsigned depth, unsigned type, unsigned interlace)
{
  Bytes p = hex("89504e470d0a1a0a"), fields;
  be(fields, w, 4);
  be(fields, h, 4);
  be(fields, depth, 1);
  be(fields, type, 1);
  be(fields, 0, 2);
  be(fields, interlace, 1);
  chunk(p, "IHDR", fields);
  return p;
}
unsigned long adler(const Bytes &b)
{
  unsigned a = 1, sum = 0;
  for (size_t i = 0; i < b.size(); ++i)
  {
    a = (a + b[i]) % 65521;
    sum = (sum + a) % 65521;
  }
  return (sum << 16) | a;
}
Bytes stored(const Bytes &raw)
{
  Bytes z = hex("7801");
  size_t pos = 0;
  do
  {
    const unsigned n = static_cast<unsigned>(std::min<size_t>(65535, raw.size() - pos));
    be(z, pos + n == raw.size(), 1);
    be(z, n, 1);
    be(z, n >> 8, 1);
    be(z, ~n, 1);
    be(z, (~n) >> 8, 1);
    z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
    pos += n;
  } while (pos < raw.size());
  be(z, adler(raw), 4);
  return z;
}
Bits::Bits()
    : bytes(hex("7801")),
      bit(0)
{
}
void Bits::write(unsigned n, unsigned width)
{
  for (unsigned i = 0; i < width; ++i)
  {
    if (!bit)
      bytes.push_back(0);
    bytes.back() |= static_cast<unsigned char>(((n >> i) & 1) << bit);
    bit = (bit + 1) % 8;
  }
}
void Bits::code(unsigned n, unsigned width)
{
  while (width--)
    write((n >> width) & 1, 1);
}
void Bits::symbol(unsigned n)
{
  if (n < 144)
    code(48 + n, 8);
  else if (n < 256)
    code(400 + n - 144, 9);
  else if (n < 280)
    code(n - 256, 7);
  else
    code(192 + n - 280, 8);
}
Bytes fixed(const Bytes &raw)
{
  Bits b;
  b.write(3, 3);
  for (size_t i = 0; i < raw.size(); ++i)
    b.symbol(raw[i]);
  b.symbol(256);
  be(b.bytes, adler(raw), 4);
  return b.bytes;
}
void dataEnd(Bytes &p, const Bytes &z)
{
  chunk(p, "IDAT", z);
  chunk(p, "IEND", Bytes());
}
Bytes png(unsigned w, unsigned h, unsigned depth, unsigned type, const Bytes &raw)
{
  Bytes p = header(w, h, depth, type);
  dataEnd(p, stored(raw));
  return p;
}
Bytes load(const char *path)
{
  FILE *file = std::fopen(path, "rb");
  CHECK(file != 0);
  Bytes b;
  unsigned char block[8192];
  size_t n;
  while ((n = std::fread(block, 1, sizeof(block), file)))
    b.insert(b.end(), block, block + n);
  CHECK(!std::ferror(file));
  CHECK(!std::fclose(file));
  return b;
}
void save(const char *path, const Bytes &b)
{
  FILE *f = std::fopen(path, "wb");
  CHECK(f != 0);
  CHECK(b.empty() || std::fwrite(&b[0], 1, b.size(), f) == b.size());
  CHECK(!std::fclose(f));
}
namespace
{
  struct Cursor
  {
    const Bytes &data;
    size_t pos;
    explicit Cursor(const Bytes &b)
        : data(b),
          pos(0)
    {
    }
    unsigned byte()
    {
      CHECK(pos < data.size());
      return data[pos++];
    }
    unsigned word()
    {
      const unsigned high = byte();
      return high * 256 + byte();
    }
    void rect(unsigned w, unsigned h)
    {
      CHECK(!word() && !word() && word() == h && word() == w);
    }
  };
} // namespace
Bytes walk(const Bytes &p, unsigned w, unsigned h)
{
  using namespace loka::toolbox;
  pict::PictParseResult result;
  CHECK(!p.empty() && pict::ParsePict(&p[0], p.size(), 0, p.size(), result));
  CHECK(result.pictureOffset == 512 && result.pictureSize == p.size() - 512);
  CHECK(result.width == static_cast<int>(w) && result.height == static_cast<int>(h));
  CHECK(ScanToolboxPictAdmission(&p[512], p.size() - 512).admitsTranslation());
  Cursor c(p);
  for (int i = 0; i < 512; ++i)
    CHECK(!c.byte());
  CHECK(c.word() == (p.size() - 512 <= 32767 ? p.size() - 512 : 0));
  c.rect(w, h);
  CHECK(c.word() == 17 && c.word() == 767 && c.word() == 3072 && c.word() == 65534 && !c.word());
  for (int i = 0; i < 2; ++i)
    CHECK(c.word() == 72 && !c.word());
  c.rect(w, h);
  CHECK(!c.word() && !c.word());
  CHECK(c.word() == 1 && c.word() == 10);
  c.rect(w, h);
  const unsigned stride = ((w + 15) / 16) * 2;
  CHECK(c.word() == (stride < 8 ? 144U : 152U) && c.word() == stride);
  for (int i = 0; i < 3; ++i)
    c.rect(w, h);
  CHECK(!c.word());
  Bytes pixels;
  for (unsigned y = 0; y < h; ++y)
  {
    Bytes raw;
    if (stride < 8)
      while (raw.size() < stride)
        raw.push_back(c.byte());
    else
    {
      const unsigned count = stride <= 250 ? c.byte() : c.word();
      const size_t end = c.pos + count;
      while (c.pos < end)
      {
        const unsigned ctl = c.byte();
        CHECK(ctl != 128);
        if (ctl > 128)
          raw.insert(raw.end(), 257 - ctl, c.byte());
        else
          for (unsigned i = 0; i <= ctl; ++i)
            raw.push_back(c.byte());
      }
      CHECK(c.pos == end && raw.size() == stride);
    }
    for (unsigned x = 0; x < stride * 8; ++x)
    {
      const bool black = (raw[x / 8] & (128 >> (x % 8))) != 0;
      if (x < w)
        pixels.push_back(black);
      else
        CHECK(!black);
    }
  }
  if (c.pos % 2)
    CHECK(!c.byte());
  CHECK(c.word() == 255 && c.pos == p.size());
  return pixels;
}
Bytes convert(const Bytes &p, unsigned width, unsigned height, const char *w, const char *h)
{
  save("in.png", p);
  CHECK(run("in.png", "out.pict", w, h) == 0);
  return walk(load("out.pict"), width, height);
}
