#include "WebPreviewEntry.hpp"
#include "app/nodes/ImageView.hpp"

WindowProps loka::web::PreviewWindow(PlatformContext *)
{
  return WindowProps().scene(loka::app::ImageView().file("picture.png"));
}
