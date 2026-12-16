#include "MacScrollViewContext.hpp"
#include "MacGroundMoveSubscription.hpp"
#include "../MacInputDoor.hpp"
#include "../MacObjCCompat.hpp"
#include "../platform/MacNativeGeometry.hpp"
#include "../MacScenePlatformController.hpp"

#include <cassert>
#include <AppKit/AppKit.h>

@interface LokaScrollDocumentView : NSView
@end

@implementation LokaScrollDocumentView
- (BOOL)isFlipped
{
  return YES;
}
@end

/** Committed vertical scroller clearance in native points. A POD keeps
    Objective-C 1 allocation's zero initialization sufficient. */
struct MacScrollerClearance
{
  CGFloat top;
  CGFloat bottom;

  bool operator==(const MacScrollerClearance &other) const
  {
    return this->top == other.top && this->bottom == other.bottom;
  }
};

@interface LokaScrollView : NSScrollView
{
  MacScrollViewContext *context_;
  MacScrollerClearance scrollerClearance_;
}
- (void)setContext:(MacScrollViewContext *)value;
- (void)setScrollerClearance:(MacScrollerClearance)value;
- (void)clipViewBoundsChanged:(NSNotification *)notification;
@end

@implementation LokaScrollView
- (void)setScrollerClearance:(MacScrollerClearance)value
{
  if (!(scrollerClearance_ == value))
  {
    scrollerClearance_ = value;
    [self tile];
  }
}

- (void)tile
{
  [super tile];
  if (scrollerClearance_.top == 0 && scrollerClearance_.bottom == 0)
    return;

  NSScroller *scroller = [self verticalScroller];
  if (scroller)
    loka::macos::InsetMacScrollerFrame(scroller, [self isFlipped], scrollerClearance_.top, scrollerClearance_.bottom);
}

- (void)setContext:(MacScrollViewContext *)value
{
  context_ = value;
}

- (void)clipViewBoundsChanged:(NSNotification *)notification
{
  (void)notification;
  if (context_)
  {
    MacInputDoor::scrollBoundsChange(*context_);
  }
}

- (void)preferredScrollerStyleChanged:(NSNotification *)notification
{
  (void)notification;
  if (context_)
  {
    MacInputDoor::scrollerStyleChange(*context_);
  }
}
@end

MacScrollViewContext::MacScrollViewContext(MacScenePlatformController *controller,
                                           void *parentView,
                                           int x,
                                           int y,
                                           int width,
                                           int height,
                                           loka::app::ScrollViewNode *node)
    : MacRetirableContext(controller),
      groundMove_(0),
      node_(node),
      scrollView_(0)
{
  NSView *parent = (NSView *)parentView;
  const loka::macos::MacRect frame =
      this->controller()->projection().projectFrame(loka::core::Frame(x, y, width, height));
  LokaScrollView *scrollView = [[LokaScrollView alloc] initWithFrame:frame.r];
  if (!scrollView)
  {
    return;
  }
  [scrollView setDrawsBackground:NO];
  [scrollView setBorderType:NSNoBorder];
  [scrollView setHasHorizontalScroller:NO];
  [scrollView setHasVerticalScroller:YES];
  [scrollView setAutohidesScrollers:NO];

  const NSSize contentSize = [scrollView contentSize];
  LokaScrollDocumentView *documentView =
      [[LokaScrollDocumentView alloc] initWithFrame:NSMakeRect(0, 0, contentSize.width, 0)];
  if (!documentView)
  {
    [scrollView release];
    return;
  }
  [scrollView setDocumentView:documentView];
  [documentView release];

  [scrollView setContext:this];
  NSClipView *clipView = [scrollView contentView];
  [clipView setPostsBoundsChangedNotifications:YES];
  [[NSNotificationCenter defaultCenter] addObserver:scrollView
                                           selector:@selector(clipViewBoundsChanged:)
                                               name:NSViewBoundsDidChangeNotification
                                             object:clipView];
  // 10.7+ retiles every scroll view when the user switches between overlay
  // and legacy scrollers; the height offered to the children follows that
  // through a relayout. The name is spelled out so pre-10.7 SDKs compile; the
  // notification simply never arrives there.
  [[NSNotificationCenter defaultCenter] addObserver:scrollView
                                           selector:@selector(preferredScrollerStyleChanged:)
                                               name:@"NSPreferredScrollerStyleDidChangeNotification"
                                             object:nil];
  if (parent)
  {
    [parent addSubview:scrollView];
  }
  this->scrollView_ = scrollView;
}

MacScrollViewContext::~MacScrollViewContext()
{
  assert(!this->scrollView_ && "terminal fact delivery must queue the native ScrollView before context reclaim");
  // The terminal fact already detached; reclaim without it must still leave
  // the ZStack's subscription pointing at nothing.
  if (this->groundMove_)
    this->groundMove_->detach();
}

void MacScrollViewContext::readLifecycleFactOnAttach()
{
  if (this->node_ && this->node_->lifecycleFact() == loka::app::scene::NODE_FACT_ATTACHED)
  {
    this->applyAttachedPresentation();
  }
}

void MacScrollViewContext::onFactChanged(loka::app::scene::NodeLifecycleFact previous,
                                         loka::app::scene::NodeLifecycleFact next)
{
  (void)previous;
  if (next == loka::app::scene::NODE_FACT_ATTACHED)
  {
    this->applyAttachedPresentation();
  }
  else
  {
    this->applyDetachedPresentation();
    if (next == loka::app::scene::NODE_FACT_RETIRED)
    {
      if (this->groundMove_)
        this->groundMove_->detach();
      LokaScrollView *scrollView = (LokaScrollView *)this->scrollView_;
      NSClipView *clipView = [scrollView contentView];
      [[NSNotificationCenter defaultCenter] removeObserver:scrollView
                                                      name:NSViewBoundsDidChangeNotification
                                                    object:clipView];
      [[NSNotificationCenter defaultCenter] removeObserver:scrollView
                                                      name:@"NSPreferredScrollerStyleDidChangeNotification"
                                                    object:nil];
      [scrollView setContext:0];
      [scrollView removeFromSuperview];
      this->retireNativeObject(this->scrollView_);
      this->node_ = 0;
    }
  }
}

bool MacScrollViewContext::isValid() const
{
  return this->scrollView_ != 0;
}

void *MacScrollViewContext::documentView() const
{
  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  return scrollView ? (void *)[scrollView documentView] : 0;
}

int MacScrollViewContext::visibleWidth() const
{
  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  if (!scrollView)
  {
    return 0;
  }
  const NSSize size = [scrollView contentSize];
  return size.width > 0 ? this->controller()->projection().clientCapacityToLu(size.width) : 0;
}

void MacScrollViewContext::applyAttachedPresentation()
{
  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  if (scrollView)
  {
    [scrollView setHidden:NO];
  }
}

void MacScrollViewContext::applyDetachedPresentation()
{
  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  if (scrollView)
  {
    [scrollView setHidden:YES];
  }
}

MacScrollViewContext::BoundsNotificationMute::BoundsNotificationMute(MacScrollViewContext &context)
    : clipView_([(NSScrollView *)context.scrollView_ contentView]),
      postsBounds_([(NSClipView *)this->clipView_ postsBoundsChangedNotifications] != NO)
{
  [(NSClipView *)this->clipView_ setPostsBoundsChangedNotifications:NO];
}

MacScrollViewContext::BoundsNotificationMute::~BoundsNotificationMute()
{
  [(NSClipView *)this->clipView_ setPostsBoundsChangedNotifications:this->postsBounds_ ? YES : NO];
}

void MacScrollViewContext::relayout(int x, int y, int width, int height)
{
  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  if (!scrollView)
  {
    return;
  }
  loka::macos::SetMacFrame(scrollView,
                           this->controller()->projection().projectFrame(loka::core::Frame(x, y, width, height)));
  // The document frame is not touched here: it is part of the metrics that
  // commit only after the traversal succeeds, so a refused pass leaves the
  // previous document and scroller metrics intact; restoring notifications
  // after layout still lets AppKit report its native origin.
}

namespace
{
  CGFloat nativeMaximum(NSView *documentView, NSClipView *clipView, bool horizontal)
  {
    const NSSize document = [documentView frame].size;
    const NSSize clip = [clipView bounds].size;
    const CGFloat extent = horizontal ? document.width - clip.width : document.height - clip.height;
    return extent > 0 ? extent : 0;
  }
} // namespace

int MacScrollViewContext::commitScrollMetrics(int contentWidth,
                                              int contentHeight,
                                              int viewportHeight,
                                              int clampedX,
                                              int requestedY,
                                              bool horizontalBar,
                                              const loka::app::ScrollViewContentInsets &contentInsets)
{
  if (contentHeight < 0)
  {
    contentHeight = 0;
  }
  if (viewportHeight < 0)
  {
    viewportHeight = 0;
  }
  int maximum = contentHeight - viewportHeight;
  if (maximum < 0)
  {
    maximum = 0;
  }
  const int clamped = this->clampOffset(requestedY, maximum);

  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  NSView *documentView = scrollView ? [scrollView documentView] : nil;
  if (!scrollView || !documentView)
  {
    return clamped;
  }
  const NSPoint previousOrigin = [[scrollView contentView] bounds].origin;
  [scrollView setHasHorizontalScroller:horizontalBar];
  const loka::macos::MacProjection &projection = this->controller()->projection();
  const MacScrollerClearance clearance = {projection.projectLength(0, contentInsets.top()).pt,
                                          projection.projectLength(0, contentInsets.bottom()).pt};
  [(LokaScrollView *)scrollView setScrollerClearance:clearance];
  const CGFloat width = projection.projectLength(0, contentWidth).pt;
  const CGFloat clipWidth = [scrollView contentSize].width;
  loka::macos::SetMacDocumentSize(
      scrollView, width > clipWidth ? width : clipWidth, projection.projectLength(0, contentHeight));
  NSClipView *clipView = [scrollView contentView];
  const CGFloat nativeY = [clipView bounds].origin.y;
  // Within the live range the input clamp is inert. Preserve the exact point
  // when input already reports the requested fact at this projection.
  const bool keepNativeY = nativeY >= 0 && nativeY <= nativeMaximum(documentView, clipView, false)
                           && projection.scrollPositionToLu(nativeY) == requestedY;
  const CGFloat y = keepNativeY ? nativeY : projection.scrollOffsetToNative(clamped).pt;
  loka::macos::ScrollMacDocument(documentView, NSMakePoint(projection.scrollOffsetToNative(clampedX).pt, y));
  if (this->groundMove_ && !NSEqualPoints(previousOrigin, [[scrollView contentView] bounds].origin))
    this->groundMove_->receive(scrollView);
  return keepNativeY ? requestedY : clamped;
}

bool MacScrollViewContext::applyScrollRequest(const loka::app::ScrollDestination &destination)
{
  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  NSView *documentView = [scrollView documentView];
  NSClipView *clipView = [scrollView contentView];
  if (!documentView || !clipView)
    return false;
  BoundsNotificationMute mute(*this);
  const loka::macos::MacProjection &projection = this->controller()->projection();
  const CGFloat x = projection.scrollOffsetToNative(destination.x()).pt;
  const CGFloat y = destination.isEnd() ? nativeMaximum(documentView, clipView, false)
                                        : projection.scrollOffsetToNative(destination.extentOrigin().y).pt;
  loka::macos::ScrollMacDocument(documentView, NSMakePoint(x, y));
  this->publishClipViewBoundsOrigin();
  return true;
}

void MacScrollViewContext::publishClipViewBoundsOrigin()
{
#ifdef LOKA_LIFECYCLE_AUDIT
  assert(this->controller()->borrowPhase().open());
#endif
  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  if (!scrollView)
  {
    return;
  }
  const NSRect bounds = [[scrollView contentView] bounds];
  const loka::macos::MacProjection &projection = this->controller()->projection();
  const int x = this->clampOffset(projection.scrollPositionToLu(bounds.origin.x), this->maximumOffset(true));
  const int y = this->clampOffset(projection.scrollPositionToLu(bounds.origin.y), this->maximumOffset(false));
  // Repeated native bounds notifications, including any delayed layout echo,
  // are same-value no-ops inside publishOrigin, the echo-loop breaker.
  if (this->node_)
    this->node_->publishOrigin(x, y);
  if (this->groundMove_)
    this->groundMove_->receive(scrollView);
}

int MacScrollViewContext::horizontalRange(int contentWidthLu) const
{
  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  if (!scrollView || contentWidthLu <= 0)
  {
    return 0;
  }
  const loka::macos::MacProjection &projection = this->controller()->projection();
  const CGFloat extent = projection.projectLength(0, contentWidthLu).pt - [scrollView contentSize].width;
  return extent > 0 ? projection.scrollPositionToLu(extent) : 0;
}

int MacScrollViewContext::clampOffset(int value, int maximum) const
{
  if (value < 0)
  {
    return 0;
  }
  if (value > maximum)
  {
    return maximum;
  }
  return value;
}

int MacScrollViewContext::maximumOffset(bool horizontal) const
{
  NSScrollView *scrollView = (NSScrollView *)this->scrollView_;
  NSView *documentView = scrollView ? [scrollView documentView] : nil;
  if (!scrollView || !documentView)
  {
    return 0;
  }
  // Convert the native difference once. Rounding the two sizes separately can lose a logical unit.
  return this->controller()->projection().scrollPositionToLu(
      nativeMaximum(documentView, [scrollView contentView], horizontal));
}

void MacScrollViewContext::handleScrollerStyleChange()
{
#ifdef LOKA_LIFECYCLE_AUDIT
  assert(this->controller()->borrowPhase().open());
#endif
  this->controller()->requestRelayout();
}
