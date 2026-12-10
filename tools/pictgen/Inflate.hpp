#ifndef PICTGEN_INFLATE_HPP
#define PICTGEN_INFLATE_HPP
namespace pictgen
{
  /** Consecutive IDAT payloads, excluding their framing. EOF is -1. */
  struct CompressedBytes
  {
    virtual int next() = 0;

  protected:
    ~CompressedBytes() {}
  };
  /** Receives at most the admitted filtered extent. */
  struct FilteredBytes
  {
    virtual bool put(unsigned char byte) = 0;

  protected:
    ~FilteredBytes() {}
  };
  bool inflate(CompressedBytes &source, FilteredBytes &output, unsigned long extent);
} // namespace pictgen
#endif
