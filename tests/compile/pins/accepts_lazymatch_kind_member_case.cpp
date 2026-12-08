#define PIN_CLASS_KIND
#include "LazyMatchPin.hpp"
void pin(loka::core::ObservableList<ChatRow> &rows, NodeComposition &c)
{
  c.declare(LazyMatch(rows, reservation::SeatNodes<Leaf>(), 8).arm<Last>(ClassKind()));
}
