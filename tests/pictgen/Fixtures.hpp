#ifndef PICTGEN_TEST_FIXTURES_HPP
#define PICTGEN_TEST_FIXTURES_HPP
#include <cstdio>
#include <vector>
typedef std::vector<unsigned char> Bytes;
void check(bool ok, const char *expression, int line);
#define CHECK(expr) check((expr), #expr, __LINE__)
extern const char *tool;
extern const char *fixture;
void be(Bytes &b, unsigned long n, unsigned bytes);
Bytes hex(const char *s);
void append(Bytes &to, const Bytes &from);
void chunk(Bytes &png, const char *name, const Bytes &payload);
Bytes header(unsigned w, unsigned h, unsigned depth, unsigned type, unsigned interlace = 0);
Bytes stored(const Bytes &raw);
Bytes fixed(const Bytes &raw);
struct Bits
{
  Bytes bytes;
  unsigned bit;
  Bits();
  void write(unsigned n, unsigned width);
  void code(unsigned n, unsigned width);
  void symbol(unsigned n);
};
unsigned long adler(const Bytes &bytes);
Bytes png(unsigned w, unsigned h, unsigned depth, unsigned type, const Bytes &raw);
void dataEnd(Bytes &p, const Bytes &z);
Bytes load(const char *path);
void save(const char *path, const Bytes &bytes);
enum Fault
{
  Normal,
  WriteLimit,
  MemoryLimit,
  ExclusiveCreate,
  RenameFailure,
  CloseFailure
};
int run(const char *source = "in.png",
        const char *out = "out.pict",
        const char *w = 0,
        const char *h = 0,
        Fault fault = Normal);
Bytes convert(const Bytes &p, unsigned width, unsigned height, const char *w = 0, const char *h = 0);
Bytes walk(const Bytes &picture, unsigned width, unsigned height);
void pixels();
void packing();
void rig();
void refusals();
void limits();
void fileBudget();
void largest();
void publication();
#endif
