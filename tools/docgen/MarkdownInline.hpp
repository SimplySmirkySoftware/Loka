#ifndef LOKA_DOCGEN_MARKDOWN_INLINE_HPP
#define LOKA_DOCGEN_MARKDOWN_INLINE_HPP

#include <climits>
#include <cstring>
#include <string>
#include <vector>

namespace docgen
{
  struct Run
  {
    std::string text;
    size_t linkStart;        // One-based index of the label's first run, or zero for unlinked text.
    std::string destination; // Owned by the first run of each link.
    unsigned marks;
    bool code;
  };
  typedef std::vector<Run> Inline;

  struct ImageFields
  {
    std::string src, alt;
    unsigned width, height;
    ImageFields()
        : width(0),
          height(0)
    {
    }
  };

  /** Consume one Unicode scalar from a UTF-8 field. */
  inline bool readScalar(const std::string &s, size_t &i, unsigned &value)
  {
    const unsigned lead = static_cast<unsigned char>(s[i++]);
    if (lead < 0x80)
    {
      value = lead;
      return true;
    }
    if (lead < 0xc2 || lead > 0xf4)
      return false;
    const unsigned count = lead < 0xe0 ? 1 : (lead < 0xf0 ? 2 : 3);
    value = lead & (0x7fU >> (count + 1));
    for (unsigned n = 0; n < count; ++n)
    {
      if (i == s.size())
        return false;
      const unsigned byte = static_cast<unsigned char>(s[i++]);
      if ((byte & 0xc0) != 0x80)
        return false;
      value = (value << 6) | (byte & 0x3f);
    }
    return !(count == 2 && value < 0x800) && !(count == 3 && value < 0x10000) && !(value >= 0xd800 && value <= 0xdfff)
           && value <= 0x10ffff;
  }

  namespace spelling
  {
    inline bool take(const std::string &s, size_t &i, const char *token)
    {
      const size_t width = std::strlen(token);
      if (s.compare(i, width, token))
        return false;
      i += width;
      return true;
    }

    inline bool digit(char c)
    {
      return c >= '0' && c <= '9';
    }

    inline bool edgeSpace(unsigned c)
    {
      return c == 9 || c == 32 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x202f || c == 0x205f
             || c == 0x3000;
    }

    /** Decode only the numeric spellings produced for whitespace and a leading U+FEFF. */
    inline bool reference(const std::string &s, size_t &i, unsigned &value, std::string &out)
    {
      if (!take(s, i, "&#"))
        return false;
      const unsigned base = take(s, i, "x") ? 16 : 10;
      const size_t first = i;
      value = 0;
      while (i < s.size() && s[i] != ';')
      {
        const char c = s[i++];
        if (!digit(c) && !(base == 16 && c >= 'A' && c <= 'F'))
          return false;
        value = value * base + (digit(c) ? c - '0' : c - 'A' + 10);
        if (value > 0xffff)
          return false;
      }
      if (i == first || s[first] == '0' || !take(s, i, ";") || (value < 128) != (base == 10)
          || (!edgeSpace(value) && value != 0xfeff))
        return false;
      if (value < 128)
        out += static_cast<char>(value);
      else
      {
        if (value < 0x800)
          out += static_cast<char>(0xc0 | (value >> 6));
        else
        {
          out += static_cast<char>(0xe0 | (value >> 12));
          out += static_cast<char>(0x80 | ((value >> 6) & 0x3f));
        }
        out += static_cast<char>(0x80 | (value & 0x3f));
      }
      return true;
    }

    inline bool destination(const std::string &s, size_t &i, std::string &out)
    {
      if (!take(s, i, "](<"))
        return false;
      while (i < s.size() && s[i] != '>')
      {
        if (s[i] == '\n')
          return false;
        if (s[i] == '\\')
        {
          if (++i == s.size() || !std::strchr("<>\\&", s[i]))
            return false;
        }
        else if (s[i] == '<' || s[i] == '&')
          return false;
        out += s[i++];
      }
      return !out.empty() && take(s, i, ">)");
    }

    enum SpacePhase
    {
      LEADING,
      INK,
      INTERNAL_SPACE,
      TRAILING
    };
    /** Check edges across plain/link run boundaries, which do not create physical lines. */
    inline bool recordSpace(SpacePhase &phase, unsigned scalar, bool encoded)
    {
      if (edgeSpace(scalar))
      {
        if (encoded && phase == INTERNAL_SPACE)
          return false;
        if (!encoded && (phase == LEADING || phase == TRAILING))
          return false;
        if (phase != LEADING)
          phase = encoded ? TRAILING : INTERNAL_SPACE;
      }
      else
      {
        if (phase == TRAILING)
          return false;
        phase = INK;
      }
      return true;
    }

    inline bool extraStripSpace(unsigned c)
    {
      return c == 11 || c == 12 || (c >= 0x1c && c <= 0x1f) || c == 0x85 || c == 0x2028 || c == 0x2029;
    }

    inline bool
    plain(const std::string &s, size_t &i, bool decorated, bool firstRun, SpacePhase &phase, std::string &out)
    {
      const size_t first = i;
      bool lineStart = !decorated && firstRun;
      bool digits = false;
      const char *punctuation = "\\`*_[]<&#~";
      while (i < s.size() && !std::strchr("[]*<`", s[i]))
      {
        const size_t start = i;
        if (s[i] == '\n')
        {
          if (phase == INTERNAL_SPACE)
            return false;
          phase = LEADING;
          out += s[i++];
          lineStart = true;
          digits = false;
          continue;
        }
        unsigned scalar = 0;
        const bool encoded = s[i] == '&';
        if (encoded)
        {
          if (!reference(s, i, scalar, out) || (scalar == 0xfeff && !(firstRun && start == first)))
            return false;
        }
        else
        {
          const bool escaped = s[i] == '\\';
          if (escaped && ++i == s.size())
            return false;
          const char c = s[i];
          const bool beforeLink = !decorated && c == '!' && i + 1 < s.size() && s[i + 1] == '[';
          const bool needsEscape = std::strchr(punctuation, c) || (lineStart && std::strchr(">+-=", c))
                                   || (digits && (c == '.' || c == ')')) || beforeLink;
          if (escaped != needsEscape)
            return false;
          const size_t payload = i;
          if (!readScalar(s, i, scalar) || (scalar == 0xfeff && firstRun && start == first))
            return false;
          const bool stripped = extraStripSpace(scalar);
          if (!decorated && stripped && (start == 0 || i == s.size()))
            return false;
          out.append(s, payload, i - payload);
        }
        if (!recordSpace(phase, scalar, encoded))
          return false;
        digits = (lineStart || digits) && scalar >= '0' && scalar <= '9';
        lineStart = false;
      }
      return i != first;
    }

    /** Inverse of Backticks / AppendInlineCode. Re-spell the decoded bytes to verify both fence and padding. */
    inline bool inlineCode(const std::string &s, size_t &i, SpacePhase &phase, std::string &body)
    {
      const size_t open = i;
      while (i < s.size() && s[i] == '`')
        ++i;
      const size_t width = i - open, first = i;
      while (i < s.size())
      {
        if (s[i] == '\n')
          return false;
        if (s[i] != '`')
        {
          ++i;
          continue;
        }
        const size_t close = i;
        while (i < s.size() && s[i] == '`')
          ++i;
        if (i - close != width)
          continue;
        body.assign(s, first, close - first);
        if (body[0] == ' ' && body[body.size() - 1] == ' ' && body.find_first_not_of(' ') != std::string::npos)
          body = body.substr(1, body.size() - 2);
        if (body.empty())
          return false;
        size_t longest = 0, ticks = 0;
        bool onlySpaces = true, onlyStripSpace = true;
        for (size_t p = 0; p < body.size();)
        {
          unsigned scalar = 0;
          if (!readScalar(body, p, scalar))
            return false;
          ticks = scalar == '`' ? ticks + 1 : 0;
          if (ticks > longest)
            longest = ticks;
          if (scalar != ' ')
            onlySpaces = false;
          if (!edgeSpace(scalar))
          {
            if (!extraStripSpace(scalar))
              onlyStripSpace = false;
            if (!recordSpace(phase, scalar, false))
              return false;
          }
        }
        const bool spaced = body[0] == ' ' && body[body.size() - 1] == ' ' && !onlySpaces;
        if (spaced && onlyStripSpace)
          return false;
        const std::string pad = spaced || body[0] == '`' || body[body.size() - 1] == '`' ? " " : "";
        const std::string fence(longest + 1, '`');
        return s.compare(open, i - open, fence + pad + body + pad + fence) == 0;
      }
      return false;
    }

    struct Payload
    {
      size_t open, first, end;
    };

    inline bool markedEdges(const std::string &text)
    {
      size_t last = text.size() - 1;
      while ((static_cast<unsigned char>(text[last]) & 0xc0) == 0x80)
        --last;
      size_t first = 0;
      unsigned left, right;
      return readScalar(text, first, left) && readScalar(text, last, right) && left != '\n' && right != '\n'
             && !edgeSpace(left) && !edgeSpace(right);
    }

    /** Consume one projected run, including its matching wrappers. Link labels use this same cursor. */
    inline bool readRun(const std::string &s,
                        size_t &i,
                        size_t linkStart,
                        SpacePhase &phase,
                        Inline &runs,
                        std::vector<Payload> &payloads)
    {
      Run run;
      run.linkStart = linkStart;
      run.marks = 0;
      Payload payload;
      payload.open = i;
      std::string close;
      if (s[i] == '*')
      {
        while (run.marks < 3 && take(s, i, "*"))
          ++run.marks;
        close.assign(run.marks, '*');
      }
      else
      {
        if (take(s, i, "<strong>"))
        {
          run.marks = 2;
          close = "</strong>";
        }
        if (take(s, i, "<em>"))
        {
          ++run.marks;
          close = "</em>" + close;
        }
      }
      payload.first = i;
      run.code = i < s.size() && s[i] == '`';
      if (run.code ? !inlineCode(s, i, phase, run.text)
                   : !plain(s, i, linkStart || run.marks, runs.empty(), phase, run.text))
        return false;
      payload.end = i;
      if (run.marks && (!markedEdges(run.text) || !take(s, i, close.c_str())))
        return false;
      runs.push_back(run);
      payloads.push_back(payload);
      return true;
    }

    inline bool alphanumeric(char c)
    {
      return digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    }

    // Mirror Markdown.hpp StarEdge and WriteInline, using MarkdownInline::spell's emitted payload edges.
    inline bool starEdge(char outside, char inside)
    {
      if (!outside || outside == ' ' || outside == '\t' || outside == '\n')
        return inside >= '!' && inside <= '~';
      return alphanumeric(inside) && outside >= '!' && outside <= '~' && outside != '*' && outside != '_'
             && !alphanumeric(outside);
    }

    inline bool canonicalRuns(const std::string &s, const Inline &runs, const std::vector<Payload> &payloads, size_t &i)
    {
      for (size_t r = 0; r < runs.size(); ++r)
      {
        const Run &run = runs[r];
        const Payload &p = payloads[r];
        i = p.open;
        const bool samePrev = r && runs[r - 1].linkStart == run.linkStart;
        if (samePrev && runs[r - 1].marks == run.marks && runs[r - 1].code == run.code)
          return false; // collect coalesces these runs.
        if (!run.marks)
          continue;
        const bool sameNext = r + 1 < runs.size() && runs[r + 1].linkStart == run.linkStart;
        char left = !p.open || (!samePrev && run.linkStart) ? 0 : s[p.open - 1];
        char right = 0;
        if (sameNext)
        {
          right = runs[r + 1].marks ? '<' : s[payloads[r + 1].first];
          if (right == '\n')
            right = '\\'; // inlineLines consumed the physical hard-break marker.
        }
        else if (r + 1 < runs.size() && !run.linkStart)
          right = '[';
        const bool touching = samePrev && runs[r - 1].marks;
        const bool literal =
            sameNext && !runs[r + 1].marks && !runs[r + 1].code
            && (s.compare(payloads[r + 1].first, 2, "\\*") == 0 || s.compare(payloads[r + 1].first, 2, "\\_") == 0);
        const bool stars = !touching && !literal && starEdge(left, s[p.first]) && starEdge(right, s[p.end - 1]);
        if (stars != (s[p.open] == '*'))
          return false;
      }
      return true;
    }

    inline bool field(const std::string &s, Inline &out, size_t &i)
    {
      SpacePhase phase = LEADING;
      std::vector<Payload> payloads;
      while (i < s.size())
      {
        if (!take(s, i, "["))
        {
          if (!readRun(s, i, 0, phase, out, payloads))
            return false;
          continue;
        }
        const size_t first = out.size();
        while (i < s.size() && s[i] != ']')
          if (!readRun(s, i, first + 1, phase, out, payloads))
            return false;
        if (first == out.size() || !destination(s, i, out[first].destination))
          return false;
        const size_t previousLink = first ? out[first - 1].linkStart : 0;
        if (previousLink && out[previousLink - 1].destination == out[first].destination)
          return false; // The writer would merge adjacent labels with the same destination.
      }
      return phase != INTERNAL_SPACE
             && (out.empty() || (out.front().text[0] != '\n' && out.back().text[out.back().text.size() - 1] != '\n'))
             && canonicalRuns(s, out, payloads, i);
    }

    inline bool attribute(const std::string &s, size_t &i, std::string &out)
    {
      while (i < s.size() && s[i] != '"')
      {
        if (s[i] == '&')
        {
          if (take(s, i, "&amp;"))
            out += '&';
          else if (take(s, i, "&lt;"))
            out += '<';
          else if (take(s, i, "&gt;"))
            out += '>';
          else if (take(s, i, "&quot;"))
            out += '"';
          else
            return false;
        }
        else if (s[i] == '<' || s[i] == '>')
          return false;
        else
          out += s[i++];
      }
      return take(s, i, "\"");
    }

    inline bool dimension(const std::string &s, size_t &i, unsigned &value)
    {
      if (i == s.size() || s[i] < '1' || s[i] > '9')
        return false;
      value = 0;
      while (i < s.size() && digit(s[i]))
      {
        const unsigned next = s[i++] - '0';
        if (value > (UINT_MAX - next) / 10)
          return false;
        value = value * 10 + next;
      }
      return take(s, i, "\"");
    }
  } // namespace spelling

  /** Parse a complete inline field. LF denotes a physical break whose marker was consumed by the block parser. */
  inline bool parseInline(const std::string &s, Inline &out, size_t *errorOffset = 0)
  {
    size_t i = 0;
    Inline parsed;
    const bool ok = spelling::field(s, parsed, i);
    if (ok)
      out.swap(parsed);
    if (errorOffset)
      *errorOffset = ok ? s.size() : i;
    return ok;
  }

  /** Strip the table's padding and its additional escape before each payload pipe. */
  inline bool splitCells(const std::string &s, std::vector<std::string> &cells)
  {
    size_t i = 0;
    if (!spelling::take(s, i, "|"))
      return false;
    while (i < s.size())
    {
      if (cells.size() == 8 || !spelling::take(s, i, " "))
        return false;
      std::string cell;
      while (i < s.size() && s[i] != '|')
      {
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == '|')
          ++i;
        cell += s[i++];
      }
      if (cell.empty() || cell[cell.size() - 1] != ' ' || !spelling::take(s, i, "|"))
        return false;
      cell.resize(cell.size() - 1);
      cells.push_back(cell);
    }
    return !cells.empty();
  }

  /** Decode one standalone image in either of the writer's two forms. */
  inline bool parseImage(const std::string &s, ImageFields &out)
  {
    size_t i = 0;
    if (spelling::take(s, i, "!["))
    {
      while (i < s.size() && s[i] != ']')
      {
        const bool escaped = s[i] == '\\';
        if (escaped && ++i == s.size())
          return false;
        if (escaped != (std::strchr("\\`*_[]<&~", s[i]) != 0))
          return false;
        out.alt += s[i++];
      }
      return spelling::destination(s, i, out.src) && i == s.size();
    }
    return spelling::take(s, i, "<img src=\"") && spelling::attribute(s, i, out.src) && !out.src.empty()
           && spelling::take(s, i, " alt=\"") && spelling::attribute(s, i, out.alt) && spelling::take(s, i, " width=\"")
           && spelling::dimension(s, i, out.width) && spelling::take(s, i, " height=\"")
           && spelling::dimension(s, i, out.height) && spelling::take(s, i, ">") && i == s.size();
  }
} // namespace docgen

#endif
