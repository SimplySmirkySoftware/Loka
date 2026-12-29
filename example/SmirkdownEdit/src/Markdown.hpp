#pragma once
#include "Inline.hpp"
#include "app/doc/List.hpp"
#include "LinePrefix.hpp"
namespace smirkdown
{
  namespace markup
  {
    typedef std::vector<AttributedString> Cells;
    enum Kind
    {
      Para,
      Head,
      Bullet,
      Number,
      Quote,
      Fence,
      Grid,
      Rule
    };
    /** The source opening of one projected list, including ordinal restarts. */
    class ListIdentity
    {
      size_t start_;

    public:
      explicit ListIdentity(size_t start = 0)
          : start_(start)
      {
      }
      bool operator==(const ListIdentity &other) const
      {
        return this->start_ == other.start_;
      }
    };
    /** One semantic block of an immutable capture, with authored runs or table rows. */
    struct Block
    {
      Kind kind;
      unsigned level;
      ListIdentity list;
      Source text;
      AttributedString runs;
      std::vector<Cells> rows;
      Block()
          : kind(Para),
            level(0)
      {
      }
    };
    inline PhysicalPrefix fieldPrefix(const Source &field)
    {
      PhysicalPrefix p;
      for (size_t i = 0; i < field.size(); ++i)
        p.consume(field[i]);
      return p;
    }
    typedef std::vector<Source> Fields;
    inline Fields splitRow(const Source &s)
    {
      Fields row;
      if (s.size() < 2 || s[0] != '|' || s[s.size() - 1] != '|')
        return row;
      Source cell;
      size_t slashes = 0;
      for (size_t i = 1; i < s.size(); ++i)
      {
        if (s[i] == '|')
        {
          if (slashes > 1 || (slashes && i + 1 == s.size()))
            return Fields();
          if (slashes)
          {
            cell[cell.size() - 1] = '|';
          }
          else
          {
            size_t a = !cell.empty() && cell[0] == ' ' ? 1 : 0, b = cell.size();
            if (b > a && cell[b - 1] == ' ')
              --b;
            row.push_back(cell.substr(a, b - a));
            cell.clear();
          }
        }
        else
          cell += s[i];
        slashes = s[i] == '\\' ? slashes + 1 : 0;
      }
      return row;
    }
    inline bool divider(const Fields &row, size_t width)
    {
      if (!width || row.size() != width)
        return false;
      for (size_t i = 0; i < width; ++i)
      {
        const Source &s = row[i];
        size_t a = !s.empty() && s[0] == ':', b = s.size();
        if (b > a && s[b - 1] == ':')
          --b;
        if (b - a < 3 || s.find_first_not_of('-', a) < b)
          return false;
      }
      return true;
    }
    /** Joins complete fields only after both neighbors' scan modes are known. */
    class JoinedFields
    {
      Runs runs_;
      enum Join
      {
        First,
        Soft,
        Slash
      };
      Join join_;

    public:
      JoinedFields()
          : join_(First)
      {
      }
      void add(const Source &field, bool literal)
      {
        if (this->join_ != First)
        {
          if (this->join_ == Slash)
            this->runs_.put(literal ? "\\ " : "\n");
          else
            this->runs_.put(" ");
        }
        if (literal)
        {
          this->runs_.put(field);
          this->join_ = Soft;
        }
        else
          this->join_ = scanField(field, this->runs_) ? Slash : Soft;
      }
      bool finish(AttributedString &runs)
      {
        if (this->join_ == Slash)
          this->runs_.put("\\");
        return this->runs_.build(runs);
      }
    };
    /** One bounded field and its completed source decision, preserving the presence of LF. */
    struct PhysicalLine
    {
      LineDecision decision;
      Source::const_iterator first, last;
      bool lf;
      PhysicalLine(LineDecision d, Source::const_iterator start, Source::const_iterator end, bool newline)
          : decision(d),
            first(start),
            last(end),
            lf(newline)
      {
      }
      bool nestedItem() const
      {
        return this->decision.role == ListHead && this->decision.level > 1;
      }
      Source bytes() const
      {
        return Source(this->first, this->last);
      }
      Source field() const
      {
        return Source(this->first + this->decision.skip, this->last);
      }
    };
    /** Classifies one physical line on demand; a production can inspect its successor without consuming it. */
    class PhysicalLines
    {
      Source::const_iterator next_, end_;
      LineReader context_;
      bool completeEnd_, lost_;
      PhysicalLine line_;

    public:
      PhysicalLines(const Source &input, const LineReader &context, bool completeEnd)
          : next_(input.begin()),
            end_(input.end()),
            context_(context),
            completeEnd_(completeEnd),
            lost_(true),
            line_(LineDecision(), input.end(), input.end(), false)
      {
      }
      bool empty() const
      {
        return this->next_ == this->end_;
      }
      PhysicalLine &front()
      {
        if (this->line_.first == this->next_)
          return this->line_;
        const bool fragment = !this->context_.atStart(), code = this->context_.inCode();
        Source::const_iterator end = this->next_;
        while (end != this->end_ && *end != '\n')
          this->context_.consume(*end++);
        const bool lf = end != this->end_;
        LineDecision d = this->context_.finish();
        if (fragment || (!lf && !this->completeEnd_))
          d = LineDecision(fragment ? (end == this->next_ ? Blank : Literal) : code ? CodeLine : Literal);
        if (d.role == ListHead && d.level == 1)
          this->lost_ = false;
        if (this->lost_ && (d.role == ListHead || d.role == ListField))
          d = LineDecision(Literal);
        this->line_ = PhysicalLine(d, this->next_, end, lf);
        return this->line_;
      }
      PhysicalLine take()
      {
        const PhysicalLine &line = this->front();
        this->next_ = line.last + line.lf;
        return line;
      }
    };
    /** Pass-local list family and sibling count at one projected depth. */
    struct ListLevel
    {
      char family;
      size_t count;
      ListIdentity id;
      ListLevel()
          : family(0),
            count(0)
      {
      }
    };
    /** Parsed blocks of one bounded capture, including its boundary notices. */
    class Markdown
    {
      std::vector<Block> blocks_;
      bool complete_;
      Markdown &operator=(const Markdown &);

      /** Published containers, leaves and table cells up to a draft boundary. */
      struct ForestCost
      {
        size_t blocks, cells;
        explicit ForestCost(size_t fixed)
            : blocks(fixed),
              cells(0)
        {
        }
        bool fits(size_t blockLimit, size_t cellLimit) const
        {
          return this->blocks <= blockLimit && this->cells <= cellLimit;
        }
      };
      /** Source and forest boundary immediately before one indivisible unit. */
      struct UnitStart
      {
        Source::const_iterator anchor;
        ForestCost cost;
        size_t blockIndex, rows;
        UnitStart(Source::const_iterator start, const ForestCost &before, size_t index, size_t keptRows = 0)
            : anchor(start),
              cost(before),
              blockIndex(index),
              rows(keptRows)
        {
        }
      };
      void recoverOverflow(const Source &input, const std::vector<UnitStart> &units, size_t blocks, size_t cells)
      {
        size_t first = 0;
        while (first + 1 < units.size() && units[first + 1].cost.fits(blocks - 2, cells))
          ++first;
        const UnitStart &cut = units[first];
        this->blocks_.resize(cut.blockIndex + (cut.rows != 0));
        if (cut.rows)
          this->blocks_.back().rows.resize(cut.rows);
        this->notice("Too many blocks or table cells. The rest is shown as source.");
        Block raw;
        raw.kind = Fence;
        raw.text.assign(cut.anchor, input.end());
        this->blocks_.push_back(raw);
      }

    public:
      Markdown()
          : complete_(true)
      {
      }
      bool complete() const
      {
        return this->complete_;
      }
      void notice(const Source &s)
      {
        Block b;
        Runs runs;
        runs.put(s);
        this->complete_ = runs.build(b.runs) && this->complete_;
        this->blocks_.push_back(b);
      }
      size_t size() const
      {
        return this->blocks_.size();
      }
      const Block &at(size_t i) const
      {
        return this->blocks_.at(i);
      }
      /** Builds whole units until their cumulative cost first proves that recovery is required. */
      bool parse(const Source &input, size_t blocks, size_t cells, const LineReader &context, bool completeEnd)
      {
        PhysicalLines lines(input, context, completeEnd);
        ForestCost cost(this->size());
        std::vector<UnitStart> units;
        ListLevel levels[16];
        unsigned depth = 0;
        while (!lines.empty())
        {
          const PhysicalLine l = lines.take();
          const LineDecision &d = l.decision;
          Block b;
          JoinedFields fields;
          if (d.role != ListHead)
            depth = 0;
          if (d.role == Blank || (d.role == Quoted && fieldPrefix(l.field()).isBlank()))
            continue;
          if (!l.nestedItem())
            units.push_back(UnitStart(l.first, cost, this->size()));
          ++cost.blocks;
          if (d.role == OpenFence || d.role == CodeLine || d.role == CloseFence)
          {
            b.kind = Fence;
            if (d.role == CodeLine)
              b.text.assign(l.first, l.last + l.lf);
            if (d.role != CloseFence)
            {
              while (!lines.empty() && lines.front().decision.role == CodeLine)
              {
                const PhysicalLine body = lines.take();
                b.text.append(body.first, body.last + body.lf);
              }
              if (!lines.empty() && lines.front().decision.role == CloseFence)
                lines.take();
            }
          }
          else if (d.role == PipeRow)
          {
            Fields header = splitRow(l.bytes());
            if (lines.empty() || lines.front().decision.role != PipeRow
                || !divider(splitRow(lines.front().bytes()), header.size()))
              fields.add(l.bytes(), true);
            else
            {
              bool wide = header.size() > 8;
              b.kind = wide ? Fence : Grid;
              const size_t width = header.size();
              PhysicalLine last = lines.take(); // The divider belongs to the header unit.
              Fields row = header;
              for (;;)
              {
                if (!wide)
                {
                  if (!b.rows.empty())
                    units.push_back(UnitStart(last.first, cost, this->size(), b.rows.size()));
                  cost.cells += width;
                  Cells values;
                  for (size_t k = 0; k < width; ++k)
                  {
                    JoinedFields cell;
                    cell.add(row[k], false);
                    AttributedString value;
                    if (!cell.finish(value))
                      this->complete_ = false;
                    values.push_back(value);
                  }
                  b.rows.push_back(values);
                  if (!this->complete_ || !cost.fits(blocks, cells))
                    break;
                }
                if (lines.empty() || lines.front().decision.role != PipeRow)
                  break;
                row = splitRow(lines.front().bytes());
                if (row.size() != width)
                {
                  lines.front().decision = LineDecision(Literal);
                  break;
                }
                last = lines.take();
              }
              if (wide)
                b.text.assign(l.first, last.last + last.lf);
            }
          }
          else if (d.role == HorizontalRule)
            b.kind = Rule;
          else if (d.role == Heading)
          {
            b.kind = Head;
            b.level = static_cast<unsigned>(d.level);
            fields.add(l.field(), false);
          }
          else if (d.role == ListHead)
          {
            unsigned level = static_cast<unsigned>((std::min)(d.level, size_t(16)));
            ListLevel &slot = levels[level - 1];
            if (level > depth || slot.family != d.family
                || (d.family == '.' && slot.count == doc::NumberedItemProps::MaximumOrdinal))
            {
              slot.family = d.family;
              slot.count = 0;
              slot.id = ListIdentity(l.first - input.begin() + 1);
              ++cost.blocks;
            }
            ++slot.count;
            depth = level;
            b.level = level - 1;
            b.list = slot.id;
            b.kind = d.family == '.' ? Number : Bullet;
            fields.add(l.field(), fieldPrefix(l.field()).literalField());
            while (!lines.empty() && lines.front().decision.role == ListField)
            {
              Source s = lines.take().field();
              fields.add(s, fieldPrefix(s).literalField());
            }
          }
          else if (d.role == Quoted)
          {
            ++cost.blocks;
            b.kind = Quote;
            fields.add(l.field(), fieldPrefix(l.field()).literalField());
            while (!lines.empty() && lines.front().decision.role == Quoted
                   && !fieldPrefix(lines.front().field()).isBlank())
            {
              Source s = lines.take().field();
              fields.add(s, fieldPrefix(s).literalField());
            }
          }
          else
          {
            fields.add(l.field(), d.role == Literal || d.role == IndentedProse);
            if (d.role == Prose || d.role == ReturnProse || d.role == IndentedProse)
              while (!lines.empty()
                     && (lines.front().decision.role == Prose || lines.front().decision.role == IndentedProse))
              {
                const PhysicalLine next = lines.take();
                fields.add(next.field(), next.decision.role == IndentedProse);
              }
          }
          if (b.kind != Grid && b.kind != Fence && b.kind != Rule && !fields.finish(b.runs))
            this->complete_ = false;
          if (!this->complete_)
            return false;
          this->blocks_.push_back(b);
          if (!cost.fits(blocks, cells))
          {
            // A direct item and its entire subtree form a single deciding unit.
            if (d.role == ListHead && !lines.empty() && lines.front().nestedItem())
              continue;
            this->recoverOverflow(input, units, blocks, cells);
            break;
          }
        }
        return this->complete_;
      }
    };
  } // namespace markup
} // namespace smirkdown
