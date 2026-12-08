#include "app/nodes/nestable/LazyList.hpp"
using loka::app::LazyItemOffer;
void pin(LazyItemOffer &dest, const LazyItemOffer &source)
{
  (void)source;
  (void)dest;
}
