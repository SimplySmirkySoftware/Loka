#include "WebPreviewEntry.hpp"
#include "app/doc/Image.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/RowColumn.hpp"

namespace
{
  using namespace loka::app;

  class Pictures : public scene::BoundaryNodeFor<Pictures>
  {
  public:
    explicit Pictures(const scene::BoundaryPropsFor<Pictures> &props)
        : scene::BoundaryNodeFor<Pictures>(props)
    {
    }
    virtual void composeNode(scene::NodeComposition &composition)
    {
      composition.declare(VStack() << doc::Image("listed.png", "Listed picture")
                                   << doc::Image("loose.png", "Loose picture"));
    }
  };
} // namespace

WindowProps loka::web::PreviewWindow(PlatformContext *)
{
  return WindowProps().scene(loka::app::scene::Boundary<Pictures>());
}
