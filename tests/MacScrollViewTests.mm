#include "support/RefusedScrollViewSeat.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/ScrollViewSettlement.hpp"
#include "support/Headless.hpp"
#include "support/WindowAdmissionTestApp.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "MacInputDoor.hpp"
#include "app/nodes/nestable/Box.hpp"
#include <vector>
#include "MacScrollViewTests.hpp"
#include "app/layout/FallbackControlMetrics.hpp"

#include "MacSceneLayout.hpp"
#include "MacObjCCompat.hpp"
#include "support/TestVerify.hpp"

#include <AppKit/AppKit.h>
#include <cassert>
#include <cstdio>

#include "MacScenePlatformController.hpp"
#include "testing/MacScenePlatformTestAccess.hpp"
#include "app/nodes/controls/Button.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/RectSurface.hpp"
#include "context/MacScrollViewContext.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/nestable/ScrollView.hpp"
#include "app/scene/state/NodeState.hpp"
#include "core/State.hpp"
#include "core/StateTracker.hpp"

// Match the NSInteger ABI used by MacObjCCompat for pre-10.7 style selectors.
#if !defined(MAC_OS_X_VERSION_MAX_ALLOWED) || (MAC_OS_X_VERSION_MAX_ALLOWED < 1070)
@interface NSScrollView (LokaViewportStyleTestCompat)
- (NSInteger)scrollerStyle;
@end
#endif

namespace
{
  class ViewportFact
  {
  public:
    explicit ViewportFact(int initial)
        : storage_(loka::core::Frame(0, initial, 0, 0)),
          tracker_(),
          state_(&this->storage_, &this->tracker_),
          changeCount_(0)
    {
      this->tracker_.addState(&this->storage_);
      this->storage_.bind(&ViewportFact::ChangedThunk, this, false);
    }

    ~ViewportFact()
    {
      this->storage_.unbind(&ViewportFact::ChangedThunk, this);
    }

    loka::app::scene::NodeState<loka::core::Frame> &state()
    {
      return this->state_;
    }

    int changeCount() const
    {
      return this->changeCount_;
    }

    void resetChangeCount()
    {
      this->changeCount_ = 0;
    }

  private:
    static void ChangedThunk(void *userData)
    {
      ViewportFact *self = static_cast<ViewportFact *>(userData);
      if (self)
      {
        ++self->changeCount_;
      }
    }

    loka::core::MutableState<loka::core::Frame> storage_;
    loka::core::PushStateTracker tracker_;
    loka::app::scene::NodeState<loka::core::Frame> state_;
    int changeCount_;

    ViewportFact(const ViewportFact &);
    ViewportFact &operator=(const ViewportFact &);
  };

  void CountClickThunk(void *userData)
  {
    ++*static_cast<int *>(userData);
  }

  loka::app::StackNode *
  addButtonColumn(loka::app::ScrollViewNode &scrollView, int buttonCount, loka::core::EmitterState *firstOnClick = 0)
  {
    loka::app::StackNode *column =
        new loka::app::StackNode((loka::app::StackProps(loka::app::STACK_AXIS_COLUMN)));
    for (int i = 0; i < buttonCount; ++i)
    {
      loka::app::ButtonProps props;
      if (i == 0 && firstOnClick)
      {
        props.onClick(firstOnClick);
      }
      column->addChild(new loka::app::ButtonNode(props));
    }
    scrollView.addChild(column);
    return column;
  }

  void establishLayout(MacScenePlatformController &controller, loka::app::scene::Node *root, int width, int height)
  {
    controller.onChange(root, loka::app::scene::NODE_DIRTY_NONE, false);
    controller.relayout(width, height);
  }

  NSScrollView *scrollViewUnderRoot(NSView *root)
  {
    NSArray *children = [root subviews];
    for (NSUInteger i = 0; i < [children count]; ++i)
    {
      NSView *child = [children objectAtIndex:i];
      if ([child isKindOfClass:[NSScrollView class]])
      {
        return (NSScrollView *)child;
      }
    }
    return nil;
  }

  NSArray *buttonsInDocument(NSScrollView *scrollView)
  {
    return scrollView ? [[scrollView documentView] subviews] : nil;
  }

  bool frameEquals(NSView *view, CGFloat x, CGFloat y, CGFloat width, CGFloat height)
  {
    const NSRect frame = [view frame];
    return frame.origin.x == x && frame.origin.y == y && frame.size.width == width && frame.size.height == height;
  }

  int clipOffset(NSScrollView *scrollView)
  {
    return static_cast<int>([[scrollView contentView] bounds].origin.y);
  }

  // Mirrors the layout's two sources deliberately: actual view width, but
  // preference-derived horizontal chrome height (see ScrollViewDesign debt).
  loka::core::Frame visibleViewport(MacScenePlatformController &controller,
                                    loka::app::ScrollViewNode &scroll,
                                    int x,
                                    int y,
                                    int width,
                                    int height,
                                    bool horizontalBar)
  {
    MacScrollViewContext *context = static_cast<MacScrollViewContext *>(scroll.getContext());
    LOKA_VERIFY(context != 0);
    const loka::core::Frame seat(MacSceneLayout::kRootInset,
                                 MacSceneLayout::kRootInset,
                                 width - 2 * MacSceneLayout::kRootInset,
                                 height - 2 * MacSceneLayout::kRootInset);
    return loka::core::Frame(x,
                             y,
                             context->visibleWidth(),
                             horizontalBar ? controller.projection().clientHeightBelowHorizontalScroller(seat)
                                           : seat.height);
  }

  void checkViewportSize(int contentWidth, int contentHeight, bool verticalOverflow, bool horizontalOverflow)
  {
    using namespace loka::app;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
    LOKA_VERIFY(root != nil);
    {
      MacScenePlatformController controller(root, RailMetrics());
      ViewportFact fact(ScrollViewProps::topOrigin().y);
      ScrollViewNode scroll(ScrollViewProps(fact.state()).contentInsets(ScrollViewContentInsets::of(12, 3)));
      scroll.addChild(new ImageViewNode(ImageViewProps().size(contentWidth, contentHeight)));
      establishLayout(controller, &scroll, 300, 140);
      NSScrollView *native = scrollViewUnderRoot(root);
      LOKA_VERIFY(native != nil);
      if ([native respondsToSelector:@selector(scrollerStyle)] &&
          [NSScroller respondsToSelector:@selector(preferredScrollerStyle)])
      {
        std::printf("[style] content=%dx%d actual=%ld preferred=%ld (0=legacy, 1=overlay)\n",
                    contentWidth,
                    contentHeight,
                    static_cast<long>([native scrollerStyle]),
                    static_cast<long>([NSScroller preferredScrollerStyle]));
      }
      else
        std::printf("[style] legacy-only runtime\n");
      LOKA_VERIFY([native hasVerticalScroller]);
      LOKA_VERIFY(([native hasHorizontalScroller] == YES) == horizontalOverflow);
      LOKA_VERIFY(([[native documentView] frame].size.height > [[native contentView] bounds].size.height)
                  == verticalOverflow);
      const loka::core::Frame expected = visibleViewport(controller, scroll, 0, -12, 300, 140, horizontalOverflow);
      const loka::core::Frame first = fact.state().get();
      const int firstWrites = fact.changeCount();
      LOKA_VERIFY(first == expected);
      LOKA_VERIFY(firstWrites == 1);
      fact.resetChangeCount();
      controller.relayout(300, 140);
      const loka::core::Frame second = fact.state().get();
      const int secondWrites = fact.changeCount();
      LOKA_VERIFY(second == expected);
      LOKA_VERIFY(secondWrites == 0);
      controller.onChange(0, scene::NODE_DIRTY_NONE, false);
    }
    LOKA_VERIFY([[root subviews] count] == 0);
    [root release];
    [pool drain];
  }
} // namespace

void testMacScrollViewViewportSizeNoOverflow()
{
  checkViewportSize(100, 17, false, false);
}

void testMacScrollViewViewportSizeVerticalOverflow()
{
  checkViewportSize(100, 400, true, false);
}

void testMacScrollViewViewportSizeBothOverflows()
{
  checkViewportSize(400, 400, true, true);
}

void testMacScrollViewParentsChildrenToFlippedDocumentView()
{
  std::printf("\n==== [testMacScrollViewParentsChildrenToFlippedDocumentView] start ====\n");
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, loka::app::RailMetrics());
    // Nodes are declared after the controller so they leave scope first:
    // ~Node remains the terminal retire door while the native queue owner is
    // alive. Releasing rootNode_ below also prevents clearNodeContexts from
    // replacing a live context without terminal fact delivery.
    ViewportFact offset(10);
    loka::app::ScrollViewNode scrollView((loka::app::ScrollViewProps(offset.state())));
    addButtonColumn(scrollView, 6);
    establishLayout(controller, &scrollView, 300, 140);

    NSScrollView *nativeScrollView = scrollViewUnderRoot(root);
    LOKA_VERIFY(nativeScrollView != nil);
    assert([nativeScrollView superview] == root);
    assert([nativeScrollView hasVerticalScroller]);
    assert(![nativeScrollView autohidesScrollers]);
    LOKA_VERIFY(frameEquals(nativeScrollView,
                            MacSceneLayout::kRootInset,
                            MacSceneLayout::kRootInset,
                            300 - 2 * MacSceneLayout::kRootInset,
                            140 - 2 * MacSceneLayout::kRootInset));

    NSView *documentView = [nativeScrollView documentView];
    LOKA_VERIFY(documentView != nil);
    assert([documentView isFlipped]);
    NSArray *buttons = buttonsInDocument(nativeScrollView);
    assert([buttons count] == 6);
    for (NSUInteger i = 0; i < [buttons count]; ++i)
    {
      assert([[buttons objectAtIndex:i] superview] == documentView);
    }
    const int buttonHeight = controller.rowLayoutMetrics().buttonHeight;
    const int advance = buttonHeight + MacSceneLayout::kGap;
    LOKA_VERIFY(frameEquals([buttons objectAtIndex:0], 0, 0, [nativeScrollView contentSize].width, buttonHeight));
    assert([(NSView *)[buttons objectAtIndex:1] frame].origin.y == advance);
    assert([documentView frame].size.height == 6 * advance - MacSceneLayout::kGap);
    assert(clipOffset(nativeScrollView) == 10);

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewParentsChildrenToFlippedDocumentView] PASSED ====\n");
}

void testMacScrollViewOffsetIsRelayoutInput()
{
  std::printf("\n==== [testMacScrollViewOffsetIsRelayoutInput] start ====\n");
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, loka::app::RailMetrics());
    ViewportFact offset(0);
    loka::app::ScrollViewNode scrollView((loka::app::ScrollViewProps(offset.state())));
    addButtonColumn(scrollView, 6);
    establishLayout(controller, &scrollView, 300, 140);
    NSScrollView *nativeScrollView = scrollViewUnderRoot(root);
    LOKA_VERIFY(nativeScrollView != nil);
    NSView *documentView = [nativeScrollView documentView];
    NSArray *buttons = buttonsInDocument(nativeScrollView);
    assert([buttons count] == 6);
    const NSRect buttonAtZero = [[buttons objectAtIndex:0] frame];

    offset.state().set(loka::core::Frame(0, 7, 0, 0));
    controller.relayout(300, 140);
    assert(clipOffset(nativeScrollView) == 7);
    LOKA_VERIFY(NSEqualRects([[buttons objectAtIndex:0] frame], buttonAtZero)
                && "AppKit scrolls the document; child content coordinates stay fixed");
    const NSRect settledScrollFrame = [nativeScrollView frame];
    const NSRect settledDocumentFrame = [documentView frame];
    const NSRect settledButtonFrame = [[buttons objectAtIndex:0] frame];

    controller.relayout(300, 140);
    assert(clipOffset(nativeScrollView) == 7);
    LOKA_VERIFY(NSEqualRects([nativeScrollView frame], settledScrollFrame));
    LOKA_VERIFY(NSEqualRects([documentView frame], settledDocumentFrame));
    LOKA_VERIFY(NSEqualRects([[buttons objectAtIndex:0] frame], settledButtonFrame));

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewOffsetIsRelayoutInput] PASSED ====\n");
}

void testMacScrollViewBoundsObservationPublishesOffsetFact()
{
  std::printf("\n==== [testMacScrollViewBoundsObservationPublishesOffsetFact] start ====\n");
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, loka::app::RailMetrics());
    ViewportFact offset(0);
    loka::app::ScrollViewNode scrollView((loka::app::ScrollViewProps(offset.state())));
    addButtonColumn(scrollView, 6);
    establishLayout(controller, &scrollView, 300, 140);
    NSScrollView *nativeScrollView = scrollViewUnderRoot(root);
    LOKA_VERIFY(nativeScrollView != nil);
    NSClipView *clipView = [nativeScrollView contentView];

    const loka::core::Frame visible = visibleViewport(controller, scrollView, 0, 0, 300, 140, false);
    offset.resetChangeCount();
    [clipView setBoundsOrigin:NSMakePoint(0, 12)];
    [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification object:clipView];
    const loka::core::Frame moved = offset.state().get();
    LOKA_VERIFY(moved == loka::core::Frame(0, 12, visible.width, visible.height));
    assert(offset.changeCount() == 1 && "an explicit duplicate notification must remain a same-value no-op");

    offset.state().set(loka::core::Frame(0, 13, visible.width, visible.height));
    offset.resetChangeCount();
    controller.relayout(300, 140);
    assert(clipOffset(nativeScrollView) == 13);
    const loka::core::Frame echoed = offset.state().get();
    LOKA_VERIFY(echoed == loka::core::Frame(0, 13, visible.width, visible.height));
    assert(offset.changeCount() == 0 && "the layout-driven scrollPoint echo must not republish the same fact");

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewBoundsObservationPublishesOffsetFact] PASSED ====\n");
}

void testMacScrollViewResizeReclampsOffsetOnce()
{
  std::printf("\n==== [testMacScrollViewResizeReclampsOffsetOnce] start ====\n");
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, loka::app::RailMetrics());
    const int buttonHeight = controller.rowLayoutMetrics().buttonHeight;
    const int contentHeight = 6 * buttonHeight + 5 * MacSceneLayout::kGap;
    const int initialMax = contentHeight - (140 - 2 * MacSceneLayout::kRootInset);
    const int resizedMax = contentHeight - (240 - 2 * MacSceneLayout::kRootInset);
    ViewportFact offset(100);
    loka::app::ScrollViewNode scrollView((loka::app::ScrollViewProps(offset.state())));
    addButtonColumn(scrollView, 6);
    establishLayout(controller, &scrollView, 300, 140);
    NSScrollView *nativeScrollView = scrollViewUnderRoot(root);
    LOKA_VERIFY(nativeScrollView != nil);
    const loka::core::Frame initial = offset.state().get();
    LOKA_VERIFY(initial
                == visibleViewport(controller,
                                   scrollView,
                                   0,
                                   initialMax <= 0    ? 0
                                   : initialMax < 100 ? initialMax
                                                      : 100,
                                   300,
                                   140,
                                   false));

    offset.resetChangeCount();
    controller.relayout(300, 240);
    const loka::core::Frame resized = offset.state().get();
    LOKA_VERIFY(resized
                == visibleViewport(controller, scrollView, 0, resizedMax > 0 ? resizedMax : 0, 300, 240, false));
    assert(offset.changeCount() == 1 && "a range-changing resize must publish one clamped fact");
    assert(clipOffset(nativeScrollView) == (resizedMax > 0 ? resizedMax : 0));
    controller.relayout(300, 240);
    assert(offset.changeCount() == 1);

    offset.state().set(loka::core::Frame(0, 20, resized.width, resized.height));
    offset.resetChangeCount();
    controller.relayout(300, 100);
    const loka::core::Frame smaller = offset.state().get();
    LOKA_VERIFY(smaller == visibleViewport(controller, scrollView, 0, 20, 300, 100, false));
    assert(offset.changeCount() == 1 && "a still-valid offset survives resize with one new-size fact write");

    offset.state().set(loka::core::Frame(0, 40000, 0, 0));
    offset.resetChangeCount();
    controller.relayout(300, 100);
    const loka::core::Frame recovered = offset.state().get();
    LOKA_VERIFY(
        recovered
        == visibleViewport(
            controller, scrollView, 0, contentHeight - (100 - 2 * MacSceneLayout::kRootInset), 300, 100, false));
    assert(offset.changeCount() == 1);
    controller.relayout(300, 100);
    assert(offset.changeCount() == 1);

    const CGFloat widthWhileOverflowing = [nativeScrollView contentSize].width;
    controller.relayout(300, 400);
    assert([nativeScrollView contentSize].width == widthWhileOverflowing
           && "the non-autohiding vertical scroller must keep content width stable");

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewResizeReclampsOffsetOnce] PASSED ====\n");
}

void testMacNestedScrollViewRefusesWithoutDisturbingOuterScope()
{
  std::printf("\n==== [testMacNestedScrollViewRefusesWithoutDisturbingOuterScope] start ====\n");
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, loka::app::RailMetrics());
    ViewportFact outerOffset(5);
    ViewportFact innerOffset(3);
    loka::app::ScrollViewNode outer((loka::app::ScrollViewProps(outerOffset.state())));
    loka::app::ScrollViewNode *inner = new loka::app::ScrollViewNode((loka::app::ScrollViewProps(innerOffset.state())));
    loka::app::StackNode *innerColumn = addButtonColumn(*inner, 1);
    loka::app::ButtonNode *innerButton = innerColumn->childrenHead()->asButtonNode();
    outer.addChild(inner);
    addButtonColumn(outer, 6);
    establishLayout(controller, &outer, 300, 140);

    NSScrollView *nativeScrollView = scrollViewUnderRoot(root);
    LOKA_VERIFY(nativeScrollView != nil);
    assert([[root subviews] count] == 1 && "a nested ScrollView must refuse before materializing NSScrollView");
    LOKA_VERIFY(inner->getContext() == 0);
    LOKA_VERIFY(innerButton && innerButton->getContext() == 0);
    LOKA_VERIFY([buttonsInDocument(nativeScrollView) count] == 6);

    NSClipView *clipView = [nativeScrollView contentView];
    [clipView setBoundsOrigin:NSMakePoint(0, 6)];
    [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification object:clipView];
    assert(outerOffset.state().get().y == 6);
    assert(innerOffset.state().get().y == 3);
    controller.relayout(300, 140);
    assert(clipOffset(nativeScrollView) == 6 && "the outer scope must remain live after the inner refusal");

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacNestedScrollViewRefusesWithoutDisturbingOuterScope] PASSED ====\n");
}

void testMacScrollViewButtonClickReachesLokaHandler()
{
  std::printf("\n==== [testMacScrollViewButtonClickReachesLokaHandler] start ====\n");
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, loka::app::RailMetrics());
    loka::core::EmitterState firstClick;
    ViewportFact offset(0);
    loka::app::ScrollViewNode scrollView((loka::app::ScrollViewProps(offset.state())));
    addButtonColumn(scrollView, 2, &firstClick);
    establishLayout(controller, &scrollView, 300, 140);
    NSScrollView *nativeScrollView = scrollViewUnderRoot(root);
    LOKA_VERIFY(nativeScrollView != nil);
    NSArray *buttons = buttonsInDocument(nativeScrollView);
    assert([buttons count] == 2);

    int clicks = 0;
    firstClick.bind(&CountClickThunk, &clicks, false);
    NSButton *button = (NSButton *)[buttons objectAtIndex:0];
    [button performClick:nil];
    LOKA_VERIFY(clicks == 1 && "a click inside the document view must reach the Loka handler");

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewButtonClickReachesLokaHandler] PASSED ====\n");
}

#include "app/nodes/Text.hpp"
#include "app/nodes/nestable/Box.hpp"
#include "app/nodes/nestable/Fragment.hpp"
#include "app/ConfirmDialog.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include <climits>
// Keep Show after RequestSettlement and all other includes (#1359).
#include "app/nodes/nestable/Show.hpp"

void testMacScrollViewContainerGapsAndNoSeats()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::dsl;
  using namespace loka::dsl::testing;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 160)];
  {
    MacScenePlatformController controller(root, RailMetrics());
    ViewportFact offset(0);
    loka::core::MutableState<bool> hidden(false);
    // No MacWindow owns this plain NSView: the dialog has no transport.
    loka::core::MutableState<ConfirmResult> resultStorage;
    NodeState<ConfirmResult> result(&resultStorage, 0);
    NodeDefinitionBase *definition = (ScrollView(offset.state()).testId("gapScroll")
                                      << Text("First") << Fragment() << (Show(hidden) << Text("Hidden"))
                                      << ConfirmDialog().result(result) << Text("Second") << Text("Third"))
                                         .clone();
    LOKA_VERIFY(definition != 0);
    Scene scene(definition);
    LOKA_VERIFY(scene.mount(&controller));
    SceneTestAccess::updateAttached(scene, true);
    const int visible = 30;
    // A Scene-driven pass uses the real host size after size publication dirties layout.
    [root setFrameSize:NSMakeSize(300, visible + 2 * MacSceneLayout::kRootInset)];
    controller.relayout(300, visible + 2 * MacSceneLayout::kRootInset);
    NSScrollView *viewport = scrollViewUnderRoot(root);
    LOKA_VERIFY(viewport != nil);
    NSArray *children = [[viewport documentView] subviews];
    LOKA_VERIFY([children count] == 3);
    int bottom = 0;
    int totalHeight = 0;
    for (NSUInteger i = 0; i < 3; ++i)
    {
      const NSRect frame = [[children objectAtIndex:i] frame];
      LOKA_VERIFY(NSMinY(frame) == bottom + (i > 0 ? MacSceneLayout::kGap : 0));
      totalHeight += static_cast<int>(frame.size.height);
      bottom = static_cast<int>(NSMaxY(frame));
    }
    LOKA_VERIFY([viewport contentSize].height == visible);
    const int maximum = totalHeight + 2 * MacSceneLayout::kGap - visible;
    LOKA_VERIFY(maximum > 0);
    LOKA_VERIFY([[viewport documentView] frame].size.height == maximum + visible);
    SceneTestAccess::unmount(scene);
    controller.drainNativeRetirements();
  }
  [root release];
  [pool drain];
}

namespace
{
  // kind() supplies the seat verdict; asBoundary() counts actual dispatch.
  class GapDispatchText : public loka::app::TextNode
  {
  public:
    explicit GapDispatchText(int &visits)
        : TextNode(loka::app::TextProps("Following")),
          visits_(visits)
    {
    }
    virtual loka::app::scene::BoundaryNode *asBoundary()
    {
      ++this->visits_;
      return 0;
    }

  private:
    int &visits_;
  };
} // namespace

void testMacScrollViewGappedOriginRefuses()
{
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  for (int generic = 0; generic < 2; ++generic)
  {
    NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 100)];
    {
      MacScenePlatformController controller(root, RailMetrics());
      ViewportFact offset(0);
      int visits = 0;
      ScrollViewNode scroll((ScrollViewProps(offset.state())));
      loka::app::scene::NestableNode *content = &scroll;
      if (generic)
      {
        FragmentNode *fragment = new FragmentNode((FragmentProps()));
        scroll.addChild(fragment);
        content = fragment;
      }
      BoxNode *leading = new BoxNode(BoxProps().setSize(100, 100));
      TextNode *following = new GapDispatchText(visits);
      content->addChild(leading);
      content->addChild(following);
      establishLayout(controller, &scroll, 300, 100);
      NSScrollView *viewport = scrollViewUnderRoot(root);
      LOKA_VERIFY(viewport != nil);
      const NSRect before = [[viewport documentView] frame];
      LOKA_VERIFY(visits > 0);
      LOKA_VERIFY(before.size.height > [viewport contentSize].height);
      visits = 0;
      // The old end fits short; only the intervening gap crosses the limit.
      leading->props.setSize(100, static_cast<short>(SHRT_MAX - MacSceneLayout::kRootInset - MacSceneLayout::kGap + 1));
      controller.relayout(300, 100);
      LOKA_VERIFY(visits == 0);
      const bool unchanged = NSEqualRects([[viewport documentView] frame], before);
      LOKA_VERIFY(unchanged);
      const int offsetValue = offset.state().get().y;
      LOKA_VERIFY(offsetValue == 0);
      const int settledClip = clipOffset(viewport);
      LOKA_VERIFY(settledClip == 0);
      controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
    }
    [root release];
  }
  [pool drain];
}

void testMacScrollViewHorizontalRangeAndScroller()
{
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller(root, RailMetrics());
    ViewportFact fact(0);
    ScrollViewNode scroll((ScrollViewProps(fact.state())));
    StackNode *column = new StackNode(StackProps(STACK_AXIS_COLUMN));
    ImageViewNode *image = new ImageViewNode(ImageViewProps().size(400, 10));
    column->addChild(image);
    scroll.addChild(column);
    fact.state().set(loka::core::Frame(1000, 0, 0, 0));
    establishLayout(controller, &scroll, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    NSClipView *clip = [native contentView];
    const loka::macos::MacProjection &projection = controller.projection();
    const int maximum = 400 - projection.clientCapacityToLu([native contentSize].width);
    LOKA_VERIFY([[native documentView] frame].size.width == projection.projectLength(0, 400).pt);
    LOKA_VERIFY([native hasHorizontalScroller] == YES);
    const loka::core::Frame clamped = fact.state().get();
    LOKA_VERIFY(clamped.x == maximum);
    LOKA_VERIFY([clip bounds].origin.x == projection.scrollOffsetToNative(maximum).pt);
    fact.state().set(loka::core::Frame(-7, 0, 0, 0));
    controller.relayout(300, 140);
    const loka::core::Frame negative = fact.state().get();
    LOKA_VERIFY(negative.x == 0);
    image->props.size(50, 10);
    controller.relayout(300, 140);
    const loka::core::Frame narrow = fact.state().get();
    LOKA_VERIFY([native hasHorizontalScroller] == NO);
    LOKA_VERIFY(narrow.x == 0);
    LOKA_VERIFY([[native documentView] frame].size.width == [native contentSize].width);
    // An intrinsic image without a source refuses width measurement.
    image->props.size(0, 10).attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC));
    fact.state().set(loka::core::Frame(50, 0, 0, 0));
    controller.relayout(300, 140);
    const loka::core::Frame unknown = fact.state().get();
    LOKA_VERIFY(unknown.x == 0);
    LOKA_VERIFY([native hasHorizontalScroller] == NO);
    LOKA_VERIFY([clip bounds].origin.x == 0);

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
}

void testMacScrollViewBoundsObservationPublishesBothAxes()
{
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller(root, RailMetrics());
    ViewportFact fact(0);
    ScrollViewNode scroll((ScrollViewProps(fact.state())));
    StackNode *column = new StackNode(StackProps(STACK_AXIS_COLUMN));
    ImageViewNode *image = new ImageViewNode(ImageViewProps().size(400, 10));
    column->addChild(image);
    scroll.addChild(column);
    image->props.size(400, 300);
    establishLayout(controller, &scroll, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    NSClipView *clip = [native contentView];
    LOKA_VERIFY([native hasHorizontalScroller] == YES);
    const loka::core::Frame visible = visibleViewport(controller, scroll, 0, 0, 300, 140, true);
    const loka::core::Frame laidOut = fact.state().get();
    LOKA_VERIFY(laidOut == visible);
    fact.resetChangeCount();
    [clip setBoundsOrigin:NSMakePoint(12, 7)];
    [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification object:clip];
    const loka::core::Frame moved = fact.state().get();
    LOKA_VERIFY(moved == loka::core::Frame(12, 7, visible.width, visible.height));
    const bool publishedOnce = fact.changeCount() == 1;
    LOKA_VERIFY(publishedOnce);
    [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification object:clip];
    const bool duplicateIsNoOp = fact.changeCount() == 1;
    LOKA_VERIFY(duplicateIsNoOp);

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
}

void testMacScrollViewRelayoutKeepsDocumentWidth()
{
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller(root, RailMetrics());
    ViewportFact fact(0);
    ScrollViewNode scroll((ScrollViewProps(fact.state())));
    StackNode *column = new StackNode(StackProps(STACK_AXIS_COLUMN));
    ImageViewNode *image = new ImageViewNode(ImageViewProps().size(400, 10));
    column->addChild(image);
    scroll.addChild(column);
    fact.state().set(loka::core::Frame(50, 0, 0, 0));
    establishLayout(controller, &scroll, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    NSClipView *clip = [native contentView];
    const NSRect before = [[native documentView] frame];
    const NSPoint origin = [clip bounds].origin;
    LOKA_VERIFY(origin.x == controller.projection().scrollOffsetToNative(50).pt);
    fact.resetChangeCount();
    // Pin relayout itself: the subsequent metrics commit must not hide shrinkage.
    MacScrollViewContext *context = static_cast<MacScrollViewContext *>(scroll.getContext());
    context->relayout(MacSceneLayout::kRootInset,
                      MacSceneLayout::kRootInset,
                      300 - 2 * MacSceneLayout::kRootInset,
                      140 - 2 * MacSceneLayout::kRootInset);
    const bool relayoutPreservedDocument = NSEqualRects([[native documentView] frame], before);
    LOKA_VERIFY(relayoutPreservedDocument);
    LOKA_VERIFY(NSEqualPoints([clip bounds].origin, origin));
    controller.relayout(300, 140);
    const bool layoutPreservedDocument = NSEqualRects([[native documentView] frame], before);
    LOKA_VERIFY(layoutPreservedDocument);
    LOKA_VERIFY(NSEqualPoints([clip bounds].origin, origin));
    const loka::core::Frame unchanged = fact.state().get();
    LOKA_VERIFY(unchanged == visibleViewport(controller, scroll, 50, 0, 300, 140, true));
    const bool noRepublish = fact.changeCount() == 0;
    LOKA_VERIFY(noRepublish);

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
}

void testMacScrollViewRefusedLayoutKeepsHorizontalMetrics()
{
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller(root, RailMetrics());
    ViewportFact fact(0);
    ScrollViewNode scroll((ScrollViewProps(fact.state())));
    int visits = 0;
    ImageViewNode *leading = new ImageViewNode(ImageViewProps().size(400, 100));
    scroll.addChild(leading);
    scroll.addChild(new GapDispatchText(visits));
    fact.state().set(loka::core::Frame(50, 0, 0, 0));
    establishLayout(controller, &scroll, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    NSClipView *clip = [native contentView];
    const NSRect before = [[native documentView] frame];
    const NSRect clipBefore = [clip bounds];
    const BOOL barBefore = [native hasHorizontalScroller];
    const loka::core::Frame factBefore = fact.state().get();
    LOKA_VERIFY(barBefore == YES && factBefore.x == 50);
    LOKA_VERIFY(visits > 0);
    visits = 0;
    fact.resetChangeCount();
    leading->props.size(1000, SHRT_MAX - MacSceneLayout::kRootInset - MacSceneLayout::kGap + 1);
    controller.relayout(300, 140);
    LOKA_VERIFY(visits == 0);
    const bool documentUnchanged = NSEqualRects([[native documentView] frame], before);
    LOKA_VERIFY(documentUnchanged);
    LOKA_VERIFY([native hasHorizontalScroller] == barBefore);
    const bool clipUnchanged = NSEqualRects([clip bounds], clipBefore);
    LOKA_VERIFY(clipUnchanged);
    const loka::core::Frame refused = fact.state().get();
    LOKA_VERIFY(refused.x == factBefore.x && refused.y == factBefore.y);
    const bool factUnchanged = fact.changeCount() == 0;
    LOKA_VERIFY(factUnchanged);

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
}

void testMacScrollViewHorizontalScrollerShortensChildHeight()
{
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller(root, RailMetrics());
    ViewportFact fact(0);
    ScrollViewNode scroll((ScrollViewProps(fact.state())));
    scroll.addChild(new RectSurfaceNode(RectSurfaceProps().size(400, 0)));
    establishLayout(controller, &scroll, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    NSClipView *clip = [native contentView];
    LOKA_VERIFY([native hasHorizontalScroller] == YES);
    const int seatHeight = 140 - 2 * MacSceneLayout::kRootInset;
    CGFloat thickness = 0;
    if ([NSScroller respondsToSelector:@selector(preferredScrollerStyle)] &&
        [NSScroller respondsToSelector:@selector(scrollerWidthForControlSize:scrollerStyle:)])
    {
      const NSInteger style = [NSScroller preferredScrollerStyle];
      if (style == 1)
      {
        std::printf("[skip] overlay scrollers take no space\n");
        thickness = 0;
      }
      else
        thickness = [NSScroller scrollerWidthForControlSize:LOKA_MAC_CONTROL_SIZE_REGULAR
                                              scrollerStyle:[NSScroller preferredScrollerStyle]];
    }
    else
    {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
      thickness = [NSScroller scrollerWidth];
#pragma clang diagnostic pop
    }
    const CGFloat expectedHeight = seatHeight > thickness ? seatHeight - thickness : 0;
    LOKA_VERIFY([[native documentView] frame].size.height == expectedHeight);
    LOKA_VERIFY([clip bounds].size.height == expectedHeight);
    fact.state().set(loka::core::Frame(0, 1000, 0, 0));
    controller.relayout(300, 140);
    const loka::core::Frame clamped = fact.state().get();
    LOKA_VERIFY(clamped.y == 0);
    LOKA_VERIFY([clip bounds].origin.y == 0);

    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
}

void testMacScrollViewMaximumSurvivesFractionalScale()
{
  std::printf("\n==== [testMacScrollViewMaximumSurvivesFractionalScale] start ====\n");
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 420, 240)];
  LOKA_VERIFY(root != nil);
  {
    // 5/4 space scale: a 401 lu document projects to a fractional edge, and
    // the maximum the bounds notification clamps with must agree with the
    // maximum layout admitted, or the notification republishes one unit short.
    MacScenePlatformController controller((void *)root, RailMetrics(Ratio(), Ratio(5, 4)));
    ViewportFact offset(0);
    offset.state().set(loka::core::Frame(1000, 0, 0, 0));
    ScrollViewNode scrollView((ScrollViewProps(offset.state())));
    StackNode *column = addButtonColumn(scrollView, 2);
    column->addChild(new ImageViewNode(ImageViewProps().size(401, 10)));
    establishLayout(controller, &scrollView, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    const loka::core::Frame admitted = offset.state().get();
    LOKA_VERIFY(admitted.x > 0);
    LOKA_VERIFY(admitted == visibleViewport(controller, scrollView, admitted.x, 0, 300, 140, true));
    offset.resetChangeCount();
    NSClipView *clipView = [native contentView];
    [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification object:clipView];
    const loka::core::Frame republished = offset.state().get();
    const int changes = offset.changeCount();
    LOKA_VERIFY(republished == admitted && changes == 0
                && "the bounds notification must clamp with the maximum layout admitted, not one unit short");
    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewMaximumSurvivesFractionalScale] PASSED ====\n");
}

void testMacScrollViewScrollerStyleChangeRequestsRelayout()
{
  std::printf("\n==== [testMacScrollViewScrollerStyleChangeRequestsRelayout] start ====\n");
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, RailMetrics());
    ViewportFact offset(0);
    ScrollViewNode scrollView((ScrollViewProps(offset.state())));
    addButtonColumn(scrollView, 6);
    establishLayout(controller, &scrollView, 300, 140);
    LOKA_VERIFY(!controller.hasPendingRelayout());
    // AppKit retiles every scroll view when the preferred scroller style
    // changes; the children's offered height must follow through a relayout.
    [[NSNotificationCenter defaultCenter] postNotificationName:@"NSPreferredScrollerStyleDidChangeNotification"
                                                        object:nil];
    LOKA_VERIFY(controller.hasPendingRelayout() && "a scroller style change must request a relayout");
    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewScrollerStyleChangeRequestsRelayout] PASSED ====\n");
}

void testMacScrollViewCongruentWidthsLeaveNoHorizontalRange()
{
  std::printf("\n==== [testMacScrollViewCongruentWidthsLeaveNoHorizontalRange] start ====\n");
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 420, 240)];
  LOKA_VERIFY(root != nil);
  {
    // 5/4 space scale: a content width one logical unit wider than the clip
    // can project to the same native width; then there is nothing to scroll.
    MacScenePlatformController controller((void *)root, RailMetrics(Ratio(), Ratio(5, 4)));
    ViewportFact offset(0);
    ScrollViewNode scrollView((ScrollViewProps(offset.state())));
    StackNode *column = addButtonColumn(scrollView, 2);
    ImageViewNode *image = new ImageViewNode(ImageViewProps().size(10, 10));
    column->addChild(image);
    establishLayout(controller, &scrollView, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    // Search a few seat widths for a clip whose projected width a wider
    // logical width still fits into (341 pt holds both 272 and 273 lu).
    int congruent = 0;
    int width = 300;
    CGFloat clipWidth = 0;
    int visible = 0;
    for (width = 289; width <= 300 && !congruent; ++width)
    {
      controller.relayout(width, 140);
      clipWidth = [native contentSize].width;
      visible = controller.projection().clientCapacityToLu(clipWidth);
      for (int candidate = visible + 1; candidate <= visible + 4; ++candidate)
      {
        if (controller.projection().projectLength(0, candidate).pt <= clipWidth)
        {
          congruent = candidate;
          break;
        }
      }
      if (congruent)
        break;
    }
    if (!congruent)
    {
      std::printf("[skip] no logical width wider than the clip projects into it at 5/4 for seat widths 289..300\n");
    }
    else
    {
      image->props.size(congruent, 10);
      offset.state().set(loka::core::Frame(50, 0, 0, 0));
      controller.relayout(width, 140);
      const bool scroller = [native hasHorizontalScroller] == YES;
      const int x = offset.state().get().x;
      LOKA_VERIFY(!scroller && x == 0 && "widths that project to the same native width leave no range");
    }
    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewCongruentWidthsLeaveNoHorizontalRange] PASSED ====\n");
}

void testMacScrollViewRefusedWidenedLayoutKeepsDocumentWidth()
{
  std::printf("\n==== [testMacScrollViewRefusedWidenedLayoutKeepsDocumentWidth] start ====\n");
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller(root, RailMetrics());
    ViewportFact fact(0);
    ScrollViewNode scroll((ScrollViewProps(fact.state())));
    int visits = 0;
    ImageViewNode *leading = new ImageViewNode(ImageViewProps().size(400, 100));
    scroll.addChild(leading);
    scroll.addChild(new GapDispatchText(visits));
    fact.state().set(loka::core::Frame(50, 0, 0, 0));
    establishLayout(controller, &scroll, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    const NSRect before = [[native documentView] frame];
    LOKA_VERIFY(visits > 0);
    visits = 0;
    // The seat widens past the committed document while the traversal
    // refuses: the document keeps the width of the last successful layout.
    leading->props.size(400, SHRT_MAX - MacSceneLayout::kRootInset - MacSceneLayout::kGap + 1);
    controller.relayout(900, 140);
    LOKA_VERIFY(visits == 0);
    const bool clipWider = [native contentSize].width > before.size.width;
    LOKA_VERIFY(clipWider && "the fixture must widen the clip past the committed document");
    const bool documentUnchanged = NSEqualRects([[native documentView] frame], before);
    LOKA_VERIFY(documentUnchanged && "a refused pass must not grow the document before the commit");
    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewRefusedWidenedLayoutKeepsDocumentWidth] PASSED ====\n");
}

// Simulate a backing-scale transition while the controller and props stay fixed.
@interface LokaScrollerScaleTestWindow : NSWindow
{
  CGFloat testScale_;
}
- (void)setTestScale:(CGFloat)value;
@end

@implementation LokaScrollerScaleTestWindow
- (void)setTestScale:(CGFloat)value
{
  testScale_ = value;
}
- (CGFloat)backingScaleFactor
{
  return testScale_ > 0 ? testScale_ : 1;
}
@end

namespace
{
  // Use the inherited selector through its actual ABI on old and new SDKs.
  void setTestScrollerStyle(NSScrollView *view, NSInteger style)
  {
    typedef void (*Setter)(id, SEL, NSInteger);
    const SEL selector = NSSelectorFromString(@"setScrollerStyle:");
    Setter setter = reinterpret_cast<Setter>([view methodForSelector:selector]);
    setter(view, selector, style);
  }

  void checkScrollerClearance(NSScrollView *native, CGFloat top, CGFloat bottom)
  {
    // Plain AppKit is the zero-inset baseline, independent of the override.
    NSScrollView *baseline = [[NSScrollView alloc] initWithFrame:[native frame]];
    [baseline setBorderType:[native borderType]];
    [baseline setHasVerticalScroller:YES];
    [baseline setHasHorizontalScroller:[native hasHorizontalScroller]];
    [baseline setAutohidesScrollers:NO];
    if ([native respondsToSelector:NSSelectorFromString(@"setScrollerStyle:")])
      setTestScrollerStyle(baseline, [native scrollerStyle]);
    NSView *document = [[[[native documentView] class] alloc] initWithFrame:[[native documentView] frame]];
    [baseline setDocumentView:document];
    [document release];
    // A sibling in the same window shares its backing scale, so both views
    // align their frames to the same pixel grid.
    [[native superview] addSubview:baseline];
    [baseline tile];
    NSRect expected = [[baseline verticalScroller] frame];
    expected.origin.y += [native isFlipped] ? top : bottom;
    expected.size.height -= top + bottom;
    if (expected.size.height < 0)
      expected.size.height = 0;
    LOKA_VERIFY([native isFlipped] == [baseline isFlipped]);
    LOKA_VERIFY([[native verticalScroller] superview] == native);
    const NSRect actual = [[native verticalScroller] frame];
    LOKA_VERIFY(NSEqualRects(actual, expected));
    LOKA_VERIFY(NSEqualRects([[native contentView] frame], [[baseline contentView] frame]));
    if ([native hasHorizontalScroller])
      LOKA_VERIFY(NSEqualRects([[native horizontalScroller] frame], [[baseline horizontalScroller] frame]));
    [baseline removeFromSuperview];
    [baseline release];
  }

  void checkScrollerClearanceTransitions(int top, int bottom)
  {
    using namespace loka::app;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    LokaScrollerScaleTestWindow *window =
        [[LokaScrollerScaleTestWindow alloc] initWithContentRect:NSMakeRect(0, 0, 440, 300)
                                                       styleMask:0
                                                         backing:NSBackingStoreBuffered
                                                           defer:YES];
    NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 440, 300)];
    [window setContentView:root];
    {
      MacScenePlatformController controller(root, RailMetrics(Ratio(), Ratio(5, 4)));
      ViewportFact fact(ScrollViewProps::topOrigin().y);
      ScrollViewNode scroll((ScrollViewProps(fact.state())));
      ImageViewNode *child = new ImageViewNode(ImageViewProps().size(40, 400));
      scroll.addChild(child);
      establishLayout(controller, &scroll, 300, 180);
      NSScrollView *native = scrollViewUnderRoot(root);
      LOKA_VERIFY(native != nil);
      checkScrollerClearance(native, 0, 0);
      [native tile];
      [native tile];
      checkScrollerClearance(native, 0, 0);
      const bool styles = [native respondsToSelector:NSSelectorFromString(@"setScrollerStyle:")];
      if (!styles)
        std::printf("[skip] scroller style switching needs 10.7\n");
      // Both capability branches run the geometry pins. The supported branch
      // explicitly exercises legacy -> overlay -> legacy, including restoration.
      NSRect legacyFrame = NSZeroRect;
      for (int stylePass = 0; stylePass < (styles ? 3 : 1); ++stylePass)
      {
        if (styles)
        {
          setTestScrollerStyle(native, stylePass == 1 ? 1 : 0);
          if (stylePass > 0)
          {
            checkScrollerClearance(native,
                                   controller.projection().projectLength(0, top).pt,
                                   controller.projection().projectLength(0, bottom).pt);
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.001]];
            checkScrollerClearance(native,
                                   controller.projection().projectLength(0, top).pt,
                                   controller.projection().projectLength(0, bottom).pt);
          }
        }
        scroll.props.contentInsets(ScrollViewContentInsets::of(top, bottom));
        child->props.size(40, 400);
        controller.relayout(300, 180);
        const CGFloat projectedTop = controller.projection().projectLength(0, top).pt;
        const CGFloat projectedBottom = controller.projection().projectLength(0, bottom).pt;
        checkScrollerClearance(native, projectedTop, projectedBottom);
        const NSRect frame = [[native verticalScroller] frame];
        if (stylePass == 0)
          legacyFrame = frame;
        if (stylePass == 2)
          LOKA_VERIFY(NSEqualRects(frame, legacyFrame));
        const NSRect documentBefore = [[native documentView] frame];
        NSArray *children = [[native documentView] subviews];
        LOKA_VERIFY([children count] == 1);
        const NSRect childBefore = [[children objectAtIndex:0] frame];
        LOKA_VERIFY(childBefore.origin.y == projectedTop);
        [native tile];
        [native tile];
        checkScrollerClearance(native, projectedTop, projectedBottom);
        LOKA_VERIFY(NSEqualRects([[native documentView] frame], documentBefore));
        LOKA_VERIFY(NSEqualRects([[children objectAtIndex:0] frame], childBefore));
        [[native contentView] scrollToPoint:NSMakePoint(0, 30)];
        [native reflectScrolledClipView:[native contentView]];
        checkScrollerClearance(native, projectedTop, projectedBottom);
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.001]];
        checkScrollerClearance(native, projectedTop, projectedBottom);
        child->props.size(40, 500);
        controller.relayout(300, 180);
        checkScrollerClearance(native, projectedTop, projectedBottom);
        [window setContentSize:NSMakeSize(500, 340)];
        controller.relayout(340, 200);
        checkScrollerClearance(native, projectedTop, projectedBottom);
        child->props.size(600, 500);
        controller.relayout(340, 200);
        LOKA_VERIFY([native hasHorizontalScroller]);
        checkScrollerClearance(native, projectedTop, projectedBottom);
        [native tile];
        [native tile];
        checkScrollerClearance(native, projectedTop, projectedBottom);
        child->props.size(40, 500);
        controller.relayout(340, 200);
        LOKA_VERIFY(![native hasHorizontalScroller]);
        checkScrollerClearance(native, projectedTop, projectedBottom);
      }
      scroll.props.contentInsets(ScrollViewContentInsets::of(0, 0));
      controller.relayout(340, 200);
      checkScrollerClearance(native, 0, 0);
      scroll.props.contentInsets(ScrollViewContentInsets::of(top, bottom));
      controller.relayout(300, 180);
      const CGFloat oldTop = controller.projection().projectLength(0, top).pt;
      const CGFloat oldBottom = controller.projection().projectLength(0, bottom).pt;
      [window setTestScale:1.25];
      controller.relayout(300, 180);
      const CGFloat newTop = controller.projection().projectLength(0, top).pt;
      const CGFloat newBottom = controller.projection().projectLength(0, bottom).pt;
      LOKA_VERIFY(newTop != oldTop || newBottom != oldBottom);
      checkScrollerClearance(native, newTop, newBottom);
      scroll.props.contentInsets(ScrollViewContentInsets::of(200, 100));
      controller.relayout(300, 180);
      checkScrollerClearance(
          native, controller.projection().projectLength(0, 200).pt, controller.projection().projectLength(0, 100).pt);
      LOKA_VERIFY([[native verticalScroller] frame].size.height == 0);
      scroll.props.contentInsets(ScrollViewContentInsets::of(0, 0));
      controller.relayout(300, 180);
      checkScrollerClearance(native, 0, 0);
      controller.onChange(0, scene::NODE_DIRTY_NONE, false);
    }
    LOKA_VERIFY([[root subviews] count] == 0);
    [root release];
    [window release];
    [pool drain];
  }
} // namespace

void testMacScrollViewInsetsPlaceContentBelowTheTopInset()
{
  checkScrollerClearanceTransitions(11, 0);
  checkScrollerClearanceTransitions(0, 7);
  checkScrollerClearanceTransitions(11, 7);
  std::printf("\n==== [testMacScrollViewInsetsPlaceContentBelowTheTopInset] start ====\n");
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, RailMetrics());
    ViewportFact fact(ScrollViewProps::topOrigin().y);
    ScrollViewNode scroll(ScrollViewProps(fact.state()).contentInsets(ScrollViewContentInsets::of(12, 3)));
    const int childHeight = 100;
    const int viewportHeight = 60;
    scroll.addChild(new ImageViewNode(ImageViewProps().size(40, childHeight)));
    establishLayout(controller, &scroll, 300, viewportHeight + 2 * MacSceneLayout::kRootInset);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    NSView *document = [native documentView];
    LOKA_VERIFY([document isFlipped]);
    NSArray *children = [document subviews];
    LOKA_VERIFY([children count] == 1);
    const NSRect childBefore = [[children objectAtIndex:0] frame];
    const loka::macos::MacProjection &projection = controller.projection();
    LOKA_VERIFY(childBefore.origin.y == projection.projectLength(0, 12).pt);
    LOKA_VERIFY([document frame].size.height == projection.projectLength(0, childHeight + 15).pt);
    LOKA_VERIFY([[native contentView] bounds].origin.y == 0);
    const loka::core::Frame initial = fact.state().get();
    LOKA_VERIFY(
        initial
        == visibleViewport(controller, scroll, 0, -12, 300, viewportHeight + 2 * MacSceneLayout::kRootInset, false));

    fact.state().set(loka::core::Frame(0, 100, 0, 0));
    fact.resetChangeCount();
    controller.relayout(300, viewportHeight + 2 * MacSceneLayout::kRootInset);
    const int maximum = childHeight + 15 - viewportHeight;
    LOKA_VERIFY([[native contentView] bounds].origin.y == projection.scrollOffsetToNative(maximum).pt);
    const loka::core::Frame clamped = fact.state().get();
    const int changes = fact.changeCount();
    LOKA_VERIFY(clamped == loka::core::Frame(0, maximum - 12, initial.width, initial.height) && changes == 1);
    const bool childUnchanged = NSEqualRects([[children objectAtIndex:0] frame], childBefore);
    LOKA_VERIFY(childUnchanged && "the clip view scrolls; the child's document frame stays fixed");
    controller.relayout(300, viewportHeight + 2 * MacSceneLayout::kRootInset);
    const int settledChanges = fact.changeCount();
    const loka::core::Frame settled = fact.state().get();
    LOKA_VERIFY(settled == clamped && settledChanges == 1);
    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewInsetsPlaceContentBelowTheTopInset] PASSED ====\n");
}

void testMacScrollViewInsetsGrowTheHeightlessExtent()
{
  std::printf("\n==== [testMacScrollViewInsetsGrowTheHeightlessExtent] start ====\n");
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, RailMetrics());
    ViewportFact fact(ScrollViewProps::topOrigin().y);
    ScrollViewNode scroll(ScrollViewProps(fact.state()).contentInsets(ScrollViewContentInsets::of(12, 3)));
    scroll.addChild(new ImageViewNode(ImageViewProps().size(40, 7)));
    establishLayout(controller, &scroll, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    loka::app::scene::LayoutState seat;
    seat.x = 0;
    seat.y = 5;
    seat.width = 200;
    seat.height = 0;
    seat.spacing = MacSceneLayout::kGap;
    const int bottom = loka::dsl::testing::MacScenePlatformTestAccess::layoutNode(controller, &scroll, seat);
    LOKA_VERIFY(bottom == seat.y + 7 + 15);
    const NSRect before = [[native documentView] frame];
    const loka::core::Frame factBefore = fact.state().get();
    fact.resetChangeCount();
    seat.y = SHRT_MAX - 20;
    // A narrower seat too: only a commit would resize the document to it, so
    // the unchanged document proves the refusal skipped the commit.
    seat.width = 150;
    const int refused = loka::dsl::testing::MacScenePlatformTestAccess::layoutNode(controller, &scroll, seat);
    LOKA_VERIFY(refused == seat.y);
    const bool documentUnchanged = NSEqualRects([[native documentView] frame], before);
    LOKA_VERIFY(documentUnchanged);
    const loka::core::Frame factAfter = fact.state().get();
    const int changes = fact.changeCount();
    LOKA_VERIFY(factAfter == factBefore && changes == 0);
    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewInsetsGrowTheHeightlessExtent] PASSED ====\n");
}

void testMacScrollViewInsetsRefuseAnExtentAboveShort()
{
  std::printf("\n==== [testMacScrollViewInsetsRefuseAnExtentAboveShort] start ====\n");
  using namespace loka::app;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller((void *)root, RailMetrics());
    ViewportFact fact(0);
    ScrollViewNode scroll(ScrollViewProps(fact.state()).contentInsets(ScrollViewContentInsets::of(11, 7)));
    // A non-native box isolates extent refusal from projected leaf short overflow.
    scroll.addChild(new BoxNode(BoxProps().setSize(40, 7)));
    establishLayout(controller, &scroll, 300, 140);
    NSScrollView *native = scrollViewUnderRoot(root);
    LOKA_VERIFY(native != nil);
    checkScrollerClearance(native, 11, 7);
    const NSRect before = [[native documentView] frame];
    const loka::core::Frame factBefore = fact.state().get();
    fact.resetChangeCount();
    scroll.props.contentInsets(ScrollViewContentInsets::of(SHRT_MAX, 0));
    controller.relayout(300, 140);
    const bool documentUnchanged = NSEqualRects([[native documentView] frame], before);
    LOKA_VERIFY(documentUnchanged);
    checkScrollerClearance(native, 11, 7);
    [native tile];
    checkScrollerClearance(native, 11, 7);
    const loka::core::Frame factAfter = fact.state().get();
    const int changes = fact.changeCount();
    LOKA_VERIFY(factAfter == factBefore && changes == 0);
    controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacScrollViewInsetsRefuseAnExtentAboveShort] PASSED ====\n");
}

void testMacRootClipAdmitsScrollView()
{
  std::printf("\n==== [testMacRootClipAdmitsScrollView] start ====\n");
  using namespace loka::app;
  using namespace loka::app::scene;
  typedef loka::dsl::testing::MacScenePlatformTestAccess Access;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller(root, RailMetrics());
    ViewportFact fact(0);
    ScrollViewNode scroll((ScrollViewProps(fact.state())));
    addButtonColumn(scroll, 6);
    ProjectionParentScopeStack &scopes = Access::projectionScopes(controller);
    LOKA_VERIFY(scopes.resetRoot(root, loka::core::Frame(0, 0, 300, 140)));
    LayoutState seat;
    seat.x = 0;
    seat.y = 0;
    seat.width = 300;
    seat.height = 140;
    seat.spacing = MacSceneLayout::kGap;
    {
      // Future clip boxes borrow the enclosing translation and channel.
      const ProjectionParentScope parent = scopes.current();
      ProjectionClipScopeGuard clip(scopes, parent);
      LOKA_VERIFY(clip.isActive());
      LOKA_VERIFY(scopes.currentIsClip() && !scopes.current().channel);
      LOKA_VERIFY(Access::layoutNode(controller, &scroll, seat) == 140);
      NSScrollView *native = scrollViewUnderRoot(root);
      LOKA_VERIFY(native != nil);
      LOKA_VERIFY([native superview] == root);
      LOKA_VERIFY([buttonsInDocument(native) count] == 6);
      LOKA_VERIFY(scopes.currentIsClip() && scopes.activeDepth() == 1);
      LOKA_VERIFY(!scopes.current().hasShortRangeRefusal());
    }
    LOKA_VERIFY(scopes.activeDepth() == 0);
    controller.onChange(0, NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacRootClipAdmitsScrollView] PASSED ====\n");
}

void testMacRootClipHasNoShortRangeChannel()
{
  std::printf("\n==== [testMacRootClipHasNoShortRangeChannel] start ====\n");
  using namespace loka::app;
  using namespace loka::app::scene;
  typedef loka::dsl::testing::MacScenePlatformTestAccess Access;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller(root, RailMetrics());
    ProjectionParentScopeStack &scopes = Access::projectionScopes(controller);
    LayoutState seat;
    seat.x = 0;
    seat.y = 7;
    seat.width = 100;
    seat.height = 30;
    seat.spacing = MacSceneLayout::kGap;
    // Exercise the same calls with ROOT and then with a root CLIP.
    for (int withClip = 0; withClip != 2; ++withClip)
    {
      ImageViewNode image(ImageViewProps().size(20, 11));
      const ProjectionParentScope parent = scopes.current();
      if (withClip)
        LOKA_VERIFY(scopes.pushClip(parent));
      LOKA_VERIFY(!scopes.current().channel);
      LOKA_VERIFY(!Access::refuseNarrowingInScrollScope(controller, SHRT_MAX + 1));
      LOKA_VERIFY(!Access::refuseNarrowingInScrollScope(controller, SHRT_MIN - 1));
      Access::refuseScrollViewShortRange(controller);
      LOKA_VERIFY(!scopes.current().hasShortRangeRefusal());
      LOKA_VERIFY(Access::layoutNode(controller, &image, seat) == seat.y + 11);
      if (withClip)
        LOKA_VERIFY(scopes.pop());
    }
    controller.onChange(0, NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY([[root subviews] count] == 0);
  [root release];
  [pool drain];
  std::printf("==== [testMacRootClipHasNoShortRangeChannel] PASSED ====\n");
}

void testMacViewportClipShortRangeRefusalSkipsSubtree()
{
  std::printf("\n==== [testMacViewportClipShortRangeRefusalSkipsSubtree] start ====\n");
  using namespace loka::app;
  using namespace loka::app::scene;
  typedef loka::dsl::testing::MacScenePlatformTestAccess Access;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
  LOKA_VERIFY(root != nil);
  {
    MacScenePlatformController controller(root, RailMetrics());
    ProjectionParentScopeStack &scopes = Access::projectionScopes(controller);
    LayoutState seat;
    seat.x = 0;
    seat.y = 7;
    seat.width = 100;
    seat.height = 30;
    seat.spacing = MacSceneLayout::kGap;
    for (int withClip = 0; withClip != 2; ++withClip)
    {
      StackNode column((StackProps(STACK_AXIS_COLUMN)));
      ButtonNode *button = new ButtonNode(ButtonProps());
      column.addChild(button);
      const ProjectionParentScope parent = scopes.current();
      ProjectionViewportScopeGuard viewport(scopes, parent);
      LOKA_VERIFY(viewport.isActive());
      LOKA_VERIFY(!scopes.current().hasShortRangeRefusal());
      if (withClip)
        LOKA_VERIFY(scopes.pushClip(scopes.current()));
      Access::refuseScrollViewShortRange(controller);
      LOKA_VERIFY(scopes.current().hasShortRangeRefusal());
      LOKA_VERIFY(Access::refuseNarrowingInScrollScope(controller, seat.y));
      LOKA_VERIFY(Access::layoutNode(controller, &column, seat) == seat.y);
      LOKA_VERIFY(button->getContext() == 0);
      LOKA_VERIFY([[root subviews] count] == 0);
      if (withClip)
        LOKA_VERIFY(scopes.pop());
      LOKA_VERIFY(scopes.current().hasShortRangeRefusal());
    }
    LOKA_VERIFY(!scopes.current().hasShortRangeRefusal());
    controller.onChange(0, NODE_DIRTY_NONE, false);
  }
  [root release];
  [pool drain];
  std::printf("==== [testMacViewportClipShortRangeRefusalSkipsSubtree] PASSED ====\n");
}

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using loka::core::Frame;
  typedef loka::app::testing::SettleTrace<ScrollTarget, Frame> ScrollTrace;

  class ScrollRequestStorage : private HeadlessStateOwner
  {
  public:
    NodeState<Frame> viewport;
    Request<ScrollTarget> request;
    explicit ScrollRequestStorage(bool immediate = true)
    {
      if (immediate)
      {
        StateBatchBase::CreateImmediateState(this, this->viewport, Frame());
        StateBatchBase::CreateImmediateState(this, this->request, ScrollTarget::None());
      }
    }
  };

  /** One ordered record for takes, native observations and publications. */
  struct ScrollObservation
  {
    enum Kind
    {
      TAKE,
      PUBLICATION,
      NOTIFICATION,
      RETURNED
    };
    Kind kind;
    NSPoint origin;
    Frame fact;
    BOOL posts;
    ScrollObservation(Kind k, NSClipView *clip, const Frame &value)
        : kind(k),
          origin(clip ? [clip bounds].origin : NSZeroPoint),
          fact(value),
          posts(clip ? [clip postsBoundsChangedNotifications] : NO)
    {
    }
  };
  struct ScrollObservations
  {
    ScrollRequestStorage &storage;
    NSClipView *clip;
    std::vector<ScrollObservation> events;
    explicit ScrollObservations(ScrollRequestStorage &s)
        : storage(s),
          clip(nil)
    {
      this->storage.viewport.state()->bind(&published, this, false);
      this->storage.request.state()->bind(&taken, this, false);
    }
    ~ScrollObservations()
    {
      this->storage.viewport.state()->unbind(&published, this);
      this->storage.request.state()->unbind(&taken, this);
    }
    void record(ScrollObservation::Kind kind)
    {
      this->events.push_back(ScrollObservation(kind, this->clip, this->storage.viewport.get()));
    }
    static void published(void *data)
    {
      static_cast<ScrollObservations *>(data)->record(ScrollObservation::PUBLICATION);
    }
    static void taken(void *data)
    {
      ScrollObservations &self = *static_cast<ScrollObservations *>(data);
      if (self.storage.request.get().isNone())
        self.record(ScrollObservation::TAKE);
    }
    unsigned count(ScrollObservation::Kind kind) const
    {
      unsigned result = 0;
      for (std::size_t i = 0; i != this->events.size(); ++i)
        if (this->events[i].kind == kind)
          ++result;
      return result;
    }
  };
} // namespace

@interface LokaScrollRequestObserver : NSObject
{
  ScrollObservations *observations_;
}
- (void)setObservations:(ScrollObservations *)value;
- (void)boundsChanged:(NSNotification *)notification;
@end
@implementation LokaScrollRequestObserver
- (void)setObservations:(ScrollObservations *)value
{
  observations_ = value;
}
- (void)boundsChanged:(NSNotification *)notification
{
  (void)notification;
  observations_->record(ScrollObservation::NOTIFICATION);
}
@end

namespace
{
  struct ScrollRequestHost
  {
    NSAutoreleasePool *pool;
    NSView *host;
    ScrollRequestHost()
        : pool([[NSAutoreleasePool alloc] init]),
          host(nil)
    {
      [NSApplication sharedApplication];
      this->host = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 160)];
    }
    ~ScrollRequestHost()
    {
      [this->host release];
      [this->pool drain];
    }
  };
  struct ScrollRequestFixture : ScrollRequestHost
  {
    ScrollRequestStorage storage;
    MacScenePlatformController controller;
    ScrollViewNode node;
    ScrollObservations observed;
    LokaScrollRequestObserver *observer;
    ScrollRequestFixture(int width = 600, int height = 700, int top = 0, const RailMetrics &metrics = RailMetrics())
        : controller(host, metrics),
          node(ScrollViewProps(storage.viewport)
                   .scrollTo(storage.request)
                   .contentInsets(ScrollViewContentInsets::of(top, 0))),
          observed(storage),
          observer([[LokaScrollRequestObserver alloc] init])
    {
      this->node.addChild(new BoxNode(Box().width(width).height(height).props));
      this->controller.onChange(&this->node, NODE_DIRTY_NONE, false);
    }
    ~ScrollRequestFixture()
    {
      [[NSNotificationCenter defaultCenter] removeObserver:this->observer];
      [this->observer setObservations:0];
      [this->observer release];
      this->controller.onChange(0, NODE_DIRTY_NONE, false);
    }
    void visit(int height = 160)
    {
      this->controller.relayout(300, height == 0 ? 2 * MacSceneLayout::kRootInset : height);
    }
    NSScrollView *native() const
    {
      return scrollViewUnderRoot(this->host);
    }
    void observe()
    {
      this->observed.clip = [this->native() contentView];
      [this->observer setObservations:&this->observed];
      [[NSNotificationCenter defaultCenter] addObserver:this->observer
                                               selector:@selector(boundsChanged:)
                                                   name:NSViewBoundsDidChangeNotification
                                                 object:this->observed.clip];
    }
    void post(int x, int y)
    {
      this->observed.events.clear();
      ScrollTrace::instance().clear();
      this->storage.request.set(ScrollTarget::Origin(x, y));
    }
    void postEnd()
    {
      this->observed.events.clear();
      ScrollTrace::instance().clear();
      this->storage.request.set(loka::app::testing::scrollEnd());
    }
    CGFloat nativeEnd() const
    {
      return [[this->native() documentView] frame].size.height - [[this->native() contentView] bounds].size.height;
    }
    void result(ScrollRequestResult expected)
    {
      LOKA_VERIFY(this->storage.request.get().isNone());
      LOKA_VERIFY(ScrollTrace::instance().size() != 0);
      const loka::app::testing::SettleTraceRow<ScrollTarget, Frame> &row =
          ScrollTrace::instance().at(ScrollTrace::instance().size() - 1);
      LOKA_VERIFY(row.count == 1 && row.seam[0] == expected);
    }
    void checkPublication(int x, int y, int top)
    {
      LOKA_VERIFY(this->observed.count(ScrollObservation::TAKE) == 1);
      LOKA_VERIFY(this->observed.count(ScrollObservation::PUBLICATION) == 1);
      bool taken = false;
      for (std::size_t i = 0; i != this->observed.events.size(); ++i)
      {
        const ScrollObservation &event = this->observed.events[i];
        if (event.kind == ScrollObservation::TAKE)
          taken = true;
        if (event.kind == ScrollObservation::PUBLICATION)
        {
          LOKA_VERIFY(taken && event.posts == NO);
          LOKA_VERIFY(event.fact.x == x && event.fact.y == y);
          LOKA_VERIFY(event.origin.x == this->controller.projection().scrollOffsetToNative(x).pt);
          LOKA_VERIFY(event.origin.y == this->controller.projection().scrollOffsetToNative(y + top).pt);
        }
      }
      LOKA_VERIFY(this->storage.viewport.get().x == x && this->storage.viewport.get().y == y);
      this->observed.record(ScrollObservation::RETURNED);
    }
  };

  void removeDocumentOnRequestTake(void *data)
  {
    ScrollRequestFixture &fixture = *static_cast<ScrollRequestFixture *>(data);
    if (fixture.storage.request.get().isNone())
    {
      // Isolate the native apply refusal from AppKit's bounds notifications.
      [[fixture.native() contentView] setPostsBoundsChangedNotifications:NO];
      [fixture.native() setDocumentView:nil];
    }
  }

  void requestAndStoppedEcho(int top, bool beyond)
  {
    ScrollRequestFixture f(600, 700, top);
    f.visit();
    f.post(10, 20);
    f.visit();
    f.observe();
    const NSPoint originA = [f.observed.clip bounds].origin;
    f.post(beyond ? 3000 : 30, beyond ? 3000 : 40);
    f.visit();
    f.result(SCROLL_OK);
    const NSRect document = [[f.native() documentView] frame];
    const NSRect clip = [[f.native() contentView] bounds];
    const int x = beyond ? f.controller.projection().scrollPositionToLu(document.size.width - clip.size.width) : 30;
    const int y =
        beyond ? f.controller.projection().scrollPositionToLu(document.size.height - clip.size.height) - top : 40;
    f.checkPublication(x, y, top);
    LOKA_VERIFY([f.observed.clip postsBoundsChangedNotifications] == YES);
    // L2 is deliberately stopped: only AppKit's run loop may deliver an echo.
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) == 1);
    if (!f.observed.count(ScrollObservation::NOTIFICATION))
      std::printf("[skip] no automatic bounds notification observed; synchrony not proven\n");
    bool took = false;
    for (std::size_t i = 0; i != f.observed.events.size(); ++i)
    {
      const ScrollObservation &event = f.observed.events[i];
      if (event.kind == ScrollObservation::TAKE)
        took = true;
      // The helper restores its own mute before the request is taken, so an
      // earlier notification may legitimately read A. After take, apply and
      // report stay inside one mute and every notification must read B.
      if (event.kind == ScrollObservation::NOTIFICATION)
        LOKA_VERIFY(NSEqualPoints(event.origin, took ? clip.origin : originA));
    }
  }
} // namespace

void testMacScrollRefusedViewport()
{
  loka::testing::RefusedScrollViewSeat seat;
  ScrollRequestFixture f;
  f.observed.events.clear();
  f.node.props = ScrollViewProps(seat.viewport);
  f.visit();
  f.observe();
  [f.observed.clip setBoundsOrigin:NSMakePoint(30, 40)];
  [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification object:f.observed.clip];
  LOKA_VERIFY([f.observed.clip bounds].origin.y == 40);
  f.visit();
  LOKA_VERIFY(NSEqualPoints([f.observed.clip bounds].origin, NSZeroPoint));
  LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) == 0);
  LOKA_VERIFY(!seat.viewport.isValid());
}

void testMacScrollRequestEnd()
{
  ScrollRequestFixture f;
  f.visit();
  f.observe();
  NSScrollView *native = f.native();
  const bool styles = [native respondsToSelector:NSSelectorFromString(@"setScrollerStyle:")];
  if (!styles)
    std::printf("[skip] scroller style switching needs 10.7\n");
  for (int style = 0; style < (styles ? 2 : 1); ++style)
  {
    if (styles)
    {
      setTestScrollerStyle(native, style);
      [native tile];
      LOKA_VERIFY([native scrollerStyle] == style);
    }
    f.post(25, 40);
    f.visit();
    f.result(SCROLL_OK);
    LOKA_VERIFY([native hasHorizontalScroller]);
    LOKA_VERIFY(f.storage.viewport.get().x == 25 && f.storage.viewport.get().y == 40);
    f.postEnd();
    f.visit();
    f.result(SCROLL_OK);
    const NSRect clip = [[native contentView] bounds];
    LOKA_VERIFY(clip.origin.x == 25 && clip.origin.y == f.nativeEnd() && clip.origin.y > 40);
    f.checkPublication(25, f.controller.projection().scrollPositionToLu(clip.origin.y), 0);
  }
}

void testMacScrollRequestEndAfterGrowth()
{
  ScrollRequestFixture f;
  f.visit();
  const CGFloat previousEnd = f.nativeEnd();
  f.postEnd();
  f.node.addChild(new BoxNode(Box().width(600).height(120).props));
  f.visit();
  f.result(SCROLL_OK);
  const CGFloat end = f.nativeEnd();
  LOKA_VERIFY(end > previousEnd && [[f.native() contentView] bounds].origin.y == end);
  const Frame settled = f.storage.viewport.get();
  LOKA_VERIFY(settled.y == f.controller.projection().scrollPositionToLu(end));
  f.node.addChild(new BoxNode(Box().width(600).height(120).props));
  f.visit();
  LOKA_VERIFY(f.nativeEnd() > end && [[f.native() contentView] bounds].origin.y == end);
  LOKA_VERIFY(f.storage.viewport.get() == settled);
}

void testMacScrollRequestEndVerticalOnly()
{
  // As in the Origin heightless pin, the wide document keeps its nonzero X
  // when this visit has no room for a horizontal scroller.
  ScrollRequestFixture f;
  f.visit();
  f.post(25, 40);
  f.visit();
  f.result(SCROLL_OK);
  f.visit(0);
  LOKA_VERIFY(![f.native() hasHorizontalScroller] && f.storage.viewport.get().x == 25);
  f.observe();
  f.postEnd();
  f.visit(0);
  f.result(SCROLL_OK);
  const CGFloat end = f.nativeEnd();
  LOKA_VERIFY(end > 40 && [[f.native() contentView] bounds].origin.y == end);
  f.checkPublication(25, f.controller.projection().scrollPositionToLu(end), 0);
}

/** Records the point before AppKit clamps it. A test can also restrict the
    accepted move to distinguish a native readback from a computed reply. */
@interface LokaEndProbeDocument : NSView
{
  CGFloat requestedY_;
  CGFloat limitY_;
}
- (void)resetRequestedY;
- (CGFloat)requestedY;
- (void)setLimitY:(CGFloat)value;
@end

@implementation LokaEndProbeDocument
- (BOOL)isFlipped
{
  return YES;
}
- (void)resetRequestedY
{
  // A zero request must overwrite this sentinel after the take.
  requestedY_ = -1;
}
- (CGFloat)requestedY
{
  return requestedY_;
}
- (void)setLimitY:(CGFloat)value
{
  limitY_ = value;
}
- (void)scrollPoint:(NSPoint)point
{
  requestedY_ = point.y;
  if (limitY_ > 0 && point.y > limitY_)
    point.y = limitY_;
  [super scrollPoint:point];
}
@end

void testMacScrollRequestEndFractionalReadback()
{
  const int top = 12;
  ScrollRequestFixture f(600, 700, top, RailMetrics(Ratio(), Ratio(5, 4)));
  f.visit();
  NSScrollView *native = f.native();
  NSView *original = [[native documentView] retain];
  LokaEndProbeDocument *probe = [[LokaEndProbeDocument alloc] initWithFrame:[original frame]];
  [native setDocumentView:probe];
  const loka::macos::MacProjection &projection = f.controller.projection();
  // Four adjacent logical heights cover one 5/4 rounding period. Vary the
  // document as well: native chrome affects the clip's residue in that period.
  int height = 160;
  bool mismatch = false;
  BoxNode *extra = new BoxNode(Box().width(40).height(20).props);
  f.node.addChild(extra);
  for (int row = 20; row < 24 && !mismatch; ++row)
  {
    extra->props.height = row;
    for (height = 160; height < 164; ++height)
    {
      f.visit(height);
      const CGFloat end = f.nativeEnd();
      mismatch = projection.scrollOffsetToNative(projection.scrollPositionToLu(end)).pt == end + 1;
      if (mismatch)
        break;
    }
  }
  LOKA_VERIFY(mismatch);
  f.post(25, 40);
  f.visit(height);
  f.result(SCROLL_OK);
  f.observe();
  f.postEnd();
  f.visit(height);
  f.result(SCROLL_OK);
  const CGFloat end = f.nativeEnd();
  const NSPoint settled = [[native contentView] bounds].origin;
  const Frame fact = f.storage.viewport.get();
  LOKA_VERIFY([probe requestedY] == end && settled.y == end);
  LOKA_VERIFY(fact.x == 25 && settled.x == projection.scrollOffsetToNative(25).pt);
  LOKA_VERIFY(fact.y == projection.scrollPositionToLu(settled.y) - top);
  [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification
                                                      object:[native contentView]];
  LOKA_VERIFY(f.storage.viewport.get() == fact);
  for (int i = 0; i < 2; ++i)
  {
    f.visit(height);
    LOKA_VERIFY(NSEqualPoints([[native contentView] bounds].origin, settled));
    LOKA_VERIFY(f.storage.viewport.get() == fact);
  }

  // Start below the limit so only the request hits it, after layout has finished.
  f.post(25, 0);
  f.visit(height);
  f.result(SCROLL_OK);
  LOKA_VERIFY(f.storage.viewport.get().y == 0);
  [probe setLimitY:50];
  f.postEnd();
  f.visit(height);
  f.result(SCROLL_OK);
  LOKA_VERIFY([probe requestedY] == end && [[native contentView] bounds].origin.y == 50);
  f.checkPublication(25, projection.scrollPositionToLu(50) - top, top);
  [native setDocumentView:original];
  [probe release];
  [original release];
}

namespace
{
  void checkNarrowBottomReplay(bool postEnd)
  {
    ScrollRequestFixture f(40, 702, 0, RailMetrics(Ratio(), Ratio(5, 4)));
    f.visit(161);
    f.observe();
    LOKA_VERIFY(![f.native() hasHorizontalScroller]);
    LOKA_VERIFY([[f.native() documentView] frame].size.height == 878);
    LOKA_VERIFY([f.observed.clip bounds].size.height == 161 && f.nativeEnd() == 717);
    if (postEnd)
    {
      f.postEnd();
      f.visit(161);
      f.result(SCROLL_OK);
    }
    else
    {
      [f.observed.clip setBoundsOrigin:NSMakePoint(0, f.nativeEnd())];
      [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification
                                                          object:f.observed.clip];
      LOKA_VERIFY(f.observed.count(ScrollObservation::TAKE) == 0);
    }
    LOKA_VERIFY([f.observed.clip bounds].origin.y == 717 && f.storage.viewport.get().y == 574);
    [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification
                                                        object:f.observed.clip];
    LOKA_VERIFY([f.observed.clip bounds].origin.y == 717 && f.storage.viewport.get().y == 574);
    for (int i = 0; i < 2; ++i)
    {
      f.visit(161);
      LOKA_VERIFY([f.observed.clip bounds].origin.y == 717 && f.storage.viewport.get().y == 574);
    }
  }

  void resetProbeOnRequestTake(void *data)
  {
    ScrollRequestFixture &f = *static_cast<ScrollRequestFixture *>(data);
    if (f.storage.request.get().isNone())
      [(LokaEndProbeDocument *)[f.native() documentView] resetRequestedY];
  }
} // namespace

void testMacScrollRequestEndNarrowReplay()
{
  checkNarrowBottomReplay(true);
}

void testMacScrollNativeDragNarrowReplay()
{
  checkNarrowBottomReplay(false);
}

void testMacScrollRequestEndNarrowResize()
{
  ScrollRequestFixture f(40, 701, 0, RailMetrics(Ratio(), Ratio(5, 4)));
  f.visit(160);
  f.observe();
  f.postEnd();
  f.visit(160);
  f.result(SCROLL_OK);
  LOKA_VERIFY(f.nativeEnd() == 716 && [f.observed.clip bounds].origin.y == 716);
  LOKA_VERIFY(f.storage.viewport.get().y == 573);

  f.observed.events.clear();
  f.visit(162);
  LOKA_VERIFY(f.nativeEnd() == 713);
  LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) == 1);
  for (std::size_t i = 0; i != f.observed.events.size(); ++i)
  {
    const ScrollObservation &event = f.observed.events[i];
    if (event.kind == ScrollObservation::PUBLICATION)
    {
      LOKA_VERIFY(event.posts == NO && event.origin.y == 713);
      LOKA_VERIFY(event.fact.y == 570 && event.fact.height == 130);
    }
  }
  LOKA_VERIFY([f.observed.clip postsBoundsChangedNotifications] == YES);
  [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification object:f.observed.clip];
  LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) == 1);
}

void testMacScrollRequestEndZeroRange()
{
  ScrollRequestFixture f(40, 30);
  f.visit();
  NSScrollView *native = f.native();
  NSView *original = [[native documentView] retain];
  LokaEndProbeDocument *probe = [[LokaEndProbeDocument alloc] initWithFrame:[original frame]];
  [native setDocumentView:probe];
  f.visit();
  f.observe();
  LOKA_VERIFY(f.nativeEnd() < 0);
  f.postEnd();
  f.storage.request.state()->bind(&resetProbeOnRequestTake, &f, false);
  f.visit();
  f.storage.request.state()->unbind(&resetProbeOnRequestTake, &f);
  f.result(SCROLL_OK);
  LOKA_VERIFY(f.observed.count(ScrollObservation::TAKE) == 1 && f.nativeEnd() < 0);
  LOKA_VERIFY([probe requestedY] == 0 && [f.observed.clip bounds].origin.y == 0);
  LOKA_VERIFY(f.storage.viewport.get().y == 0 && f.observed.count(ScrollObservation::PUBLICATION) == 0);
  [native setDocumentView:original];
  [probe release];
  [original release];
}

void testMacScrollRequestBothAxesAndStoppedEcho()
{
  requestAndStoppedEcho(0, false);
  requestAndStoppedEcho(0, true);
  requestAndStoppedEcho(12, false);
  requestAndStoppedEcho(12, true);
}

void testMacScrollRequestMissingDocumentAtApply()
{
  ScrollRequestFixture f;
  f.visit();
  f.observe();
  NSScrollView *native = f.native();
  NSView *document = [[native documentView] retain];
  LOKA_VERIFY(document != nil);
  const BOOL posts = [[native contentView] postsBoundsChangedNotifications];
  const Frame before = f.storage.viewport.get();
  // Consumption follows successful layout and precedes the native apply.
  f.storage.request.state()->bind(&removeDocumentOnRequestTake, &f, false);
  f.post(30, 40);
  f.visit();
  f.storage.request.state()->unbind(&removeDocumentOnRequestTake, &f);
  LOKA_VERIFY([native documentView] == nil);
  f.result(SCROLL_UNAVAILABLE);
  LOKA_VERIFY(f.observed.count(ScrollObservation::TAKE) == 1);
  LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) == 0);
  LOKA_VERIFY(f.storage.viewport.get() == before);
  [native setDocumentView:document];
  [document release];
  [[native contentView] setPostsBoundsChangedNotifications:posts];
}

void testMacScrollRequestSmallDocument()
{
  ScrollRequestFixture f(40, 30);
  f.visit();
  f.observe();
  // Both-axis motion is refused when X is absent, even for a small document.
  const Frame before = f.storage.viewport.get();
  f.post(3000, 3000);
  f.visit();
  f.result(SCROLL_UNAVAILABLE);
  LOKA_VERIFY(f.storage.viewport.get() == before);
  // A Y-only request is admitted and AppKit clamps to zero.
  f.post(0, 3000);
  f.visit();
  f.result(SCROLL_OK);
  const int nativeY = clipOffset(f.native());
  LOKA_VERIFY(nativeY == 0);
  LOKA_VERIFY(f.storage.viewport.get().y == 0);
  LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) == 0);
  [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
  LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) == 0);
  if (!f.observed.count(ScrollObservation::NOTIFICATION))
    std::printf("[skip] no automatic bounds notification observed; synchrony not proven\n");
}

void testMacScrollRequestOriginalMuteAndNativeControl()
{
  ScrollRequestFixture f;
  f.visit();
  f.observe();
  [f.observed.clip setPostsBoundsChangedNotifications:NO];
  f.post(30, 40);
  f.visit();
  f.result(SCROLL_OK);
  f.checkPublication(30, 40, 0);
  LOKA_VERIFY([f.observed.clip postsBoundsChangedNotifications] == NO);
  [f.observed.clip setBoundsOrigin:NSMakePoint(50, 60)];
  [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification object:f.observed.clip];
  LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) == 2);
  LOKA_VERIFY(f.storage.viewport.get().x == 50 && f.storage.viewport.get().y == 60);
}

void testMacScrollRequestAbsentXAndHeightless()
{
  ScrollRequestFixture f(40, 700);
  f.visit();
  f.observe();
  const Frame before = f.storage.viewport.get();
  f.post(30, 0);
  f.visit();
  f.result(SCROLL_UNAVAILABLE);
  LOKA_VERIFY(f.storage.viewport.get() == before);
  f.post(0, 40);
  f.visit();
  f.result(SCROLL_OK);
  f.checkPublication(0, 40, 0);
  ScrollRequestFixture wide;
  wide.visit();
  wide.post(25, 40);
  wide.visit();
  wide.visit(0);
  LOKA_VERIFY(![wide.native() hasHorizontalScroller]);
  LOKA_VERIFY(wide.storage.viewport.get().x == 25);
  wide.post(25, 60);
  wide.visit(0);
  wide.result(SCROLL_OK);
  LOKA_VERIFY(wide.storage.viewport.get().x == 25 && wide.storage.viewport.get().y == 60);
  LOKA_VERIFY([[wide.native() contentView] bounds].origin.x == 25);
}

void testMacScrollRequestRefusedNestedVisit()
{
  // Borrowed endpoints must outlive the nested node and its cancellation.
  ScrollRequestStorage inner;
  ScrollRequestFixture f;
  ScrollViewNode *nested = new ScrollViewNode(ScrollViewProps(inner.viewport).scrollTo(inner.request));
  f.node.addChild(nested);
  inner.request.set(ScrollTarget::Origin(10, 20));
  ScrollTrace::instance().clear();
  f.visit();
  LOKA_VERIFY(inner.request.get().isNone());
  LOKA_VERIFY(inner.viewport.get() == Frame());
  LOKA_VERIFY(!nested->getContext());
  bool refused = false;
  for (std::size_t i = 0; i != ScrollTrace::instance().size(); ++i)
  {
    const loka::app::testing::SettleTraceRow<ScrollTarget, Frame> &row = ScrollTrace::instance().at(i);
    if (row.count == 1 && row.seam[0] == SCROLL_UNAVAILABLE)
      refused = true;
  }
  LOKA_VERIFY(refused);
}

void testMacScrollRequestFirstVisit()
{
  ScrollRequestFixture f;
  LOKA_VERIFY(!f.node.getContext());
  f.post(30, 40);
  f.visit();
  f.result(SCROLL_OK);
  LOKA_VERIFY(f.storage.viewport.get().x == 30 && f.storage.viewport.get().y == 40);
  const int nativeY = clipOffset(f.native());
  LOKA_VERIFY([[f.native() contentView] bounds].origin.x == 30 && nativeY == 40);
}
namespace
{
  class ScrollRoot;
  struct ScrollRootProps : NodePropsBase<ScrollRootProps>
  {
    typedef ScrollRoot NodeType;
    struct TypeTag
    {
    };
    ScrollRequestStorage *storage;
    explicit ScrollRootProps(ScrollRequestStorage *value = 0)
        : storage(value)
    {
    }
    bool operator<(const PropsBase &rhs) const
    {
      return this->storage < static_cast<const ScrollRootProps &>(rhs).storage;
    }
  };
  class ScrollRoot : public StdCompositionBoundaryNodeBase<ScrollRootProps>
  {
  public:
    explicit ScrollRoot(const ScrollRootProps &props)
        : StdCompositionBoundaryNodeBase<ScrollRootProps>(props)
    {
      this->state(this->props.storage->viewport, Frame());
      this->state(this->props.storage->request, ScrollTarget::None());
    }
    virtual void composeNode(NodeComposition &composition)
    {
      composition.declare(
          ScrollView(ScrollViewProps(this->props.storage->viewport).scrollTo(this->props.storage->request))
          << Box().width(400).height(500));
    }
  };
  class ScrollSceneController : public MacScenePlatformController
  {
  public:
    unsigned focusReads;
    bool project;
    explicit ScrollSceneController(NSView *host, bool initialProjection = true)
        : MacScenePlatformController(host, RailMetrics()),
          focusReads(0),
          project(initialProjection)
    {
    }
    virtual void onChange(Node *root, NodeDirtyFlags flags, bool full)
    {
      MacScenePlatformController::onChange(root, this->project ? flags : NODE_DIRTY_NONE, full);
    }
    virtual void onBoundaryApply(Node *root,
                                 BoundaryNode *boundary,
                                 const BoundaryLocalApplyInfo &info,
                                 const PlatformApplyPlan &plan)
    {
      MacScenePlatformController::onBoundaryApply(root, boundary, info, plan);
      if (this->project && (info.hasLayoutWork || plan.hasLayoutWork()))
        this->relayout(0, 0);
    }
    virtual bool readNativeFocus(NodeContext *&out)
    {
      ++this->focusReads;
      out = 0;
      return true;
    }
  };
  class ScrollLogicalWindow : public Window
  {

  public:
    unsigned syncs, admissions, drains;
    ScrollLogicalWindow(ScrollRequestStorage &storage)
        : Window(0, WindowProps().scene(new Scene(Boundary<ScrollRoot>(ScrollRootProps(&storage))))),
          syncs(0),
          admissions(0),
          drains(0)
    {
    }
    virtual ~ScrollLogicalWindow()
    {
      this->unmountSceneForTeardown(*this->scene());
    }
    virtual bool hasLiveScenePlatform() const
    {
      return true;
    }
    virtual void applyNativeVisibility()
    {
      ++this->admissions;
    }
    virtual bool hasPendingScenePlatformSync() const
    {
      return true;
    }
    virtual void synchronizeScenePlatform()
    {
      ++this->syncs;
    }
    virtual void drainNativeRetirements()
    {
      ++this->drains;
    }
  };
  struct ScrollSceneFixture : ScrollRequestHost
  {
    ScrollRequestStorage storage;
    ScrollSceneController controller;
    ScrollLogicalWindow window;
    WindowAdmissionTestApp app;
    unsigned callbacks;
    bool probe, expectRun;
    ScrollSceneFixture()
        : storage(false),
          controller(host),
          window(storage),
          app(window),
          callbacks(0),
          probe(false),
          expectRun(false)
    {
      LOKA_VERIFY(window.scene()->mount(&controller));
      app.flush();
      loka::dsl::testing::SceneTestAccess::updateAttached(*window.scene(), true);
      window.scene()->requestInvalidate(NODE_DIRTY_LAYOUT);
      app.flush();
      while (window.scene()->hasPendingInvalidation())
        LOKA_VERIFY(window.scene()->flushInvalidation());
      storage.viewport.state()->bind(&changed, this, false);
    }
    ~ScrollSceneFixture()
    {
      storage.viewport.state()->unbind(&changed, this);
    }
    static void changed(void *data)
    {
      ScrollSceneFixture &f = *static_cast<ScrollSceneFixture *>(data);
      ++f.callbacks;
      if (!f.probe)
        return;
      LOKA_VERIFY(f.controller.borrowPhase().open());
      LOKA_VERIFY(f.window.scene()->isRunInProgress() == f.expectRun);
      const unsigned syncs = f.window.syncs, drains = f.window.drains;
      const unsigned admissions = f.window.admissions, focus = f.controller.focusReads;
      f.window.scene()->requestInvalidate(NODE_DIRTY_LAYOUT);
      LOKA_VERIFY(!f.window.scene()->flushInvalidation());
      LOKA_VERIFY(!f.window.flushSceneInvalidation());
      f.app.admitAndApplyWindows();
      f.app.reconcileAtCompletion();
      LOKA_VERIFY(f.window.syncs == syncs && f.window.drains == drains);
      LOKA_VERIFY(f.window.admissions == admissions && f.controller.focusReads == focus);
    }
    void ordinaryFlush()
    {
      const unsigned syncs = window.syncs, drains = window.drains;
      const unsigned admissions = window.admissions, focus = controller.focusReads;
      app.flush();
      app.reconcileAtCompletion();
      LOKA_VERIFY(window.syncs > syncs && window.drains > drains);
      LOKA_VERIFY(window.admissions > admissions && controller.focusReads > focus);
      LOKA_VERIFY(!window.scene()->hasPendingInvalidation());
    }
  };
  void sceneBorrow(bool probe)
  {
    ScrollSceneFixture f;
    f.expectRun = true;
    f.probe = probe;
    f.storage.request.set(ScrollTarget::Origin(25, 40));
    while (f.window.scene()->hasPendingInvalidation())
      LOKA_VERIFY(f.window.scene()->flushInvalidation());
    LOKA_VERIFY(f.storage.request.get().isNone());
    LOKA_VERIFY(f.storage.viewport.get().x == 25 && f.storage.viewport.get().y == 40);
    LOKA_VERIFY(f.callbacks == 1);
    f.probe = false;
    f.ordinaryFlush();
  }
  struct MountProbe
  {
    Scene &scene;
    ScrollSceneController &controller;
    unsigned calls;
    MountProbe(Scene &s, ScrollSceneController &c)
        : scene(s),
          controller(c),
          calls(0)
    {
    }
    static void changed(void *data)
    {
      MountProbe &p = *static_cast<MountProbe *>(data);
      ++p.calls;
      LOKA_VERIFY(p.controller.borrowPhase().open() && !p.scene.isRunInProgress());
      p.scene.requestInvalidate(NODE_DIRTY_LAYOUT);
      LOKA_VERIFY(!p.scene.flushInvalidation());
    }
  };
  void deferredMount()
  {
    ScrollRequestStorage storage(false);
    ScrollRequestHost native;
    ScrollSceneController controller(native.host, false);
    ScrollLogicalWindow window(storage);
    WindowAdmissionTestApp app(window);
    LOKA_VERIFY(window.scene()->mount(&controller));
    loka::dsl::testing::SceneTestAccess::updateAttached(*window.scene(), true);
    MountProbe probe(*window.scene(), controller);
    storage.viewport.state()->bind(&MountProbe::changed, &probe, false);
    controller.project = true;
    // Mac onChange projects the mounted tree outside a Scene run as well.
    controller.onChange(loka::dsl::testing::SceneTestAccess::rootNode(*window.scene()), NODE_DIRTY_LAYOUT, false);
    LOKA_VERIFY(probe.calls == 1);
    LOKA_VERIFY(window.scene()->hasPendingInvalidation() && !controller.borrowPhase().open());
    storage.viewport.state()->unbind(&MountProbe::changed, &probe);
    app.flush();
    LOKA_VERIFY(!window.scene()->hasPendingInvalidation());
  }
} // namespace

void testMacScrollRequestSceneBorrow()
{
  sceneBorrow(true);
}
void testMacScrollRequestDeferredMount()
{
  deferredMount();
}
namespace
{
  struct NativeScrollStorage : ScrollRequestStorage
  {
    NodeState<Frame> followingExtent;
    NativeScrollStorage()
        : ScrollRequestStorage(false)
    {
    }
  };
  class NativeScrollRoot;
  struct NativeScrollProps : NodePropsBase<NativeScrollProps>
  {
    typedef NativeScrollRoot NodeType;
    struct TypeTag
    {
    };
    NativeScrollStorage *storage;
    explicit NativeScrollProps(NativeScrollStorage *value = 0)
        : storage(value)
    {
    }
    bool operator<(const PropsBase &rhs) const
    {
      return this->storage < static_cast<const NativeScrollProps &>(rhs).storage;
    }
  };
  class NativeScrollRoot : public StdCompositionBoundaryNodeBase<NativeScrollProps>
  {
  public:
    explicit NativeScrollRoot(const NativeScrollProps &props)
        : StdCompositionBoundaryNodeBase<NativeScrollProps>(props)
    {
      this->state(this->props.storage->viewport, Frame());
      this->state(this->props.storage->request, ScrollTarget::None());
      this->state(this->props.storage->followingExtent, Frame());
    }
    virtual void composeNode(NodeComposition &composition)
    {
      composition.declare(
          VStack() << (ScrollView(ScrollViewProps(this->props.storage->viewport).scrollTo(this->props.storage->request))
                       << Box().width(2000).height(2000))
                   << RectSurface().laidOutExtent(this->props.storage->followingExtent));
    }
  };
  struct NativeScrollProbe
  {
    MacScenePlatformController &controller;
    NativeScrollStorage &storage;
    unsigned visits, following;
    NativeScrollProbe(MacScenePlatformController &c, NativeScrollStorage &s)
        : controller(c),
          storage(s),
          visits(0),
          following(0)
    {
    }
    static void viewport(void *data)
    {
      NativeScrollProbe &p = *static_cast<NativeScrollProbe *>(data);
      ++p.visits;
      LOKA_VERIFY(p.controller.borrowPhase().open());
    }
    static void afterVisit(void *data)
    {
      NativeScrollProbe &p = *static_cast<NativeScrollProbe *>(data);
      ++p.following;
      // This sibling publishes after the ScrollView arm's visit scope has closed.
      LOKA_VERIFY(p.controller.borrowPhase().open());
      LOKA_VERIFY(p.storage.request.get().isNone());
      LOKA_VERIFY(p.storage.viewport.get().x == 30 && p.storage.viewport.get().y == 40);
    }
  };
} // namespace

void testMacScrollRequestPendingLayoutOuterBorrow()
{
  ScrollRequestHost native;
  NativeScrollStorage storage;
  MacScenePlatformController controller(native.host, RailMetrics());
  Scene scene(Boundary<NativeScrollRoot>(NativeScrollProps(&storage)));
  LOKA_VERIFY(scene.mount(&controller));
  loka::dsl::testing::SceneTestAccess::updateAttached(scene, true);
  while (scene.hasPendingInvalidation())
    LOKA_VERIFY(scene.flushInvalidation());
  {
    BorrowScope posting(controller);
    storage.request.set(ScrollTarget::Origin(30, 40));
  }
  LOKA_VERIFY(!storage.request.get().isNone());
  NativeScrollProbe probe(controller, storage);
  storage.viewport.state()->bind(&NativeScrollProbe::viewport, &probe, false);
  storage.followingExtent.state()->bind(&NativeScrollProbe::afterVisit, &probe, false);
  [native.host setFrameSize:NSMakeSize(480, 320)];
  controller.requestRelayout();
  MacScenePlatformController::flushPendingRelayouts();
  LOKA_VERIFY(probe.visits > 0 && probe.following == 1);
  LOKA_VERIFY(storage.request.get().isNone() && !controller.borrowPhase().open());
  storage.viewport.state()->unbind(&NativeScrollProbe::viewport, &probe);
  storage.followingExtent.state()->unbind(&NativeScrollProbe::afterVisit, &probe);
  loka::dsl::testing::SceneTestAccess::unmount(scene);
}

namespace
{
  void shrunkRowScrollRequest(bool removeRange)
  {
    // Keep the existing fixture's zero-sized Box; it has no horizontal claim.
    ScrollRequestFixture f(0, 0);
    StackProps props(STACK_AXIS_ROW);
    props.rowUndeclaredWidth_ = ROW_UNDECLARED_WIDTH_NATURAL;
    StackNode *row = new StackNode(props);
    const int fixedWidth = removeRange ? 40 : 340;
    row->addChild(new BoxNode(Box().width(fixedWidth).height(20).props));
    TextNode *title = new TextNode(
        TextProps("A deliberately very long toolbar title that initially leaves a large horizontal scrolling range"));
    row->addChild(title);
    f.node.addChild(row);
    f.visit();
    f.post(20, 0);
    f.visit();
    f.result(SCROLL_OK);
    LOKA_VERIFY(f.storage.viewport.get().x == 20);
    f.observe();
    const CGFloat oldDocumentWidth = [[f.native() documentView] frame].size.width;
    // Pending request and shrink enter the same real controller visit. No
    // layout helper or context commit is called directly by this pin.
    f.post(3000, 0);
    title->props.blockStyle_ = BlockStyle().truncation(TEXT_TRUNCATION_ELLIPSIS);
    f.visit();
    f.result(removeRange ? SCROLL_UNAVAILABLE : SCROLL_OK);
    MacScrollViewContext *context = static_cast<MacScrollViewContext *>(f.node.getContext());
    const int estimate = fixedWidth + MacSceneLayout::kGap + 1;
    const CGFloat points = f.controller.projection().projectLength(0, estimate).pt;
    const CGFloat clipWidth = [f.native() contentSize].width;
    const int expected = points > clipWidth ? f.controller.projection().scrollPositionToLu(points - clipWidth) : 0;
    LOKA_VERIFY(context->horizontalRange(estimate) == expected);
    LOKA_VERIFY(removeRange ? expected == 0 : expected > 0);
    LOKA_VERIFY(f.storage.viewport.get().x == expected);
    LOKA_VERIFY([[f.native() documentView] frame].size.width == (points > clipWidth ? points : clipWidth));
    LOKA_VERIFY([[f.native() documentView] frame].size.width < oldDocumentWidth);
    LOKA_VERIFY([[f.native() contentView] bounds].origin.x
                == f.controller.projection().scrollOffsetToNative(expected).pt);
    LOKA_VERIFY(f.observed.count(ScrollObservation::TAKE) == 1);
    LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) <= 2);
    LOKA_VERIFY(ScrollTrace::instance().size() == 1);
    const Frame settled = f.storage.viewport.get();
    const unsigned publications = f.observed.count(ScrollObservation::PUBLICATION);
    // A bounded feedback drain through the same visit door must reach idle.
    for (int i = 0; i < 3 && f.controller.hasPendingRelayout(); ++i)
      f.visit();
    LOKA_VERIFY(!f.controller.hasPendingRelayout());
    f.visit();
    [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification
                                                        object:[f.native() contentView]];
    LOKA_VERIFY(f.storage.viewport.get() == settled);
    LOKA_VERIFY(f.observed.count(ScrollObservation::TAKE) == 1);
    LOKA_VERIFY(f.observed.count(ScrollObservation::PUBLICATION) == publications);
    std::printf("[pin] shrunk Row removeRange=%d estimate=%d points=%.2f range=%d takes=1 publications=%u\n",
                removeRange,
                estimate,
                static_cast<double>(points),
                expected,
                publications);
  }
} // namespace

void testMacScrollRequestShrunkRowClamps()
{
  shrunkRowScrollRequest(false);
}

void testMacScrollRequestShrunkRowRemovesRange()
{
  shrunkRowScrollRequest(true);
}
