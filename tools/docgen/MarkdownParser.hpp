#ifndef LOKA_DOCGEN_MARKDOWN_PARSER_HPP
#define LOKA_DOCGEN_MARKDOWN_PARSER_HPP

#include "MarkdownInline.hpp"

namespace docgen
{
  /** A static document block. Containers own their children in declaration order. */
  struct Block
  {
    enum Kind
    {
      Heading,
      Paragraph,
      List,
      NumberedList,
      Item,
      Fence,
      Table,
      Rule,
      Quote,
      Image
    };
    Kind kind;
    unsigned level;
    ImageFields image;
    std::string text;
    Inline content;
    std::vector<Block> children;
    std::vector<std::vector<Inline> > rows;

    explicit Block(Kind k)
        : kind(k),
          level(0)
    {
    }
  };

  struct Error
  {
    size_t line;
    std::string message;
    bool at(size_t n, const char *why)
    {
      line = n;
      message = why;
      return false;
    }
  };

  namespace detail
  {
    const unsigned MaximumDepth = 16;

    struct Line
    {
      size_t number;
      std::string text;
      Line(size_t n, const std::string &s)
          : number(n),
            text(s)
      {
      }
      Line strip(size_t prefix) const
      {
        return Line(number, text.substr(prefix));
      }
    };
    typedef std::vector<Line> Lines;

    inline bool splitLines(const std::string &bytes, Lines &lines, Error &error)
    {
      size_t begin = 0;
      for (size_t pos = 0; pos < bytes.size();)
      {
        unsigned value = 0;
        if (!readScalar(bytes, pos, value) || !value || value == '\r' || (begin == 0 && pos == 3 && value == 0xfeff))
          return error.at(lines.size() + 1, "expected UTF-8 without BOM, NUL or CR");
        if (value == '\n')
        {
          lines.push_back(Line(lines.size() + 1, bytes.substr(begin, pos - begin - 1)));
          begin = pos;
        }
      }
      return begin == bytes.size() || error.at(lines.size() + 1, "expected final LF");
    }

    inline bool hardBreak(const std::string &line)
    {
      size_t i = line.size();
      while (i && line[i - 1] == '\\')
        --i;
      return (line.size() - i) % 2 != 0;
    }

    // A writer-protected GFM delimiter after a pipe-bearing hard-break line.
    inline bool delimiter(const std::string &line, size_t i)
    {
      if (line.size() - i < 2 || (line[i] != '|' && line[i] != ':'))
        return false;
      if (line[i] == '|')
        ++i;
      while (i < line.size())
      {
        i = line.find_first_not_of(" \t", i);
        if (i == std::string::npos)
          return false;
        if (line[i] == ':')
          ++i;
        size_t dash = i;
        while (i < line.size() && line[i] == '-')
          ++i;
        if (i == dash)
          return false;
        if (i < line.size() && line[i] == ':')
          ++i;
        i = line.find_first_not_of(" \t", i);
        if (i == std::string::npos)
          return true;
        if (line[i++] != '|')
          return false;
      }
      return true;
    }

    inline bool inlineLines(const Lines &lines, size_t &i, Inline &out, Error &error)
    {
      const size_t firstLine = i;
      std::string spelling;
      bool afterPipe = false;
      for (;;)
      {
        const Line &line = lines[i++];
        const bool more = hardBreak(line.text);
        if (afterPipe && !more && delimiter(line.text, 0))
          return error.at(line.number, "expected protected table delimiter");
        const size_t first = afterPipe && !more && line.text[0] == '\\' && delimiter(line.text, 1) ? 1 : 0;
        spelling.append(line.text, first, line.text.size() - first - (more ? 1 : 0));
        if (!more)
          break;
        if (i == lines.size() || lines[i].text.empty())
          return error.at(line.number, "expected hard-break continuation");
        spelling += '\n';
        afterPipe = line.text.find('|') != std::string::npos;
      }
      size_t offset = 0;
      if (parseInline(spelling, out, &offset))
        return true;
      size_t badLine = firstLine;
      for (size_t j = 0; j < offset && j < spelling.size(); ++j)
        if (spelling[j] == '\n' && badLine + 1 < i)
          ++badLine;
      return error.at(lines[badLine].number, "unsupported inline spelling");
    }

    /** The width excludes the following space. Zero width means ordinary text. */
    struct Marker
    {
      size_t width;
      unsigned ordinal;
      explicit Marker(const std::string &s)
          : width(0),
            ordinal(0)
      {
        if (s.compare(0, 2, "- ") == 0 || s.compare(0, 2, "* ") == 0)
        {
          width = 1;
          return;
        }
        if (s.empty() || s[0] < '1' || s[0] > '9')
          return;
        size_t n = 0;
        unsigned number = 0;
        while (n < s.size() && s[n] >= '0' && s[n] <= '9')
        {
          if (number < 100)
            number = number * 10 + static_cast<unsigned>(s[n] - '0');
          ++n;
        }
        if (n < s.size() && (s[n] == '.' || s[n] == ')') && (n + 1 == s.size() || s[n + 1] == ' '))
        {
          width = n + 1;
          ordinal = number;
        }
      }
      char symbol(const std::string &s) const
      {
        return width ? s[width - 1] : 0;
      }
    };

    inline bool isFence(const std::string &s)
    {
      return s.size() >= 3 && s.find_first_not_of('`') == std::string::npos;
    }

    inline bool fence(const Lines &lines, size_t &i, Block &block, Error &error)
    {
      const Line &open = lines[i++];
      size_t longest = 0;
      while (i < lines.size() && lines[i].text != open.text)
      {
        const std::string &body = lines[i++].text;
        size_t ticks = 0;
        for (size_t j = 0; j < body.size(); ++j)
        {
          ticks = body[j] == '`' ? ticks + 1 : 0;
          if (ticks > longest)
            longest = ticks;
        }
        if (longest >= open.text.size())
          return error.at(lines[i - 1].number, "body exceeds fence length");
        block.text += body;
        block.text += '\n';
      }
      if (i == lines.size())
        return error.at(open.number, "unclosed fence");
      if (open.text.size() != (longest < 3 ? 3 : longest + 1))
        return error.at(open.number, "noncanonical fence length");
      ++i;
      return true;
    }

    inline bool table(const Lines &lines, size_t &i, Block &block, Error &error)
    {
      const size_t start = i;
      while (i < lines.size() && !lines[i].text.empty() && lines[i].text[0] == '|')
      {
        const Line &row = lines[i++];
        std::vector<std::string> cells;
        if (!splitCells(row.text, cells) || (!block.rows.empty() && cells.size() != block.rows.front().size()))
          return error.at(row.number, "malformed table row or column count");
        if (i == start + 2)
        {
          for (size_t col = 0; col < cells.size(); ++col)
            if (cells[col] != "---")
              return error.at(row.number, "expected table delimiter");
        }
        else
        {
          block.rows.push_back(std::vector<Inline>(cells.size()));
          for (size_t col = 0; col < cells.size(); ++col)
            if (!parseInline(cells[col], block.rows.back()[col]))
              return error.at(row.number, "unsupported inline spelling in cell");
        }
      }
      return true;
    }

    inline bool list(const Lines &, size_t &, std::vector<Block> &, char, char, unsigned, Error &);

    inline bool children(const Lines &body, size_t i, Block &item, unsigned depth, Error &error)
    {
      if (depth > MaximumDepth)
        return error.at(body[i].number, "item nesting exceeds 16");
      char previous = 0;
      while (i < body.size())
      {
        if (body[i].text.empty())
        {
          // A head followed by a bare first ordinal would otherwise form a continuation.
          if (!item.children.empty() || item.content.empty() || i + 1 >= body.size() || body[i + 1].text != "1.")
            return error.at(body[i].number, "unexpected blank line inside item");
          ++i;
        }
        else if (item.children.empty() && !item.content.empty() && body[i].text == "1.")
          return error.at(body[i].number, "expected blank line before bare ordinal");
        const Marker marker(body[i].text);
        const char symbol = marker.symbol(body[i].text);
        if (symbol)
        {
          if (!list(body, i, item.children, symbol, previous, depth + 1, error))
            return false;
        }
        else if (isFence(body[i].text))
        {
          item.children.push_back(Block(Block::Fence));
          if (!fence(body, i, item.children.back(), error))
            return false;
        }
        else
          return error.at(body[i].number, "expected list or fence inside item");
        previous = symbol;
      }
      return true;
    }

    inline bool list(const Lines &lines,
                     size_t &i,
                     std::vector<Block> &siblings,
                     char symbol,
                     char previous,
                     unsigned depth,
                     Error &error)
    {
      if (depth > MaximumDepth)
        return error.at(lines[i].number, "list nesting exceeds 16");
      // Mirror ContainerWriter::Frame::recordChild at the first emitted line of each sibling list.
      const bool numbered = symbol == '.' || symbol == ')';
      const char primary = numbered ? '.' : '-';
      const char alternate = numbered ? ')' : '*';
      if (symbol != (previous == primary ? alternate : primary))
        return error.at(lines[i].number, "unexpected sibling list marker");
      siblings.push_back(Block(numbered ? Block::NumberedList : Block::List));
      Block &block = siblings.back();
      while (i < lines.size())
      {
        const Line &first = lines[i];
        const Marker marker(first.text);
        if (marker.symbol(first.text) != symbol)
          break;
        if (marker.ordinal && (marker.ordinal > 99 || marker.ordinal != block.children.size() + 1))
          return error.at(first.number, "expected consecutive ordinal in 1..99");
        if (first.text.size() == marker.width + 1)
          return error.at(first.number, "empty list head after space");
        const std::string indent(marker.width + 1, ' ');
        Lines body;
        body.push_back(first.strip(first.text.size() == marker.width ? marker.width : indent.size()));
        ++i;
        while (i < lines.size())
        {
          size_t next = i;
          while (next < lines.size() && lines[next].text.empty())
            ++next;
          if (next == lines.size() || lines[next].text.compare(0, indent.size(), indent) != 0)
            break;
          if (lines[next].text.size() == indent.size())
            return error.at(lines[next].number, "blank lines inside an item have no indentation");
          while (i < next)
            body.push_back(lines[i++]);
          body.push_back(lines[i++].strip(indent.size()));
        }
        block.children.push_back(Block(Block::Item));
        Block &item = block.children.back();
        if (body.size() > 1 && body.front().text.empty())
          return error.at(body[1].number, "empty head must share its first child's line");
        size_t pos = 0;
        if (!Marker(body[0].text).width && !isFence(body[0].text) && !inlineLines(body, pos, item.content, error))
          return false;
        if (pos < body.size() && !children(body, pos, item, depth + 1, error))
          return false;
      }
      return true;
    }

    inline bool blocks(const Lines &lines, std::vector<Block> &out, unsigned depth, Error &error)
    {
      char previous = 0;
      for (size_t i = 0; i < lines.size();)
      {
        const Line &line = lines[i];
        const std::string &s = line.text;
        if (s.empty())
          return error.at(line.number, "unexpected blank line");
        const Marker marker(s);
        const char symbol = marker.symbol(s);
        if (symbol)
        {
          if (!list(lines, i, out, symbol, previous, depth + 1, error))
            return false;
        }
        else if (s[0] == '>')
        {
          if (depth == MaximumDepth)
            return error.at(line.number, "quote nesting exceeds 16");
          Lines inner;
          while (i < lines.size() && !lines[i].text.empty() && lines[i].text[0] == '>')
          {
            const Line &quoted = lines[i++];
            if (quoted.text != ">" && (quoted.text.size() < 3 || quoted.text[1] != ' '))
              return error.at(quoted.number, "malformed quote prefix");
            inner.push_back(quoted.strip(quoted.text == ">" ? 1 : 2));
          }
          out.push_back(Block(Block::Quote));
          if (!blocks(inner, out.back().children, depth + 1, error))
            return false;
        }
        else if (s[0] == '#')
        {
          size_t level = s.find_first_not_of('#');
          if (level == std::string::npos)
            level = s.size();
          if (level > 6 || (level != s.size() && (s[level] != ' ' || level + 1 == s.size())))
            return error.at(line.number, "invalid heading");
          out.push_back(Block(Block::Heading));
          out.back().level = static_cast<unsigned>(level);
          if (level != s.size() && !parseInline(s.substr(level + 1), out.back().content))
            return error.at(line.number, "unsupported heading text");
          ++i;
        }
        else if (isFence(s))
        {
          out.push_back(Block(Block::Fence));
          if (!fence(lines, i, out.back(), error))
            return false;
        }
        else if (s == "***")
        {
          out.push_back(Block(Block::Rule));
          ++i;
        }
        else if (s.compare(0, 2, "![") == 0 || s.compare(0, 4, "<img") == 0)
        {
          out.push_back(Block(Block::Image));
          if (!parseImage(s, out.back().image))
            return error.at(line.number, "malformed image");
          ++i;
        }
        else if (s[0] == '|' && !hardBreak(s) && i + 1 < lines.size() && lines[i + 1].text.compare(0, 3, "| -") == 0)
        {
          out.push_back(Block(Block::Table));
          if (!table(lines, i, out.back(), error))
            return false;
        }
        else
        {
          out.push_back(Block(Block::Paragraph));
          if (!inlineLines(lines, i, out.back().content, error))
            return false;
        }
        previous = symbol;
        if (i != lines.size())
        {
          if (!lines[i].text.empty())
            return error.at(lines[i].number, "expected blank line between blocks");
          if (++i == lines.size())
            return error.at(lines[i - 1].number, "trailing blank line");
        }
      }
      return true;
    }
  } // namespace detail

  /** Parse one UTF-8 document, publishing its root blocks only after validation succeeds. */
  inline bool parseMarkdown(const std::string &bytes, std::vector<Block> &out, Error &error)
  {
    detail::Lines lines;
    std::vector<Block> parsed;
    if (!detail::splitLines(bytes, lines, error) || !detail::blocks(lines, parsed, 0, error))
      return false;
    out.swap(parsed);
    return true;
  }
} // namespace docgen
#endif
