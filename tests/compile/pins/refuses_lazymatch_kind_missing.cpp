#define PIN_KIND_MISSING
#include "LazyMatchPin.hpp"
void pin(loka::core::ObservableList<ChatRow> &rows, NodeComposition &c, loka::core::State<loka::core::Frame> &view)
{
  (void)view;
  reservation::SeatNodes<Leaf> seats;
  c.declare(LazyMatch(rows, seats, 8).otherwise<Last>());
}
