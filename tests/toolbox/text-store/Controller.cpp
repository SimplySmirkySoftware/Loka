// Observe the first native handle bucket at each exit, before member destructors run.
#include "ViewProbe.hpp"
#include "Hooks.hpp"
#include "app/scene/projection/NativeHandlePool.hpp"
#define drainWith(disposer) drainWith((loka::toolbox::testing::bucketDrain(), disposer))
#include "ToolboxScenePlatformController.hpp"
#define commitDocumentReplacement(old, fresh, view, focused)                                                           \
  commitDocumentReplacement((view_probe::forbid(), old), fresh, view, focused);                                        \
  view_probe::allow()
#include "ToolboxScenePlatformController.cpp"

bool loka::toolbox::testing::TextStoreAccess::attach(ToolboxScenePlatformController &controller,
                                                     loka::app::scene::TextStoreRow &row,
                                                     loka::app::scene::NodeContext &context,
                                                     const loka::app::TextViewPresentation &presentation)
{
  return controller.prepareDocumentView(row, context, presentation);
}

bool loka::toolbox::testing::TextStoreAccess::editRow(ToolboxScenePlatformController &controller,
                                                      ToolboxDocumentViewContext &view)
{
  std::size_t index;
  return controller.editControls_.find(&view, index);
}

void loka::toolbox::testing::TextStoreAccess::render(ToolboxScenePlatformController &controller,
                                                     ToolboxDocumentViewContext &view)
{
  controller.pressLedger_.begin();
  view.render(&controller);
  controller.pressLedger_.commit();
}

void loka::toolbox::testing::TextStoreAccess::mount(ToolboxWindow &window, ToolboxScenePlatformController *controller)
{
  // The window owns the injected controller exactly as in mountReplacementScene.
  assert(!window.scenePlatformController_);
  window.scenePlatformController_ = controller;
}

ToolboxTextParking &loka::toolbox::testing::TextStoreAccess::parking(ToolboxScenePlatformController &controller)
{
  return controller.textParking_;
}
