#include "app/doc/Table.hpp"
#include "app/doc/List.hpp"
#include "app/doc/Paragraph.hpp"
#include "app/doc/Inline.hpp"

void documentTablePin()
{
  using namespace loka::app;
  doc::Table() | doc::Row | static_cast<const char *>(0);
}
