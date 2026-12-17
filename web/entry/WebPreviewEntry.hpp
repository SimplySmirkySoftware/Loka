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
    NodeType must be a single macro argument. Use a typedef for a type containing a comma.
    The first line names the requirement, so a type that is not a node fails there
    before the Boundary template reports the same mistake at length. */
#define LOKA_WEB_PREVIEW(NodeType)                                                                                     \
  WindowProps loka::web::PreviewWindow(PlatformContext *)                                                              \
  {                                                                                                                    \
    const loka::app::scene::Node *LOKA_WEB_PREVIEW_needs_a_Loka_node_type = static_cast<NodeType *>(0);                \
    (void)LOKA_WEB_PREVIEW_needs_a_Loka_node_type;                                                                     \
    return WindowProps().scene(loka::app::scene::Boundary<NodeType>());                                                \
  }

#endif
