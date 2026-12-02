#include "WebPreviewEntry.hpp"
#include "MainNode.hpp"

WindowProps loka::web::PreviewWindow(PlatformContext *)
{
  return WindowProps().size(96, 64).scene(loka::app::scene::Component(minesweeper::MineCellProps(false, 2, 0)));
}
