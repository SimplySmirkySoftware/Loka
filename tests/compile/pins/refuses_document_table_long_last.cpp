#include "app/doc/Table.hpp"
#include "app/doc/List.hpp"
#include "app/doc/Paragraph.hpp"
#include "app/doc/Inline.hpp"

void documentTablePin()
{
  using namespace loka::app;
  Column() << (doc::Table() | doc::Row | "a" | "b" | doc::Row | "c" | "d" | "e");
}
