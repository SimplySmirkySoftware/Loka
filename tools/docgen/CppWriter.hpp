#ifndef LOKA_DOCGEN_CPP_WRITER_HPP
#define LOKA_DOCGEN_CPP_WRITER_HPP

#include "MarkdownParser.hpp"
#include <cstdio>

namespace docgen
{
  inline void octalByte(std::string &out, unsigned char byte)
  {
    out += '\\';
    out += static_cast<char>('0' + (byte >> 6));
    out += static_cast<char>('0' + ((byte >> 3) & 7));
    out += static_cast<char>('0' + (byte & 7));
  }

  /** Emit one C++98 string literal using only printable ASCII source bytes. */
  inline void literal(std::string &out, const std::string &value)
  {
    out += '"';
    for (size_t i = 0; i < value.size(); ++i)
    {
      unsigned char byte = static_cast<unsigned char>(value[i]);
      if (byte == '\n')
        out += "\\n";
      else if (byte < 32 || byte >= 127)
        octalByte(out, byte);
      else
      {
        if (byte == '"' || byte == '\\' || byte == '?')
          out += '\\';
        out += static_cast<char>(byte);
      }
    }
    out += '"';
  }

  inline void number(std::string &out, size_t value)
  {
    char buffer[3 * sizeof(value) + 1];
    std::sprintf(buffer, "%lu", static_cast<unsigned long>(value));
    out += buffer;
  }

  inline std::string style(const Run &run)
  {
    std::string result;
    if (run.linked())
      result = "loka::app::Link";
    const char *parts[] = {run.style().bold() ? "loka::app::Bold" : "",
                           run.style().italic() ? "loka::app::Italic" : "",
                           run.style().code() ? "loka::app::Monospace" : ""};
    for (unsigned i = 0; i < 3; ++i)
      if (*parts[i])
      {
        if (!result.empty())
          result += " + ";
        result += parts[i];
      }
    return result.empty() ? "loka::app::TextStyle()" : result;
  }

  inline void appendTarget(std::string &out, const Run &run)
  {
    out += ", loka::app::LinkTarget(loka::core::String::Literal(";
    literal(out, run.destination());
    out += "))";
  }

  inline void singleExpression(std::string &out, const Run &run)
  {
    if (!run.linked() && run.style().plain())
    {
      literal(out, run.text());
      return;
    }
    const bool simpleLink = run.linked() && run.style().plain();
    const bool simpleCode = !run.linked() && !run.style().emphasized() && run.style().code();
    if (simpleLink)
      out += "doc::Link(";
    else if (simpleCode)
      out += "doc::Code(";
    else
      out += run.linked() ? "loka::app::Linked(" : "loka::app::Styled(";
    literal(out, run.text());
    if (simpleLink)
    {
      out += ", ";
      literal(out, run.destination());
    }
    else if (!simpleCode)
    {
      out += ", " + style(run);
      if (run.linked())
        appendTarget(out, run);
    }
    out += ")";
  }

  /** The page owns one prelude and one declaration expression. Build a field before publishing the page. */
  struct FieldBuilders
  {
    std::string prelude;
    size_t count;
    FieldBuilders()
        : count(0)
    {
    }

    void expression(std::string &out, const Inline &runs)
    {
      if (runs.empty())
      {
        literal(out, "");
        return;
      }
      if (runs.size() == 1)
      {
        singleExpression(out, runs.front());
        return;
      }
      std::string name = "field";
      number(name, ++this->count);
      std::string &p = this->prelude;
      p += "      loka::app::AttributedString::Builder " + name + "(";
      number(p, runs.size());
      p += ");\n";
      for (size_t i = 0; i < runs.size(); ++i)
      {
        const Run &run = runs[i];
        if (run.opensLabelAt(i))
        {
          p += "      {\n        const loka::app::LinkTarget target(loka::core::String::Literal(";
          literal(p, run.destination());
          p += "));\n";
        }
        const std::string indent = run.linked() ? "        " : "      ";
        p += indent + "if (!" + name + (run.linked() ? ".appendLink(" : ".append(");
        p += "loka::core::String::Literal(";
        literal(p, run.text());
        p += "), " + style(run);
        if (run.linked())
          p += ", target";
        p += ")) { c.noteCaptureRefusal(); return; }\n";
        if (run.linked() && (i + 1 == runs.size() || !run.sameLabel(runs[i + 1])))
          p += "      }\n";
      }
      out += name + ".build()";
    }
  };

  inline void blockExpression(std::string &out, const Block &block, unsigned indent, FieldBuilders &fields)
  {
    const bool grouped = !block.children.empty() || block.kind == Block::Table;
    if (grouped)
      out += '(';
    switch (block.kind)
    {
    case Block::Heading:
      out += "doc::Heading(";
      number(out, block.level);
      out += ", ";
      fields.expression(out, block.content);
      out += ")";
      break;
    case Block::Paragraph:
    case Block::Item:
      out += block.kind == Block::Paragraph ? "doc::Paragraph(" : "doc::Item(";
      fields.expression(out, block.content);
      out += ")";
      break;
    case Block::Fence:
      out += "doc::CodeBlock(";
      literal(out, block.text);
      out += ")";
      break;
    case Block::Image:
      out += "doc::Image(";
      literal(out, block.image.src);
      out += ", ";
      literal(out, block.image.alt);
      if (block.image.width)
      {
        out += ", doc::ImageSize(";
        number(out, block.image.width);
        out += ", ";
        number(out, block.image.height);
        out += ")";
      }
      out += ")";
      break;
    case Block::Table:
      out += "doc::Table()";
      for (size_t r = 0; r < block.rows.size(); ++r)
      {
        out += '\n';
        out.append(indent + 2, ' ');
        out += "| doc::Row";
        for (size_t c = 0; c < block.rows[r].size(); ++c)
        {
          out += " | ";
          fields.expression(out, block.rows[r][c]);
        }
      }
      break;
    case Block::Rule:
      out += "doc::Rule()";
      break;
    case Block::Quote:
      out += "doc::Quote()";
      break;
    case Block::NumberedList:
      out += "doc::NumberedList()";
      break;
    case Block::List:
      out += "doc::List()";
      break;
    }
    for (size_t i = 0; i < block.children.size(); ++i)
    {
      out += '\n';
      out.append(indent + 2, ' ');
      out += "<< ";
      blockExpression(out, block.children[i], indent + 2, fields);
    }
    if (grouped)
      out += ')';
  }

  /** Format a complete, validated page. The source label cannot introduce a physical C++ line or trigraph. */
  inline std::string writeHeader(const std::vector<Block> &blocks, const std::string &basename, const std::string &name)
  {
    std::string out = "// Generated by LokaDocGen; edit the Markdown source and regenerate: ";
    for (size_t i = 0; i < basename.size(); ++i)
    {
      const unsigned char byte = static_cast<unsigned char>(basename[i]);
      if (byte < 32 || byte >= 127 || byte == '\\' || byte == '?')
        octalByte(out, byte);
      else
        out += static_cast<char>(byte);
    }
    const std::string guard = "LOKA_GENERATED_" + name + "_HPP";
    out += "\n#ifndef " + guard + "\n#define " + guard + "\n\n";
    out += "#include \"app/doc/CodeBlock.hpp\"\n"
           "#include \"app/doc/Heading.hpp\"\n"
           "#include \"app/doc/Image.hpp\"\n"
           "#include \"app/doc/Inline.hpp\"\n"
           "#include \"app/doc/List.hpp\"\n"
           "#include \"app/doc/Paragraph.hpp\"\n"
           "#include \"app/doc/Quote.hpp\"\n"
           "#include \"app/doc/Rule.hpp\"\n"
           "#include \"app/doc/Table.hpp\"\n"
           "#include \"app/nodes/boundary/StdComposition.hpp\"\n\n";
    out += "namespace loka_generated\n{\n  class " + name + " : public loka::app::scene::BoundaryNodeFor<" + name
           + ">\n  {\n  public:\n    explicit " + name + "(const loka::app::scene::BoundaryPropsFor<" + name
           + "> &props)\n        : loka::app::scene::BoundaryNodeFor<" + name + ">(props)\n    {\n    }\n\n";
    out += "    virtual void composeNode(loka::app::scene::NodeComposition &c)\n    {\n"
           "      namespace doc = loka::app::doc;\n"
           "      // clang-format off\n";
    FieldBuilders fields;
    std::string page = "      c.declare(loka::app::Column()";
    for (size_t i = 0; i < blocks.size(); ++i)
    {
      page += "\n          << ";
      blockExpression(page, blocks[i], 10, fields);
    }
    out += fields.prelude + page;
    out += ");\n      // clang-format on\n    }\n  };\n} // namespace loka_generated\n";
    out += "#endif\n";
    return out;
  }
} // namespace docgen
#endif
