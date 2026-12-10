#include "app/nodes/nestable/LazyList.hpp"
using loka::app::LazyItemOffer;
void pin(const LazyItemOffer &source)
{
  LazyItemOffer copy(source);
  (void)copy;
}
