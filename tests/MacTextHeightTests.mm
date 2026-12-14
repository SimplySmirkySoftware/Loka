#include "MacTextHeightTests.hpp"
#include "support/MacTextVersionFixture.hpp"
#include "support/MacNativeRefusal.hpp"
#include "testing/MacTextVersionTestAccess.hpp"
#include "app/layout/FallbackControlMetrics.hpp"
#include "app/nodes/nestable/LazyList.hpp"
#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

// The Tiger SDK predates backingScaleFactor. The guarded send uses the
// compatibility signature for NSWindow and the matching screen signature here.
@interface NSScreen (LokaTextHeightBackingScale)
- (CGFloat)backingScaleFactor;
@end

namespace
{
  using loka::core::String;
  const char sentence[] = "A short sentence with enough words to span several new rows.";
  const char japanese[] =
      "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e\xe3\x81\xae\xe6\x96\x87\xe7\xab\xa0\xe3\x81\xa7\xe3\x81\x99";

  int Query(const MacScenePlatformController &controller, const TextProps &props, int width)
  {
    int height = -1;
    LOKA_VERIFY(
        controller.queryTextHeight(props.text_->get(), props.resolvedTextStyle(), props.blockStyle_, width, height));
    return height;
  }

  int Minimum(const MacScenePlatformController &controller, const TextStyle &style)
  {
    const int fallback = layout::FallbackControlMetrics::kTextHeight;
    if (!style.declaresFont())
      return fallback;
    NSFont *font = (NSFont *)controller.textFont(style);
    return std::max(
        fallback,
        controller.projection().measurementToLu([font ascender] + std::fabs([font descender]) + [font leading]));
  }

  String InvalidUtf8()
  {
    return String(loka::core::Managed<loka::platform::String>::Wrap(new VersionInvalidUtf8()));
  }

  // The undeclared layout keeps natural alignment. Its minimum height alone
  // cannot distinguish a cell configured with explicit left alignment.
  IMP originalAttributedValue;
  NSTextAlignment draftAlignment;
  id ObserveAlignment(id cell, SEL selector)
  {
    id value = ((id(*)(id, SEL))originalAttributedValue)(cell, selector);
    draftAlignment = [(NSTextFieldCell *)cell alignment];
    return value;
  }

  NSSize OversizeCell(id, SEL, NSRect)
  {
    return NSMakeSize(10, SHRT_MAX - 1);
  }

  NSSize UnrepresentableCell(id, SEL, NSRect)
  {
    return NSMakeSize(10, CGFLOAT_MAX);
  }

  NSSize UnpaddableCell(id, SEL, NSRect)
  {
    return NSMakeSize(10, static_cast<CGFloat>(INT_MAX - 1));
  }

  IMP originalFieldInit, originalPoolInit;
  unsigned fieldInits, poolInits;
  id CountFieldInit(id field, SEL selector, NSRect frame)
  {
    ++fieldInits;
    return ((id(*)(id, SEL, NSRect))originalFieldInit)(field, selector, frame);
  }

  id RefusePoolInit(id pool, SEL selector)
  {
    // Balance the allocated receiver using the pool's normal push/pop pair.
    id initialized = ((id(*)(id, SEL))originalPoolInit)(pool, selector);
    if (++poolInits != 1)
      return initialized;
    [initialized release];
    return nil;
  }

  void VerifyScreenScales()
  {
    NSArray *screens = [NSScreen screens];
    std::vector<CGFloat> scales;
    const char *const labels[] = {"", "x", sentence, japanese};
    const int widths[] = {0, 200, 40, 16};
    const BlockStyle blocks[] = {
        BlockStyle(), BlockStyle(), BlockStyle().wrap(TEXT_WRAP_WORD), BlockStyle().wrap(TEXT_WRAP_CHAR)};
    const TextStyle styles[] = {TextStyle(), FontSize<24>(), Bold};
    const int styleIndices[] = {0, 2, 1, 0};
    int firstHeights[sizeof(labels) / sizeof(labels[0])];
    for (NSUInteger i = 0; i < [screens count]; ++i)
    {
      NSScreen *screen = [screens objectAtIndex:i];
      const CGFloat scale = [screen respondsToSelector:@selector(backingScaleFactor)] ? [screen backingScaleFactor] : 1;
      if (std::find(scales.begin(), scales.end(), scale) != scales.end())
        continue;
      TextVersionFixture f(Text("").props, loka::macos::DefaultRailMetrics());
      NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(20, 20, 160, 120)
                                                     styleMask:0
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO
                                                        screen:screen];
      LOKA_VERIFY(window);
      [window setReleasedWhenClosed:NO];
      [window setContentView:f.root];
      [window orderFront:nil];
      LOKA_VERIFY([f.label() window] == window && [window screen] == screen);
      const CGFloat observed =
          [window respondsToSelector:@selector(backingScaleFactor)] ? [window backingScaleFactor] : 1;
      LOKA_VERIFY(observed == scale);
      for (size_t k = 0; k < sizeof(labels) / sizeof(labels[0]); ++k)
      {
        LOKA_VERIFY((Text(labels[k]) + styles[styleIndices[k]] + blocks[k]).applyPropsToNode(&f.node));
        f.state.width = widths[k];
        const int height = Query(f.controller, f.node.props, widths[k]);
        f.layout();
        std::printf("[height] scale=%g label=%zu width=%d wrap=%d style=%d query=%d leaf=%d\n",
                    static_cast<double>(observed),
                    k,
                    widths[k],
                    blocks[k].hasWrap_ ? static_cast<int>(blocks[k].wrap_) : -1,
                    styleIndices[k],
                    height,
                    f.state.height);
        LOKA_VERIFY(f.state.height == height);
        if (scales.empty())
          firstHeights[k] = height;
        else
          LOKA_VERIFY(height == firstHeights[k]);
      }
      scales.push_back(observed);
      [window orderOut:nil];
      [window close];
      [window release];
    }
    LOKA_VERIFY(!scales.empty());
    std::printf("[scale] screens=");
    for (size_t i = 0; i < scales.size(); ++i)
      std::printf("%s%gx", i ? "," : "", static_cast<double>(scales[i]));
    std::printf("\n");
    if (scales.size() == 1)
      std::printf("[skip] cross-scale: only %gx available\n", static_cast<double>(scales.front()));
  }

  void VerifyLeafRefusal(IMP cellSize)
  {
    TextVersionFixture f((Text(sentence) + BlockStyle().wrap(TEXT_WRAP_WORD)).props);
    typedef loka::dsl::testing::MacTextVersionTestAccess Access;
    f.installRoot();
    f.layout();
    const short height = f.state.height;
    const NSRect frame = [f.label() frame];
    LOKA_VERIFY(height > 0 && Access::version(f.context()).value());
    LOKA_VERIFY(!f.controller.hasPendingRelayout());
    {
      MacNativeRefusal refusal(@selector(cellSizeForBounds:), cellSize);
      f.node.requeueLayoutInputs(NODE_DIRTY_LAYOUT);
      LOKA_VERIFY(f.node.layout(&f.controller, f.state) == f.state.y);
      LOKA_VERIFY(!Access::version(f.context()).value() && ![[f.label() stringValue] length]);
      LOKA_VERIFY(f.state.height == 0 && NSEqualRects([f.label() frame], NSZeroRect));
      LOKA_VERIFY(Node::LayoutInputsCheckpoint(f.node).inputs() & NODE_DIRTY_LAYOUT);
      LOKA_VERIFY(f.controller.hasPendingRelayout());
    }
    f.layout();
    LOKA_VERIFY(f.state.height == height && NSEqualRects([f.label() frame], frame));
    LOKA_VERIFY(Access::version(f.context()).value() && [[f.label() stringValue] length]);
  }

  class MeasuredLabel;
  struct MeasuredLabelProps : NodePropsBase<MeasuredLabelProps>
  {
    typedef MeasuredLabelProps TypeTag;
    typedef MeasuredLabel NodeType;
    explicit MeasuredLabelProps(const char *value = "")
        : label(String::Literal(value))
    {
    }
    bool operator<(const PropsBase &other) const
    {
      return other.propsTypeId() == this->propsTypeId()
             && this->label.compare(static_cast<const MeasuredLabelProps &>(other).label) < 0;
    }
    bool operator!=(const MeasuredLabelProps &other) const
    {
      return !this->label.equals(other.label);
    }
    BlockStyle block() const
    {
      return BlockStyle().wrap(TEXT_WRAP_WORD);
    }
    int lazyHeight(const LazyItemOffer &offer) const
    {
      int height = -1;
      // Initial composition can precede projection. The offer records refusal
      // and the list retries when the mounted scene becomes available.
      if (offer.queryTextHeight(this->label, TextStyle(), this->block(), offer.width, height))
        return height;
      return 1;
    }
    String label;
  };

  class MeasuredLabel : public ComponentNodeWithProps<MeasuredLabelProps>
  {
  public:
    explicit MeasuredLabel(const MeasuredLabelProps &p)
        : ComponentNodeWithProps<MeasuredLabelProps>(p)
    {
    }
    virtual void composeChildren(NodeComposition &composition)
    {
      composition.declare(Text(this->props.label) + this->props.block());
    }
  };
} // namespace

void testMacTextHeightAgreement()
{
  TextVersionFixture f(Text("").props, loka::macos::DefaultRailMetrics());
  NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 500, 500)
                                                 styleMask:0
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
  LOKA_VERIFY(window);
  [window setContentView:f.root];
  VerifyScreenScales();

  const char *const labels[] = {"", "x", "abc", "a\nb", "ab\n", "aa bb cc dd ee", "a\n\nb c", sentence, japanese};
  const int widths[] = {0, 1, 7, 16, 40, 80, 200};
  const TextStyle styles[] = {TextStyle(), FontSize<24>(), Bold};
  const TextWrap wraps[] = {TEXT_WRAP_NONE, TEXT_WRAP_NONE, TEXT_WRAP_CHAR, TEXT_WRAP_WORD};
  for (size_t l = 0; l < sizeof(labels) / sizeof(labels[0]); ++l)
    for (size_t w = 0; w < sizeof(wraps) / sizeof(wraps[0]); ++w)
      for (int ellipsis = 0; ellipsis < 2; ++ellipsis)
        for (int center = 0; center < 2; ++center)
          for (size_t s = 0; s < sizeof(styles) / sizeof(styles[0]); ++s)
          {
            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
            BlockStyle block;
            if (w)
              block.wrap(wraps[w]);
            block.truncation(ellipsis ? TEXT_TRUNCATION_ELLIPSIS : TEXT_TRUNCATION_NONE);
            block.align(center ? TEXT_ALIGN_CENTER : TEXT_ALIGN_LEFT);
            LOKA_VERIFY((Text(labels[l]) + styles[s] + block).applyPropsToNode(&f.node));
            for (size_t i = 0; i < sizeof(widths) / sizeof(widths[0]); ++i)
            {
              f.state.width = static_cast<short>(widths[i]);
              const int height = Query(f.controller, f.node.props, widths[i]);
              LOKA_VERIFY(f.context().layout(&f.controller, f.state) == height && f.state.height == height);
              if (!widths[i] || wraps[w] == TEXT_WRAP_NONE || !*labels[l])
                LOKA_VERIFY(height == Minimum(f.controller, styles[s]));
            }
            [pool release];
          }
  const TextProps wrapped = (Text(sentence) + BlockStyle().wrap(TEXT_WRAP_WORD)).props;
  LOKA_VERIFY(Query(f.controller, wrapped, 40) > Query(f.controller, wrapped, 200));
  originalAttributedValue = [NSTextFieldCell instanceMethodForSelector:@selector(attributedStringValue)];
  {
    MacNativeRefusal observe(@selector(attributedStringValue), (IMP)ObserveAlignment);
    draftAlignment = LOKA_MAC_TEXT_ALIGNMENT_LEFT;
    LOKA_VERIFY(Query(f.controller, Text("x").props, 80) == layout::FallbackControlMetrics::kTextHeight);
    LOKA_VERIFY(draftAlignment == LOKA_MAC_TEXT_ALIGNMENT_NATURAL);
  }
  [window release];
}

void testMacTextHeightRefusals()
{
  TextVersionNativeScope native;
  MacScenePlatformController controller(native.root, RailMetrics());
  const String label = String::Literal("words");
  const TextStyle style;
  const BlockStyle block = BlockStyle().wrap(TEXT_WRAP_WORD);
  int out = -71;
  const loka::macos::MacProjection &projection = controller.projection();
  LOKA_VERIFY(!projection.queryMeasurementToLu(-0.25, out) && out == -71);
  LOKA_VERIFY(!projection.queryMeasurementToLu(std::numeric_limits<CGFloat>::quiet_NaN(), out) && out == -71);
  LOKA_VERIFY(!projection.queryMeasurementToLu(CGFLOAT_MAX, out) && out == -71);
  int rounded = -1;
  LOKA_VERIFY(projection.queryMeasurementToLu(3.25, rounded) && rounded == 4
              && rounded == projection.measurementToLu(3.25));
  LOKA_VERIFY(!controller.queryTextHeight(label, style, block, -1, out) && out == -71);
  LOKA_VERIFY(controller.queryTextHeight(label, style, block, SHRT_MAX, out));
  const int good = out;
  LOKA_VERIFY(!controller.queryTextHeight(label, style, block, SHRT_MAX + 1, out) && out == good);
  LOKA_VERIFY(!controller.queryTextHeight(InvalidUtf8(), style, block, 40, out) && out == good);
  {
    MacNativeRefusal oversized(@selector(cellSizeForBounds:), (IMP)OversizeCell);
    LOKA_VERIFY(!controller.queryTextHeight(label, style, block, 1, out) && out == good);
  }
  if (sizeof(CGFloat) == 8)
  {
    LOKA_VERIFY(projection.queryMeasurementToLu(static_cast<CGFloat>(INT_MAX - 1), rounded) && rounded == INT_MAX - 1);
    MacNativeRefusal unpaddable(@selector(cellSizeForBounds:), (IMP)UnpaddableCell);
    LOKA_VERIFY(!controller.queryTextHeight(label, style, block, 40, out) && out == good);
  }
  MacNativeRefusal unrepresentable(@selector(cellSizeForBounds:), (IMP)UnrepresentableCell);
  LOKA_VERIFY(!controller.queryTextHeight(label, style, block, 40, out) && out == good);
}

void testMacTextHeightLeafRefusal()
{
  VerifyLeafRefusal((IMP)UnrepresentableCell);
  if (sizeof(CGFloat) == 8)
    VerifyLeafRefusal((IMP)UnpaddableCell);
  else
    std::printf("[skip] padding guard: 32-bit CGFloat\n");
}

void testMacTextHeightNilPool()
{
  TextVersionNativeScope native;
  MacScenePlatformController controller(native.root, RailMetrics());
  const String label = String::Literal("short");
  const TextStyle style;
  const BlockStyle block;
  int out = -71;
  originalFieldInit = [NSTextField instanceMethodForSelector:@selector(initWithFrame:)];
  originalPoolInit = [NSAutoreleasePool instanceMethodForSelector:@selector(init)];
  MacNativeRefusal count(@selector(initWithFrame:), (IMP)CountFieldInit, [NSTextField class]);
  fieldInits = poolInits = 0;
  bool answered;
  {
    MacNativeRefusal refuse(@selector(init), (IMP)RefusePoolInit, [NSAutoreleasePool class]);
    answered = controller.queryTextHeight(label, style, block, 80, out);
  }
  LOKA_VERIFY(fieldInits == 0);
  LOKA_VERIFY(poolInits == 1 && !answered && out == -71);
  LOKA_VERIFY(controller.queryTextHeight(label, style, block, 80, out));
  LOKA_VERIFY(fieldInits == 1 && out > 0);
}

void testMacTextHeightPlacedWidth()
{
  TextVersionFixture f(Text("").props, loka::macos::DefaultRailMetrics());
  f.state.x = 1;
  f.state.width = 101;
  const CGFloat originWidth = f.controller.projection().projectLength(0, 101).pt;
  const CGFloat placedWidth = f.controller.projection().projectLength(1, 102).pt;
  LOKA_VERIFY(originWidth == 126 && placedWidth == 127);
  // Find a native wrap boundary with wide and narrow glyphs in the rig's font.
  // 10.9's Lucida Grande needs 'a' (e.g. "W" + 17 "a"); 26.x finds one with 'i'.
  const BlockStyle block = BlockStyle().wrap(TEXT_WRAP_CHAR);
  const char narrowGlyphs[] = {'i', 'a'};
  for (size_t g = 0; g < sizeof(narrowGlyphs); ++g)
    for (int wide = 0; wide <= 12; ++wide)
      for (int narrow = 1; narrow <= 48; ++narrow)
      {
        const std::string text = std::string(wide, 'W') + std::string(narrow, narrowGlyphs[g]);
        LOKA_VERIFY((Text(String::Utf8(text.c_str(), text.size())) + block).applyPropsToNode(&f.node));
        f.layout();
        NSTextFieldCell *cell = [f.label() cell];
        const NSSize atOrigin = [cell cellSizeForBounds:NSMakeRect(0, 0, originWidth, CGFLOAT_MAX)];
        const NSSize atPlacement = [cell cellSizeForBounds:NSMakeRect(0, 0, placedWidth, CGFLOAT_MAX)];
        const int minimum = layout::FallbackControlMetrics::kTextHeight;
        const int expected = std::max(minimum, f.controller.projection().measurementToLu(atOrigin.height) + 2);
        const int placed = std::max(minimum, f.controller.projection().measurementToLu(atPlacement.height) + 2);
        if (expected == placed)
          continue;
        LOKA_VERIFY(expected == f.state.height);
        LOKA_VERIFY(Query(f.controller, f.node.props, 101) == expected);
        return;
      }
  LOKA_VERIFY(false && "no wrapped label distinguished 126 from 127 points");
}

void testMacTextHeightNoSideEffects()
{
  TextVersionFixture f((Text("live wrapped label") + BlockStyle().wrap(TEXT_WRAP_WORD)).props);
  f.installRoot();
  f.layout();
  typedef loka::dsl::testing::MacTextVersionTestAccess Access;
  const MacTextVersion before = Access::version(f.context());
  const NSRect frame = [f.label() frame];
  CGFloat constraint = 0;
  LOKA_VERIFY(before.measure().queryConstraint(constraint));
  LOKA_VERIFY(!f.controller.hasPendingRelayout());
  const TextProps other = (Text(sentence) + FontSize<24>() + BlockStyle().wrap(TEXT_WRAP_WORD)).props;
  LOKA_VERIFY(Query(f.controller, other, 16) > 0);
  int out = -1;
  LOKA_VERIFY(!f.controller.queryTextHeight(InvalidUtf8(), TextStyle(), BlockStyle(), 80, out));
  const MacTextVersion &after = Access::version(f.context());
  LOKA_VERIFY([[f.label() stringValue] isEqualToString:@"live wrapped label"]);
  LOKA_VERIFY(NSEqualRects(frame, [f.label() frame]));
  LOKA_VERIFY(before.value() == after.value() && after.measure().reusable(constraint));
  LOKA_VERIFY(before.measure().extent() == after.measure().extent());
  LOKA_VERIFY(!f.controller.hasPendingRelayout());
}

void testMacTextHeightPaintOnly()
{
  TextVersionNativeScope native;
  MacScenePlatformController controller(native.root, RailMetrics());
  const TextProps plain = (Text(sentence) + BlockStyle().wrap(TEXT_WRAP_WORD)).props;
  const int height = Query(controller, plain, 80);
  TextProps painted = plain;
  painted.textStyle_.color(TEXT_COLOR_RED);
  LOKA_VERIFY(Query(controller, painted, 80) == height);
  painted.textStyle_ = Underline;
  LOKA_VERIFY(Query(controller, painted, 80) == height);
  painted.textStyle_.color(TEXT_COLOR_RED);
  LOKA_VERIFY(Query(controller, painted, 80) == height);
}

void testMacTextHeightLazyList()
{
  using namespace loka::core;
  typedef loka::dsl::testing::SceneTestAccess SceneAccess;
  typedef reservation::SeatNodes<reservation::Nodes<MeasuredLabel, 1, reservation::Nodes<TextNode, 1> > > Seats;
  TextVersionNativeScope native;
  MacScenePlatformController controller(native.root, RailMetrics());
  PushStateTracker tracker;
  ObservableList<MeasuredLabelProps> rows;
  const int width = 80;
  MutableState<Frame> viewport(Frame(0, 0, width, 500));
  tracker.addState(&viewport);
  LOKA_VERIFY(rows.attach(&tracker, 3) == ATTACH_OK);
  const char *const labels[] = {"x", sentence, "last"};
  for (unsigned short i = 0; i < 3; ++i)
    LOKA_VERIFY(rows.insert(i, MeasuredLabelProps(labels[i])) == EDIT_OK);
  Scene scene(LazyList(rows, Seats(), 3).margin(0).viewport(viewport).clone());
  LOKA_VERIFY(scene.mount(&controller));
  SceneAccess::updateAttached(scene, true);
  // A distinct viewport drives a selection under the mounted controller.
  {
    StateTrackerGuard guard(&tracker);
    viewport.set(Frame(0, 0, width, 499));
  }
  for (int pass = 0; pass < 8 && scene.hasPendingInvalidation(); ++pass)
    scene.flushInvalidation();
  LOKA_VERIFY(!scene.hasPendingInvalidation());
  controller.relayout(500, 500);
  NSArray *fields = [native.root subviews];
  LOKA_VERIFY([fields count] == 3);
  CGFloat nextY = 0;
  int heights[3];
  for (unsigned short i = 0; i < 3; ++i)
  {
    NSTextField *field = [fields objectAtIndex:i];
    LOKA_VERIFY([field isKindOfClass:[NSTextField class]]);
    LOKA_VERIFY([[field stringValue] isEqualToString:[NSString stringWithUTF8String:labels[i]]]);
    const MeasuredLabelProps &row = rows.at(i).value;
    LOKA_VERIFY(controller.queryTextHeight(row.label, TextStyle(), row.block(), width, heights[i]));
    const NSRect frame = [field frame];
    LOKA_VERIFY(frame.size.width == width && frame.size.height == heights[i]);
    if (i)
      LOKA_VERIFY(frame.origin.y == nextY);
    nextY = NSMaxY(frame);
  }
  LOKA_VERIFY(heights[1] > heights[0]);
  SceneAccess::unmount(scene);
}

void testMacTextHeightTiming()
{
  TextVersionFixture shortLeaf(Text("short").props);
  TextVersionFixture longLeaf((Text(sentence) + BlockStyle().wrap(TEXT_WRAP_WORD)).props);
  const String labels[] = {shortLeaf.node.props.text_->get(), longLeaf.node.props.text_->get()};
  const BlockStyle blocks[] = {BlockStyle(), longLeaf.node.props.blockStyle_};
  const TextStyle style;
  TextVersionFixture *leaves[] = {&shortLeaf, &longLeaf};
  for (int n = 100; n <= 1000; n *= 10)
    for (int leaf = 0; leaf < 2; ++leaf)
    {
      int failures = 0;
      const CFAbsoluteTime start = CFAbsoluteTimeGetCurrent();
      for (int i = 0; i < n; ++i)
      {
        const int k = i % 2;
        if (leaf)
        {
          TextVersionFixture &f = *leaves[k];
          f.state.width = 200;
          f.state.inputs = NODE_DIRTY_LAYOUT;
          f.context().layout(&f.controller, f.state);
          if (f.state.height <= 0)
            ++failures;
        }
        else
        {
          int out = 0;
          if (!shortLeaf.controller.queryTextHeight(labels[k], style, blocks[k], 200, out))
            ++failures;
        }
      }
      const double elapsed = CFAbsoluteTimeGetCurrent() - start;
      LOKA_VERIFY(failures == 0);
      std::printf("[time] N=%d %s total_ms=%.3f per_query_us=%.3f failures=%d\n",
                  n,
                  leaf ? "mixed_leaf_layout" : "mixed",
                  elapsed * 1000,
                  elapsed * 1000000 / n,
                  failures);
    }
}
