#include "WebPreviewEntry.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/Text.hpp"

WindowProps loka::web::PreviewWindow(PlatformContext *)
{
  using namespace loka::app;
  return WindowProps().scene(
      VStack().gap(8) //
      << Text("One picture, three fits")
      << (HStack().naturalWidth().gap(16) //
          << (VStack().gap(4)             //
              << Text("Natural")
              << ImageView().file("Dummy/face.png").attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC)))
          << (VStack().gap(4) //
              << Text("Contain")
              << ImageView().file("Dummy/face.png").size(80, 80).attr(ImageViewAttr().fit(IMAGE_FIT_CONTAIN)))
          << (VStack().gap(4) //
              << Text("Cover")
              << ImageView().file("Dummy/face.png").size(80, 80).attr(ImageViewAttr().fit(IMAGE_FIT_COVER)))));
}
