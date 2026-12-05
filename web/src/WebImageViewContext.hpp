#ifndef LOKA_WEB_IMAGE_VIEW_CONTEXT_HPP
#define LOKA_WEB_IMAGE_VIEW_CONTEXT_HPP
#include "WebScenePlatformController.hpp"
#include "app/nodes/ImageView.hpp"

/** One retained Image keeps this element's applied source alive through parking and replacement. */
class WebImageViewContext : public WebResourceContext
{
public:
  /** Cost: handler once per materialization, initializes one empty Image. */
  WebImageViewContext(loka::app::scene::Node &node, WebScenePlatformController &controller)
      : WebResourceContext(node, controller)
  {
  }
  /** Cost: projected visit once; reads this node's current dimensions and writes one DOM rect. */
  virtual short layout(loka::app::scene::IPlatformController *, loka::app::scene::LayoutState &);
  /** Cost: render once per reached leaf; installs only this element's source and fit. */
  virtual void render(loka::app::scene::IPlatformController *);
  /** Cost: terminal fact clears one assignment before returning its Image to the context clock. */
  virtual void onFactChanged(loka::app::scene::NodeLifecycleFact old, loka::app::scene::NodeLifecycleFact next);

private:
  short refusePlacement(short y);
  /** Cost: one render or terminal transition; one element import before the previous hold drops. */
  void apply(const loka::core::resource::Image &incoming, loka::app::ImageFit fit);
  loka::core::resource::Image applied_;
};
#endif
