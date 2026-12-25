#pragma once
#include "app/doc/Inline.hpp"
#include <algorithm>
#include <string>
#include <vector>
namespace smirkdown
{
  namespace markup
  {
    using namespace loka::app;
    using loka::core::String;
    typedef std::string Source;
    inline String utf(const Source &s)
    {
      return String::Utf8(s.data(), s.size());
    }
    inline bool punctuation(char c)
    {
      return (c >= '!' && c <= '/') || (c >= ':' && c <= '@') || (c >= '[' && c <= '`') || (c >= '{' && c <= '~');
    }
    inline bool space(char c)
    {
      return c == ' ' || (c >= '\t' && c <= '\r');
    }
    inline bool escaped(const Source &s, size_t i, size_t end)
    {
      return s[i] == '\\' && i + 1 < end && punctuation(s[i + 1]);
    }
    inline Source decode(const Source &s, size_t i, size_t end)
    {
      Source out;
      while (i < end)
      {
        if (escaped(s, i, end))
          ++i;
        out += s[i++];
      }
      return out;
    }
    /** A field accumulator coalesces decoded pieces before building immutable attributed runs. */
    class Runs
    {
      struct Piece
      {
        TextStyle style;
        Source text, target;
        Piece(TextStyle st, const Source &t)
            : style(st),
              target(t)
        {
        }
      };
      std::vector<Piece> pieces_;

    public:
      void put(const Source &s, TextStyle style = TextStyle(), const Source &target = Source())
      {
        if (s.empty())
          return;
        if (this->pieces_.empty() || this->pieces_.back().style != style || this->pieces_.back().target != target)
          this->pieces_.push_back(Piece(style, target));
        this->pieces_.back().text += s;
      }
      bool build(AttributedString &out) const
      {
        AttributedString::Builder b(this->pieces_.size());
        for (size_t i = 0; i < this->pieces_.size(); ++i)
        {
          const Piece &p = this->pieces_[i];
          if (!b.appendLink(utf(p.text), p.style, p.target.empty() ? LinkTarget() : LinkTarget(utf(p.target))))
            return false;
        }
        out = b.build();
        return out.valid();
      }
    };
    inline size_t runEnd(const Source &s, size_t i, size_t end)
    {
      size_t j = i + 1;
      while (j < end && s[j] == s[i])
        ++j;
      return j;
    }
    inline size_t flatEnd(const Source &s, size_t i, size_t end)
    {
      for (++i; i < end; ++i)
      {
        if (escaped(s, i, end))
          ++i;
        else if (s[i] == ']')
          return i + 1;
        else if (s[i] == '[')
          break;
      }
      return 0;
    }
    inline bool plainLabel(const Source &s, size_t i, size_t end)
    {
      if (i == end)
        return false;
      for (; i < end; ++i)
      {
        if (escaped(s, i, end))
          ++i;
        else if (s[i] == '*' || s[i] == '`' || s[i] == '<' || s[i] == '>')
          return false;
      }
      return true;
    }
    inline size_t bracket(const Source &s, size_t i, size_t end, Runs &out)
    {
      const size_t label = i + (s[i] == '!');
      size_t group = flatEnd(s, label, end);
      if (!group)
        return label + 1;
      size_t next = group;
      if (next < end && s[next] == '[')
      {
        size_t ref = flatEnd(s, next, end);
        if (ref)
          next = ref;
      }
      else if (next < end && s[next] == '(')
      {
        size_t begin = next + 1;
        bool angle = begin < end && s[begin] == '<';
        if (angle)
          ++begin;
        bool simple = true;
        for (size_t k = begin; k < end; ++k)
        {
          if (escaped(s, k, end))
          {
            ++k;
            continue;
          }
          if ((angle && s[k] == '>') || (!angle && s[k] == ')'))
          {
            if (angle && (k + 1 >= end || s[k + 1] != ')'))
              break;
            next = k + (angle ? 2 : 1);
            if (label == i && simple && k > begin && plainLabel(s, label + 1, group - 1))
            {
              out.put(decode(s, label + 1, group - 1), Link, decode(s, begin, k));
              return next;
            }
            break;
          }
          if (!angle && s[k] == '(')
            break;
          if (!angle && (space(s[k]) || s[k] == '<' || s[k] == '>'))
            simple = false;
        }
      }
      out.put(s.substr(i, next - i));
      return next;
    }
    /** Scan one complete field. A terminal ordinary slash is held for the physical-line join. */
    inline bool scanField(const Source &s, Runs &out)
    {
      for (size_t i = 0; i < s.size();)
      {
        const char c = s[i];
        const size_t end = i + (std::min)(size_t(512), s.size() - i);
        if (escaped(s, i, s.size()))
        {
          out.put(s.substr(i + 1, 1));
          i += 2;
          continue;
        }
        if (c == '\\' && i + 1 == s.size())
          return true;
        if (c == '[' || (c == '!' && i + 1 < s.size() && s[i + 1] == '['))
        {
          const size_t opener = c == '!' ? 2 : 1;
          size_t next = bracket(s, i, end, out);
          if (next == i + opener)
            out.put(s.substr(i, opener));
          i = next;
          continue;
        }
        if (c == '<' && i + 1 < s.size())
        {
          char a = s[i + 1];
          if ((a >= 'A' && a <= 'Z') || (a >= 'a' && a <= 'z') || a == '/' || a == '!' || a == '?')
          {
            char quote = 0;
            size_t k = i + 2;
            for (; k < end; ++k)
            {
              if (quote)
              {
                if (s[k] == quote)
                  quote = 0;
              }
              else if (s[k] == '\'' || s[k] == '"')
                quote = s[k];
              else if (s[k] == '>')
                break;
            }
            if (k < end)
            {
              out.put(s.substr(i, k + 1 - i));
              i = k + 1;
              continue;
            }
          }
        }
        if (c == '`' || c == '*')
        {
          size_t begin = runEnd(s, i, s.size()), width = begin - i, next = begin;
          bool matched = false;
          if (c == '`'
              || (width <= 2 && (!i || space(s[i - 1]) || punctuation(s[i - 1])) && begin < s.size()
                  && !space(s[begin])))
            for (size_t k = begin; k < end;)
            {
              if (c == '*' && escaped(s, k, end))
              {
                k += 2;
                continue;
              }
              if (s[k] != c)
              {
                if (c == '*' && (s[k] == '`' || s[k] == '[' || s[k] == ']' || s[k] == '<' || s[k] == '>'))
                  break;
                ++k;
                continue;
              }
              size_t tail = runEnd(s, k, end);
              bool full = tail == s.size() || s[tail] != c;
              if (full && tail - k == width && k > begin
                  && (c == '`' || (!space(s[k - 1]) && (tail == s.size() || space(s[tail]) || punctuation(s[tail])))))
              {
                Source value = c == '`' ? s.substr(begin, k - begin) : decode(s, begin, k);
                if (c == '`' && value[0] == ' ' && value[value.size() - 1] == ' '
                    && value.find_first_not_of(' ') != Source::npos)
                  value = value.substr(1, value.size() - 2);
                out.put(value, c == '`' ? Monospace : width == 1 ? Italic : Bold);
                matched = true;
                next = tail;
                break;
              }
              if (c == '*')
                break;
              k = tail;
            }
          if (!matched)
            out.put(s.substr(i, width));
          i = next;
          continue;
        }
        size_t next = s.find_first_of("\\`*[]!<", i + 1);
        if (next == Source::npos)
          next = s.size();
        out.put(s.substr(i, next - i));
        i = next;
      }
      return false;
    }
  } // namespace markup
} // namespace smirkdown
