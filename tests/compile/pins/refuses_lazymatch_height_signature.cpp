#define PIN_HEIGHT_SIGNATURE
#include "LazyMatchPin.hpp"
void pin(loka::core::ObservableList<ChatRow> &rows, NodeComposition &c, loka::core::State<loka::core::Frame> &view)
{
  (void)view;
  reservation::SeatNodes<Leaf> seats;
  c.declare(LazyMatch(rows, seats, 8).arm<First>(USER).otherwise<Last>());
}
