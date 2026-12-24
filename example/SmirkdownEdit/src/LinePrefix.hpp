#pragma once
#include <string>

namespace smirkdown
{
  /** Streaming grammar for the only prefixes that affect section boundaries. */
  class LinePrefix
  {
    enum Phase
    {
      Indent,
      Hashes,
      Ticks,
      Done
    };
    Phase phase_;
    unsigned count_;

  public:
    enum
    {
      FenceDelimiter = 7
    };
    LinePrefix()
        : phase_(Indent),
          count_(0)
    {
    }
    bool possibleHeading() const
    {
      return this->phase_ == Indent || this->phase_ == Hashes;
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
        this->phase_ = c == '#' ? Hashes : c == '`' ? Ticks : Done;
      }
      if (this->phase_ == Hashes && c == '#' && ++this->count_ <= 6)
        return 0;
      if (this->phase_ == Ticks && c == '`' && ++this->count_ < 3)
        return 0;
      unsigned token = this->phase_ == Hashes && c == ' '  ? this->count_
                       : this->phase_ == Ticks && c == '`' ? FenceDelimiter
                                                           : 0;
      this->phase_ = Done;
      return token;
    }
    static unsigned classify(const std::string &line)
    {
      LinePrefix prefix;
      for (std::size_t i = 0; i < line.size() && prefix.phase_ != Done; ++i)
      {
        unsigned token = prefix.consume(line[i]);
        if (token)
          return token;
      }
      return 0;
    }
  };
} // namespace smirkdown
