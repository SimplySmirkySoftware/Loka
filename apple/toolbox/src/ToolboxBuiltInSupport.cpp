#include "context/ToolboxClipBoxContext.hpp"
#include "ToolboxPaintDrawerType.hpp"
#include "app/RectSurface.hpp"
#include "context/ToolboxCardBandContext.hpp"
#include "context/ToolboxRibbonGroupEdgeContext.hpp"
#include "context/ToolboxConfirmDialogContext.hpp"
#include "app/ConfirmDialog.hpp"
#include "context/ToolboxTextEditorContext.hpp"
#if LOKA_TOOLBOX_UNICODE
#include "context/ToolboxUnicodeTextEditorContext.hpp"
#endif
#include "app/nodes/controls/TextEditor.hpp"
#include "ToolboxBuiltInSupport.hpp"
#include "context/ToolboxDocumentViewContext.hpp"
#include "context/ToolboxAttributedTextContext.hpp"
#include <cassert>
#include "ToolboxScenePlatformController.hpp"
#include "ToolboxWindow.hpp"
#include "ToolboxWindowContext.hpp"
#include "context/ToolboxButtonContext.hpp"
#include "context/ToolboxCellContext.hpp"
#include "context/ToolboxEditTextContext.hpp"
#include "context/ToolboxImageViewContext.hpp"
#include "context/ToolboxOpenFileDialogContext.hpp"
#include "context/ToolboxPopupMenuContext.hpp"
#include "context/ToolboxScrollBarContext.hpp"
#include "context/ToolboxTextContext.hpp"

namespace
{
  loka::app::scene::RefusedNodeHandler gRefusedToolboxTextEditor(
      loka::app::scene::NodeTypeToken<loka::app::TextEditorNode>());
  loka::app::scene::RefusedNodeHandler gRefusedToolboxButton(
      loka::app::scene::NodeTypeToken<loka::app::ButtonNode>());
  loka::app::scene::RefusedNodeHandler gRefusedToolboxEditText(
      loka::app::scene::NodeTypeToken<loka::app::EditTextNode>());
  loka::app::scene::RefusedNodeHandler gRefusedToolboxScrollBar(
      loka::app::scene::NodeTypeToken<loka::app::ScrollBarNode>());
} // namespace

bool RegisterToolboxBuiltInSupport(ToolboxScenePlatformController &controller)
{
  assert(controller.window_ && controller.window_->context());
  const int capabilities = controller.window_->context()->capabilities();
  bool ok = RegisterToolboxClipBoxNodeHandlers(controller.nodeHandlerRegistry_);
  ok = RegisterToolboxDocumentViewNodeHandler(controller.nodeHandlerRegistry_) && ok;
  ok = RegisterToolboxAttributedTextNodeHandler(controller.nodeHandlerRegistry_) && ok;
  ok = RegisterToolboxRibbonGroupEdgeNodeHandler(controller.nodeHandlerRegistry_) && ok;
  ok = RegisterToolboxCardBandNodeHandler(controller.nodeHandlerRegistry_) && ok;
  if ((capabilities & ToolboxWindowContext::CAP_CONTROL_MANAGER) != 0)
  {
    ok = RegisterToolboxButtonNodeHandler(controller.nodeHandlerRegistry_) && ok;
  }
  else
  {
    ok = controller.nodeHandlerRegistry_.registerHandler(&gRefusedToolboxButton) && ok;
  }
  ok = RegisterToolboxTextNodeHandler(controller.nodeHandlerRegistry_) && ok;
  ok = RegisterToolboxImageViewNodeHandler(controller.nodeHandlerRegistry_) && ok;
  if ((capabilities & ToolboxWindowContext::CAP_TEXT_EDIT) != 0)
  {
    ok = RegisterToolboxEditTextNodeHandler(controller.nodeHandlerRegistry_) && ok;
#if LOKA_TOOLBOX_UNICODE
    ok = RegisterToolboxUnicodeTextEditorNodeHandler(controller.nodeHandlerRegistry_) && ok;
#else
    ok = RegisterToolboxTextEditorNodeHandler(controller.nodeHandlerRegistry_) && ok;
#endif
  }
  else
  {
    ok = controller.nodeHandlerRegistry_.registerHandler(&gRefusedToolboxEditText) && ok;
    ok = controller.nodeHandlerRegistry_.registerHandler(&gRefusedToolboxTextEditor) && ok;
  }
  ok = RegisterToolboxPopupMenuNodeHandler(controller.nodeHandlerRegistry_) && ok;
  ok = RegisterToolboxCellNodeHandler(controller.nodeHandlerRegistry_) && ok;
  if ((capabilities & ToolboxWindowContext::CAP_CONTROL_MANAGER) != 0)
  {
    ok = RegisterToolboxScrollBarNodeHandler(controller.nodeHandlerRegistry_) && ok;
  }
  else
  {
    ok = controller.nodeHandlerRegistry_.registerHandler(&gRefusedToolboxScrollBar) && ok;
  }
  ok = RegisterToolboxOpenFileDialogNodeHandler(controller.nodeHandlerRegistry_) && ok;
  ok = RegisterToolboxConfirmDialogNodeHandler(controller.nodeHandlerRegistry_) && ok;
  return ok;
}

bool ToolboxScenePlatformController::registerNodeHandler(loka::app::scene::IPlatformNodeHandler *handler)
{
  if (!handler)
    return false;
  const void *key = handler->nodeTypeKey();
  if (IsToolboxPaintDrawerType(key) || IsToolboxClipBoxType(key) || IsToolboxDocumentViewType(key))
    return false;
  return this->nodeHandlerRegistry_.registerHandler(handler);
}
