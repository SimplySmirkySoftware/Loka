#ifndef LOKA_TOOLBOX_DOCUMENT_VIEW_CONTEXT_HPP
#define LOKA_TOOLBOX_DOCUMENT_VIEW_CONTEXT_HPP
#include "app/text/TextDocumentViewContext.hpp"
#include "app/nodes/controls/TextDocumentEditor.hpp"
#include "app/scene/projection/PlatformNodeHandler.hpp"
#ifdef LOKA_TOOLBOX_UNICODE
#include "ToolboxEditorSeat.hpp"
#include "text/ToolboxDocumentEdit.hpp"
#include "text/ToolboxTextStore.hpp"
#endif
class ToolboxScenePlatformController;
/** Scene-owned place. Only the Unicode flavor participates in native editor input. */
class ToolboxDocumentViewContext : public loka::app::scene::TextDocumentViewContext
#ifdef LOKA_TOOLBOX_UNICODE
    ,
                                   public ToolboxEditorSeat
#endif
{
public:
  ToolboxDocumentViewContext(ToolboxScenePlatformController &,
                             loka::app::scene::SceneTextDocuments &,
                             loka::app::TextDocumentEditorNode &,
                             const loka::app::scene::LayoutState &);
  virtual ~ToolboxDocumentViewContext()
  {
    this->retireView();
  }
  virtual short layout(loka::app::scene::IPlatformController *, loka::app::scene::LayoutState &);
#ifdef LOKA_TOOLBOX_UNICODE
  const loka::app::TextViewPresentation &presentation() const;
  virtual bool hasNativeHandle() const
  {
    return this->attachedStore() != 0;
  }
  virtual Rect chromeRect() const
  {
    return this->rect_;
  }
  virtual void idleTick();
  virtual void retryProjection() {}
  virtual void invalidateNativePresentation() {}
  virtual void documentFocus(bool);
  virtual loka::app::EditorResult scrollKey(ToolboxScrollKey);
  virtual loka::app::EditorResult key(char);
  virtual loka::app::EditorResult paste(const char *, std::size_t)
  {
    return loka::app::EDITOR_UNAVAILABLE;
  }
  virtual void repaintNative();
  virtual loka::app::EditorResult click(const Point &, const EventRecord &);
  virtual bool offerKeyEvent(const EventRecord &);
  /** Native-only Edit operations use the same user-mutation privilege as the menu. */
  bool editNative(ToolboxDocumentNativeEdit);
  virtual bool editVerb(loka::app::EditVerb);
  virtual void render(loka::app::scene::IPlatformController *);
  virtual loka::app::scene::PaintAnswer queryPaintDamage(const loka::app::scene::PaintQuery &) const;

private:
  friend class ToolboxScenePlatformController;
  ToolboxTextStore *store() const
  {
    return static_cast<ToolboxTextStore *>(this->attachedStore());
  }
  void observe();
  Rect rect_;
  WindowPtr const window_;
#endif
};
/** The built-in handler supplies the concrete context borrowed by document attachment. */
inline bool IsToolboxDocumentViewType(const void *key)
{
  return key == loka::app::scene::NodeTypeToken<loka::app::TextDocumentEditorNode>();
}
bool RegisterToolboxDocumentViewNodeHandler(loka::app::scene::PlatformNodeHandlerRegistry &);
#endif
