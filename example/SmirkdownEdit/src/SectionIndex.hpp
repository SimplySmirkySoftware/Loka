#pragma once
#include "LinePrefix.hpp"
#include "app/text/TextReader.hpp"

namespace smirkdown
{
  /** Transient prefix state for one whole-document read. */
  struct IndexPass
  {
    LinePrefix prefix;
    bool fenced;
    loka::app::TextPosition pending;
    IndexPass()
        : fenced(false)
    {
    }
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

    bool finish(const loka::app::TextDocument &doc)
    {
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
      unsigned long start = 0;
      for (unsigned long i = 0; i < n; ++i)
      {
        if (bytes[i] == '\n')
        {
          pass.prefix = LinePrefix();
          pass.pending = SectionIndex::Position();
          start = i + 1;
          continue;
        }
        unsigned level = pass.prefix.consume(bytes[i]);
        if (level == LinePrefix::FenceDelimiter)
          pass.fenced = !pass.fenced;
        else if (level && !pass.fenced && (this->count_ < SectionIndex::capacity || this->tailEnd_[level].isNone()))
        {
          SectionIndex::Position pos = pass.pending;
          if (pos.isNone() && !doc.queryPosition(chunk, start, pos))
            return false;
          if (this->count_ < SectionIndex::capacity)
          {
            SectionIndex::Row &row = this->rows_[++this->count_];
            row.start = pos;
            row.level = level;
          }
          else
            for (; level <= 6 && this->tailEnd_[level].isNone(); ++level)
              this->tailEnd_[level] = pos;
        }
      }
      return start >= n || pass.fenced || !pass.prefix.possibleHeading() || !pass.pending.isNone()
             || !this->tailEnd_[1].isNone() || doc.queryPosition(chunk, start, pass.pending);
    }

  private:
    Row rows_[capacity + 1];
    unsigned count_;
    Position end_, tailEnd_[7];
  };

} // namespace smirkdown
