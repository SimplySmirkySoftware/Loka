#include "app/doc/Table.hpp"
#include "app/doc/List.hpp"
#include "app/doc/Paragraph.hpp"
#include "app/doc/Inline.hpp"

void documentTablePin()
{
  using namespace loka::app;
  doc::Table() | doc::Row | "0" | "1" | "2" | "3" | "4" | "5" | "6" | "7" | "nine";
}
