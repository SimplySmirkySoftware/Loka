#include "app/nodes/ImageView.hpp"

using namespace loka::app;
using loka::core::String;
using loka::file::File;
typedef loka::core::State<loka::core::resource::Image> ImageState;

ImageView makeView()
{
  return ImageView().image(0);
}

ImageView &setImage(ImageView &v, ImageState *s)
{
  return v.image(s);
}

void checkTypedInitialization(ImageState &s)
{
  ImageView v = ImageView().image(&s).size(1, 2);
  (void)v;
}

void check(scene::INestableDefinition &parent, ImageState *state, const File &f, const String &name)
{
  const ImageViewAttr a;
  parent << ImageView().file(f);
  parent << ImageView().file(name);
  parent << ImageView().size(32, 16).file("map.png");
  parent << ImageView().file("map.png").attr(a);
  loka::app::ImageViewDefinition old = ImageView().image(state);
  loka::app::ImageViewDefinitionWithAttr oldAttr = ImageView().attr(a);
  loka::app::ImageViewProps p;
  p.image(state);
  parent << ImageView(p);
  parent << old << oldAttr.image(state);
  parent << ImageView().file(f).testId().size(12, 8);
  parent << ImageView().file("map.png").attr(a).size(32, 16).TEST_ID("asset");
  parent << ImageView().file("map.png").attr(a).TEST_ID("asset").size(32, 16);
  parent << ImageView().file("map.png").size(32, 16).attr(a).TEST_ID("asset");
  parent << ImageView().file("map.png").size(32, 16).TEST_ID("asset").attr(a);
  parent << ImageView().file("map.png").TEST_ID("asset").attr(a).size(32, 16);
  parent << ImageView().file("map.png").TEST_ID("asset").size(32, 16).attr(a);
  parent << ImageView().attr(a).file("map.png").size(32, 16).TEST_ID("asset");
  parent << ImageView().attr(a).file("map.png").TEST_ID("asset").size(32, 16);
  parent << ImageView().attr(a).size(32, 16).file("map.png").TEST_ID("asset");
  parent << ImageView().attr(a).size(32, 16).TEST_ID("asset").file("map.png");
  parent << ImageView().attr(a).TEST_ID("asset").file("map.png").size(32, 16);
  parent << ImageView().attr(a).TEST_ID("asset").size(32, 16).file("map.png");
  parent << ImageView().size(32, 16).file("map.png").attr(a).TEST_ID("asset");
  parent << ImageView().size(32, 16).file("map.png").TEST_ID("asset").attr(a);
  parent << ImageView().size(32, 16).attr(a).file("map.png").TEST_ID("asset");
  parent << ImageView().size(32, 16).attr(a).TEST_ID("asset").file("map.png");
  parent << ImageView().size(32, 16).TEST_ID("asset").file("map.png").attr(a);
  parent << ImageView().size(32, 16).TEST_ID("asset").attr(a).file("map.png");
  parent << ImageView().TEST_ID("asset").file("map.png").attr(a).size(32, 16);
  parent << ImageView().TEST_ID("asset").file("map.png").size(32, 16).attr(a);
  parent << ImageView().TEST_ID("asset").attr(a).file("map.png").size(32, 16);
  parent << ImageView().TEST_ID("asset").attr(a).size(32, 16).file("map.png");
  parent << ImageView().TEST_ID("asset").size(32, 16).file("map.png").attr(a);
  parent << ImageView().TEST_ID("asset").size(32, 16).attr(a).file("map.png");
  parent << ImageView().image(state).attr(a).size(32, 16).TEST_ID("asset");
  parent << ImageView().image(state).attr(a).TEST_ID("asset").size(32, 16);
  parent << ImageView().image(state).size(32, 16).attr(a).TEST_ID("asset");
  parent << ImageView().image(state).size(32, 16).TEST_ID("asset").attr(a);
  parent << ImageView().image(state).TEST_ID("asset").attr(a).size(32, 16);
  parent << ImageView().image(state).TEST_ID("asset").size(32, 16).attr(a);
  parent << ImageView().attr(a).image(state).size(32, 16).TEST_ID("asset");
  parent << ImageView().attr(a).image(state).TEST_ID("asset").size(32, 16);
  parent << ImageView().attr(a).size(32, 16).image(state).TEST_ID("asset");
  parent << ImageView().attr(a).size(32, 16).TEST_ID("asset").image(state);
  parent << ImageView().attr(a).TEST_ID("asset").image(state).size(32, 16);
  parent << ImageView().attr(a).TEST_ID("asset").size(32, 16).image(state);
  parent << ImageView().size(32, 16).image(state).attr(a).TEST_ID("asset");
  parent << ImageView().size(32, 16).image(state).TEST_ID("asset").attr(a);
  parent << ImageView().size(32, 16).attr(a).image(state).TEST_ID("asset");
  parent << ImageView().size(32, 16).attr(a).TEST_ID("asset").image(state);
  parent << ImageView().size(32, 16).TEST_ID("asset").image(state).attr(a);
  parent << ImageView().size(32, 16).TEST_ID("asset").attr(a).image(state);
  parent << ImageView().TEST_ID("asset").image(state).attr(a).size(32, 16);
  parent << ImageView().TEST_ID("asset").image(state).size(32, 16).attr(a);
  parent << ImageView().TEST_ID("asset").attr(a).image(state).size(32, 16);
  parent << ImageView().TEST_ID("asset").attr(a).size(32, 16).image(state);
  parent << ImageView().TEST_ID("asset").size(32, 16).image(state).attr(a);
  parent << ImageView().TEST_ID("asset").size(32, 16).attr(a).image(state);
}
