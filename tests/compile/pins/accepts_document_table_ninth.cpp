#include "app/doc/Table.hpp"
#include "app/doc/List.hpp"
#include "app/doc/Paragraph.hpp"
#include "app/doc/Inline.hpp"

void documentTablePin()
{
  using namespace loka::app;
  const char *cell = "x";
  Column() << (doc::Table() | doc::Row | cell | doc::Row | cell);
  Column() << (doc::Table() | doc::Row | cell | cell | doc::Row | cell | cell);
  Column() << (doc::Table() | doc::Row | cell | cell | cell | doc::Row | cell | cell | cell);
  Column() << (doc::Table() | doc::Row | cell | cell | cell | cell | doc::Row | cell | cell | cell | cell);
  Column() << (doc::Table() | doc::Row | cell | cell | cell | cell | cell | doc::Row | cell | cell | cell | cell
               | cell);
  Column() << (doc::Table() | doc::Row | cell | cell | cell | cell | cell | cell | doc::Row | cell | cell | cell | cell
               | cell | cell);
  Column() << (doc::Table() | doc::Row | cell | cell | cell | cell | cell | cell | cell | doc::Row | cell | cell | cell
               | cell | cell | cell | cell);
  Column() << (doc::Table() | doc::Row | cell | cell | cell | cell | cell | cell | cell | cell | doc::Row | cell | cell
               | cell | cell | cell | cell | cell | cell);
}
