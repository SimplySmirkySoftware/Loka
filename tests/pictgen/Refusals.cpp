#include "Fixtures.hpp"
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
namespace
{
  const Bytes seed = hex("70726576696f7573");
  void clean()
  {
    DIR *dir = opendir(".");
    CHECK(dir != 0);
    while (struct dirent *entry = readdir(dir))
      CHECK(!std::strstr(entry->d_name, ".lokapictgen-"));
    CHECK(!closedir(dir));
  }
  void diagnostic()
  {
    const Bytes msg = load("stderr.log");
    CHECK(msg.size() > 1 && msg.back() == '\n' && std::count(msg.begin(), msg.end(), '\n') == 1);
  }
  void reason(const char *part)
  {
    Bytes message = load("stderr.log");
    message.push_back(0);
    CHECK(std::strstr(reinterpret_cast<const char *>(&message[0]), part) != 0);
  }
  void rejected(const char *name, const Bytes &p, const char *w = 0, const char *h = 0, Fault fault = Normal)
  {
    fixture = name;
    save("in.png", p);
    save("out.pict", seed);
    CHECK(run("in.png", "out.pict", w, h, fault) == 1);
    diagnostic();
    CHECK(load("out.pict") == seed);
    clean();
  }
  void stream(const char *name, const Bytes &z)
  {
    Bytes p = header(1, 1, 8, 0);
    dataEnd(p, z);
    rejected(name, p);
  }
  void before(const char *name, const char *tag, const Bytes &bytes)
  {
    Bytes p = header(1, 1, 8, 0);
    chunk(p, tag, bytes);
    dataEnd(p, stored(hex("0000")));
    rejected(name, p);
  }
  Bytes match(unsigned literal, unsigned dist)
  {
    Bits b;
    b.write(3, 3);
    b.symbol(0);
    b.symbol(literal);
    if (literal <= 285)
      b.code(dist, 5);
    b.symbol(256);
    be(b.bytes, 1, 4);
    return b.bytes;
  }
  // A dynamic precode with four length-two codes for 0,1,16,18.
  Bits dynamicHeader(bool validAlphabet, unsigned distanceCount = 1)
  {
    Bits b;
    b.write(5, 3);
    b.write(0, 5);
    b.write(distanceCount - 1, 5);
    b.write(14, 4);
    const unsigned lens[] = {2, 0, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2};
    for (unsigned i = 0; i < 18; ++i)
      b.write(validAlphabet ? lens[i] : 0, 3);
    return b;
  }
  void zeroLengths(Bits &b, unsigned n)
  {
    b.code(3, 2);
    b.write(n - 11, 7);
  }
  void dynamicTrees()
  {
    Bits b = dynamicHeader(1);
    b.code(1, 2);
    zeroLengths(b, 138);
    zeroLengths(b, 117);
    b.code(1, 2);
    b.code(0, 2); // literals 0 and EOB, no distances
    b.code(0, 1);
    b.code(0, 1);
    b.code(1, 1);
    be(b.bytes, 0x00020001, 4);
    Bytes p = header(1, 1, 8, 0);
    dataEnd(p, b.bytes);
    CHECK(convert(p, 1, 1) == Bytes(1, 1));
    // A one-bit distance alphabet followed by eleven unused symbols. The
    // final repeat fills the declared table exactly.
    Bits finalRepeat = dynamicHeader(true, 12);
    finalRepeat.code(1, 2);
    zeroLengths(finalRepeat, 138);
    zeroLengths(finalRepeat, 117);
    finalRepeat.code(1, 2);
    finalRepeat.code(1, 2);
    zeroLengths(finalRepeat, 11);
    finalRepeat.code(0, 1);
    finalRepeat.code(0, 1);
    finalRepeat.code(1, 1);
    be(finalRepeat.bytes, 0x20001, 4);
    p = header(1, 1, 8, 0);
    dataEnd(p, finalRepeat.bytes);
    CHECK(convert(p, 1, 1) == Bytes(1, 1));
    Bytes reserved = b.bytes;
    reserved[2] |= 2;
    stream("reserved block with otherwise valid dynamic body", reserved);
    b = dynamicHeader(0);
    stream("empty code length tree", b.bytes);
    b = dynamicHeader(1);
    b.code(2, 2);
    b.write(0, 2);
    stream("repeat without predecessor", b.bytes);
    b = dynamicHeader(1);
    zeroLengths(b, 138);
    zeroLengths(b, 138);
    stream("repeat overruns alphabet", b.bytes);
    b = dynamicHeader(1);
    zeroLengths(b, 138);
    zeroLengths(b, 120);
    stream("missing end symbol", b.bytes);
    b = dynamicHeader(1);
    b.code(1, 2);
    b.code(1, 2);
    zeroLengths(b, 138);
    zeroLengths(b, 116);
    b.code(1, 2);
    b.code(0, 2);
    stream("oversubscribed literal tree", b.bytes);
  }
} // namespace
void refusals()
{
  const Bytes raw = hex("0000"), z = stored(raw), base = png(1, 1, 8, 0, raw);
  CHECK(convert(base, 1, 1) == Bytes(1, 1));
  Bytes p = header(1, 1, 8, 0, 1);
  dataEnd(p, z);
  rejected("Adam7", p);
  p = base;
  p[1] = 0;
  rejected("signature", p);
  p = base;
  p[32] ^= 1;
  rejected("IHDR CRC", p);
  p = base;
  p.back() ^= 1;
  rejected("IEND CRC", p);
  Bytes padded = z;
  padded.push_back(0xa5);
  p = header(1, 1, 8, 0);
  dataEnd(p, padded);
  fixture = "padding after Adler in final IDAT";
  CHECK(convert(p, 1, 1) == Bytes(1, 1));
  p[p.size() - 13] ^= 1; // Last IDAT CRC byte, immediately before IEND.
  rejected("padded IDAT CRC", p);
  p = base;
  p[p.size() - 13] ^= 1;
  rejected("IDAT CRC", p);
  p = base;
  p.push_back(0);
  rejected("trailing bytes", p);
  p = base;
  p.resize(p.size() - 12);
  rejected("missing IEND", p);
  p = header(1, 1, 8, 0);
  chunk(p, "IDAT", z);
  chunk(p, "IEND", hex("00"));
  rejected("nonempty IEND", p);
  p = header(1, 1, 8, 0);
  chunk(p, "IDAT", z);
  chunk(p, "tEXt", hex("610062"));
  chunk(p, "IDAT", Bytes());
  chunk(p, "IEND", Bytes());
  rejected("nonconsecutive IDAT", p);
  p = header(1, 1, 8, 0);
  chunk(p, "IDAT", z);
  chunk(p, "tRNS", Bytes(2));
  chunk(p, "IEND", Bytes());
  rejected("late transparency", p);
  p = header(1, 1, 8, 0);
  chunk(p, "IDAT", z);
  chunk(p, "IDAT", hex("00"));
  chunk(p, "IEND", Bytes());
  rejected("extra IDAT byte", p);
  p = header(1, 1, 8, 0);
  chunk(p, "IDAT", z);
  chunk(p, "gAMA", hex("0000b18f"));
  chunk(p, "IEND", Bytes());
  rejected("late gAMA", p);
  const Bytes gamma = hex("0000b18f");
  p = header(1, 1, 1, 3);
  chunk(p, "gAMA", gamma);
  chunk(p, "PLTE", hex("000000"));
  chunk(p, "bKGD", hex("00"));
  dataEnd(p, z);
  CHECK(convert(p, 1, 1) == Bytes(1, 1));
  p = header(1, 1, 1, 3);
  chunk(p, "PLTE", hex("000000"));
  chunk(p, "gAMA", gamma);
  dataEnd(p, z);
  rejected("gAMA follows palette", p);
  p = header(1, 1, 8, 0);
  chunk(p, "gAMA", gamma);
  chunk(p, "gAMA", gamma);
  dataEnd(p, z);
  rejected("duplicate gAMA", p);
  p = header(1, 1, 1, 3);
  chunk(p, "bKGD", hex("00"));
  chunk(p, "PLTE", hex("000000"));
  dataEnd(p, z);
  rejected("indexed background before palette", p);
  p = header(1, 1, 8, 2);
  chunk(p, "bKGD", Bytes(6));
  chunk(p, "PLTE", Bytes(3));
  dataEnd(p, stored(Bytes(4)));
  rejected("optional palette after background", p);
  p = header(1, 1, 8, 0);
  chunk(p, "IDAT", z);
  chunk(p, "sPLT", Bytes());
  chunk(p, "IEND", Bytes());
  rejected("suggested palette after raster", p);
  before("APNG", "acTL", Bytes(8));
  before("APNG frame control", "fcTL", Bytes(26));
  before("APNG frame data", "fdAT", Bytes(4));
  before("unknown critical", "ABCD", Bytes());
  before("second IHDR", "IHDR", Bytes(13));
  before("invalid chunk name", "a1CD", Bytes());
  before("short gray key", "tRNS", hex("00"));
  before("gray key outside depth", "tRNS", hex("0100"));
  before("histogram without palette", "hIST", hex("0001"));
  before("palette forbidden", "PLTE", hex("000000"));
  p = header(1, 1, 8, 0);
  chunk(p, "tRNS", hex("0000"));
  chunk(p, "tRNS", hex("0000"));
  dataEnd(p, z);
  rejected("duplicate transparency", p);
  for (unsigned i = 10; i <= 11; ++i)
  {
    Bytes fields = hex("00000001 00000001 0800 000000");
    fields[i] = 1;
    p = hex("89504e470d0a1a0a");
    chunk(p, "IHDR", fields);
    dataEnd(p, z);
    rejected(i == 10 ? "IHDR compression" : "IHDR filter method", p);
  }
  p = header(1, 1, 8, 0);
  chunk(p, "abCD", Bytes(32768, 42));
  dataEnd(p, z);
  CHECK(convert(p, 1, 1) == Bytes(1, 1));
  p[33 + 8 + 32768] ^= 1;
  rejected("skipped chunk CRC", p);
  p = header(1, 1, 1, 3);
  chunk(p, "PLTE", hex("000000"));
  chunk(p, "tRNS", Bytes()); // Every palette entry takes the default opaque alpha.
  dataEnd(p, z);
  CHECK(convert(p, 1, 1) == Bytes(1, 1));
  p = header(1, 1, 1, 3);
  chunk(p, "PLTE", hex("000000"));
  dataEnd(p, stored(hex("0080")));
  rejected("palette index", p);
  p = header(1, 1, 1, 3);
  dataEnd(p, z);
  rejected("missing palette", p);
  p = header(1, 1, 1, 3);
  chunk(p, "PLTE", Bytes(9));
  dataEnd(p, z);
  rejected("palette exceeds depth", p);
  p = header(1, 1, 1, 3);
  chunk(p, "tRNS", hex("00"));
  chunk(p, "PLTE", Bytes(3));
  dataEnd(p, z);
  rejected("tRNS before palette", p);
  p = header(1, 1, 1, 3);
  chunk(p, "PLTE", Bytes(3));
  chunk(p, "tRNS", Bytes(2));
  dataEnd(p, z);
  rejected("tRNS exceeds palette", p);
  rejected("illegal IHDR pair", png(1, 1, 4, 2, Bytes(3)));
  rejected("invalid filter", png(1, 1, 8, 0, hex("0500")));
  Bytes bad = z;
  bad.back() ^= 1;
  stream("bad Adler, good CRC", bad);
  bad = z;
  bad.resize(bad.size() - 1);
  stream("truncated Adler", bad);
  stream("short expansion", stored(hex("00")));
  reason("compressed image");
  stream("long expansion", stored(hex("000000")));
  bad = z;
  bad[5] ^= 1;
  stream("stored complement", bad);
  bad = z;
  bad[0] = 0x69;
  bad[1] = 0x1c;
  stream("compression method", bad);
  bad = z;
  bad[0] = 0x88;
  bad[1] = 0x1c;
  stream("window exponent", bad);
  bad = z;
  bad[1] = 0x20;
  stream("preset dictionary", bad);
  bad = z;
  bad[1] ^= 1;
  stream("FCHECK", bad);
  bad = z;
  bad[2] = 7;
  stream("reserved block", bad);
  bad = z;
  bad[2] = 5;
  bad[3] = 31;
  stream("reserved HLIT", bad);
  stream("reserved literal", match(286, 0));
  stream("reserved distance", match(257, 30));
  stream("distance exceeds history", match(257, 1));
  dynamicTrees();
  Bits overlap;
  overlap.write(3, 3);
  overlap.symbol(0);
  overlap.symbol(285);
  overlap.code(0, 5);
  overlap.symbol(256);
  be(overlap.bytes, 0x01030001, 4);
  p = header(258, 1, 8, 0);
  dataEnd(p, overlap.bytes);
  CHECK(convert(p, 258, 1) == Bytes(258, 1));
  Bits repeat;
  repeat.write(3, 3);
  repeat.symbol(0);
  repeat.symbol(255);
  repeat.symbol(0);
  repeat.symbol(262);
  repeat.code(1, 5);
  repeat.symbol(256);
  be(repeat.bytes, adler(hex("00 ff00 ff00 ff00 ff00 ff00")), 4);
  p = header(10, 1, 8, 0);
  dataEnd(p, repeat.bytes);
  CHECK(convert(p, 10, 1) == hex("0001 0001 0001 0001 0001"));
  // 257 literal zeros followed by a length-three match exactly 257 bytes back.
  Bits b;
  b.write(3, 3);
  for (unsigned i = 0; i < 257; ++i)
    b.symbol(0);
  b.symbol(257);
  b.code(16, 5);
  b.write(0, 7);
  b.symbol(256);
  be(b.bytes, 0x01040001, 4);
  p = header(259, 1, 8, 0);
  dataEnd(p, b.bytes);
  CHECK(convert(p, 259, 1) == Bytes(259, 1));
  b.bytes[0] = 8;
  b.bytes[1] = 29;
  p = header(259, 1, 8, 0);
  dataEnd(p, b.bytes);
  rejected("match exceeds declared 256-byte window", p);
}
void limits()
{
  const Bytes base = png(1, 1, 8, 0, hex("0000"));
  const char *bad[] = {"", "0", "-1", "+1", " 1", "1 ", "1.0", "4097", "4294967297", "9999999999999999999999999999"};
  for (unsigned i = 0; i < sizeof(bad) / sizeof(*bad); ++i)
  {
    rejected("size width", base, bad[i], "1");
    reason("--size");
    rejected("size height", base, "1", bad[i]);
    reason("--size");
  }
  CHECK(convert(base, 4096, 1, "04096", "1") == Bytes(4096, 1));
  CHECK(convert(base, 1, 4096, "1", "4096") == Bytes(4096, 1));
  rejected("source width zero", png(0, 1, 8, 0, hex("0000")), "1", "1");
  reason("PNG header");
  rejected("source height zero", png(1, 0, 8, 0, Bytes()), "1", "1");
  reason("PNG header");
  rejected("source width 8193", png(8193, 1, 8, 0, Bytes(8194)), "1", "1");
  rejected("source height 8193", png(1, 8193, 8, 0, Bytes(8193 * 2)), "1", "1");
  rejected("implicit output width", png(4097, 1, 8, 0, Bytes(4098)));
  reason("output exceeds");
  rejected("implicit output height", png(1, 4097, 8, 0, Bytes(8194)));
}
void fileBudget()
{
  const Bytes base = png(1, 1, 8, 0, hex("0000"));
  // Exactly 64 MiB with a skipped private chunk. Extend by a valid byte
  // inside a newly framed chunk for the otherwise valid over-budget twin.
  for (unsigned excess = 0; excess <= 1; ++excess)
  {
    const unsigned long count = 64UL * 1024 * 1024 - static_cast<unsigned long>(base.size()) - 12 + excess;
    Bytes prefix = header(1, 1, 8, 0);
    be(prefix, count, 4);
    append(prefix, hex("6c6f4b61")); // loKa
    save("in.png", prefix);
    FILE *file = std::fopen("in.png", "r+b");
    CHECK(file != 0);
    CHECK(!std::fseek(file, static_cast<long>(prefix.size() + count), SEEK_SET));
    // A sparse hole reads as zero. Compute its CRC incrementally.
    unsigned crc = ~0U;
    for (unsigned long i = 0; i < count + 4; ++i)
    {
      crc ^= i < 4 ? prefix[prefix.size() - 4 + i] : 0;
      for (int bit = 0; bit < 8; ++bit)
        crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0);
    }
    Bytes tail;
    be(tail, ~crc, 4);
    dataEnd(tail, stored(hex("0000")));
    CHECK(std::fwrite(&tail[0], 1, tail.size(), file) == tail.size());
    CHECK(!std::fclose(file));
    save("out.pict", seed);
    CHECK(run() == static_cast<int>(excess));
    if (excess)
    {
      diagnostic();
      CHECK(load("out.pict") == seed);
      clean();
    }
    else
      CHECK(walk(load("out.pict"), 1, 1) == Bytes(1, 1));
  }
}
void largest()
{
  // Entire RGBA16 raster is transparent. One literal zero, then overlapping
  // 258-byte runs at distance one. The filter byte is zero on every row.
  fixture = "8192 square RGBA16";
  unsigned long remaining = 8192UL * 65537;
  const unsigned long checksum = ((remaining % 65521) << 16) | 1;
  Bits b;
  b.write(3, 3);
  b.symbol(0);
  --remaining;
  while (remaining >= 258)
  {
    b.symbol(285);
    b.code(0, 5);
    remaining -= 258;
  }
  while (remaining--)
    b.symbol(0);
  b.symbol(256);
  be(b.bytes, checksum, 4);
  Bytes p = header(8192, 8192, 16, 6);
  dataEnd(p, b.bytes);
  save("in.png", p);
  CHECK(run("in.png", "out.pict", "1", "1", MemoryLimit) == 0);
  CHECK(walk(load("out.pict"), 1, 1) == Bytes(1, 0));
}
void publication()
{
  const Bytes p = png(1, 1, 8, 0, hex("0000"));
  save("in.png", p);
  const char *aliases[] = {"in.png", "./in.png", "alias.png"};
  unlink("alias.png");
  CHECK(!link("in.png", "alias.png"));
  for (unsigned i = 0; i < 3; ++i)
  {
    CHECK(run("in.png", aliases[i]) == 1);
    diagnostic();
    reason("same file");
    CHECK(load("in.png") == p && load(aliases[i]) == p);
    clean();
  }
  CHECK(!unlink("alias.png"));
#ifdef __linux__
  // A preexisting sibling owns its name, even if it resembles the template.
  save(".lokapictgen-XXXXXX", seed);
  save("out.pict", seed);
  CHECK(run("in.png", "out.pict", 0, 0, ExclusiveCreate) == 0);
  CHECK(walk(load("out.pict"), 1, 1) == Bytes(1, 1));
  CHECK(load(".lokapictgen-XXXXXX") == seed);
  CHECK(!unlink(".lokapictgen-XXXXXX"));
  clean();
#endif
  save("in.png", seed);
  CHECK(run("in.png", "./in.png") == 1);
  diagnostic();
  reason("same file");
  CHECK(load("in.png") == seed);
  clean();
  rejected("write limit", p, 0, 0, WriteLimit);
#ifdef __linux__
  rejected("rename refused", p, 0, 0, RenameFailure);
  reason("cannot publish picture");
  rejected("close refused", p, 0, 0, CloseFailure);
  reason("cannot publish picture");
#endif
  mkdir("locked", 0700);
  save("locked/out.pict", seed);
  CHECK(!chmod("locked", 0500));
  const int status = run("in.png", "locked/out.pict");
  CHECK(!chmod("locked", 0700));
  if (geteuid() != 0)
  {
    CHECK(status == 1 && load("locked/out.pict") == seed);
    diagnostic();
    reason("cannot create sibling temporary");
  }
  else
    std::fprintf(stderr, "[skip] root bypasses directory permissions\n");
  CHECK(!chdir("locked"));
  clean();
  CHECK(!chdir(".."));
  CHECK(convert(p, 1, 1) == Bytes(1, 1));
  clean();
}
