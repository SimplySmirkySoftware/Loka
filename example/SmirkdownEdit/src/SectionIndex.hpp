#pragma once
#include "LinePrefix.hpp"
#include "app/text/TextReader.hpp"
#include <climits>

namespace smirkdown
{
  /** A same-revision chunk address. Interior positions must start a scalar.
      A saved payload end may be resolved only after the reader confirms END. */
  class ChunkLocation
  {
    loka::app::TextChunk chunk_;
    unsigned long byte_;
    ChunkLocation(const loka::app::TextChunk &chunk, unsigned long byte)
        : chunk_(chunk),
          byte_(byte)
    {
    }

  public:
    ChunkLocation()
        : byte_(ULONG_MAX)
    {
    }
    static bool scalarStart(const char *bytes, size_t size, size_t at)
    {
      return at < size && (static_cast<unsigned char>(bytes[at]) & 0xc0) != 0x80;
    }
    static ChunkLocation start(const loka::app::TextChunk &chunk, const char *bytes, size_t size, size_t at)
    {
      // A chunk payload is a bounded reader buffer, so its byte offsets fit the reader's unsigned long.
      return scalarStart(bytes, size, at) ? ChunkLocation(chunk, static_cast<unsigned long>(at)) : ChunkLocation();
    }
    static ChunkLocation pendingEnd(const loka::app::TextChunk &chunk, unsigned long size)
    {
      return ChunkLocation(chunk, size);
    }
    bool resolve(const loka::app::TextDocument &doc, loka::app::TextPosition &out) const
    {
      return this->byte_ != ULONG_MAX && doc.queryPosition(this->chunk_, this->byte_, out);
    }
  };
  /** Transient prefix state for one whole-document read. */
  struct IndexPass
  {
    LineReader reader;
    ChunkLocation pending, last;
  };

  /** Bounded index of selectable headings plus closing peers in the omitted tail. */
  class SectionIndex
  {
  public:
    typedef loka::app::TextPosition Position;
    enum
    {
      capacity = 128
    };
    struct Row
    {
      Position start;
      unsigned level;
      Row()
          : level(0)
      {
      }
    };
    SectionIndex()
        : count_(0)
    {
    }
    unsigned count() const
    {
      return this->count_;
    }
    bool overflow() const
    {
      return !this->tailEnd_[6].isNone();
    }
    const Position &start(unsigned ordinal) const
    {
      return this->rows_[ordinal].start;
    }
    const Position &end() const
    {
      return this->end_;
    }
    const Position &extentEnd(unsigned ordinal) const
    {
      unsigned next = ordinal + 1;
      const unsigned level = this->rows_[ordinal].level;
      while (ordinal && next <= this->count_ && this->rows_[next].level > level)
        ++next;
      if (next <= this->count_)
        return this->start(next);
      if (ordinal && ordinal < this->count_ && !this->tailEnd_[level].isNone())
        return this->tailEnd_[level];
      return this->end_;
    }
    bool resolve(const loka::app::TextDocument &doc, const Position &caret, unsigned &ordinal) const
    {
      if (caret.isNone())
      {
        if (ordinal > this->count_)
          ordinal = this->count_;
        return true;
      }
      unsigned lo = 0, hi = this->count_ + 1;
      while (lo + 1 < hi)
      {
        unsigned mid = lo + (hi - lo) / 2;
        int order;
        if (!doc.queryOrder(this->start(mid), caret, order))
          return false;
        if (order <= 0)
          lo = mid;
        else
          hi = mid;
      }
      ordinal = lo;
      return true;
    }

    bool finish(const loka::app::TextDocument &doc, IndexPass &pass)
    {
      if (!pass.reader.atStart() && !this->finishLine(doc, pass))
        return false;
      if (!this->rows_[0].start.isNone())
        return pass.last.resolve(doc, this->end_);
      if (!doc.queryPositionAtUtf8(0, this->end_))
        return false;
      this->rows_[0].start = this->end_;
      return true;
    }
    bool consume(const loka::app::TextDocument &doc,
                 IndexPass &pass,
                 const loka::app::TextChunk &chunk,
                 const char *bytes,
                 unsigned long n)
    {
      if (this->rows_[0].start.isNone() && !ChunkLocation::start(chunk, bytes, n, 0).resolve(doc, this->rows_[0].start))
        return false;
      pass.last = ChunkLocation::pendingEnd(chunk, n);
      for (unsigned long i = 0; i < n; ++i)
      {
        if (pass.reader.atStart() && (bytes[i] == ' ' || bytes[i] == '#'))
          pass.pending = ChunkLocation::start(chunk, bytes, n, i);
        if (bytes[i] == '\n')
        {
          if (!this->finishLine(doc, pass))
            return false;
        }
        else
          pass.reader.consume(bytes[i]);
      }
      return true;
    }

  private:
    bool finishLine(const loka::app::TextDocument &doc, IndexPass &pass)
    {
      const LineDecision d = pass.reader.finish();
      if (d.role != Heading || (this->count_ == capacity && !this->tailEnd_[d.level].isNone()))
        return true;
      Position pos;
      if (!pass.pending.resolve(doc, pos))
        return false;
      if (this->count_ < capacity)
      {
        Row &row = this->rows_[++this->count_];
        row.level = static_cast<unsigned>(d.level);
        row.start = pos;
      }
      else
        for (size_t n = d.level; n <= 6 && this->tailEnd_[n].isNone(); ++n)
          this->tailEnd_[n] = pos;
      return true;
    }
    Row rows_[capacity + 1];
    unsigned count_;
    Position end_, tailEnd_[7];
  };

} // namespace smirkdown
