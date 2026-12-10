#include "LazyMatchPin.hpp"
void pin(loka::core::ObservableList<ChatRow> &rows, NodeComposition &c, loka::core::State<loka::core::Frame> &view)
{
  (void)view;
  reservation::SeatNodes<Leaf> seats;
  loka::core::OwnedDef<NodeDefinitionBase> copy(LazyMatch(rows, seats, 8)
                                                    .arm<First>(USER)
                                                    .arm<First>(USER)
                                                    .arm<First>(USER)
                                                    .arm<First>(USER)
                                                    .arm<First>(USER)
                                                    .arm<First>(USER)
                                                    .arm<First>(USER)
                                                    .arm<First>(USER)
                                                    .arm<First>(USER)
                                                    .clone());
  if (copy.isSet())
    c.declare(*copy.get());
}
