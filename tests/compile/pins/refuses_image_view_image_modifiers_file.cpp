#include "app/nodes/ImageView.hpp"

void check()
{
  using namespace loka::app;
  ImageViewAttr a;
  loka::file::File f;
  ImageView().image(0).size(32, 16).attr(a).TEST_ID("x").file(f);
}
