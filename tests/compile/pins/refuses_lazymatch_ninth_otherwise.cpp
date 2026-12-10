#include "LazyMatchPin.hpp"
template <class R>
void declareRows(loka::core::ObservableList<R> &rows, NodeComposition &c, loka::core::State<loka::core::Frame> &view)
{
  (void)view;
  reservation::SeatNodes<Leaf> seats;
  loka::core::OwnedDef<NodeDefinitionBase> copy(LazyMatch(rows, seats, 8)
                                                    .template arm<First>(USER)
                                                    .template arm<First>(USER)
                                                    .template arm<First>(USER)
                                                    .template arm<First>(USER)
                                                    .template arm<First>(USER)
                                                    .template arm<First>(USER)
                                                    .template arm<First>(USER)
                                                    .template arm<First>(USER)
                                                    .template otherwise<Last>()
                                                    .clone());
  if (copy.isSet())
    c.declare(*copy.get());
}
template void
declareRows<ChatRow>(loka::core::ObservableList<ChatRow> &, NodeComposition &, loka::core::State<loka::core::Frame> &);
