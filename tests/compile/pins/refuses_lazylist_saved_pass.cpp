#ifdef TEST_BUILD
#undef TEST_BUILD
#endif
#include "app/nodes/nestable/Canvas.hpp"

struct Saved
{
  loka::app::ResidentPass read;
};

void pin()
{
  Saved escaping;
  (void)escaping;
}
