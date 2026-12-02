#include "app/nodes/ImageView.hpp"

void check()
{
  using namespace loka::app;
  loka::file::File f;
  ImageView().file(f).image(0);
}
