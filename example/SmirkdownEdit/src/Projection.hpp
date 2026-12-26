#pragma once
#include "Markdown.hpp"
#include "app/doc/Paragraph.hpp"
#include "app/doc/Heading.hpp"
#include "app/doc/List.hpp"
#include "app/doc/Quote.hpp"
#include "app/doc/Rule.hpp"
#include "app/doc/Table.hpp"
#include "app/doc/CodeBlock.hpp"
namespace smirkdown
{
  namespace markup
  {
    using namespace loka::app::scene;
    template <unsigned N> struct TableCells
    {
      template <unsigned W>
      static doc::table_detail::Stage<W, N> fill(const doc::table_detail::Stage<W, 0> &start, const Cells &values)
      {
        return TableCells<N - 1>::fill(start, values) | values[N - 1];
      }
    };
    template <> struct TableCells<0>
    {
      template <unsigned W>
      static doc::table_detail::Stage<W, 0> fill(const doc::table_detail::Stage<W, 0> &start, const Cells &)
      {
        return start;
      }
    };
    template <unsigned W> void table(Column &column, const Block &b)
    {
      doc::table_detail::Stage<0, W> header = TableCells<W>::fill(doc::Table() | doc::Row, b.rows[0]);
      if (b.rows.size() == 1)
      {
        column << header;
        return;
      }
      doc::table_detail::Stage<W, W> row = TableCells<W>::fill(header | doc::Row, b.rows[1]);
      for (size_t i = 2; i < b.rows.size(); ++i)
        row = TableCells<W>::fill(row | doc::Row, b.rows[i]);
      column << row;
    }
    template <class List> void items(List &list, const Markdown &m, size_t &i, size_t end);

    inline bool nestedAt(const Markdown &m, size_t i, size_t end, unsigned parent)
    {
      return i < end && (m.at(i).kind == Bullet || m.at(i).kind == Number) && m.at(i).level > parent;
    }

    template <class FirstList, class ParentList>
    void nestedItem(ParentList &parent, const Block &head, const Markdown &m, size_t &i, size_t end)
    {
      FirstList first;
      items(first, m, i, end);
      doc::NestedItem item = doc::Item(head.runs) << first;
      while (nestedAt(m, i, end, head.level))
      {
        if (m.at(i).kind == Bullet)
        {
          doc::List child;
          items(child, m, i, end);
          item << child;
        }
        else
        {
          doc::NumberedList child;
          items(child, m, i, end);
          item << child;
        }
      }
      parent << item;
    }

    template <class List> void items(List &list, const Markdown &m, size_t &i, size_t end)
    {
      unsigned depth = m.at(i).level;
      Kind kind = m.at(i).kind;
      const ListIdentity listId = m.at(i).list;
      while (i < end && m.at(i).level == depth && m.at(i).kind == kind && m.at(i).list == listId)
      {
        const Block &head = m.at(i++);
        if (!nestedAt(m, i, end, depth))
          list << doc::Item(head.runs);
        else if (m.at(i).kind == Bullet)
          nestedItem<doc::List>(list, head, m, i, end);
        else
          nestedItem<doc::NumberedList>(list, head, m, i, end);
      }
    }
    inline void project(NodeComposition &c, const Markdown &m)
    {
      const size_t end = m.size();
      Column column;
      column.naturalHeight();
      for (size_t i = 0; i < end;)
      {
        const Block &b = m.at(i++);
        switch (b.kind)
        {
        case Para:
          column << doc::Paragraph(b.runs);
          break;
        case Head:
          column << doc::Heading(b.level, b.runs);
          break;
        case Bullet:
        {
          doc::List list;
          --i;
          items(list, m, i, end);
          column << list;
          break;
        }
        case Number:
        {
          doc::NumberedList list;
          --i;
          items(list, m, i, end);
          column << list;
          break;
        }
        case Quote:
          column << (doc::Quote() << doc::Paragraph(b.runs));
          break;
        case Fence:
        {
          const size_t length = b.text.size();
          column << doc::CodeBlock(String::Utf8(b.text.data(), length - (length && b.text[length - 1] == '\n')));
          break;
        }
        case Grid:
          switch (b.rows[0].size())
          {
#define WIDTH(n)                                                                                                       \
  case n:                                                                                                              \
    table<n>(column, b);                                                                                               \
    break
            WIDTH(1);
            WIDTH(2);
            WIDTH(3);
            WIDTH(4);
            WIDTH(5);
            WIDTH(6);
            WIDTH(7);
            WIDTH(8);
#undef WIDTH
          }
          break;
        case Rule:
          column << doc::Rule();
          break;
        }
      }
      c.declare(column);
    }
  } // namespace markup
} // namespace smirkdown
