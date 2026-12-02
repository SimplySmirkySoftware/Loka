#include "WebPreviewEntry.hpp"
#include "Step3Node.hpp"

WindowProps loka::web::PreviewWindow(PlatformContext *)
{
  return WindowProps().scene(loka::app::scene::Boundary<tutorial::Step3Node>());
}
