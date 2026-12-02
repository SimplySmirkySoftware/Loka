#include "app/nodes/ImageView.hpp"

void check()
{
  using namespace loka::app;
  ImageViewAttr a;
  loka::file::File f;
  ImageView().file(f).TEST_ID("x").size(32, 16).attr(a).image(0);
}
