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
  if ([window respondsToSelector:@selector(backingScaleFactor)])
    std::printf("[scale] backing=%g\n", static_cast<double>([window backingScaleFactor]));
  else
    std::printf("[scale] backing=none\n");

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
  originalAttributedValue =
      method_getImplementation(class_getInstanceMethod([NSTextFieldCell class], @selector(attributedStringValue)));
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
  LOKA_VERIFY(!controller.queryTextHeight(label, style, block, -1, out) && out == -71);
  LOKA_VERIFY(controller.queryTextHeight(label, style, block, SHRT_MAX, out));
  const int good = out;
  LOKA_VERIFY(!controller.queryTextHeight(label, style, block, SHRT_MAX + 1, out) && out == good);
  LOKA_VERIFY(!controller.queryTextHeight(InvalidUtf8(), style, block, 40, out) && out == good);
  {
    MacNativeRefusal oversized(@selector(cellSizeForBounds:), (IMP)OversizeCell);
    LOKA_VERIFY(!controller.queryTextHeight(label, style, block, 1, out) && out == good);
  }
  MacNativeRefusal unrepresentable(@selector(cellSizeForBounds:), (IMP)UnrepresentableCell);
  LOKA_VERIFY(!controller.queryTextHeight(label, style, block, 40, out) && out == good);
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
      std::printf("[time] N=%d %s total_ms=%.3f per_query_us=%.3f failures=%d\n",
                  n,
                  leaf ? "mixed_leaf_layout" : "mixed",
                  elapsed * 1000,
                  elapsed * 1000000 / n,
                  failures);
    }
}
