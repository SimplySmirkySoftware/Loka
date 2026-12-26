#pragma once
#include <cstddef>

namespace smirkdown
{
  enum LineRole
  {
    Blank,
    Prose,
    IndentedProse,
    Literal,
    ReturnProse,
    Heading,
    OpenFence,
    CodeLine,
    CloseFence,
    ListHead,
    ListField,
    Quoted,
    PipeRow,
    HorizontalRule
  };

  /** A completed physical line's source role and field boundary. */
  struct LineDecision
  {
    LineRole role;
    size_t skip, level;
    char family;
    LineDecision(LineRole r = Prose, size_t s = 0, size_t n = 0, char f = 0)
        : role(r),
          skip(s),
          level(n),
          family(f)
    {
    }
  };

  /** Finite prefix and suffix observations; a physical line never has to be buffered by the index. */
  class PhysicalPrefix
  {
    size_t indent, length, run;
    enum OrdinalPhase
    {
      Other,
      One,
      Two,
      DotOne,
      DotTwo,
      MarkerOne,
      MarkerTwo
    };
    OrdinalPhase ordinal;
    char first;
    bool spaceAfter, whiteSuffix, tickInInfo;

  public:
    PhysicalPrefix()
        : indent(0),
          length(0),
          run(0),
          ordinal(Other),
          first(0),
          spaceAfter(false),
          whiteSuffix(true),
          tickInInfo(false)
    {
    }
    void consume(char c)
    {
      if (c == ' ' && !this->length)
      {
        ++this->indent;
        return;
      }
      if (!this->length)
      {
        this->first = c;
        this->ordinal = c >= '1' && c <= '9' ? One : Other;
      }
      else
        switch (this->ordinal)
        {
        case One:
          this->ordinal = c == '.' ? DotOne : c >= '0' && c <= '9' ? Two : Other;
          break;
        case Two:
          this->ordinal = c == '.' ? DotTwo : Other;
          break;
        case DotOne:
          this->ordinal = c == ' ' ? MarkerOne : Other;
          break;
        case DotTwo:
          this->ordinal = c == ' ' ? MarkerTwo : Other;
          break;
        case Other:
        case MarkerOne:
        case MarkerTwo:
          break;
        }
      if (this->run == this->length && c == this->first)
        ++this->run;
      else
      {
        if (this->run == this->length)
          this->spaceAfter = c == ' ';
        if (c != ' ' && c != '\t')
          this->whiteSuffix = false;
        if (c == '`')
          this->tickInInfo = true;
      }
      ++this->length;
    }
    size_t marker() const
    {
      if (this->first == '-' || this->first == '*')
        return this->length == 1 ? 1 : this->run == 1 && this->spaceAfter ? 2 : 0;
      return this->ordinal == MarkerOne ? 3 : this->ordinal == MarkerTwo ? 4 : 0;
    }
    bool fence() const
    {
      return this->run >= 3 && (this->first == '~' || this->first == '`');
    }
    bool rule() const
    {
      return this->run == 3 && this->length == 3 && (this->first == '-' || this->first == '*');
    }
    bool atStart() const
    {
      return !this->indent && !this->length;
    }
    bool isBlank() const
    {
      return !this->length || (this->first == '\t' && this->whiteSuffix);
    }
    LineDecision decide(size_t &depth, char &fenceChar, size_t &fenceWidth) const
    {
      const char c = this->first;
      if (fenceWidth != 0)
      {
        if (this->indent <= 3 && c == fenceChar && this->run >= fenceWidth && this->whiteSuffix)
        {
          fenceWidth = 0;
          return LineDecision(CloseFence);
        }
        return LineDecision(CodeLine);
      }
      if (this->isBlank())
      {
        depth = 0;
        return LineDecision(Blank);
      }
      const size_t marker = this->marker(), owner = this->indent / 2;
      if (marker && this->indent % 2 == 0 && owner <= depth)
      {
        depth = owner + 1;
        return LineDecision(ListHead, this->indent + marker, depth, c == '-' || c == '*' ? c : '.');
      }
      if (owner && depth)
      {
        if (owner >= depth)
          return LineDecision(ListField, 2 * depth, depth);
        depth = 0;
        return LineDecision(marker ? Literal : ReturnProse, this->indent);
      }
      depth = 0;
      if (marker)
        return LineDecision(Literal);
      if (!this->indent && c == '>' && (this->length == 1 || (this->run == 1 && this->spaceAfter)))
        return LineDecision(Quoted, this->length == 1 ? 1 : 2);
      if (this->indent <= 3 && c == '#')
      {
        if (this->run <= 6 && (this->length == this->run || this->spaceAfter))
          return LineDecision(Heading, this->indent + this->run + (this->length != this->run), this->run);
        return LineDecision(Literal);
      }
      if (this->indent <= 3 && this->fence() && (c != '`' || !this->tickInInfo))
      {
        fenceChar = c;
        fenceWidth = this->run;
        return LineDecision(OpenFence);
      }
      if (!this->indent && this->rule())
        return LineDecision(HorizontalRule);
      if (!this->indent && c == '|')
        return LineDecision(PipeRow);
      return LineDecision(this->indent >= 4 || (!this->indent && c == '\t') ? IndentedProse : Prose);
    }
    bool literalField() const
    {
      return this->indent || this->first == '\t' || this->first == '#' || this->first == '>' || this->first == '|'
             || this->marker() || this->rule() || this->fence();
    }
  };

  /** Streaming root/list/fence context at a source position, including its unfinished prefix. */
  class LineReader
  {
    PhysicalPrefix line_;
    size_t depth_, fenceWidth_;
    char fenceChar_;

  public:
    LineReader()
        : depth_(0),
          fenceWidth_(0),
          fenceChar_(0)
    {
    }
    bool atStart() const
    {
      return this->line_.atStart();
    }
    bool inCode() const
    {
      return this->fenceWidth_ != 0;
    }
    void consume(char c)
    {
      if (c == '\n')
        this->finish();
      else
        this->line_.consume(c);
    }
    LineDecision finish()
    {
      const PhysicalPrefix p = this->line_;
      this->line_ = PhysicalPrefix();
      return p.decide(this->depth_, this->fenceChar_, this->fenceWidth_);
    }
  };
} // namespace smirkdown
