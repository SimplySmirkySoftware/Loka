#include "WebImageViewContext.hpp"
#include "app/layout/FallbackControlMetrics.hpp"
#include <climits>
using namespace loka::app;
using namespace loka::app::scene;
using loka::core::resource::Image;
namespace
{
  /** Cost: layout and render once each; borrows the prop's State for one value read. */
  Image Current(const ImageViewProps &props)
  {
    return props.image_ ? props.image_->get() : Image::Empty();
  }
} // namespace
short WebImageViewContext::layout(IPlatformController *, LayoutState &state)
{
  const ImageViewProps &props = this->owner()->asImageViewNode()->props;
  const Image image = Current(props);
  const ImageViewSizePolicy policy =
      props.hasAttr_ && props.attr_.hasSizePolicyValue_ ? props.attr_.sizePolicyValue_ : IMAGE_VIEW_SIZE_AUTO;
  const bool source = image.width() > 0 && image.height() > 0;
  int width = props.width_ > 0                                ? props.width_
              : policy == IMAGE_VIEW_SIZE_INTRINSIC && source ? image.width()
                                                              : state.width;
  int64_t height = props.height_;
  if (policy == IMAGE_VIEW_SIZE_INTRINSIC && !source && props.width_ <= 0 && props.height_ <= 0)
    width = height = 0;
  else if (height <= 0)
  {
    if (policy == IMAGE_VIEW_SIZE_FILL_PARENT && state.height > 0)
      height = state.height;
    else if (source && width > 0)
      height = int64_t(width) * image.height() / image.width();
    else if (source)
      height = image.height();
    else
      height = state.height > 0 ? state.height : int(layout::FallbackControlMetrics::kImageFallbackHeight);
  }
  // Validate in content and projected coordinates before narrowing, even at the root.
  if (width < 0 || width > SHRT_MAX || height > SHRT_MAX || state.x + width > SHRT_MAX || state.y + height > SHRT_MAX)
    return this->refusePlacement(state.y);
  state.width = static_cast<short>(width);
  state.height = static_cast<short>(height);
  LayoutState projected;
  if (!this->controller_.project(state, projected) || projected.x + width > SHRT_MAX || projected.y + height > SHRT_MAX)
    return this->refusePlacement(state.y);
  web_set_rect(this->token(), projected.x, projected.y, width, state.height);
  web_set_projected(this->token(), width > 0 && height > 0);
  return static_cast<short>(state.y + height);
}
short WebImageViewContext::refusePlacement(short y)
{
  this->controller_.refuseMeasurement();
  // As in WebCardBandContext, a hidden element must also relinquish its scrollable rectangle.
  web_set_rect(this->token(), 0, 0, 0, 0);
  web_set_projected(this->token(), 0);
  return y;
}
void WebImageViewContext::apply(const Image &incoming, ImageFit fit)
{
  web_set_image(this->token(), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(incoming.nativeHandle())), fit);
  this->applied_ = incoming;
}
void WebImageViewContext::render(IPlatformController *)
{
  const ImageViewProps &props = this->owner()->asImageViewNode()->props;
  this->apply(Current(props), props.hasAttr_ && props.attr_.hasFitValue_ ? props.attr_.fitValue_ : IMAGE_FIT_STRETCH);
}
void WebImageViewContext::onFactChanged(NodeLifecycleFact old, NodeLifecycleFact next)
{
  if (next == NODE_FACT_RETIRED && this->applied_.isValid())
    this->apply(Image::Empty(), IMAGE_FIT_STRETCH);
  WebResourceContext::onFactChanged(old, next);
}
