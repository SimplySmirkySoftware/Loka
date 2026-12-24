#pragma once
#include "app/doc/Inline.hpp"
#include "LinePrefix.hpp"
#include <string>
#include <vector>
namespace smirkdown
{
  namespace markup
  {
    using namespace loka::app;
    using loka::core::String;
    typedef std::string Source;
    typedef std::vector<Source> Cells;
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
    struct Block
    {
      Kind kind;
      unsigned level;
      Source text;
      AttributedString runs;
      std::vector<Cells> rows;
      Block()
          : kind(Para),
            level(0)
      {
      }
    };
    inline String utf(const Source &s)
    {
      return String::Utf8(s.data(), s.size());
    }
    inline bool inlineRuns(const Source &s, AttributedString &runs)
    {
      AttributedString::Builder result(4);
      size_t plain = 0, i = 0;
      while (i < s.size())
      {
        Source mark = s.compare(i, 2, "**") == 0 ? "**" : s.substr(i, 1);
        if (mark != "**" && mark != "*" && mark != "`" && mark != "[")
        {
          ++i;
          continue;
        }
        size_t begin = i + mark.size(), end = s.find(mark == "[" ? "](" : mark, begin);
        if (end == Source::npos || end == begin)
        {
          ++i;
          continue;
        }
        size_t next = end + mark.size();
        if (mark == "[")
        {
          next = s.find(')', end + 2);
          if (next == Source::npos)
          {
            ++i;
            continue;
          }
          ++next;
        }
        if (i > plain && !result.append(utf(s.substr(plain, i - plain)), TextStyle()))
          return false;
        String value = utf(s.substr(begin, end - begin));
        if (mark == "[")
        {
          if (!result.appendLink(value, Link, LinkTarget(utf(s.substr(end + 2, next - end - 3)))))
            return false;
        }
        else if (!result.append(value, mark == "**" ? Bold : mark == "*" ? Italic : Monospace))
          return false;
        plain = i = next;
      }
      if (plain < s.size() && !result.append(utf(s.substr(plain)), TextStyle()))
        return false;
      runs = result.build();
      return runs.valid();
    }
    inline Cells cells(const Source &s)
    {
      Cells result;
      if (s.size() < 2 || s[0] != '|' || s[s.size() - 1] != '|')
        return result;
      for (size_t i = 1, j; i < s.size(); i = j + 1)
      {
        j = s.find('|', i);
        result.push_back(s.substr(i, j - i));
      }
      return result;
    }
    inline bool blank(const Source &line)
    {
      return line.find_first_not_of(" \t") == Source::npos;
    }
    inline Block classify(const Source &line)
    {
      Block b;
      b.text = line;
      size_t i = line.find_first_not_of(' ');
      if (i == Source::npos)
        return b;
      Source s = line.substr(i);
      const LinePrefix prefix = LinePrefix::classify(line);
      size_t d = s.find_first_not_of("0123456789");
      if (prefix.marker().valid())
        b.kind = Fence;
      else if (s == "---" || s == "***")
        b.kind = Rule;
      else if (prefix.heading())
      {
        b.kind = Head;
        b.level = prefix.heading();
        b.text = s.substr(b.level + 1);
      }
      else if (!s.compare(0, 2, "- ") || !s.compare(0, 2, "* "))
      {
        b.kind = Bullet;
        b.level = i / 2 < 16 ? i / 2 : 15;
        b.text = s.substr(2);
      }
      else if (d != Source::npos && d && !s.compare(d, 2, ". "))
      {
        b.kind = Number;
        b.level = i / 2 < 16 ? i / 2 : 15;
        b.text = s.substr(d + 2);
      }
      else if (s[0] == '>')
      {
        b.kind = Quote;
        b.text = s.substr(s.size() > 1 && s[1] == ' ' ? 2 : 1);
      }
      return b;
    }
    /** Parsed blocks of one capture, including its boundary notices. */
    class Markdown
    {
      std::vector<Block> blocks_;
      bool complete_;
      Markdown &operator=(const Markdown &);

    public:
      void notice(const Source &text)
      {
        Block b;
        AttributedString::Builder builder(1);
        if (!builder.append(utf(text), TextStyle()))
        {
          this->complete_ = false;
          return;
        }
        b.runs = builder.build();
        this->complete_ = this->complete_ && b.runs.valid();
        this->blocks_.push_back(b);
      }
      Markdown()
          : complete_(true)
      {
      }
      bool complete() const
      {
        return this->complete_;
      }
      /** Returns the first source byte excluded by a structural bound. */
      size_t parse(const Source &input, size_t blockLimit, size_t cellLimit, FenceMarker open)
      {
        size_t cellCount = 0;
        Cells lines;
        std::vector<size_t> offsets;
        for (size_t i = 0, j; i < input.size(); i = j + 1)
        {
          j = input.find('\n', i);
          offsets.push_back(i);
          lines.push_back(input.substr(i, j - i));
          if (j == Source::npos)
            break;
        }
        for (size_t i = 0; i < lines.size();)
        {
          Source line = lines[i++];
          if (!open.valid() && blank(line))
            continue;
          if (this->size() >= blockLimit)
            return offsets[i - 1];
          Block b = classify(line);
          if (open.valid())
          {
            b.kind = Fence;
            --i;
          }
          Cells header = cells(line);
          Cells divider = i < lines.size() ? cells(lines[i]) : Cells();
          bool table = !open.valid() && !header.empty() && divider.size() == header.size();
          for (size_t k = 0; table && k < divider.size(); ++k)
            table = divider[k].find("---") != Source::npos && divider[k].find_first_not_of("-: ") == Source::npos;
          if (table)
          {
            b.kind = header.size() <= 8 ? Grid : Fence;
            if (b.kind == Grid)
            {
              if (cellCount + header.size() > cellLimit)
                return offsets[i - 1];
              b.rows.push_back(header);
            }
            else
              b.text += "\n" + lines[i];
            ++i;
            while (i < lines.size())
            {
              Cells row = cells(lines[i]);
              if (row.size() != header.size())
                break;
              if (b.kind == Grid)
              {
                if (cellCount + (b.rows.size() + 1) * header.size() > cellLimit)
                  return offsets[i];
                b.rows.push_back(row);
              }
              else
                b.text += "\n" + lines[i];
              ++i;
            }
          }
          else if (b.kind == Fence)
          {
            if (!open.valid())
              open = LinePrefix::classify(line).marker();
            size_t start = i;
            while (i < lines.size())
            {
              if (LinePrefix::classify(lines[i]).marker().closes(open))
                break;
              ++i;
            }
            b.text.clear();
            for (size_t k = start; k < i; ++k)
            {
              if (k != start)
                b.text += '\n';
              b.text += lines[k];
            }
            open = FenceMarker();
            if (i < lines.size())
              ++i;
          }
          else if (b.kind == Para)
          {
            while (i < lines.size() && !blank(lines[i]) && classify(lines[i]).kind == Para && cells(lines[i]).empty())
              b.text += " " + lines[i++];
          }
          if (b.kind != Grid && b.kind != Fence && b.kind != Rule && !inlineRuns(b.text, b.runs))
          {
            this->complete_ = false;
            return input.size();
          }
          cellCount += b.rows.empty() ? 0 : b.rows.size() * b.rows.front().size();
          if (b.kind != Fence)
            Source().swap(b.text);
          this->blocks_.push_back(b);
        }
        return input.size();
      }
      size_t size() const
      {
        return this->blocks_.size();
      }
      const Block &at(size_t i) const
      {
        return this->blocks_.at(i);
      }
    };
  } // namespace markup
} // namespace smirkdown
