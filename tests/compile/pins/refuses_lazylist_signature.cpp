#include "app/nodes/nestable/LazyList.hpp"
#include "app/reservation/SeatNodes.hpp"
using namespace loka::app::scene;
class Probe;
struct Props : NodePropsBase<Props>
{
  typedef Props TypeTag;
  typedef Probe NodeType;
  short lazyHeight(const loka::app::LazyItemOffer &) const
  {
    return 1;
  }
  bool operator<(const PropsBase &) const
  {
    return false;
  }
  bool operator!=(const Props &) const
  {
    return false;
  }
};
class Probe : public ComponentNodeWithProps<Props>
{
public:
  typedef ::Props TypeTag;
  explicit Probe(const Props &p)
      : ComponentNodeWithProps<Props>(p)
  {
    (void)p;
  }
  virtual void composeChildren(NodeComposition &) {}
};
void pin(loka::core::ObservableList<Props> &list, NodeComposition &c)
{
  loka::app::reservation::SeatNodes<loka::app::reservation::Nodes<Probe, 1> > nodes;
  (void)nodes;
  c.declare(loka::app::LazyListDefinition<Props>(loka::app::LazyListProps<Props>(list, nodes, 4)));
}
