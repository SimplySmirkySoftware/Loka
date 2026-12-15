#include "ToolboxDocumentViewContext.hpp"
#include "ToolboxScenePlatformController.hpp"
#include "app/scene/Scene.hpp"
#include "app/scene/projection/RetainedNodeHandler.hpp"
#include "ToolboxEditorFrame.hpp"
#ifdef LOKA_TOOLBOX_UNICODE
#include <Gestalt.h>
#include "ToolboxPaintSuppressScope.hpp"
#include "ToolboxPortScope.hpp"
#include "ToolboxWindow.hpp"
#include "ToolboxPaintGround.hpp"
#include "context/ToolboxPaintSupport.hpp"
#endif
using namespace loka::app;
namespace
{
  class Handler : public scene::RetainedNodeHandler<Handler, TextDocumentEditorNode, ToolboxDocumentViewContext>
  {
  public:
    static TextDocumentEditorNode *cast(scene::Node *node)
    {
      return node && node->nodeTypeKey() == scene::NodeTypeToken<TextDocumentEditorNode>()
                 ? static_cast<TextDocumentEditorNode *>(node)
                 : 0;
    }
    static ToolboxDocumentViewContext *
    create(TextDocumentEditorNode *node, scene::IPlatformController *controller, const scene::LayoutState &state)
    {
      return static_cast<ToolboxScenePlatformController *>(controller)->createDocumentView(*node, state);
    }
  };
  Handler handler;
} // namespace
bool RegisterToolboxDocumentViewNodeHandler(scene::PlatformNodeHandlerRegistry &registry)
{
  return registry.registerHandler(&handler);
}
ToolboxDocumentViewContext *ToolboxScenePlatformController::createDocumentView(TextDocumentEditorNode &node,
                                                                               const scene::LayoutState &state)
{
  scene::BoundaryNode *root = this->rootNode_ ? this->rootNode_->asBoundary() : 0;
  if (!root || !root->getScene())
    return 0;
  return new (std::nothrow) ToolboxDocumentViewContext(*this, root->getScene()->textDocuments(), node, state);
}
ToolboxDocumentViewContext::ToolboxDocumentViewContext(ToolboxScenePlatformController &controller,
                                                       scene::SceneTextDocuments &documents,
                                                       TextDocumentEditorNode &node,
                                                       const scene::LayoutState &state)
    : TextDocumentViewContext(controller, documents, node)
#ifdef LOKA_TOOLBOX_UNICODE
      ,
      rect_(ToolboxEditorFrame(state.x, state.y, state.width, state.height)),
      window_(controller.window_->window())
#endif
{
  (void)state;
}
short ToolboxDocumentViewContext::layout(scene::IPlatformController *, scene::LayoutState &state)
{
  const Rect rect = ToolboxEditorFrame(state.x, state.y, state.width, state.height);
#ifdef LOKA_TOOLBOX_UNICODE
  this->rect_ = rect;
#endif
  state.y = rect.bottom;
  return state.width;
}
#ifdef LOKA_TOOLBOX_UNICODE
namespace
{
  bool admitsDocumentSystem()
  {
    static const struct
    {
      long system;
      TXNVersionValue version;
      TXNFeatureBits features;
    } qualified[] = {{0x0921, 0x01308000UL, 1}};
    long system;
    if (Gestalt(gestaltSystemVersion, &system) != noErr)
      return false;
    TXNFeatureBits features;
    const TXNVersionValue version = TXNVersionInformation(&features);
    for (std::size_t i = 0; i < sizeof(qualified) / sizeof(qualified[0]); ++i)
    {
      if (system == qualified[i].system && version == qualified[i].version && features == qualified[i].features)
        return true;
    }
    return false;
  }
} // namespace
bool ToolboxScenePlatformController::attachTextView(scene::TextStoreRow &row,
                                                    scene::NodeContext &context,
                                                    const TextViewPresentation &presentation)
{
  return this->prepareDocumentView(row, context, presentation);
}
bool ToolboxScenePlatformController::admitsDocumentFrame(const Rect &rect) const
{
  Rect port, clip;
  return this->window_ && this->window_->queryPortRect(port) && !EmptyRect(&rect) && SectRect(&rect, &port, &clip)
         && EqualRect(&clip, &rect) && this->intersectWithProjectionClip(rect, clip) && EqualRect(&clip, &rect);
}
bool ToolboxScenePlatformController::prepareDocumentView(scene::TextStoreRow &row,
                                                         scene::NodeContext &context,
                                                         const TextViewPresentation &presentation)
{
  ToolboxDocumentViewContext &view = static_cast<ToolboxDocumentViewContext &>(context);
  const Rect rect = view.chromeRect();
  if (&row.controller() != this || !this->textParking_.window() || !this->paintSuppressClipRgn_
      || !admitsDocumentSystem() || !this->textParking_.editWitness().countsEveryEdit()
      || !this->admitsDocumentFrame(rect))
    return false;
  std::size_t index;
  const bool existing = this->editControls_.find(&view, index);
  if (!existing && !this->editControls_.prepareAppend())
    return false;
  ToolboxPortScope windowPort(this->window_->window());
  ToolboxPaintSuppressScope suppress(this->paintSuppressClipRgn_);
  if (!static_cast<ToolboxTextStore &>(row).prepare(this->window_->window(), this->textParking_, rect, presentation))
  {
    if (!existing)
      this->editControls_.cancel();
    return false;
  }
  if (!existing)
  {
    EditTextControlBinding binding(&view, &view, 0);
    binding.placement = ToolboxNativePlacement(rect, rect);
    binding.usedThisFrame = true;
    this->editControls_.commitAppend(binding);
  }
  return true;
}
const TextViewPresentation &ToolboxDocumentViewContext::presentation() const
{
  return static_cast<TextDocumentEditorNode *>(this->owner())->props.presentation_;
}
void ToolboxDocumentViewContext::observe()
{
  if (this->store())
    this->store()->pending();
}
void ToolboxDocumentViewContext::documentFocus(bool focused)
{
  ToolboxPortScope port(this->window_);
  this->observe();
  if (this->store())
    this->store()->focus(focused);
  this->observe();
}
void ToolboxDocumentViewContext::idleTick()
{
  ToolboxPortScope port(this->window_);
  this->observe();
  if (this->store())
    TXNIdle(this->store()->object());
  this->observe();
}
bool ToolboxDocumentViewContext::offerKeyEvent(const EventRecord &event)
{
  ToolboxPortScope port(this->window_);
  if (!this->store())
    return false;
  this->observe();
  if (event.what == keyDown || event.what == autoKey)
    TXNKeyDown(this->store()->object(), &event);
  this->observe();
  return true;
}
EditorResult ToolboxDocumentViewContext::key(char value)
{
  EventRecord event = EventRecord();
  event.what = keyDown;
  event.message = static_cast<unsigned char>(value);
  return this->offerKeyEvent(event) ? EDITOR_OK : EDITOR_UNAVAILABLE;
}
EditorResult ToolboxDocumentViewContext::scrollKey(ToolboxScrollKey key)
{
  switch (key)
  {
  case SCROLL_PAGE_UP:
    return this->key(0x0b);
  case SCROLL_PAGE_DOWN:
    return this->key(0x0c);
  case SCROLL_HOME:
    return this->key(0x01);
  case SCROLL_END:
    return this->key(0x04);
  }
  return EDITOR_UNAVAILABLE;
}
EditorResult ToolboxDocumentViewContext::click(const Point &, const EventRecord &event)
{
  ToolboxPortScope port(this->window_);
  if (!this->store())
    return EDITOR_UNAVAILABLE;
  this->observe();
  TXNClick(this->store()->object(), &event);
  this->observe();
  return EDITOR_OK;
}
bool ToolboxDocumentViewContext::editNative(ToolboxDocumentNativeEdit verb)
{
  ToolboxPortScope port(this->window_);
  if (!this->store())
    return false;
  this->observe();
  ToolboxDocumentEdit(this->store()->object(), this->presentation().readOnly(), verb);
  this->observe();
  return true;
}
bool ToolboxDocumentViewContext::editVerb(EditVerb verb)
{
  ToolboxPortScope port(this->window_);
  if (!this->store())
    return false;
  this->observe();
  ToolboxDocumentEdit(this->store()->object(), this->presentation().readOnly(), verb);
  this->observe();
  return true;
}
void ToolboxDocumentViewContext::repaintNative()
{
  ToolboxPortScope port(this->window_);
  if (this->store())
    this->store()->draw();
}
void ToolboxDocumentViewContext::render(scene::IPlatformController *controller)
{
  if (this->store() && static_cast<ToolboxScenePlatformController *>(controller)->placeDocumentView(*this))
    return;
  if (!this->window_ || ToolboxPaintClip::currentClipMisses(this->rect_))
    return;
  ToolboxPaintClip clip(this->rect_);
  if (!clip.isActive() || !clip.touches(this->rect_))
    return;
  loka::toolbox::ToolboxPaintGround(SURFACE_GROUND_DOCUMENT, this->rect_);
  FrameRect(&this->rect_);
  MoveTo(this->rect_.left + 3, this->rect_.top + 14);
  const char label[] = "Editor unavailable";
  DrawText(label, 0, sizeof(label) - 1);
}
scene::PaintAnswer ToolboxDocumentViewContext::queryPaintDamage(const scene::PaintQuery &query) const
{
  if (this->store() && query.scope == ToolboxPaintScope() && query.placement == scene::PLACEMENT_ELIGIBLE)
  {
    ToolboxScenePlatformController &controller =
        static_cast<ToolboxScenePlatformController &>(this->store()->controller());
    if (controller.documentFramePlaced(*this->store(), this->rect_))
      return scene::PaintAnswer::nativeScheduled();
  }
  return scene::PaintAnswer::refused(scene::PAINT_REFUSED_PLACEMENT_UNSETTLED);
}
bool ToolboxScenePlatformController::documentFramePlaced(const ToolboxTextStore &store, const Rect &rect) const
{
  std::size_t index;
  return this->editControls_.find(store.attachedView(), index) && this->editControls_[index].usedThisFrame
         && EqualRect(&rect, &this->editControls_[index].placement.visible());
}
void ToolboxScenePlatformController::commitDocumentReplacement(ToolboxTextStore &old,
                                                               ToolboxTextStore &replacement,
                                                               ToolboxDocumentViewContext &view,
                                                               bool inheritFocus)
{
  ToolboxPortScope port(this->window_->window());
  old.pending();
  old.park(this->window_->window(), this->textParking_.window());
  replacement.transferFrom(old);
  if (inheritFocus)
    view.documentFocus(true);
  view.repaintNative();
  this->window_->requestInvalidate();
}
#endif
