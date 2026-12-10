#include "app/nodes/ImageView.hpp"

void check()
{
  using namespace loka::app;
  ImageViewAttr a;
  loka::file::File f;
  ImageView().file(f).attr(a).attr(a);
}
