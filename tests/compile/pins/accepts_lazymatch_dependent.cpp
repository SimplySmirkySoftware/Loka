#include "LazyMatchPin.hpp"
template <class R>
void declareRows(loka::core::ObservableList<R> &rows, NodeComposition &c, loka::core::State<loka::core::Frame> &view)
{
  (void)view;
  reservation::SeatNodes<Leaf> seats;
  c.declare(LazyMatch(rows, seats, 8).template arm<First>(USER).template otherwise<Last>());
}
template void
declareRows<ChatRow>(loka::core::ObservableList<ChatRow> &, NodeComposition &, loka::core::State<loka::core::Frame> &);
