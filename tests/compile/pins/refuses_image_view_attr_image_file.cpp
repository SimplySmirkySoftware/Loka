#include "app/nodes/ImageView.hpp"

void check()
{
  using namespace loka::app;
  ImageViewAttr a;
  loka::file::File f;
  ImageView().attr(a).image(0).file(f);
}
