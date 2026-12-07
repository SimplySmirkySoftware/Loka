#include "Fixtures.hpp"
#include "PictParser.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
namespace
{
  const char *const matrix[] = {"100000011", "001001000", "010100001", "111000100", "000010110"};
  Bytes expectedMatrix()
  {
    Bytes p;
    for (int y = 0; y < 5; ++y)
      for (int x = 0; x < 9; ++x)
        p.push_back(matrix[y][x] == '1');
    return p;
  }
  Bytes matrixPng(unsigned type, unsigned depth)
  {
    Bytes p = header(9, 5, depth, type);
    if (type == 3)
    {
      chunk(p, "PLTE", hex("ff0000 000000"));
      chunk(p, "tRNS", hex("00"));
    }
    if (type == 0 && depth == 16)
      chunk(p, "tRNS", hex("0002"));
    if (type == 2)
      chunk(p, "tRNS", hex("0000 0000 0001"));
    const Bytes pixels = expectedMatrix();
    Bytes raw;
    for (unsigned y = 0; y < 5; ++y)
    {
      raw.push_back(0);
      for (unsigned x = 0; x < 9; ++x)
      {
        const bool black = pixels[y * 9 + x] != 0;
        const unsigned max = (1U << depth) - 1;
        const unsigned sample = type == 3                  ? static_cast<unsigned>(black)
                                : type == 0 && depth == 16 ? (black ? 1 : 2)
                                                           : (black ? 0 : max);
        if (depth < 8)
        {
          if (x * depth % 8 == 0)
            raw.push_back(0);
          raw.back() |= static_cast<unsigned char>(sample << (8 - depth - x * depth % 8));
        }
        else if (type == 2 || type == 6)
        {
          be(raw, 0, depth / 8);
          be(raw, 0, depth / 8);
          be(raw, black ? 0 : type == 2 ? 1 : max, depth / 8);
          if (type == 6)
            be(raw, black ? max : 0, depth / 8);
        }
        else
        {
          be(raw, sample, depth / 8);
          if (type == 4)
            be(raw, max, depth / 8);
        }
      }
    }
    dataEnd(p, depth == 8 ? fixed(raw) : stored(raw));
    return p;
  }
  Bytes grayPng(unsigned w, unsigned h, const Bytes &gray)
  {
    Bytes raw;
    for (unsigned y = 0; y < h; ++y)
    {
      raw.push_back(0);
      raw.insert(raw.end(), gray.begin() + y * w, gray.begin() + (y + 1) * w);
    }
    return png(w, h, 8, 0, raw);
  }
  // Independent full-grid oracle: pull six preceding errors at each point.
  // No row recycling, packed bits, forward edge writes or resampling here.
  Bytes dots(const Bytes &gray, int w, int h)
  {
    std::vector<int> share(gray.size());
    Bytes bits;
    const int dx[] = {-1, -2, 1, 0, -1, 0}, dy[] = {0, 0, -1, -1, -1, -2};
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
      {
        int value = gray[y * w + x];
        for (unsigned k = 0; k < 6; ++k)
        {
          const int px = x + dx[k], py = y + dy[k];
          if (px >= 0 && px < w && py >= 0)
            value += share[py * w + px];
        }
        value = std::max(0, std::min(value, 255));
        const int error = value < 128 ? value : value - 255;
        bits.push_back(value < 128);
        share[y * w + x] = (error < 0 ? -1 : 1) * (std::abs(error) / 8);
      }
    return bits;
  }
  void expectGray(unsigned w, unsigned h, const Bytes &gray, const char *expected)
  {
    const Bytes result = convert(grayPng(w, h, gray), w, h);
    for (size_t i = 0; i < result.size(); ++i)
      CHECK(result[i] == (expected[i] == '1'));
  }
  void dynamic()
  {
    // One-time provenance (zlib 1.3). Byte 0 of each row selects filter 0..4.
    // Straight subtraction from the matrix above, using its prior raw row:
    // raw = bytes.fromhex("0000ffffffffffff0000 01ff0001ff0001ff0000 "
    //   "020001ff0100ff000001 03810081ff0000018080 04ff00000001ff0001ff")
    // z = zlib.compressobj(9, zlib.DEFLATED, 15, 8, zlib.Z_HUFFMAN_ONLY)
    // print((z.compress(raw) + z.flush()).hex())
    const Bytes compressed = hex("780105c18101803000c320aa1ebe5d1e81aa6259168f35b1f7bab173beb0ac1feb851106");
    CHECK(((compressed[2] >> 1) & 3) == 2);
    Bytes p = header(9, 5, 8, 0);
    for (size_t i = 0; i < compressed.size(); ++i)
    {
      chunk(p, "IDAT", Bytes(1, compressed[i]));
      chunk(p, "IDAT", Bytes());
    }
    chunk(p, "tEXt", hex("610062"));
    chunk(p, "IEND", Bytes());
    CHECK(convert(p, 9, 5) == expectedMatrix());
  }
  void packets(const Bytes &bitmap, const Bytes &encoded)
  {
    Bytes raw = hex("00");
    for (size_t i = 0; i < bitmap.size(); ++i)
      raw.push_back(bitmap[i] ^ 255);
    const unsigned w = static_cast<unsigned>(bitmap.size()) * 8;
    convert(png(w, 1, 1, 0, raw), w, 1);
    const Bytes p = load("out.pict");
    // 512 file header + 82 picture bytes before count and packets.
    Bytes wanted;
    be(wanted, static_cast<unsigned long>(encoded.size()), bitmap.size() > 250 ? 2 : 1);
    append(wanted, encoded);
    CHECK(p.size() >= 594 + wanted.size() && std::equal(wanted.begin(), wanted.end(), p.begin() + 594));
  }
} // namespace
void pixels()
{
  const unsigned types[] = {0, 2, 3, 4, 6};
  for (unsigned i = 0; i < 5; ++i)
    for (unsigned d = 1; d <= 16; d *= 2)
      if ((types[i] == 0 || types[i] == 3 || d >= 8) && !(types[i] == 3 && d == 16))
        CHECK(convert(matrixPng(types[i], d), 9, 5) == expectedMatrix());
  dynamic();
  Bytes low(32, 0x55);
  low.insert(low.begin(), 0);
  CHECK(convert(png(128, 1, 2, 0, low), 128, 1) == dots(Bytes(128, 85), 128, 1));
  CHECK(convert(png(64, 1, 4, 0, low), 64, 1) == dots(Bytes(64, 85), 64, 1));
  // For RGB8 Sub the red byte of pixel two is relative to red, three bytes back.
  CHECK(convert(png(2, 1, 8, 2, hex("01 ff0000 0100ff")), 2, 1) == hex("0101"));
  CHECK(convert(png(2, 1, 8, 2, hex("01 ff0000 00ffff")), 2, 1) == hex("0100"));
  // Rounded luminances are 128 in the first five rows, then 115.
  const char *colors[] = {"1891bfe6", "af0541a9", "607690e7", "381b5a99", "9731e5d1", "443bebce"};
  for (unsigned i = 0; i < 6; ++i)
  {
    Bytes raw(1, 0);
    append(raw, hex(colors[i]));
    CHECK(convert(png(1, 1, 8, 6, raw), 1, 1) == Bytes(1, i == 5));
  }
  // High bytes 127 and 128, with adversarial low bytes.
  CHECK(convert(png(1, 1, 16, 0, hex("007fff")), 1, 1) == Bytes(1, 1));
  CHECK(convert(png(1, 1, 16, 0, hex("008000")), 1, 1) == Bytes(1, 0));
  // White at 128 propagates -15, making 142 black and 143 white.
  expectGray(2, 1, hex("808e"), "01");
  expectGray(2, 1, hex("808f"), "00");
  // A 3x3 to 2x2 area average weights the corner, edges and centre 4:2:2:1.
  Bytes gray = hex("00 ff 00  ff 00 ff  00 00 ff");
  // Rounded values 113,113,57,170. First black adds 14 to the second (=127).
  CHECK(convert(grayPng(3, 3, gray), 2, 2, "2", "2") == hex("01010100"));
  CHECK(convert(grayPng(2, 1, hex("7f80")), 1, 1, "1", "1") == Bytes(1, 0));
  CHECK(convert(grayPng(2, 1, hex("00ff")), 3, 1, "3", "1") == hex("010000"));
  convert(grayPng(1, 1, Bytes(1, 0)), 1, 1);
  Bytes canonical(512, 0);
  append(canonical,
         hex("0056 0000000000010001 001102ff0c00 fffe0000 0048000000480000 "
             "0000000000010001 00000000 0001000a 0000000000010001 00900002 "
             "0000000000010001 0000000000010001 0000000000010001 0000 8000 00ff"));
  CHECK(load("out.pict") == canonical);
}
void packing()
{
  // 8192 * 2060 * 255 exceeds 32 bits even within one vertical contribution.
  Bytes white(2060 * 1025, 255);
  for (unsigned y = 0; y < 2060; ++y)
    white[y * 1025] = 0;
  CHECK(convert(png(8192, 2060, 1, 0, white), 1, 2060, "1", "2060") == Bytes(2060, 0));
  const unsigned widths[] = {48, 49, 2000, 2001, 1024, 1040, 4096};
  for (unsigned i = 0; i < 7; ++i)
  {
    const unsigned w = widths[i];
    Bytes gray(w);
    for (unsigned x = 0; x < w; ++x)
      gray[x] = (x / 13 + x / 7) % 2 ? 255 : 0;
    CHECK(convert(grayPng(w, 1, gray), w, 1) == dots(gray, w, 1));
  }
  packets(hex("1122223333334455"), hex("02112222 fe33 014455"));
  packets(Bytes(130, 231), hex("81e7 01e7e7"));
  Bytes literals;
  for (unsigned i = 0; i < 130; ++i)
    literals.push_back(i);
  Bytes expected(1, 127);
  expected.insert(expected.end(), literals.begin(), literals.begin() + 128);
  append(expected, hex("018081"));
  packets(literals, expected);
  // Each 512-byte row takes 516 packet bytes and a 2-byte count.
  // 130 rows => L=67424, whose 16-bit truncation looks like a legal extent.
  Bytes raw;
  for (int y = 0; y < 130; ++y)
  {
    raw.push_back(0);
    for (int i = 0; i < 512; ++i)
      raw.push_back(static_cast<unsigned char>(i));
  }
  convert(png(4096, 64, 1, 0, Bytes(raw.begin(), raw.begin() + 64 * 513)), 4096, 64);
  convert(png(4096, 130, 1, 0, raw), 4096, 130);
  Bytes p = load("out.pict");
  CHECK(p.size() - 512 == 67424);
  const unsigned truncated = (p.size() - 512) & 65535;
  CHECK(truncated >= 84 && truncated <= 32767);
  p[512] = static_cast<unsigned char>(truncated >> 8);
  p[513] = static_cast<unsigned char>(truncated);
  loka::toolbox::pict::PictParseResult parsed;
  CHECK(loka::toolbox::pict::ParsePict(&p[0], p.size(), 0, p.size(), parsed) && parsed.pictureSize == truncated);
}
void rig()
{
  const unsigned w = 96, h = 64;
  Bytes gray;
  for (unsigned y = 0; y < h; ++y)
    for (unsigned x = 0; x < w; ++x)
    {
      const bool mark = (x >= 3 && x <= 6 && y >= 3 && y <= 15) || (x >= 3 && x <= 17 && y >= 12 && y <= 15);
      gray.push_back(mark || x == y + 23 ? 0 : y >= 32 ? (255 * x) / (w - 1) : 255);
    }
  save("map.png", grayPng(w, h, gray));
  CHECK(run("map.png", "map.pict") == 0);
  const Bytes bits = dots(gray, w, h);
  CHECK(walk(load("map.pict"), w, h) == bits);
  FILE *f = std::fopen("expected.pbm", "wb");
  CHECK(f != 0);
  std::fprintf(f, "P1\n%u %u\n", w, h);
  for (unsigned y = 0; y < h; ++y)
    for (unsigned x = 0; x < w; ++x)
      CHECK(std::fprintf(f, "%d%c", bits[y * w + x], x + 1 == w ? '\n' : ' ') > 0);
  CHECK(!std::fclose(f));
}
