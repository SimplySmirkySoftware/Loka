#ifndef LOKA_WEB_PREVIEW_ENTRY_HPP
#define LOKA_WEB_PREVIEW_ENTRY_HPP

#include "app/core/Window.hpp"
#include "app/nodes/boundary/StdComposition.hpp"

namespace loka
{
  namespace web
  {
    /** Return window props with one scene for the component being previewed.
        Called once per app run from compose. Cloning costs depend on the scene. */
    WindowProps PreviewWindow(PlatformContext *);
  } // namespace web
} // namespace loka

/** Define one preview window at file scope for a Boundary with default props.
    NodeType must be a single macro argument. Use a typedef for a type containing a comma. */
#define LOKA_WEB_PREVIEW(NodeType)                                                                                     \
  WindowProps loka::web::PreviewWindow(PlatformContext *)                                                              \
  {                                                                                                                    \
    return WindowProps().scene(loka::app::scene::Boundary<NodeType>());                                                \
  }

#endif
