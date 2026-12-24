#pragma once
#include <string>

namespace smirkdown
{
  /** The character and full run length of an opening or closing delimiter. */
  class FenceMarker
  {
    char character_;
    size_t length_;

  public:
    FenceMarker(char c = 0, size_t length = 0)
        : character_(c),
          length_(length)
    {
    }
    bool valid() const
    {
      return this->length_ >= 3;
    }
    bool closes(const FenceMarker &open) const
    {
      return open.valid() && this->character_ == open.character_ && this->length_ >= open.length_;
    }
  };

  /** Incremental Markdown line prefix, shared by the index and the parser. */
  class LinePrefix
  {
    enum Phase
    {
      Indent,
      Hashes,
      Backticks,
      Tildes,
      BacktickSuffix,
      TildeSuffix,
      Heading,
      Done
    };
    Phase phase_;
    size_t count_;

  public:
    LinePrefix()
        : phase_(Indent),
          count_(0)
    {
    }
    bool possibleHeading() const
    {
      return this->phase_ == Indent || this->phase_ == Hashes;
    }
    unsigned heading() const
    {
      return this->phase_ == Heading ? static_cast<unsigned>(this->count_) : 0;
    }
    FenceMarker marker() const
    {
      if (this->phase_ == Backticks || this->phase_ == BacktickSuffix)
        return FenceMarker('`', this->count_);
      if (this->phase_ == Tildes || this->phase_ == TildeSuffix)
        return FenceMarker('~', this->count_);
      return FenceMarker();
    }
    unsigned consume(char c)
    {
      if (this->phase_ == Indent)
      {
        if (c == ' ')
        {
          if (++this->count_ > 3)
            this->phase_ = Done;
          return 0;
        }
        this->count_ = 0;
        this->phase_ = c == '#' ? Hashes : c == '`' ? Backticks : c == '~' ? Tildes : Done;
      }
      if (this->phase_ == Hashes)
      {
        if (c == '#' && ++this->count_ <= 6)
          return 0;
        this->phase_ = c == ' ' ? Heading : Done;
        return this->heading();
      }
      if (this->phase_ == Backticks || this->phase_ == Tildes)
      {
        if (c == (this->phase_ == Backticks ? '`' : '~'))
          ++this->count_;
        else
          this->phase_ = this->phase_ == Backticks ? BacktickSuffix : TildeSuffix;
      }
      return 0;
    }
    static LinePrefix classify(const std::string &line)
    {
      LinePrefix prefix;
      for (size_t i = 0; i < line.size(); ++i)
      {
        prefix.consume(line[i]);
        if (prefix.phase_ != Indent && prefix.phase_ != Hashes && prefix.phase_ != Backticks && prefix.phase_ != Tildes)
          break;
      }
      return prefix;
    }
    void finishLine(FenceMarker &open) const
    {
      const FenceMarker mark = this->marker();
      if (!open.valid())
        open = mark;
      else if (mark.closes(open))
        open = FenceMarker();
    }
  };
} // namespace smirkdown
