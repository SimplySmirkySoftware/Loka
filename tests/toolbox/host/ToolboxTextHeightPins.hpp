#ifndef LOKA_TEST_TOOLBOX_TEXT_HEIGHT_PINS_HPP
#define LOKA_TEST_TOOLBOX_TEXT_HEIGHT_PINS_HPP

#include "app/nodes/nestable/LazyList.hpp"
#include "support/LokaAllocFailure.hpp"
#include "support/PropsReconciliation.hpp"

namespace
{
  using namespace loka::core;

  void sweepTextHeight(ToolboxScenePlatformController &controller, const TextStyle &style, const BlockStyle &block)
  {
    const char *labels[] = {"", "x", "abc", "a\nb", "ab\n", "aa bb cc", "a\n\nb c"};
    for (unsigned i = 0; i < sizeof(labels) / sizeof(labels[0]); ++i)
    {
      const String label(labels[i]);
      TextDefinitionWithAttr definition = Text(label) + style + block;
      TextNode leaf(definition.props);
      ToolboxTextContext context(&leaf, &controller);
      for (short width = 0; width <= 40; ++width)
      {
        LayoutState seat;
        seat.width = width;
        seat.lineHeight = ToolboxLayoutMetrics::kRootLineHeight;
        context.layout(&controller, seat);
        int answer = -1;
        LOKA_VERIFY(controller.queryTextHeight(label, style, block, width, answer));
        LOKA_VERIFY(answer > 0 && answer == seat.y);
        int painted = -1;
        LOKA_VERIFY(controller.queryTextHeight(label, style + Red, block, width, painted) && painted == answer);
      }
    }
  }

  void heightAgreement()
  {
    ToolboxWindow window;
    ToolboxScenePlatformController controller(&window);
    const TextStyle styles[] = {TextStyle(), SizeOf(12), SizeOf(12) + Bold};
    const TextWrap wraps[] = {TEXT_WRAP_NONE, TEXT_WRAP_CHAR, TEXT_WRAP_WORD};
    for (unsigned s = 0; s < 3; ++s)
      for (unsigned w = 0; w < 3; ++w)
      {
        BlockStyle block;
        block.wrap(wraps[w]);
        sweepTextHeight(controller, styles[s], block);
        sweepTextHeight(controller, styles[s], block.truncation(TEXT_TRUNCATION_ELLIPSIS));
      }
    // Fake advances are 4 px at size 12 and 5 px when bold. Native pitch is 12 + 3 + 2.
    int out = -1;
    const String label("abc");
    const BlockStyle wrap = BlockStyle().wrap(TEXT_WRAP_CHAR);
    LOKA_VERIFY(controller.queryTextHeight(label, styles[0], wrap, 8, out) && out == 32);
    LOKA_VERIFY(controller.queryTextHeight(label, styles[1], wrap, 8, out) && out == 34);
    LOKA_VERIFY(controller.queryTextHeight(label, styles[2], wrap, 8, out) && out == 51);
    LOKA_VERIFY(controller.queryTextHeight(label, styles[0], BlockStyle(), SHRT_MAX, out) && out == 18);
    // Width zero does not wrap on Toolbox: an embedded or trailing newline keeps one line.
    const char *newlines[] = {"a\nb", "ab\n"};
    for (unsigned i = 0; i < 2; ++i)
    {
      LOKA_VERIFY(controller.queryTextHeight(String(newlines[i]), styles[0], wrap, 0, out) && out == 18);
      LOKA_VERIFY(controller.queryTextHeight(String(newlines[i]), styles[1], wrap, 0, out) && out == 17);
    }
    // Four characters fit: CHAR makes two lines; WORD moves both "bb" and "cc".
    LOKA_VERIFY(controller.queryTextHeight(String("aa bb cc"), styles[1], wrap, 16, out) && out == 34);
    LOKA_VERIFY(controller.queryTextHeight(String("aa bb cc"), styles[1], BlockStyle().wrap(TEXT_WRAP_WORD), 16, out)
                && out == 51);
  }

  void checkRestored(GrafPtr caller, GrafPtr window)
  {
    GrafPtr current = 0;
    GetPort(&current);
    LOKA_VERIFY(current == caller);
    LOKA_VERIFY(window->txFont == 9 && window->txSize == 21 && window->txFace == italic);
  }

  void heightRefusals()
  {
    ToolboxWindow window, caller;
    HostPortScope port(caller.window());
    ToolboxScenePlatformController controller(&window), portless(0);
    window.port.txFont = 9;
    window.port.txSize = 21;
    window.port.txFace = italic;
    const String label(std::string(64, 'x'));
    const TextStyle style = SmallLabel + Bold;
    const BlockStyle wrap = BlockStyle().wrap(TEXT_WRAP_CHAR);
    int out = -7;
    const int invalid[] = {-1, SHRT_MAX + 1};
    for (unsigned i = 0; i < 2; ++i)
    {
      const int fonts = toolbox_host::fonts;
      LOKA_VERIFY(!controller.queryTextHeight(label, style, wrap, invalid[i], out) && out == -7);
      LOKA_VERIFY(toolbox_host::fonts == fonts);
      checkRestored(caller.window(), window.window());
    }
    LOKA_VERIFY(!portless.queryTextHeight(label, style, wrap, 4, out) && out == -7);
    checkRestored(caller.window(), window.window());
    // An in-scope refusal at a changed size also borrows no busy cursor.
    const int refusalEntries = controller.cursorOwner()->outerEntries;
    loka::core::testing::failLokaAllocRaw("TextLineBreaker", "Table", 1);
    LOKA_VERIFY(!controller.queryTextHeight(label, style, wrap, 4, out) && out == -7);
    LOKA_VERIFY(loka::core::testing::lokaAllocMatchingAttempts() == 1);
    LOKA_VERIFY(controller.cursorOwner()->outerEntries == refusalEntries);
    loka::core::testing::allowLokaAllocRaw();
    checkRestored(caller.window(), window.window());
    LOKA_VERIFY(!controller.queryTextHeight(String(std::string(2400, 'x')), style, wrap, 4, out) && out == -7);
    checkRestored(caller.window(), window.window());

    // A native pitch outside 1..SHRT_MAX refuses an unwrapped, explicitly sized leaf and the query alike.
    const int pitches[] = {-1, 0, SHRT_MAX + 1};
    for (unsigned i = 0; i < 3; ++i)
    {
      // Fake pitch = size 12 + (3 + extraDescent) + leading 2.
      toolbox_host::extraDescent = static_cast<short>(pitches[i] - 17);
      const TextStyle sized = SizeOf(12);
      LOKA_VERIFY(!controller.queryTextHeight(String("x"), sized, BlockStyle(), 40, out) && out == -7);
      checkRestored(caller.window(), window.window());
      TextDefinitionWithAttr definition = Text(String("x")) + sized;
      TextNode leaf(definition.props);
      ToolboxTextContext context(&leaf, &controller);
      LayoutState seat;
      seat.width = 40;
      seat.lineHeight = ToolboxLayoutMetrics::kRootLineHeight;
      LOKA_VERIFY(context.layout(&controller, seat) == 0 && seat.y == 0);
      checkRestored(caller.window(), window.window());
    }
    // The largest representable pitch is still an answer, for the query and the leaf alike,
    // unwrapped and through the wrapped count and height guards.
    toolbox_host::extraDescent = static_cast<short>(SHRT_MAX - 17);
    for (unsigned wrapped = 0; wrapped < 2; ++wrapped)
    {
      const BlockStyle maxBlock = wrapped ? BlockStyle().wrap(TEXT_WRAP_CHAR) : BlockStyle();
      LOKA_VERIFY(controller.queryTextHeight(String("x"), SizeOf(12), maxBlock, 40, out) && out == SHRT_MAX);
      out = -7;
      TextDefinitionWithAttr definition = Text(String("x")) + SizeOf(12) + maxBlock;
      TextNode leaf(definition.props);
      ToolboxTextContext context(&leaf, &controller);
      LayoutState seat;
      seat.width = 40;
      seat.lineHeight = ToolboxLayoutMetrics::kRootLineHeight;
      LOKA_VERIFY(context.layout(&controller, seat) == 40 && seat.y == SHRT_MAX);
      checkRestored(caller.window(), window.window());
    }
    toolbox_host::extraDescent = 0;

    // A size-changing query borrows no busy cursor; the same leaf layout outside a batch does (positive control).
    {
      const int entries = controller.cursorOwner()->outerEntries;
      LOKA_VERIFY(controller.queryTextHeight(label, style, wrap, 40, out));
      out = -7;
      LOKA_VERIFY(!controller.queryTextHeight(label, style, wrap, -1, out) && out == -7);
      LOKA_VERIFY(controller.cursorOwner()->outerEntries == entries);
      TextDefinitionWithAttr definition = Text(label) + style + wrap;
      TextNode leaf(definition.props);
      ToolboxTextContext context(&leaf, &controller);
      LayoutState seat;
      seat.width = 40;
      seat.lineHeight = ToolboxLayoutMetrics::kRootLineHeight;
      context.layout(&controller, seat);
      LOKA_VERIFY(controller.cursorOwner()->outerEntries > entries);
      checkRestored(caller.window(), window.window());
    }
    loka::core::testing::failLokaAllocRaw("ToolboxPlainText", "Lines", 1);
    LOKA_VERIFY(controller.queryTextHeight(label, style, wrap, 4, out) && out == 64 * 14);
    LOKA_VERIFY(loka::core::testing::lokaAllocMatchingAttempts() == 0);
    checkRestored(caller.window(), window.window());
    // The same hook must fire on a real wrapped leaf.
    {
      TextDefinitionWithAttr definition = Text(label) + style + wrap;
      TextNode leaf(definition.props);
      ToolboxTextContext context(&leaf, &controller);
      LayoutState seat;
      seat.width = 4;
      seat.lineHeight = ToolboxLayoutMetrics::kRootLineHeight;
      LOKA_VERIFY(context.layout(&controller, seat) == 0 && loka::core::testing::lokaAllocMatchingAttempts() == 1);
    }
    loka::core::testing::allowLokaAllocRaw();
  }
  class LabelRow;
  struct LabelProps : NodePropsBase<LabelProps>
  {
    typedef LabelRow NodeType;
    struct TypeTag
    {
    };
    String label;
    explicit LabelProps(const char *value = "")
        : label(value)
    {
    }
    bool operator<(const PropsBase &other) const
    {
      return this->label.compare(static_cast<const LabelProps &>(other).label) < 0;
    }
    static BlockStyle block()
    {
      return BlockStyle().wrap(TEXT_WRAP_CHAR);
    }
    int lazyHeight(const LazyItemOffer &offer) const
    {
      int height;
      return offer.queryTextHeight(this->label, TextStyle(), block(), offer.width - 16, height) ? height + 16 : 1;
    }
  };
  class LabelRow : public ComponentNodeWithProps<LabelProps>
  {
  public:
    explicit LabelRow(const LabelProps &p)
        : ComponentNodeWithProps<LabelProps>(p)
    {
    }
    virtual void composeChildren(NodeComposition &c)
    {
      c.declare(Box().padding(8) << (Text(this->props.label) + LabelProps::block()));
    }
  };
  Node *findProps(Node *node, const void *type)
  {
    if (node->propsTypeId() == type)
      return node;
    if (INestable *parent = node->asNestable())
      for (Node *child = parent->childrenHead(); child; child = child->nextInComposition)
        if (Node *found = findProps(child, type))
          return found;
    return 0;
  }

  void measuredRows()
  {
    PushStateTracker tracker;
    ObservableList<LabelProps> list;
    LOKA_VERIFY(list.attach(&tracker, 2) == ATTACH_OK);
    LOKA_VERIFY(list.insert(0, LabelProps("abcdefghijklmnopqrstuvwx")) == EDIT_OK);
    LOKA_VERIFY(list.insert(1, LabelProps("end")) == EDIT_OK);
    MutableState<Frame> viewport(Frame(0, 0, 100, 100));
    typedef reservation::Nodes<LabelRow, 2, reservation::Nodes<BoxNode, 2, reservation::Nodes<TextNode, 2> > > Nodes;
    typedef LazyListDefinition<LabelProps> List;
    List rows = LazyList(list, reservation::SeatNodes<Nodes>(), 2).viewport(viewport);

    typedef PropsReconciliationSupport::Tree<List> Tree;
    PropsReconciliationSupport::Props<List> props(&rows);
    ToolboxWindow native;
    HostPortScope port(native.window());
    SceneController controller(native);
    Scene scene((Boundary<Tree>(props)));
    LOKA_VERIFY(scene.mount(&controller));
    loka::dsl::testing::SceneTestAccess::updateAttached(scene, true);
    scene.requestInvalidate(NODE_DIRTY_LAYOUT);
    PropsReconciliationSupport::settle(scene);
    Node *root = PropsReconciliationSupport::root(scene);
    LayoutState seat = controller.layoutBounds();
    seat.lineHeight = ToolboxLayoutMetrics::kRootLineHeight;
    LayoutNode(root, seat, &controller, 0);
    Node *first = findProps(root, LabelProps::staticTypeId());
    LOKA_VERIFY(first && first->nextInComposition);
    Node *a = findProps(first, TextProps::staticTypeId());
    Node *b = findProps(first->nextInComposition, TextProps::staticTypeId());
    LOKA_VERIFY(a && b && a->getContext() && b->getContext());
    const Rect ra = loka::testing::ToolboxTextContextAccess::rect(*static_cast<ToolboxTextContext *>(a->getContext()));
    const Rect rb = loka::testing::ToolboxTextContextAccess::rect(*static_cast<ToolboxTextContext *>(b->getContext()));
    int height = -1;
    LOKA_VERIFY(controller.queryTextHeight(list.at(0).value.label, TextStyle(), LabelProps::block(), 100 - 16, height));
    LOKA_VERIFY(height == 32 && ra.bottom - ra.top == height && ra.right - ra.left == 84);
    LOKA_VERIFY(ra.left == 8 && ra.top == 8 && rb.top == ra.bottom + 16 && rb.bottom - rb.top == 18);
    loka::dsl::testing::SceneTestAccess::unmount(scene);
  }
} // namespace
#endif
