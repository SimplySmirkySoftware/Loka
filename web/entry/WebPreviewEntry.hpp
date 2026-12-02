#ifndef LOKA_WEB_PREVIEW_ENTRY_HPP
#define LOKA_WEB_PREVIEW_ENTRY_HPP

#include "app/core/Window.hpp"

namespace loka
{
  namespace web
  {
    /** Return window props with one scene for the component being previewed.
        Called once per app run from compose. Cloning costs depend on the scene. */
    WindowProps PreviewWindow(PlatformContext *);
  } // namespace web
} // namespace loka

#endif
