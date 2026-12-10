#include "app/nodes/nestable/LazyList.hpp"
using loka::app::LazyItemOffer;
void pin(const LazyItemOffer &source)
{
  const LazyItemOffer &copy = source;
  (void)copy;
}
