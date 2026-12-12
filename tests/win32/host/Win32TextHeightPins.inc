#include "support/PropsReconciliation.hpp"
#include "app/nodes/nestable/LazyList.hpp"
#include "app/layout/CanvasLayout.hpp"
namespace
{
  bool checkedTextHeight(Win32ScenePlatformController &controller,
                         HostWindow &root,
                         const String &label,
                         const TextStyle &style,
                         const BlockStyle &block,
                         int width,
                         int &out)
  {
    const int acquisitions = win32_host::acquisitions;
    const int releases = win32_host::releases;
    const int before = out;
    HFONT original = root.dc.font;
    const bool answered = controller.queryTextHeight(label, style, block, width, out);
    LOKA_VERIFY(win32_host::acquisitions - acquisitions == win32_host::releases - releases);
    LOKA_VERIFY(win32_host::borrowedDCs[&root.dc] == 0 && root.dc.font == original);
    LOKA_VERIFY(answered || out == before);
    return answered;
  }

  void sweepTextHeight(Win32ScenePlatformController &controller,
                       HostWindow &root,
                       const char *label,
                       const TextStyle &style,
                       const BlockStyle &block,
                       int &largest)
  {
    const String value(label);
    TextProps props(label);
    props.textStyle_ = style;
    props.blockStyle_ = block;
    TextNode node(props);
    Win32TextContext *leaf = new Win32TextContext(&controller, &root, 0, 0, 40, 20, &node);
    node.setContext(leaf);
    const bool wrapped = block.hasWrap_ && block.wrap_ != TEXT_WRAP_NONE
                         && !(block.hasTruncation_ && block.truncation_ == TEXT_TRUNCATION_ELLIPSIS);
    for (short width = 0; width <= 40; ++width)
    {
      int answer = -1;
      LOKA_VERIFY(checkedTextHeight(controller, root, value, style, block, width, answer));
      for (short x = 0; x <= (wrapped ? 7 : 0); ++x)
      {
        LayoutState seat;
        seat.width = width;
        seat.x = x;
        const int height = leaf->layout(&controller, seat);
        LOKA_VERIFY(height == seat.height && height > 0);
        LOKA_VERIFY(x != 0 || height == answer);
        largest = std::max(largest, std::abs(height - answer));
        // At 120 dpi, 5 lu is 8 px at zero but 7 px at x=1.
        if (controller.displayScale().dpi() == 120 && width == 5 && x == 1 && std::strcmp(label, "abc") == 0
            && block.wrap_ == TEXT_WRAP_CHAR && !style.declaresFont())
          LOKA_VERIFY(answer == 25 && height == 33);
      }
      win32_host::events.clear();
      win32_host::dirtySubtrees.clear();
    }
  }

  class WinHeightRow;
  struct WinHeightProps : NodePropsBase<WinHeightProps>
  {
    typedef WinHeightRow NodeType;
    struct TypeTag
    {
    };
    String label;
    explicit WinHeightProps(const char *value = "")
        : label(value)
    {
    }
    bool operator<(const PropsBase &other) const
    {
      return this->label.compare(static_cast<const WinHeightProps &>(other).label) < 0;
    }
    static BlockStyle block()
    {
      return BlockStyle().wrap(TEXT_WRAP_CHAR);
    }
    int lazyHeight(const LazyItemOffer &offer) const
    {
      int height = 0;
      return offer.queryTextHeight(this->label, TextStyle(), block(), offer.width, height) ? height : 1;
    }
  };
  class WinHeightRow : public ComponentNodeWithProps<WinHeightProps>
  {
  public:
    explicit WinHeightRow(const WinHeightProps &p)
        : ComponentNodeWithProps<WinHeightProps>(p)
    {
    }
    virtual void composeChildren(NodeComposition &c)
    {
      c.declare(Text(this->props.label) + WinHeightProps::block());
    }
  };
  class HeightRowTraversal : public IPlatformLayoutTraversal
  {
  public:
    explicit HeightRowTraversal(Win32ScenePlatformController &controller)
        : controller_(controller)
    {
    }
    virtual int layoutChild(Node *child, const LayoutState &state)
    {
      TextNode *text = child->asNestable()->childrenHead()->asTextNode();
      LOKA_VERIFY(text && !text->getContext());
      Win32TextContext *leaf = new Win32TextContext(
          &this->controller_, this->controller_.rootHwnd(), state.x, state.y, state.width, state.height, text);
      text->setContext(leaf);
      LayoutState seat = state;
      const int bottom = leaf->layout(&this->controller_, seat);
      LOKA_VERIFY(state.width == 8 && seat.height == state.height && bottom == state.y + state.height);
      return bottom;
    }
    virtual void setLayoutResultY(short) {}
    virtual short layoutResultY() const
    {
      return 0;
    }

  private:
    Win32ScenePlatformController &controller_;
  };

  void pinMeasuredWinRows(Win32ScenePlatformController &controller)
  {
    PushStateTracker tracker;
    ObservableList<WinHeightProps> list;
    LOKA_VERIFY(list.attach(&tracker, 2) == ATTACH_OK);
    LOKA_VERIFY(list.insert(0, WinHeightProps("abc")) == EDIT_OK);
    LOKA_VERIFY(list.insert(1, WinHeightProps("x")) == EDIT_OK);
    MutableState<Frame> viewport(Frame(0, 0, 8, 80));
    typedef reservation::Nodes<WinHeightRow, 2, reservation::Nodes<TextNode, 2> > Nodes;
    typedef LazyListDefinition<WinHeightProps> List;
    List rows = LazyList(list, reservation::SeatNodes<Nodes>(), 2).viewport(viewport);
    typedef PropsReconciliationSupport::Tree<List> Tree;
    PropsReconciliationSupport::Props<List> props(&rows);
    Scene scene((Boundary<Tree>(props)));
    LOKA_VERIFY(scene.mount(&controller));
    loka::dsl::testing::SceneTestAccess::updateAttached(scene, true);
    scene.requestInvalidate(NODE_DIRTY_LAYOUT);
    PropsReconciliationSupport::settle(scene);
    Node *node = PropsReconciliationSupport::root(scene);
    while (node && !node->asCanvasNode())
      node = node->asNestable() ? node->asNestable()->childrenHead() : 0;
    LOKA_VERIFY(node && node->asCanvasNode()->childrenCount() == 2);
    HeightRowTraversal traversal(controller);
    LayoutState seat;
    seat.width = 8;
    const size_t start = win32_host::windows.size();
    LOKA_VERIFY(layout::CanvasPlatformLayoutHandler().layoutNode(node, seat, &traversal) == 55);
    LOKA_VERIFY(win32_host::windows.size() == start + 2);
    const RECT &first = win32_host::windows[start]->rect;
    const RECT &second = win32_host::windows[start + 1]->rect;
    LOKA_VERIFY(first.top == 0 && first.bottom == 34 && second.top == first.bottom && second.bottom == 55);
    loka::dsl::testing::SceneTestAccess::unmount(scene);
  }

  class HeightLabelState : public State<String>
  {
  public:
    explicit HeightLabelState(unsigned &reads)
        : State<String>(String("ab")),
          reads_(reads)
    {
    }
    virtual String get() const
    {
      ++this->reads_;
      return State<String>::get();
    }

  private:
    unsigned &reads_;
  };

  void pinHeightReadOrder(HostWindow &root)
  {
    Win32ScenePlatformController controller;
    controller.rootHwnd_ = &root;
    unsigned reads = 0;
    HeightLabelState label(reads);
    TextProps props(&label);
    props.blockStyle_.wrap(TEXT_WRAP_CHAR);
    props.textStyle_ = Italic;
    TextNode node(props);
    Win32TextContext *leaf = new Win32TextContext(&controller, &root, 0, 0, 8, 20, &node);
    node.setContext(leaf);
    LayoutState seat;
    seat.width = 8;
    const unsigned before = reads;
    win32_host::failMetrics = true;
    LOKA_VERIFY(leaf->layout(&controller, seat) == 0 && reads == before);
    win32_host::failMetrics = false;
    node.props.textStyle_ = TextStyle();
    win32_host::failDC = true;
    LOKA_VERIFY(leaf->layout(&controller, seat) == 0 && reads == before);
    win32_host::failDC = false;
    LOKA_VERIFY(leaf->layout(&controller, seat) == 21 && reads == before + 1);
  }

  void refuseHeightRelease(void *argument)
  {
    using namespace win32_host;
    int &remaining = *static_cast<int *>(argument);
    if (--remaining == 0)
      refuseRelease = true;
    else
      pressHook.arm(PRESS_GET_DC, refuseHeightRelease, argument);
  }

  void pinHeightRelease(Win32ScenePlatformController &controller,
                        HostWindow &root,
                        const TextStyle &style,
                        const BlockStyle &block,
                        int borrow)
  {
    using namespace win32_host;
    TextProps props("abc");
    props.textStyle_ = style;
    props.blockStyle_ = block;
    TextNode node(props);
    Win32TextContext *leaf = new Win32TextContext(&controller, &root, 0, 0, 8, 20, &node);
    node.setContext(leaf);
    int remaining = borrow;
    int attempts = releaseAttempts;
    int answer = -7;
    pressHook.arm(PRESS_GET_DC, refuseHeightRelease, &remaining);
    LOKA_VERIFY(!controller.queryTextHeight(String("abc"), style, block, 8, answer) && answer == -7);
    LOKA_VERIFY(releaseAttempts == attempts + borrow && borrowedDCs[&root.dc] == 1);
    refuseRelease = false;
    LOKA_VERIFY(ReleaseDC(&root, &root.dc));

    remaining = borrow;
    attempts = releaseAttempts;
    LayoutState seat;
    seat.width = 8;
    pressHook.arm(PRESS_GET_DC, refuseHeightRelease, &remaining);
    LOKA_VERIFY(leaf->layout(&controller, seat) == 0 && seat.height == 0);
    HWND window = leaf->hwnd();
    LOKA_VERIFY(releaseAttempts == attempts + borrow && borrowedDCs[&window->dc] == 1);
    refuseRelease = false;
    LOKA_VERIFY(ReleaseDC(window, &window->dc));
  }

  void pinTextHeight()
  {
    using namespace win32_host;
    unsigned requests = 0;
    RecordingMeasurementController controller(requests);
    HostWindow root = HostWindow();
    HostFont original = {6, 2, 0, 3};
    root.dc.font = &original;
    controller.rootHwnd_ = &root;
    const TextStyle styles[] = {TextStyle(), FontSize<24>(), Italic};
    const TextWrap wraps[] = {TEXT_WRAP_NONE, TEXT_WRAP_NONE, TEXT_WRAP_CHAR, TEXT_WRAP_WORD};
    const TextTruncation truncations[] = {TEXT_TRUNCATION_NONE, TEXT_TRUNCATION_CLIP, TEXT_TRUNCATION_ELLIPSIS};
    const char *labels[] = {"", "x", "abc", "a\nb", "ab\n", "aa bb cc", "a\n\nb c"};
    const BlockStyle wrap = BlockStyle().wrap(TEXT_WRAP_CHAR);
    const String value("abc");
    int answer = -7;
    const int acquired = acquisitions, restored = restoreAttempts;
    restoreFont = &original;
    LOKA_VERIFY(checkedTextHeight(controller, root, value, Italic, wrap, 8, answer) && answer == 89);
    LOKA_VERIFY(acquisitions == acquired + 3 && restoreAttempts == restored + 3);
    refusedRestores = 1;
    answer = -7;
    LOKA_VERIFY(!controller.queryTextHeight(value, Italic, BlockStyle(), 8, answer));
    LOKA_VERIFY(refusedRestores == 0 && answer == -7 && borrowedDCs[&root.dc] == 0);
    root.dc.font = &original; // The fake persists the selection after ReleaseDC.
    // Refuse the final SelectObject in the wrapped query, the rectangle font restore.
    const int beforeSelections = selections;
    LOKA_VERIFY(checkedTextHeight(controller, root, value, Italic, wrap, 8, answer));
    refuseSelection = selections + (selections - beforeSelections);
    answer = -7;
    LOKA_VERIFY(!controller.queryTextHeight(value, Italic, wrap, 8, answer));
    LOKA_VERIFY(selections == refuseSelection && answer == -7 && borrowedDCs[&root.dc] == 0);
    refuseSelection = 0;
    root.dc.font = &original;
    restoreFont = 0;
    LOKA_VERIFY(checkedTextHeight(controller, root, String("a\nb"), styles[0], wrap, 0, answer) && answer == 34);
    LOKA_VERIFY(checkedTextHeight(controller, root, String("ab\n"), styles[0], wrap, 0, answer) && answer == 34);
    LOKA_VERIFY(checkedTextHeight(controller, root, value, Italic, BlockStyle(), SHRT_MAX, answer) && answer == 27);
    LOKA_VERIFY(checkedTextHeight(controller, root, value, styles[0], BlockStyle(), 0, answer) && answer == 20);
    LOKA_VERIFY(checkedTextHeight(controller, root, value, Italic + Red, wrap, 8, answer) && answer == 89);

    LOKA_VERIFY(checkedTextHeight(
                    controller, root, value, Italic, BlockStyle(wrap).truncation(TEXT_TRUNCATION_ELLIPSIS), 8, answer)
                && answer == 27);
    // Two generated lines exceed the representable layout advance.
    HFONT large = controller.fallbackFont(Italic);
    const int leading = large->leading;
    large->leading = SHRT_MAX / 2;
    LOKA_VERIFY(!checkedTextHeight(controller, root, String("a\nb"), Italic, wrap, 0, answer));
    large->leading = SHRT_MAX - large->ascent - large->descent;
    LOKA_VERIFY(checkedTextHeight(controller, root, value, Italic, BlockStyle(), 8, answer) && answer == SHRT_MAX);
    {
      TextNode node((Text("abc") + Italic).props);
      Win32TextContext *leaf = new Win32TextContext(&controller, &root, 0, 0, 8, 20, &node);
      node.setContext(leaf);
      LayoutState seat;
      seat.width = 8;
      LOKA_VERIFY(leaf->layout(&controller, seat) == SHRT_MAX && seat.height == SHRT_MAX);
    }
    large->leading = leading;

    LOKA_VERIFY(!checkedTextHeight(controller, root, value, Italic, wrap, -1, answer));
    LOKA_VERIFY(!checkedTextHeight(controller, root, value, Italic, wrap, SHRT_MAX + 1, answer));
    controller.rootHwnd_ = 0;
    LOKA_VERIFY(!checkedTextHeight(controller, root, value, Italic, wrap, 8, answer));
    controller.rootHwnd_ = &root;
    failDC = true;
    LOKA_VERIFY(!checkedTextHeight(controller, root, value, Italic, wrap, 8, answer));
    // The null-font minimum does not need a DC.
    LOKA_VERIFY(checkedTextHeight(controller, root, value, styles[0], BlockStyle(), 8, answer) && answer == 20);
    failDC = false;
    failMetrics = true;
    LOKA_VERIFY(!checkedTextHeight(controller, root, value, Italic, wrap, 8, answer));
    failMetrics = false;
    // The query converts nothing itself; like the leaf, an unwrapped label keeps its minimum.
    failConversion = true;
    LOKA_VERIFY(checkedTextHeight(controller, root, value, styles[0], BlockStyle(), 8, answer) && answer == 20);
    failConversion = false;
    failDrawText = true;
    LOKA_VERIFY(!checkedTextHeight(controller, root, value, Italic, wrap, 8, answer));
    failDrawText = false;
    loka::core::testing::failLokaAllocRaw("Win32AttributedText", "Break", 1);
    LOKA_VERIFY(!checkedTextHeight(controller, root, value, Italic, wrap, 8, answer));
    loka::core::testing::allowLokaAllocRaw();

    {
      const String embedded(std::string("a\0b", 3));
      LOKA_VERIFY(!checkedTextHeight(controller, root, embedded, styles[0], wrap, 40, answer));
      Win32ScenePlatformController leafController;
      leafController.rootHwnd_ = &root;
      TextNode node((Text(embedded) + wrap).props);
      Win32TextContext *leaf = new Win32TextContext(&leafController, &root, 0, 0, 40, 20, &node);
      node.setContext(leaf);
      LayoutState seat;
      seat.width = 40;
      LOKA_VERIFY(leaf->layout(&leafController, seat) == 0 && seat.height == 0);
    }

    TextNode live((Text("live text") + wrap).props);
    Win32TextContext *leaf = new Win32TextContext(&controller, &root, 0, 0, 12, 20, &live);
    live.setContext(leaf);
    LayoutState seat;
    seat.width = 12;
    const int advance = leaf->layout(&controller, seat);
    const std::wstring presented = leaf->hwnd()->text;
    PaintQuery paint;
    paint.placement = PLACEMENT_ELIGIBLE;
    paint.scope = Win32RetirableContext::paintScope();
    LOKA_VERIFY(leaf->queryPaintDamage(paint).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    const unsigned initialRequests = requests;
    LOKA_VERIFY(checkedTextHeight(controller, root, value, Italic, wrap, 8, answer));
    LOKA_VERIFY(leaf->hwnd()->text == presented && leaf->queryPaintDamage(paint).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    const int calls = measurementCalls();
    LOKA_VERIFY(leaf->layout(&controller, seat) == advance && measurementCalls() == calls);
    LOKA_VERIFY(requests == initialRequests && !controller.deferredRetries.pending());

    Win32ScenePlatformController releaseController;
    releaseController.rootHwnd_ = &root;
    pinHeightRelease(releaseController, root, Italic, BlockStyle(), 1);
    pinHeightRelease(releaseController, root, TextStyle(), wrap, 1);
    pinHeightRelease(releaseController, root, TextStyle(), wrap, 2);
    pinHeightReadOrder(root);
    pinMeasuredWinRows(controller);

    for (unsigned dpi = 96; dpi <= 120; dpi += 24)
    {
      controller.displayScale_ = loka::win32::Win32DisplayScale(dpi, RailMetrics(Ratio(), Ratio(5, 4)));
      int largest = 0;
      for (unsigned l = 0; l < sizeof(labels) / sizeof(labels[0]); ++l)
        for (unsigned s = 0; s < 3; ++s)
          for (unsigned w = 0; w < 4; ++w)
            for (unsigned t = 0; t <= sizeof(truncations) / sizeof(truncations[0]); ++t)
              for (unsigned a = 0; a < 2; ++a)
              {
                BlockStyle block;
                if (w)
                  block.wrap(wraps[w]);
                if (t)
                  block.truncation(truncations[t - 1]);
                block.align(a ? TEXT_ALIGN_CENTER : TEXT_ALIGN_LEFT);
                sweepTextHeight(controller, root, labels[l], styles[s], block, largest);
              }
      std::printf("[estimate] %u dpi max absolute difference = %d lu\n", dpi, largest);
    }
  }
} // namespace
