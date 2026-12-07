#define PIN_CLASS_KIND
#define PIN_KIND_COPY_PUBLIC
#include "LazyMatchPin.hpp"
void pin(loka::core::ObservableList<ChatRow> &rows, NodeComposition &c)
{
  c.declare(LazyMatch(rows, reservation::SeatNodes<Leaf>(), 8).otherwise<Last>());
}
