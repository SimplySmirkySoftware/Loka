#include "app/nodes/ImageView.hpp"

void check()
{
  using namespace loka::app;
  ImageViewAttr a;
  ImageView().image(0).attr(a).attr(a);
}
