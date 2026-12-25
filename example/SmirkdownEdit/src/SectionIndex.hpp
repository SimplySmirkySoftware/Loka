#pragma once
#include "LinePrefix.hpp"
#include "app/text/TextReader.hpp"

namespace smirkdown
{
  /** Transient prefix state for one whole-document read. */
  struct IndexPass
  {
    LineReader reader;
    loka::app::TextPosition pending;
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
      if (!pass.reader.atStart())
        this->finishLine(pass);
      if (!this->end_.isNone())
        return true;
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
      if (this->rows_[0].start.isNone() && !doc.queryPosition(chunk, 0, this->rows_[0].start))
        return false;
      if (!doc.queryPosition(chunk, n, this->end_))
        return false;
      for (unsigned long i = 0; i < n; ++i)
      {
        if (pass.reader.atStart() && (bytes[i] == ' ' || bytes[i] == '#') && !doc.queryPosition(chunk, i, pass.pending))
          return false;
        if (bytes[i] == '\n')
          this->finishLine(pass);
        else
          pass.reader.consume(bytes[i]);
      }
      return true;
    }

  private:
    void finishLine(IndexPass &pass)
    {
      LineDecision decision = pass.reader.finish();
      if (decision.role == Heading)
      {
        if (this->count_ < capacity)
        {
          Row &r = this->rows_[++this->count_];
          r.level = static_cast<unsigned>(decision.level);
          r.start = pass.pending;
        }
        else
          for (size_t n = decision.level; n <= 6 && this->tailEnd_[n].isNone(); ++n)
            this->tailEnd_[n] = pass.pending;
      }
      pass.pending = Position();
    }
    Row rows_[capacity + 1];
    unsigned count_;
    Position end_, tailEnd_[7];
  };

} // namespace smirkdown
