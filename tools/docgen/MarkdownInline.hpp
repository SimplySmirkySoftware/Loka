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
    std::string text, url;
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

    inline bool plain(const std::string &s, size_t &i, bool label, SpacePhase &phase, std::string &out)
    {
      const size_t first = i;
      bool lineStart = !label && i == 0;
      bool digits = false;
      const char *punctuation = "\\`*_[]<&#~";
      while (i < s.size() && s[i] != (label ? ']' : '['))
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
          if (!reference(s, i, scalar, out) || (scalar == 0xfeff && start != (label ? 1U : 0U)))
            return false;
        }
        else
        {
          const bool escaped = s[i] == '\\';
          if (escaped && ++i == s.size())
            return false;
          const char c = s[i];
          const bool beforeLink = !label && c == '!' && i + 1 < s.size() && s[i + 1] == '[';
          const bool needsEscape = std::strchr(punctuation, c) || (lineStart && std::strchr(">+-=", c))
                                   || (digits && (c == '.' || c == ')')) || beforeLink;
          if (escaped != needsEscape)
            return false;
          const size_t payload = i;
          if (!readScalar(s, i, scalar) || (scalar == 0xfeff && start == (label ? 1U : 0U)))
            return false;
          const bool stripped = scalar == 11 || scalar == 12 || (scalar >= 0x1c && scalar <= 0x1f) || scalar == 0x85
                                || scalar == 0x2028 || scalar == 0x2029;
          if (!label && stripped && (start == 0 || i == s.size()))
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
    spelling::SpacePhase phase = spelling::LEADING;
    size_t i = 0;
    while (i < s.size())
    {
      Run run;
      const bool link = s[i] == '[';
      if (link)
        ++i;
      if (!spelling::plain(s, i, link, phase, run.text)
          || (link && (!spelling::destination(s, i, run.url) || (!out.empty() && run.url == out.back().url))))
      {
        if (errorOffset)
          *errorOffset = i;
        return false;
      }
      out.push_back(run);
    }
    if (errorOffset)
      *errorOffset = i;
    return phase != spelling::INTERNAL_SPACE
           && (out.empty() || (out.front().text[0] != '\n' && out.back().text[out.back().text.size() - 1] != '\n'));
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
