#include "LazyVariableListTests.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "platform/null/NullWindow.hpp"
#include "support/WindowAdmissionTestApp.hpp"
#include "app/doc/Render.hpp"
#include "app/doc/Paragraph.hpp"
#include "platform/null/context/NullTextMetrics.hpp"
#include "app/layout/CanvasLayout.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/nestable/LazyList.hpp"
#include "app/nodes/nestable/Keyed.hpp"
#include "app/nodes/nestable/Match.hpp"
#include "app/nodes/nestable/Show.hpp"
#include "platform/null/NullScenePlatformController.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "testing/app/AppTestAccess.hpp"
#include "support/LokaAllocFailure.hpp"
#include "support/TestVerify.hpp"
#include "support/SeatBuildRequestAccess.hpp"
#include <string>

namespace loka
{
  namespace testing
  {
    void failLazyItemValueClone(int ordinal);
  } // namespace testing
} // namespace loka

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::core;
  using loka::dsl::testing::SceneTestAccess;
  int calls, residentCalls, binds;
  bool includeText, refuseNextApply, documentRows;
  void (*beforeAssign)() = 0;
  void (*afterAssign)() = 0;
  void (*onBind)() = 0;
  void (*onConstruct)() = 0;
  void (*onAttach)() = 0;
  void (*onDetach)() = 0;
  enum MeasuredHeight
  {
    MEASURE_TEXT = -4,
    BAD_WIDTH = -5,
    GROWING = -6,
    SHRINKING = -7,
    PADDED = -8
  };
  enum QuerySequence
  {
    NORMAL,
    REFUSE_THEN_INVALID,
    INVALID_THEN_REFUSE,
    INVALID_ONLY
  };
  QuerySequence nextSequence = NORMAL;
  void checkInvalidQueries(const LazyItemOffer &offer, const String &label)
  {
    int out = -77;
    LOKA_VERIFY(!offer.queryTextHeight(label, TextStyle(), BlockStyle(), INT_MAX, out) && out == -77);
    // The fixture controller answers this legal width with an oversized height.
    LOKA_VERIFY(!offer.queryTextHeight(label, TextStyle(), BlockStyle(), SHRT_MAX, out) && out == -77);
  }
  class RowNode;
  struct RowProps : NodePropsBase<RowProps>
  {
    typedef RowProps TypeTag;
    typedef RowNode NodeType;
    explicit RowProps(int h = 3)
        : height(h),
          resident(false)
    {
    }
    RowProps(const RowProps &other)
        : NodePropsBase<RowProps>(other),
          height(other.height),
          resident(false)
    {
    }
    RowProps &operator=(const RowProps &other)
    {
      this->height = other.height;
      return *this;
    }
    int pixels(int width) const
    {
      if (height == -2)
        return width == 10 ? 3 : 0;
      return height == -3 ? 3 : (height == -1 ? width : height);
    }
    bool operator<(const PropsBase &other) const
    {
      return other.propsTypeId() == this->propsTypeId() && height < static_cast<const RowProps &>(other).height;
    }
    bool operator!=(const RowProps &other) const
    {
      return height != other.height;
    }
    int lazyHeight(const LazyItemOffer &offer) const
    {
      if (resident)
        ++residentCalls;
      else
        ++calls;
      if (height == GROWING || height == SHRINKING || height == PADDED)
      {
        int answer = -77;
        const int width = height == SHRINKING ? 2 : 1;
        if (offer.queryTextHeight(String("row"), TextStyle(), BlockStyle(), width, answer))
          return answer + (height == PADDED ? 1 : 0);
        LOKA_VERIFY(answer == -77);
        return 1;
      }
      if (height == MEASURE_TEXT || height == BAD_WIDTH)
      {
        int measured = -77;
        const String label("a\nb");
        if (nextSequence != NORMAL)
        {
          const QuerySequence sequence = nextSequence;
          nextSequence = NORMAL;
          if (sequence != REFUSE_THEN_INVALID)
            checkInvalidQueries(offer, label);
          if (sequence != INVALID_ONLY)
          {
            LOKA_VERIFY(!offer.queryTextHeight(label, TextStyle(), BlockStyle(), 0, measured) && measured == -77);
          }
          if (sequence == REFUSE_THEN_INVALID)
            checkInvalidQueries(offer, label);
          LOKA_VERIFY(offer.queryTextHeight(label, TextStyle(), BlockStyle(), 0, measured) && measured == 24);
          return measured;
        }
        const int width = height == BAD_WIDTH ? INT_MAX : offer.width - 16;
        if (offer.queryTextHeight(label, TextStyle(), BlockStyle(), width, measured))
          return measured;
        LOKA_VERIFY(measured == -77);
        // A later successful query and a valid fallback cannot undo the first failure.
        offer.queryTextHeight(label, TextStyle(), BlockStyle(), 0, measured);
        return 1;
      }
      return pixels(offer.width);
    }
    int height;
    bool resident;
  };
  class RowNode : public ComponentNodeWithProps<RowProps>
  {
  public:
    explicit RowNode(const RowProps &p)
        : ComponentNodeWithProps<RowProps>(p)
    {
      this->props.resident = true;
      if (onConstruct)
        onConstruct();
    }
    virtual void attachNode(NodeComposition &)
    {
      if (onAttach)
        onAttach();
    }
    virtual void detachNode(NodeComposition &c)
    {
      if (onDetach)
        onDetach();
      ComponentNodeWithProps<RowProps>::detachNode(c);
    }
    virtual void composeChildren(NodeComposition &c)
    {
      if (documentRows)
        c.declare(doc::Paragraph(this->props.height == MEASURE_TEXT ? "measured" : "fixed"));
      else if (includeText)
        c.declare(Text("row"));
    }
    virtual void declareBindings(BindingToken &)
    {
      ++binds;
      if (onBind)
        onBind();
    }
  };
} // namespace
namespace loka
{
  namespace app
  {
    namespace scene
    {
      template <> struct NodePropsApplier< ::RowNode, ::RowProps>
      {
        static bool apply(::RowNode *row, const ::RowProps &p)
        {
          if (refuseNextApply)
          {
            refuseNextApply = false;
            return false;
          }
          if (beforeAssign)
            beforeAssign();
          row->props = p;
          if (afterAssign)
            afterAssign();
          return true;
        }
      };
      template <> struct NodePropsCompatibility< ::RowNode, ::RowProps>
      {
        static bool accepts(const ::RowNode *, const ::RowProps &p)
        {
          return p.height != -3;
        }
      };
    } // namespace scene
  } // namespace app
} // namespace loka
namespace
{
  typedef ObservableList<RowProps> List;
  typedef reservation::SeatNodes<reservation::Nodes<RowNode, 1, reservation::Nodes<TextNode, 1> > > Nodes;
  typedef LazyListDefinition<RowProps> Definition;
  typedef LazyListNode<RowProps> Owner;
  typedef LazyListProps<RowProps> Props;
  class ObservedOwner : public Owner
  {
  public:
    explicit ObservedOwner(const LazyListProps<RowProps> &p)
        : Owner(p),
          layoutOnlyRequests(0)
    {
    }
    virtual bool flushViewDirtyImmediately(NodeDirtyFlags flags) const
    {
      if (flags == NODE_DIRTY_LAYOUT)
        ++this->layoutOnlyRequests;
      return Owner::flushViewDirtyImmediately(flags);
    }
    mutable unsigned layoutOnlyRequests;
  };
  struct Model
  {
    List *source, *other;
    State<Frame> *viewport;
    State<bool> *swap;
    bool fixed, park;
    Definition definition(List &list, unsigned maximum = 16) const
    {
      return LazyList(list, Nodes(), maximum).viewport(*viewport).margin(0);
    }
  };
  Model *model;
  class Root : public BoundaryNodeFor<Root>
  {
  public:
    explicit Root(const BoundaryPropsFor<Root> &p)
        : BoundaryNodeFor<Root>(p)
    {
      this->state(this->shown, true);
    }
    NodeState<bool> shown;
    virtual void composeNode(NodeComposition &c)
    {
      if (model->fixed)
        c.declare(LazyColumn(*model->source, Nodes(), 16).cells(10, 3).viewport(*model->viewport));
      else if (model->park)
        c.declare(Show(*this->shown.state())
                  << BoundaryDefinition<Props, ObservedOwner>(model->definition(*model->source).props));
      else if (model->swap)
        c.declare(Fragment() << Match(*model->swap)
                                    .arm(false, model->definition(*model->source))
                                    .otherwise(model->definition(*model->other)));
      else
        c.declare(BoundaryDefinition<Props, ObservedOwner>(model->definition(*model->source).props));
    }
  };
  class Projection : public NullScenePlatformController
  {
  public:
    Projection()
        : textVisit(0)
    {
    }
    virtual bool
    queryTextHeight(const String &text, const TextStyle &style, const BlockStyle &block, int width, int &out) const
    {
      if (width == SHRT_MAX)
      {
        out = INT_MAX;
        return true;
      }
      return NullScenePlatformController::queryTextHeight(text, style, block, width, out);
    }
    void (*textVisit)(const LayoutState &);
    virtual bool prepareProjectedLayout(Node *node, LayoutState &state)
    {
      if (textVisit && node->asTextNode())
        textVisit(state);
      return NullScenePlatformController::prepareProjectedLayout(node, state);
    }
  };
  struct Fixture
  {
    Fixture(unsigned short capacity = 12,
            bool swap = false,
            bool fixed = false,
            int width = 10,
            unsigned short count = 5,
            bool replaySource = false,
            bool park = false,
            int initialHeight = 3)
        : view(Frame(0, 2, width, 5)),
          switchSource(false),
          scene((Boundary<Root>()))
    {
      calls = residentCalls = binds = 0;
      config.source = &list;
      config.other = &other;
      config.viewport = &view;
      config.swap = swap ? &switchSource : 0;
      config.fixed = fixed;
      config.park = park;
      model = &config;
      tracker.addState(&view);
      tracker.addState(&switchSource);
      LOKA_VERIFY(list.attach(&tracker, capacity) == ATTACH_OK);
      LOKA_VERIFY(other.attach(&tracker, 20) == ATTACH_OK);
      for (unsigned short i = 0; i < count; ++i)
      {
        LOKA_VERIFY(list.insert(i, RowProps(initialHeight)) == EDIT_OK);
        LOKA_VERIFY(other.insert(i, RowProps(replaySource && i ? (i == 2 ? 2 : 3) : 4)) == EDIT_OK);
      }
      scene.mount(&platform);
      SceneTestAccess::updateAttached(scene, true);
      drain();
    }
    ~Fixture()
    {
      SceneTestAccess::unmount(scene);
      drain();
    }
    void drain()
    {
      scene.flushInvalidation();
      scene.flushInvalidation();
      platform.drainNativeRetirements();
    }
    void scroll(const Frame &frame)
    {
      {
        StateTrackerGuard guard(&tracker);
        view.set(frame);
      }
      drain();
    }
    Node *node()
    {
      Node *n = SceneTestAccess::rootBoundary(scene)->childrenHead();
      while (n && n->propsTypeId() != Props::staticTypeId()
             && n->propsTypeId() != LazyViewProps<RowProps>::staticTypeId())
        n = n->asNestable() ? n->asNestable()->childrenHead() : 0;
      LOKA_VERIFY(n != 0);
      return n;
    }
    CanvasNode *canvas()
    {
      Node *generation = node()->asBoundary()->childrenHead();
      if (!generation)
        return 0;
      Node *fragment = generation->asNestable()->childrenHead();
      return fragment->asNestable()->childrenHead()->asCanvasNode();
    }
    void window(unsigned first, unsigned count)
    {
      CanvasNode *c = canvas();
      LOKA_VERIFY(c && c->placement().firstIndex == first && c->childrenCount() == count);
    }
    void rebind(List &source)
    {
      LOKA_VERIFY(config.definition(source).applyPropsToNode(node()));
      drain();
    }
    Model config;
    PushStateTracker tracker;
    List list, other;
    MutableState<Frame> view;
    MutableState<bool> switchSource;
    Projection platform;
    Scene scene;
  };
  /** Independent source scan and resident snapshot. A child may change either after capture. */
  int sourceHeight(const List &source, int width, unsigned end)
  {
    int total = 0;
    for (unsigned i = 0; i < end; ++i)
      total += source.at(static_cast<unsigned short>(i)).value.pixels(width);
    return total;
  }
  void checkDemand(Fixture &f, unsigned margin)
  {
    const Frame view = f.view.get();
    const int h = std::max(0, view.height);
    const int far = view.y > INT_MAX - h ? INT_MAX : view.y + h;
    unsigned first = f.list.size(), end = 0;
    int top = 0;
    for (unsigned short i = 0; i < f.list.size(); ++i)
    {
      const int bottom = top + f.list.at(i).value.pixels(view.width);
      if (view.width > 0 && view.height > 0 && view.x > -view.width && view.x < view.width && bottom > view.y
          && top < far)
      {
        if (!end)
          first = i;
        end = unsigned(i) + 1;
      }
      top = bottom;
    }
    LOKA_VERIFY(f.canvas()->placement().extent.frame.height == top);
    if (!end)
      f.window(0, 0);
    else
    {
      first = first > margin ? first - margin : 0;
      end += std::min<unsigned>(margin, f.list.size() - end);
      f.window(first, end - first);
    }
  }
  class Visits : public IPlatformLayoutTraversal
  {
  public:
    explicit Visits(CanvasNode &canvas, int base, int width)
        : count(0),
          visited(0),
          afterFirst(0),
          origin(0)
    {
      for (Node *n = canvas.childrenHead(); n; n = n->nextInComposition)
      {
        LOKA_VERIFY(count < 32);
        rows[count] = n;
        const int height = static_cast<RowNode *>(n)->props.pixels(width);
        frames[count++] = Frame(0, base, width, height);
        base += height;
      }
    }
    int run(CanvasNode &canvas, short y = 0)
    {
      LayoutState state;
      state.y = y;
      origin = y;
      visited = 0;
      layout::CanvasPlatformLayoutHandler handler;
      return handler.layoutNode(&canvas, state, this);
    }
    virtual int layoutChild(Node *child, const LayoutState &s)
    {
      LOKA_VERIFY(visited < count && rows[visited] == child);
      const Frame &expected = frames[visited++];
      LOKA_VERIFY(s.x == expected.x && s.y == origin + expected.y);
      LOKA_VERIFY(s.width == expected.width && s.height == expected.height);
      if (visited == 1 && afterFirst)
        afterFirst();
      return s.y + 100; // A component's natural bottom does not position its sibling.
    }
    virtual void setLayoutResultY(short) {}
    virtual short layoutResultY() const
    {
      return 0;
    }
    unsigned count, visited;
    void (*afterFirst)();

  private:
    Node *rows[32];
    Frame frames[32];
    int origin;
  };
  class CountVisits : public Visits
  {
  public:
    explicit CountVisits(CanvasNode &canvas)
        : Visits(canvas, 0, 11)
    {
    }
    virtual int layoutChild(Node *, const LayoutState &s)
    {
      ++visited;
      return s.y;
    }
  };
  Fixture *during;
  Fixture *independent;
  Visits *nestedVisits;
  void setView(Fixture &f, const Frame &frame)
  {
    StateTrackerGuard guard(&f.tracker);
    f.view.set(frame);
  }
  void verifyPass(Fixture &f, int base, const List &source)
  {
    CanvasNode &canvas = *f.canvas();
    const int width = f.view.get().width;
    Visits visits(canvas, base, width);
    const int expected = sourceHeight(source, width, source.size());
    LOKA_VERIFY(visits.run(canvas, 2) == expected + 2 && visits.visited == visits.count);
    LOKA_VERIFY(canvas.layoutStatus() == CANVAS_LAYOUT_READY);
  }
  void widenOnRevision(void *data)
  {
    Fixture &f = *static_cast<Fixture *>(data);
    StateTrackerGuard guard(&f.tracker);
    f.view.set(Frame(0, 2, f.view.get().width + 1, 5));
  }
} // namespace

void testLazyListPublicationAndLayoutRequests()
{
  Fixture f;
  f.window(0, 3);
  const ObservedOwner &owner = *static_cast<ObservedOwner *>(f.node());
  const int bound = binds;
  unsigned wake = owner.layoutOnlyRequests;
  calls = 0;
  LOKA_VERIFY(f.list.update(f.list.at(4).id, RowProps(4)) == EDIT_OK);
  LOKA_VERIFY(owner.layoutOnlyRequests == wake + 1);
  LOKA_VERIFY(calls == 1 && binds == bound && f.canvas()->placement().extent.frame.height == 16);
  f.drain();
  f.window(0, 3);
  wake = owner.layoutOnlyRequests;
  LOKA_VERIFY(f.list.update(f.list.at(4).id, RowProps(4)) == EDIT_OK);
  f.drain();
  LOKA_VERIFY(owner.layoutOnlyRequests == wake && binds == bound);

  State<ListRevision> &revision = const_cast<State<ListRevision> &>(f.list.revision());
  revision.bind(&widenOnRevision, &f, false, true, 1);
  calls = 0;
  LOKA_VERIFY(f.list.update(f.list.at(4).id, RowProps(5)) == EDIT_OK);
  f.drain();
  f.window(0, 3);
  LOKA_VERIFY(f.view.get().width == 11 && calls == 5);
  LOKA_VERIFY(binds == bound);

  revision.bind(&widenOnRevision, &f, false, true, 1);
  const ListOp<RowProps> edits[] = {ListOp<RowProps>(UPDATE, f.list.at(2).id, 0, RowProps(4)),
                                    ListOp<RowProps>(UPDATE, f.list.at(4).id, 0, RowProps(6))};
  ArrayListOpCursor<RowProps> batch(edits, 2);
  calls = 0;
  LOKA_VERIFY(f.list.apply(batch) == EDIT_OK);
  f.drain();
  f.window(0, 3);
  LOKA_VERIFY(calls == 5 && binds == bound + 3);
}

void testLazyListOwnerEntryCosts()
{
  Fixture f;
  LOKA_VERIFY(calls == 5);
  f.window(0, 3);
  const ObservedOwner &owner = *static_cast<ObservedOwner *>(f.node());
  unsigned wake = owner.layoutOnlyRequests;
  int bound = binds;
  LOKA_VERIFY(f.list.update(f.list.at(2).id, RowProps(4)) == EDIT_OK);
  LOKA_VERIFY(calls == 6 && owner.layoutOnlyRequests == wake + 1 && binds == bound + 1);
  f.drain();
  calls = 0;
  LOKA_VERIFY(f.list.insert(0, RowProps(5)) == EDIT_OK);
  LOKA_VERIFY(calls == 1);
  f.drain();
  LOKA_VERIFY(f.list.remove(f.list.at(5).id) == EDIT_OK);
  LOKA_VERIFY(calls == 1);
  f.drain();
  LOKA_VERIFY(f.list.move(f.list.at(0).id, 2) == EDIT_OK);
  LOKA_VERIFY(calls == 6);
  f.drain();
  calls = 0;
  f.scroll(Frame(0, 3, 10, 5));
  LOKA_VERIFY(calls == 0);
  f.scroll(Frame(0, 3, 11, 5));
  LOKA_VERIFY(calls == 5);
  calls = 0;
  bound = binds;
  f.rebind(f.list);
  LOKA_VERIFY(calls == 0 && binds == bound + static_cast<int>(f.canvas()->childrenCount()));
  wake = owner.layoutOnlyRequests;
  LOKA_VERIFY(f.list.update(f.list.at(4).id, RowProps(3)) == EDIT_OK);
  LOKA_VERIFY(calls == 1 && owner.layoutOnlyRequests == wake);
  // Sample the second source twice, leaving two publications between owner entries.
  Props isolated(f.other, Nodes(), 16);
  lazy_view_detail::ListGeometry<RowProps> geometry(isolated);
  lazy_view_detail::EntryChanges cold, gap;
  MutableState<LazyViewKey> prior;
  geometry.select(f.view.get(), cold, prior);
  LOKA_VERIFY(f.other.update(f.other.at(1).id, RowProps(8)) == EDIT_OK);
  LOKA_VERIFY(f.other.update(f.other.at(4).id, RowProps(7)) == EDIT_OK);
  calls = 0;
  geometry.select(f.view.get(), gap, prior);
  LOKA_VERIFY(calls == 5 && gap.delivery(true, LIST_UPDATE) == lazy_view_detail::DELIVER_WINDOW
              && geometry.extent().frame.height == 27);
  calls = 0;
  const ListOp<RowProps> edits[] = {ListOp<RowProps>(UPDATE, f.list.at(2).id, 0, RowProps(6)),
                                    ListOp<RowProps>(UPDATE, f.list.at(4).id, 0, RowProps(6))};
  ArrayListOpCursor<RowProps> batch(edits, 2);
  bound = binds;
  LOKA_VERIFY(f.list.apply(batch) == EDIT_OK && calls == 5);
  LOKA_VERIFY(binds == bound + static_cast<int>(f.canvas()->childrenCount()));
  LOKA_VERIFY(f.list.reset() == EDIT_OK);
  f.drain();
  f.window(0, 0);
  calls = 0;
  LOKA_VERIFY(f.list.insert(0, RowProps(8)) == EDIT_OK && calls == 1);
  f.drain();
  f.window(0, 1);
}

void testLazyListAllocRetryPerDistinctInput()
{
  using namespace loka::core::testing;
  failLokaAllocRaw("LazySpans", "Prefix", 1);
  {
    Fixture f;
    LOKA_VERIFY(lokaAllocMatchingAttempts() == 1 && calls == 0);
    f.rebind(f.list);
    LOKA_VERIFY(f.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
    LOKA_VERIFY(lokaAllocMatchingAttempts() == 1);
    f.scroll(Frame(0, 200, 10, 5));
    LOKA_VERIFY(lokaAllocMatchingAttempts() == 2 && calls == 5);
    f.window(0, 0);
    LOKA_VERIFY(f.canvas()->placement().extent.frame.height == 15);
  }
  LOKA_VERIFY(lokaAllocRawLive() == 0);
  allowLokaAllocRaw();
  failLokaAllocRaw("LazySpans", "Prefix", 2);
  {
    Fixture f;
    f.rebind(f.other);
    f.rebind(f.other);
    LOKA_VERIFY(lokaAllocMatchingAttempts() == 2 && calls == 5);
    Definition changed = f.config.definition(f.other);
    LOKA_VERIFY(changed.margin(1).applyPropsToNode(f.node()));
    f.drain();
    LOKA_VERIFY(lokaAllocMatchingAttempts() == 3 && calls == 10);
    LOKA_VERIFY(f.other.update(f.other.at(0).id, RowProps(0)) == EDIT_OK);
    f.drain();
    calls = 0;
    f.scroll(Frame(0, 1, 10, 5));
    LOKA_VERIFY(calls == 0 && f.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
  }
  LOKA_VERIFY(lokaAllocRawLive() == 0);
  allowLokaAllocRaw();
  // Equal-valued view bindings, source identity and revisions are independent admissions.
  for (int reason = 0; reason < 3; ++reason)
  {
    failLokaAllocRaw("LazySpans", "Prefix", 1);
    {
      MutableState<Frame> equalView(Frame(0, 2, 10, 5));
      Fixture f;
      if (reason == 0)
      {
        Definition changed = f.config.definition(f.list);
        LOKA_VERIFY(changed.viewport(equalView).applyPropsToNode(f.node()));
      }
      else if (reason == 1)
        f.rebind(f.other);
      else
        LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(4)) == EDIT_OK);
      f.drain();
      LOKA_VERIFY(lokaAllocMatchingAttempts() == 2 && calls == 5);
    }
    LOKA_VERIFY(lokaAllocRawLive() == 0);
    allowLokaAllocRaw();
  }
}

void testLazyListAdmissionCapacityAndTeardown()
{
  using namespace loka::core::testing;
  failLokaAllocRaw("LazySpans", "Prefix", 0);
  {
    Fixture f(LOKA_LAZYFLEX_MAX_ITEMS + 1, true);
    Node *cold = f.node();
    LOKA_VERIFY(!f.canvas() && calls == 0 && lokaAllocMatchingAttempts() == 0);
    LOKA_VERIFY(!f.config.definition(f.other).applyPropsToNode(cold));
    {
      StateTrackerGuard guard(&f.tracker);
      f.switchSource.set(true);
    }
    f.drain();
    Node *admitted = f.node();
    LOKA_VERIFY(admitted != cold && f.canvas() && calls == 5);
    f.rebind(f.list);
    LOKA_VERIFY(f.node() == admitted && calls == 5 && lokaAllocMatchingAttempts() == 1);
    LOKA_VERIFY(f.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
    f.rebind(f.other);
    LOKA_VERIFY(calls == 10 && f.canvas()->placement().extent.frame.height == 20);
  }
  LOKA_VERIFY(lokaAllocRawLive() == 0);
  allowLokaAllocRaw();
  for (int failure = 0; failure < 3; ++failure)
  {
    failLokaAllocRaw("LazyView", "ItemIndex", 0);
    {
      Fixture f;
      Node *old = f.node()->asBoundary()->childrenHead();
      if (failure == 2)
        failLokaAllocRaw("Node", "ObservedUse", 1);
      else if (failure == 1)
        loka::testing::failLazyItemValueClone(2);
      else
        failLokaAllocRaw("LazyView", "ItemIndex", 1);
      {
        StateTrackerGuard guard(&f.tracker);
        f.view.set(Frame(0, 7, 10, 5));
      }
      f.scene.flushInvalidation();
      LOKA_VERIFY(f.node()->asBoundary()->childrenHead() == old);
      LOKA_VERIFY(f.canvas()->placement().extent.frame.height == 15 && calls == 5);
      f.drain();
      f.window(2, 2);
      LOKA_VERIFY(f.node()->asBoundary()->childrenHead() != old && calls == 5);
    }
    LOKA_VERIFY(lokaAllocRawLive() == 0);
    allowLokaAllocRaw();
  }
  Fixture empty(0, false, false, 0, 0);
  LOKA_VERIFY(empty.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
  empty.scroll(Frame(0, 0, 8, 10));
  LOKA_VERIFY(empty.canvas()->placement().extent.status == layout::LAZY_EXTENT_READY);
  LOKA_VERIFY(empty.canvas()->placement().extent.frame == Frame(0, 0, 0, 0));
  {
    Fixture second(12, false, false, 12);
    second.rebind(empty.other);
    empty.rebind(empty.other);
    LOKA_VERIFY(empty.other.insert(0, RowProps(-1)) == EDIT_OK);
    empty.drain();
    second.drain();
    LOKA_VERIFY(second.canvas()->placement().extent.frame.height == 12);
    LOKA_VERIFY(empty.canvas()->placement().extent.frame.height == 8);
  }
  calls = 0;
  LOKA_VERIFY(empty.other.update(empty.other.at(0).id, RowProps(9)) == EDIT_OK);
  LOKA_VERIFY(calls == 1);
}

void testLazyListSelectionRangeAndOffers()
{
  Fixture f;
  f.window(0, 3);
  LOKA_VERIFY(f.list.update(f.list.at(1).id, RowProps(-1)) == EDIT_OK);
  f.drain();
  f.scroll(Frame(0, 4, 10, 5));
  checkDemand(f, 0);
  f.window(1, 1);
  verifyPass(f, sourceHeight(f.list, 10, 1), f.list);
  LOKA_VERIFY(f.canvas()->placement().extent.frame == Frame(0, 0, 10, 22));
  f.scroll(Frame(0, 4, 12, 5));
  LOKA_VERIFY(f.canvas()->placement().extent.frame == Frame(0, 0, 12, 24));
  LOKA_VERIFY(f.config.definition(f.list).margin(USHRT_MAX).applyPropsToNode(f.node()));
  f.drain();
  f.window(0, 5);
  const Frame misses[] = {
      Frame(0, 24, 12, 5), Frame(12, 0, 12, 5), Frame(INT_MIN, 0, 12, 5), Frame(0, INT_MAX, 12, 5), Frame(0, 0, 12, 0)};
  for (unsigned i = 0; i < sizeof(misses) / sizeof(misses[0]); ++i)
  {
    f.scroll(misses[i]);
    checkDemand(f, USHRT_MAX);
    f.window(0, 0);
  }
  calls = 0;
  f.scroll(Frame(0, 0, SHRT_MAX + 1, 5));
  LOKA_VERIFY(calls == 0 && f.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);

  MutableState<Frame> offer(Frame(0, 4, 12, 5));
  Props p(f.list, Nodes(), 16);
  p.viewport = &offer;
  lazy_view_detail::ListGeometry<RowProps> capture(p);
  lazy_view_detail::EntryChanges changes;
  const layout::LazyWindow range = {1, 1};
  const LazyViewKey key(range, f.list.revision().get().structure);
  MutableState<LazyViewKey> prior;
  capture.select(offer.get(), changes, prior);
  int base = -1;
  LOKA_VERIFY(capture.seed(key, f.list.revision().get().content, base) && base == 3);
  calls = 0;
  offer.set(Frame(0, 4, 13, 5));
  LOKA_VERIFY(!capture.seed(key, f.list.revision().get().content, base) && calls == 0);
}

void testLazyListExtentPreflightCostsZeroRows()
{
  Fixture f;
  LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(SHRT_MAX)) == EDIT_OK);
  calls = 0;
  for (int i = 0; i < 3; ++i)
  {
    Frame extent;
    LOKA_VERIFY(layout::CanvasPlatformLayoutHandler::contentExtent(*f.canvas(), extent) == CANVAS_LAYOUT_READY);
    LOKA_VERIFY(extent.height == SHRT_MAX + 12 && f.canvas()->placement().extent.frame == extent);
  }
  LOKA_VERIFY(calls == 0);
  f.drain();
  f.window(0, 1);
  const int before = residentCalls;
  LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(SHRT_MAX)) == EDIT_OK);
  Frame extent;
  LOKA_VERIFY(layout::CanvasPlatformLayoutHandler::contentExtent(*f.canvas(), extent) == CANVAS_LAYOUT_READY);
  LOKA_VERIFY(residentCalls == before);
  verifyPass(f, 0, f.list);
  verifyPass(f, 0, f.list);
  LOKA_VERIFY(residentCalls == before + 1);
}

void testLazyListRecipeAndFixedGridControls()
{
  using namespace loka::core::testing;
  struct IndexRow
  {
    Node *node;
    unsigned short next;
  };
  failLokaAllocRaw("LazyView", "ItemIndex", 0);
  {
    Fixture fixed(12, false, true);
    LOKA_VERIFY(lastMatchingAllocationBytes() == fixed.canvas()->childrenCount() * sizeof(IndexRow));
  }
  allowLokaAllocRaw();
  failLokaAllocRaw("LazyView", "ItemIndex", 0);
  {
    Fixture variable;
    const size_t k = variable.canvas()->childrenCount();
    const size_t align = scene::detail::AlignOf<int>::value;
    const size_t offset = (k * sizeof(IndexRow) + align - 1) / align * align;
    LOKA_VERIFY(lokaAllocMatchingAttempts() == 1 && lastMatchingAllocationBytes() == offset + (k + 1) * sizeof(int));
  }
  allowLokaAllocRaw();
  failLokaAllocRaw("LazySpans", "Prefix", 0);
  {
    Fixture f(12, false, true);
    LOKA_VERIFY(calls == 0 && lokaAllocMatchingAttempts() == 0);
    Definition variable = f.config.definition(f.list);
    LOKA_VERIFY(!variable.isCompatibleWithNode(f.node()));
    f.scroll(Frame(0, 6, 10, 5));
    LOKA_VERIFY(calls == 0 && lokaAllocMatchingAttempts() == 0);
  }
  allowLokaAllocRaw();
  Fixture f;
  Definition variable = f.config.definition(f.list);
  OwnedDef<NodeDefinitionBase> clone(variable.clone());
  LOKA_VERIFY(clone.isSet() && clone->isCompatibleWithNode(f.node()));
  LOKA_VERIFY(!f.config.definition(f.list, 3).isCompatibleWithNode(f.node()));
  typedef reservation::SeatNodes<reservation::Nodes<RowNode, 2> > OtherNodes;
  LOKA_VERIFY(!Definition(Props(f.list, OtherNodes(), 16)).isCompatibleWithNode(f.node()));
  LOKA_VERIFY(!LazyColumn(f.list, Nodes(), 16).isCompatibleWithNode(f.node()));
}

namespace
{
  bool flushInsideVisit;
  void editAndQuery()
  {
    Fixture &f = *during;
    const int before = residentCalls;
    LOKA_VERIFY(f.list.update(f.list.at(1).id, RowProps(5)) == EDIT_OK);
    LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(4)) == EDIT_OK);
    for (int i = 0; i < 3; ++i)
    {
      Frame extent;
      LOKA_VERIFY(layout::CanvasPlatformLayoutHandler::contentExtent(*f.canvas(), extent) == CANVAS_LAYOUT_READY);
      LOKA_VERIFY(extent.height == 18);
    }
    LOKA_VERIFY(residentCalls == before);
    if (flushInsideVisit)
    {
      f.scene.flushInvalidation();
      LOKA_VERIFY(residentCalls == before);
    }
  }
  void quietReentry()
  {
    verifyPass(*independent, 0, independent->list);
    LOKA_VERIFY(!independent->scene.hasPendingInvalidation());
    LOKA_VERIFY(nestedVisits->run(*during->canvas()) == 15);
    LOKA_VERIFY(nestedVisits->run(*during->canvas(), SHRT_MAX - 7) == SHRT_MAX - 7);
    LOKA_VERIFY(during->canvas()->layoutStatus() == CANVAS_LAYOUT_SHORT_RANGE_REFUSED);
  }
  void reenter()
  {
    Fixture &f = *during;
    LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(4)) == EDIT_OK);
    setView(f, Frame(0, 8, 11, 6));
    const int before = residentCalls;
    LOKA_VERIFY(nestedVisits->run(*f.canvas()) == 15);
    LOKA_VERIFY(residentCalls == before && nestedVisits->visited == nestedVisits->count);
  }
} // namespace
namespace
{
  unsigned textCount;
  Frame textOffers[6];
  void editFromText(const LayoutState &state)
  {
    if (textCount < 6)
      textOffers[textCount] = Frame(state.x, state.y, state.width, state.height);
    if (++textCount != 1)
      return;
    Fixture &f = *during;
    LOKA_VERIFY(f.scene.isRunInProgress());
    LOKA_VERIFY(f.list.update(f.list.at(10).id, RowProps(4)) == EDIT_OK);
    const int before = residentCalls;
    Frame extent;
    LOKA_VERIFY(layout::CanvasPlatformLayoutHandler::contentExtent(*f.canvas(), extent) == CANVAS_LAYOUT_READY);
    LOKA_VERIFY(extent.height == 61 && !f.scene.flushInvalidation() && residentCalls == before);
  }
} // namespace
void testLazyListExtentReadDuringResidentPass()
{
  for (int flush = 0; flush < 2; ++flush)
  {
    flushInsideVisit = flush != 0;
    Fixture f;
    f.scroll(Frame(0, 0, 10, 32));
    during = &f;
    Visits original(*f.canvas(), 0, 10);
    original.afterFirst = editAndQuery;
    LOKA_VERIFY(original.run(*f.canvas()) == 15 && original.visited == 5);
    const int before = residentCalls;
    verifyPass(f, 0, f.list);
    LOKA_VERIFY(residentCalls == before + 5);
    f.drain();
    LOKA_VERIFY(!f.scene.hasPendingInvalidation());
  }
  includeText = true;
  Fixture f(24, false, false, 10, 20);
  f.scroll(Frame(0, 27, 10, 9));
  f.window(9, 3);
  during = &f;
  textCount = 0;
  f.platform.textVisit = editFromText;
  f.node()->asBoundary()->markViewDirty(NODE_DIRTY_LAYOUT);
  f.drain();
  f.platform.textVisit = 0;
  includeText = false;
  LOKA_VERIFY(textCount >= 6);
  LOKA_VERIFY(textOffers[1] == Frame(0, 30, 10, 3) && textOffers[2] == Frame(0, 33, 10, 3));
  LOKA_VERIFY(textOffers[4] == Frame(0, 30, 10, 4) && textOffers[5] == Frame(0, 34, 10, 3));
  LOKA_VERIFY(!f.scene.hasPendingInvalidation());
}
namespace
{
  void shrinkAndReenterShortRail()
  {
    Fixture &f = *during;
    CanvasNode &canvas = *f.canvas();
    LOKA_VERIFY(f.list.update(f.list.at(19).id, RowProps(1)) == EDIT_OK);
    Frame extent;
    LOKA_VERIFY(layout::CanvasPlatformLayoutHandler::contentExtent(canvas, extent) == CANVAS_LAYOUT_READY);
    LOKA_VERIFY(extent.height == 28501);
    LayoutState state;
    CountVisits inner(canvas);
    state.y = 4000;
    const short refused = layout::CanvasPlatformLayoutHandler::layoutShort(canvas, state, inner);
    LOKA_VERIFY(inner.visited == 0 && refused == 0 && state.y == 4000);
    LOKA_VERIFY(canvas.layoutStatus() == CANVAS_LAYOUT_SHORT_RANGE_REFUSED);
    state.y = SHRT_MAX - 30000;
    const short width = layout::CanvasPlatformLayoutHandler::layoutShort(canvas, state, inner);
    LOKA_VERIFY(inner.visited == 1 && width == 10 && state.y == SHRT_MAX);
  }

  void verifyShortPass(CanvasNode &canvas, short width, short bottom)
  {
    Visits visits(canvas, 0, width);
    LayoutState state;
    const short returned = layout::CanvasPlatformLayoutHandler::layoutShort(canvas, state, visits);
    LOKA_VERIFY(returned == width && state.y == bottom && visits.visited == 5);
    LOKA_VERIFY(canvas.layoutStatus() == CANVAS_LAYOUT_READY);
  }

  void resizeAndReenterShortRail()
  {
    setView(*during, Frame(0, 0, 7, 100));
    verifyShortPass(*during->canvas(), 10, 50);
  }

  void projectBeforeAssignment()
  {
    beforeAssign = 0;
    LOKA_VERIFY(static_cast<RowNode *>(during->canvas()->childrenHead())->props.height == 3);
    verifyPass(*during, 0, during->list);
  }

  void projectInsideApplier()
  {
    afterAssign = 0;
    LOKA_VERIFY(static_cast<RowNode *>(during->canvas()->childrenHead())->props.height == 4);
    verifyPass(*during, 0, during->list);
  }

  void projectOuterInsideApplier()
  {
    afterAssign = 0;
    LOKA_VERIFY(nestedVisits->run(*during->canvas()) == 16 && nestedVisits->visited == 5);
  }
  void applyDuringOuter()
  {
    afterAssign = projectOuterInsideApplier;
    LOKA_VERIFY(during->list.update(during->list.at(1).id, RowProps(5)) == EDIT_OK);
    LOKA_VERIFY(!afterAssign);
  }

  class FixedStatusVisits : public Visits
  {
  public:
    explicit FixedStatusVisits(CanvasNode &canvas)
        : Visits(canvas, 0, 10),
          canvas_(canvas)
    {
    }
    virtual int layoutChild(Node *child, const LayoutState &state)
    {
      LOKA_VERIFY(canvas_.layoutStatus() == CANVAS_LAYOUT_READY);
      return Visits::layoutChild(child, state);
    }

  private:
    CanvasNode &canvas_;
  };

  void checkFixedStatus(CanvasNode &canvas, int height)
  {
    FixedStatusVisits traversal(canvas);
    LOKA_VERIFY(traversal.run(canvas, SHRT_MAX) == SHRT_MAX);
    LOKA_VERIFY(canvas.layoutStatus() == CANVAS_LAYOUT_SHORT_RANGE_REFUSED);
    LOKA_VERIFY(traversal.run(canvas) == height && traversal.visited == traversal.count);
    LOKA_VERIFY(canvas.layoutStatus() == CANVAS_LAYOUT_READY);
  }
} // namespace

void testLazyListShortRailNestedBottom()
{
  Fixture f(24, false, false, 10, 20, false, false, 1500);
  during = &f;
  f.window(0, 1);
  Visits outer(*f.canvas(), 0, 10);
  outer.afterFirst = shrinkAndReenterShortRail;
  LOKA_VERIFY(outer.run(*f.canvas()) == 30000 && outer.visited == 1);

  Fixture sized(12, false, false, 10, 5, false, false, -1);
  during = &sized;
  sized.scroll(Frame(0, 0, 10, 100));
  Visits wide(*sized.canvas(), 0, 10);
  wide.afterFirst = resizeAndReenterShortRail;
  LOKA_VERIFY(wide.run(*sized.canvas()) == 50 && wide.visited == 5);
  verifyShortPass(*sized.canvas(), 7, 35);
}

void testLazyListCustomApplierProjectsInstalledHeight()
{
  Fixture f;
  during = &f;
  f.scroll(Frame(0, 0, 10, 32));
  verifyPass(f, 0, f.list);
  beforeAssign = projectBeforeAssignment;
  afterAssign = projectInsideApplier;
  LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(4)) == EDIT_OK);
  LOKA_VERIFY(!beforeAssign && !afterAssign);
  const int afterApply = residentCalls;
  verifyPass(f, 0, f.list);
  LOKA_VERIFY(residentCalls == afterApply + 5);

  Visits outer(*f.canvas(), 0, 10), inner(*f.canvas(), 0, 10);
  nestedVisits = &inner;
  outer.afterFirst = applyDuringOuter;
  LOKA_VERIFY(outer.run(*f.canvas()) == 16 && outer.visited == 5);
  verifyPass(f, 0, f.list);
#ifdef NDEBUG
  const ObservedOwner &owner = *static_cast<ObservedOwner *>(f.node());
  const unsigned wake = owner.layoutOnlyRequests;
  refuseNextApply = true;
  LOKA_VERIFY(f.list.update(f.list.at(2).id, RowProps(-2)) == EDIT_OK);
  LOKA_VERIFY(!refuseNextApply && owner.layoutOnlyRequests == wake);
  const int before = residentCalls;
  verifyPass(f, 0, f.list);
  verifyPass(f, 0, f.list);
  LOKA_VERIFY(residentCalls == before + 5);
#else
  std::fprintf(stderr, "[skip] custom Props refusal asserts in Debug\n");
#endif
}

void testLazyFixedCanvasStatusDuringChild()
{
  Fixture f(12, false, true);
  checkFixedStatus(*f.canvas(), 15);

  MutableState<Frame> view(Frame(0, 0, 10, 6));
  CanvasNode standalone(CanvasProps(10, 3, &view));
  standalone.addChild(new RowNode(RowProps()));
  standalone.addChild(new RowNode(RowProps()));
  checkFixedStatus(standalone, 6);
}

void testLazyListNestedLayoutBorrowsOuterFrames()
{
  Fixture f;
  f.scroll(Frame(0, 8, 10, 6));
  f.window(2, 3);
  during = &f;
  Visits original(*f.canvas(), 6, 10), inner(*f.canvas(), 6, 10);
  nestedVisits = &inner;
  Fixture other;
  independent = &other;
  original.afterFirst = quietReentry;
  LOKA_VERIFY(!f.scene.hasPendingInvalidation());
  LOKA_VERIFY(original.run(*f.canvas()) == 15 && f.scene.hasPendingInvalidation());
  LOKA_VERIFY(f.canvas()->layoutStatus() == CANVAS_LAYOUT_READY);
  f.drain();
  original.afterFirst = reenter;
  LOKA_VERIFY(original.run(*f.canvas()) == 15 && original.visited == 3);
  Visits early(*f.canvas(), 7, 11);
  LOKA_VERIFY(early.run(*f.canvas(), SHRT_MAX - 8) == SHRT_MAX - 8);
  LOKA_VERIFY(early.visited == 1 && f.canvas()->layoutStatus() == CANVAS_LAYOUT_SHORT_RANGE_REFUSED);
  verifyPass(f, 7, f.list);
  f.drain();
  LOKA_VERIFY(!f.scene.hasPendingInvalidation());
}
namespace
{
  void moveBaseWhileInstalling()
  {
    onAttach = 0;
    LOKA_VERIFY(during->list.update(during->list.at(0).id, RowProps(4)) == EDIT_OK);
  }
} // namespace
void testLazyListBaseMovesWithoutLocalMeasurement()
{
  Fixture f;
  f.scroll(Frame(0, 8, 10, 6));
  const ObservedOwner &owner = *static_cast<ObservedOwner *>(f.node());
  const int before = residentCalls, bound = binds;
  const unsigned wake = owner.layoutOnlyRequests;
  LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(4)) == EDIT_OK);
  verifyPass(f, 7, f.list);
  LOKA_VERIFY(residentCalls == before && binds == bound && owner.layoutOnlyRequests == wake + 1);
  // Keep the total fixed while the prefix above the window grows.
  const ListOp<RowProps> edits[] = {ListOp<RowProps>(UPDATE, f.list.at(0).id, 0, RowProps(5)),
                                    ListOp<RowProps>(UPDATE, f.list.at(4).id, 0, RowProps(2))};
  ArrayListOpCursor<RowProps> batch(edits, 2);
  LOKA_VERIFY(f.list.apply(batch) == EDIT_OK);
  verifyPass(f, 8, f.list);
  setView(f, Frame(0, 0, 10, 3));
  loka::testing::failLazyItemValueClone(1);
  f.scene.flushInvalidation();
  f.window(2, 3);
  const int clean = residentCalls;
  LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(6)) == EDIT_OK);
  verifyPass(f, 9, f.list);
  LOKA_VERIFY(residentCalls == clean);
  f.drain();

  Fixture installing;
  during = &installing;
  onAttach = moveBaseWhileInstalling;
  installing.scroll(Frame(0, 8, 10, 6));
  LOKA_VERIFY(!onAttach);
  verifyPass(installing, 7, installing.list);
}
namespace
{
  void shrinkDuringOutgoingDetach()
  {
    onDetach = 0;
    List &source = during->list;
    while (source.size() > 12)
      LOKA_VERIFY(source.remove(source.at(source.size() - 1).id) == EDIT_OK);
    loka::testing::failLazyItemValueClone(1);
  }
} // namespace
void testLazyListBaseSeedSurvivesFirstRefusal()
{
  Fixture f(24, false, false, 10, 20, false, false, 20);
  during = &f;
  // Shrink after B is published but before its first layout reads the captured base.
  onDetach = shrinkDuringOutgoingDetach;
  setView(f, Frame(0, 180, 10, 200));
  f.scene.flushInvalidation();
  LOKA_VERIFY(!onDetach && f.list.size() == 12);
  f.window(9, 10);
  LOKA_VERIFY(f.canvas()->placement().extent.frame.height == 240);
  verifyPass(f, 180, f.list);
  // The successor build is refused once; B keeps its rows and seeded base.
  f.scene.flushInvalidation();
  f.window(9, 10);
  verifyPass(f, 180, f.list);
  f.drain();
  f.window(9, 3);

  // A new structure can leave the old first index in bounds but move its prefix.
  LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(21)) == EDIT_OK);
  f.scroll(Frame(0, 181, 10, 40));
  f.window(9, 2);
  CanvasNode *installed = f.canvas();
  LOKA_VERIFY(f.list.remove(f.list.at(0).id) == EDIT_OK);
  loka::testing::failLazyItemValueClone(1);
  f.scene.flushInvalidation();
  LOKA_VERIFY(f.canvas() == installed);
  verifyPass(f, 181, f.list);
  f.drain();
#ifdef NDEBUG
  Fixture over(24, false, false, 10, 20);
  over.scroll(Frame(0, 8, 10, 6));
  installed = over.canvas();
  over.scroll(Frame(0, 0, 10, 100));
  LOKA_VERIFY(over.canvas() == installed);
  verifyPass(over, 6, over.list);
#endif
}
namespace
{
  void checkDuringReplay()
  {
    onBind = 0;
    verifyPass(*during, 6, during->other);
  }
  void resizeOnAttach()
  {
    onAttach = 0;
    setView(*during, Frame(0, 8, 12, 6));
  }
  void editOnReplacement()
  {
    onDetach = onConstruct = 0;
    LOKA_VERIFY(model->source->update(model->source->at(3).id, RowProps(3)) == EDIT_OK);
  }
} // namespace
namespace
{
  void cancelSourceReplay()
  {
    onBind = 0;
    Fixture &f = *during;
    LOKA_VERIFY(f.config.definition(f.list).applyPropsToNode(f.node()));
    LOKA_VERIFY(f.list.update(f.list.at(0).id, RowProps(4)) == EDIT_OK);
    verifyPass(f, 6, f.list);
  }
} // namespace
void testLazyListAdoptsSourceAfterReplay()
{
  Fixture f(12, false, false, 10, 5, true);
  f.scroll(Frame(0, 8, 10, 6));
  during = &f;
  onBind = checkDuringReplay;
  f.rebind(f.other);
  LOKA_VERIFY(!onBind);
  verifyPass(f, 7, f.other);
  LOKA_VERIFY(f.other.update(f.other.at(0).id, RowProps(5)) == EDIT_OK);
  verifyPass(f, 8, f.other);

  Fixture canceled(12, false, false, 10, 5, true);
  canceled.scroll(Frame(0, 8, 10, 6));
  during = &canceled;
  onBind = cancelSourceReplay;
  LOKA_VERIFY(canceled.config.definition(canceled.other).applyPropsToNode(canceled.node()));
  LOKA_VERIFY(!onBind);
  verifyPass(canceled, 6, canceled.list);
  canceled.drain();
  verifyPass(canceled, 7, canceled.list);
#ifdef NDEBUG
  Fixture skipped(12, false, false, 10, 5, true);
  LOKA_VERIFY(skipped.list.update(skipped.list.at(4).id, RowProps(5)) == EDIT_OK);
  LOKA_VERIFY(skipped.other.update(skipped.other.at(4).id, RowProps(-3)) == EDIT_OK);
  skipped.scroll(Frame(0, 8, 10, 6));
  skipped.rebind(skipped.other);
  Node *tail = skipped.canvas()->childrenHead()->nextInComposition->nextInComposition;
  LOKA_VERIFY(static_cast<RowNode *>(tail)->props.height == 5);
  verifyPass(skipped, 7, skipped.other);
#endif
}
void testLazyListResizeDuringInstallAndReattach()
{
  Fixture f(12, false, false, 10, 5, false, true);
  during = &f;
  onAttach = resizeOnAttach;
  f.scroll(Frame(0, 8, 10, 6));
  LOKA_VERIFY(!onAttach && f.view.get().width == 12);
  verifyPass(f, 6, f.list);
  const int before = binds;
  f.scroll(Frame(0, 8, 13, 6));
  LOKA_VERIFY(binds == before);
  verifyPass(f, 6, f.list);
  Root *root = static_cast<Root *>(SceneTestAccess::rootBoundary(f.scene));
  for (int i = 0; i < 2; ++i)
  {
    CanvasNode *old = f.canvas();
    root->shown.set(false);
    f.drain();
    const int parked = residentCalls;
    if (i)
    {
      setView(f, Frame(0, 8, 14, 6));
      LOKA_VERIFY(f.list.update(f.list.at(4).id, RowProps(4)) == EDIT_OK);
    }
    root->shown.set(true);
    f.drain();
    LOKA_VERIFY(f.canvas() == old && residentCalls > parked);
    verifyPass(f, 6, f.list);
  }
}
void testLazyListComposeTailOwnsItsWake()
{
  Fixture control;
  const unsigned coldWakes = static_cast<ObservedOwner *>(control.node())->layoutOnlyRequests;
  onConstruct = editOnReplacement;
  Fixture cold;
  LOKA_VERIFY(!onConstruct && static_cast<ObservedOwner *>(cold.node())->layoutOnlyRequests == coldWakes + 1);
  verifyPass(cold, 0, cold.list);
  for (int detach = 0; detach != 2; ++detach)
  {
    Fixture f;
    const ObservedOwner &owner = *static_cast<ObservedOwner *>(f.node());
    const unsigned before = owner.layoutOnlyRequests;
    if (detach)
      onDetach = editOnReplacement;
    else
      onConstruct = editOnReplacement;
    f.scroll(Frame(0, 8, 10, 6));
    LOKA_VERIFY(!onConstruct && !onDetach && owner.layoutOnlyRequests == before + 1);
    verifyPass(f, 6, f.list);
    f.drain();
    LOKA_VERIFY(owner.layoutOnlyRequests == before + 1 && !f.scene.hasPendingInvalidation());
  }
}
void testLazyListCaptureAndCancelReplay()
{
  Fixture f;
  f.scroll(Frame(0, 8, 10, 6));
  CanvasNode *old = f.canvas();
  setView(f, Frame(0, 0, 10, 3));
  LOKA_VERIFY(f.list.update(f.list.at(2).id, RowProps(4)) == EDIT_OK);
  LOKA_VERIFY(f.list.update(f.list.at(3).id, RowProps(4)) == EDIT_OK);
  const int before = binds;
  setView(f, Frame(0, 8, 10, 7));
  LOKA_VERIFY(f.canvas() == old && binds == before + 3);
  verifyPass(f, 6, f.list);
}
void testLazyListInvalidResidentPreservesReadyBottom()
{
#ifdef NDEBUG
  Fixture f;
  LOKA_VERIFY(f.list.update(f.list.at(2).id, RowProps(-2)) == EDIT_OK);
  const ObservedOwner &owner = *static_cast<ObservedOwner *>(f.node());
  const unsigned wake = owner.layoutOnlyRequests;
  LOKA_VERIFY(f.list.update(f.list.at(2).id, RowProps(-3)) == EDIT_OK);
  LOKA_VERIFY(owner.layoutOnlyRequests == wake);
  setView(f, Frame(0, 2, 11, 5));
  LOKA_VERIFY(f.canvas()->placement().extent.status == layout::LAZY_EXTENT_READY);
  CountVisits invalid(*f.canvas());
  const int before = residentCalls;
  LOKA_VERIFY(invalid.run(*f.canvas(), 2) == 17 && invalid.visited == 0);
  LOKA_VERIFY(f.canvas()->layoutStatus() == CANVAS_LAYOUT_INVALID_INPUT);
  LOKA_VERIFY(invalid.run(*f.canvas(), 2) == 17 && residentCalls == before + 3);
  LOKA_VERIFY(f.list.update(f.list.at(2).id, RowProps(6)) == EDIT_OK);
  verifyPass(f, 0, f.list);
#else
  std::fprintf(stderr, "[skip] incompatible retained Props assert in Debug\n");
#endif
}
namespace
{
  int skipBindings;
  unsigned short nestedIndex;
  void editOwedRow()
  {
    if (skipBindings-- > 0)
      return;
    onBind = 0;
    Fixture &f = *during;
    LOKA_VERIFY(f.other.update(f.other.at(nestedIndex).id, RowProps(4)) == EDIT_OK);
    setView(f, Frame(0, 8, 11, 7));
    verifyPass(f, 6, f.other);
  }
} // namespace
void testLazyListSavedTailMeasuresActualResidents()
{
  const unsigned short targets[] = {2, 2, 4, 4, 0};
  const int triggers[] = {0, 2, 2, 0, 0};
  for (unsigned i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i)
  {
    Fixture f(12, false, false, 10, 5, true);
    f.scroll(Frame(0, 8, 10, 7));
    CanvasNode *installed = f.canvas();
    during = &f;
    skipBindings = triggers[i];
    nestedIndex = targets[i];
    onBind = editOwedRow;
    LOKA_VERIFY(f.config.definition(f.other).applyPropsToNode(f.node()));
    LOKA_VERIFY(!onBind && f.canvas() == installed);
    verifyPass(f, i < 3 ? 6 : 7, f.other);
    f.drain();
    LOKA_VERIFY(f.canvas() == installed);
    verifyPass(f, 7, f.other);
    LOKA_VERIFY(!f.scene.hasPendingInvalidation());
  }
}

namespace
{
  class WarmRow;
  struct WarmProps : NodePropsBase<WarmProps>
  {
    typedef WarmProps TypeTag;
    typedef WarmRow NodeType;
    explicit WarmProps(const char *label = "")
        : text(label)
    {
    }
    bool operator<(const PropsBase &rhs) const
    {
      return rhs.propsTypeId() == this->propsTypeId() && text < static_cast<const WarmProps &>(rhs).text;
    }
    bool operator!=(const WarmProps &rhs) const
    {
      return text != rhs.text;
    }
    int lazyHeight(const LazyItemOffer &) const
    {
      return text == "short" ? 1 : 3;
    }
    std::string text;
  };

  enum WarmAction
  {
    SCROLL_TO_C,
    RETURN_TO_A,
    COMMIT_B,
    SHORTEN_B,
    EDIT_B
  };
  struct WarmTrace
  {
    explicit WarmTrace(WarmAction action)
        : action(action),
          view(Frame(0, 0, 10, 3)),
          owner(0),
          constructed(0),
          detached(0),
          reclaimedB(0)
    {
      tracker.addState(&view);
      LOKA_VERIFY(list.attach(&tracker, 3) == ATTACH_OK);
      LOKA_VERIFY(list.insert(0, WarmProps("A")) == EDIT_OK);
      LOKA_VERIFY(list.insert(1, WarmProps("B")) == EDIT_OK);
      LOKA_VERIFY(list.insert(2, WarmProps("C")) == EDIT_OK);
    }
    void select(int y)
    {
      StateTrackerGuard guard(&tracker);
      view.set(Frame(0, y, 10, 3));
    }
    CanvasNode *canvas() const
    {
      Node *fragment = owner->childrenHead()->asNestable()->childrenHead();
      return fragment->asNestable()->childrenHead()->asCanvasNode();
    }
    WarmRow *published() const;
    WarmAction action;
    PushStateTracker tracker;
    ObservableList<WarmProps> list;
    MutableState<Frame> view;
    BoundaryNode *owner;
    int constructed, detached, reclaimedB;
  };
  WarmTrace *warm;
  class WarmRow : public ComponentNodeWithProps<WarmProps>
  {
  public:
    explicit WarmRow(const WarmProps &p)
        : ComponentNodeWithProps<WarmProps>(p),
          instance(++warm->constructed)
    {
      this->state(local, 0);
    }
    virtual ~WarmRow()
    {
      if (instance == 2)
        ++warm->reclaimedB;
    }
    virtual void composeChildren(NodeComposition &) {}
    virtual void attachNode(NodeComposition &)
    {
      if (instance != 2)
        return;
      LOKA_VERIFY(this->props.text == "B");
      LOKA_VERIFY(warm->published()->instance == 1 && warm->published()->local.get() == 42);
      switch (warm->action)
      {
      case SCROLL_TO_C:
        warm->select(6);
        break;
      case RETURN_TO_A:
        LOKA_VERIFY(warm->list.update(warm->list.at(0).id, WarmProps("edited A")) == EDIT_OK);
        warm->select(0);
        break;
      case SHORTEN_B:
      case EDIT_B:
        LOKA_VERIFY(warm->list.update(warm->list.at(1).id, WarmProps(warm->action == SHORTEN_B ? "short" : "edited B"))
                    == EDIT_OK);
        break;
      case COMMIT_B:
        break;
      }
    }
    virtual void detachNode(NodeComposition &composition)
    {
      ComponentNodeWithProps<WarmProps>::detachNode(composition);
      if (!warm->owner) // The fixture has finished observing replacements before unmount.
        return;
      ++warm->detached;
      WarmRow *published = warm->published();
      if (instance == 2)
      {
        LOKA_VERIFY(published->instance == 1 && published->local.get() == 42);
      }
      else
      {
        LOKA_VERIFY(instance == 1 && local.get() == 42);
        const bool commitB = warm->action == COMMIT_B || warm->action == EDIT_B;
        LOKA_VERIFY(published->instance == (commitB ? 2 : 3));
      }
    }
    const int instance;
    NodeState<int> local;
  };
  WarmRow *WarmTrace::published() const
  {
    return static_cast<WarmRow *>(canvas()->childrenHead());
  }

  void checkWarmRedirect(bool fixed, WarmAction action)
  {
    WarmTrace trace(action);
    warm = &trace;
    typedef reservation::SeatNodes<reservation::Nodes<WarmRow, 1> > Seats;
    NullScenePlatformController platform;
    Scene scene(fixed ? LazyColumn(trace.list, Seats(), 3).cells(10, 3).margin(0).viewport(trace.view).clone()
                      : LazyList(trace.list, Seats(), 3).margin(0).viewport(trace.view).clone());
    scene.mount(&platform);
    SceneTestAccess::updateAttached(scene, true);
    scene.flushInvalidation();
    trace.owner = SceneTestAccess::rootBoundary(scene);
    LOKA_VERIFY(trace.published()->instance == 1 && trace.published()->props.text == "A");
    trace.published()->local.set(42);
    trace.select(3);
    // A redirect can retire B and then A on successive tracker runs.
    for (int i = 0; i < 4 && scene.hasPendingInvalidation(); ++i)
      scene.flushInvalidation();
    platform.drainNativeRetirements();

    WarmRow *row = trace.published();
    const bool cancelled = action == SCROLL_TO_C || action == RETURN_TO_A || action == SHORTEN_B;
    LOKA_VERIFY(trace.reclaimedB == (cancelled ? 1 : 0));
    LOKA_VERIFY(trace.detached == (cancelled && action != RETURN_TO_A ? 2 : 1));
    LOKA_VERIFY(trace.constructed == (action == SHORTEN_B ? 4 : (action == SCROLL_TO_C ? 3 : 2)));
    LOKA_VERIFY(trace.canvas()->childrenCount() == (action == SHORTEN_B ? 2u : 1u));
    switch (action)
    {
    case RETURN_TO_A:
      LOKA_VERIFY(row->instance == 1 && row->local.get() == 42);
      LOKA_VERIFY(row->props.text == "edited A");
      break;
    case SCROLL_TO_C:
      LOKA_VERIFY(row->instance == 3 && row->props.text == "C");
      break;
    case COMMIT_B:
      LOKA_VERIFY(row->instance == 2 && row->props.text == "B");
      break;
    case EDIT_B:
      LOKA_VERIFY(row->instance == 2 && row->props.text == "edited B");
      break;
    case SHORTEN_B:
      LOKA_VERIFY(row->instance == 3 && row->props.text == "short");
      LOKA_VERIFY(static_cast<WarmRow *>(row->nextInComposition)->props.text == "C");
      break;
    }
    const loka::app::scene::detail::SeatBuildRequest &request =
        loka::dsl::testing::SeatBuildRequestAccess::firstReservation(*trace.owner)->request();
    LOKA_VERIFY(loka::dsl::testing::SeatBuildRequestAccess::idle(request) && !request.retiring()
                && !scene.hasPendingInvalidation());
    scene.flushInvalidation();
    LOKA_VERIFY(trace.published() == row && !scene.hasPendingInvalidation());
    trace.owner = 0;
    SceneTestAccess::unmount(scene);
    scene.flushInvalidation();
    platform.drainNativeRetirements();
  }
} // namespace

void testLazyWindowSuccessfulAttachRedirects()
{
  for (int fixed = 0; fixed != 2; ++fixed)
  {
    checkWarmRedirect(fixed != 0, SCROLL_TO_C);
    checkWarmRedirect(fixed != 0, RETURN_TO_A);
    checkWarmRedirect(fixed != 0, COMMIT_B);
  }
  checkWarmRedirect(false, SHORTEN_B);
  checkWarmRedirect(false, EDIT_B);
  warm = 0;
}

namespace
{
  typedef loka::dsl::testing::SeatBuildRequestAccess RequestAccess;
  namespace seat = loka::app::scene::detail;
  typedef reservation::SeatNodes<reservation::Nodes<FragmentNode, 1> > FragmentSeats;
  class NestedRequestBoundary;
  class NestedRequestGeneration;
  struct NestedRequestProps : NodePropsBase<NestedRequestProps>
  {
    typedef NestedRequestProps TypeTag;
    typedef NestedRequestGeneration NodeType;
    explicit NestedRequestProps(NestedRequestBoundary *value)
        : owner(value)
    {
    }
    bool operator<(const PropsBase &) const
    {
      return false;
    }
    NestedRequestBoundary *owner;
  };

  class NestedRequestGeneration : public LazyScopeNode
  {
  public:
    typedef NestedRequestProps Props;
    typedef Props TypeTag;
    explicit NestedRequestGeneration(const Props &p)
        : props(p)
    {
      this->state(inner, 0);
    }
    virtual void declareScope(NodeComposition &c);
    virtual void attachNode(NodeComposition &);
    Props props;
    NodeState<int> inner;
  };

  class NestedRequestReservation
  {
  public:
    explicit NestedRequestReservation(BoundaryNode &owner)
        : owner_(owner),
          seat_(0)
    {
    }
    NestedRequestReservation(const NestedRequestReservation &other)
        : owner_(other.owner_),
          seat_(0)
    {
    }
    bool prepare()
    {
      if (!this->seat_)
      {
        seat::SeatLayoutTable table;
        LOKA_VERIFY(table.append(seat::NodeSlotLayout::of<NestedRequestGeneration>(1)));
        LOKA_VERIFY(table.append(seat::NodeSlotLayout::of<FragmentNode>(2)));
        this->seat_ = this->owner_.installSeatReservation(table, seat::PRESERVE_INSTALLED);
      }
      return this->seat_ != 0;
    }
    bool accepts(int) const
    {
      return true;
    }
    const seat::SeatReservation *reservation() const
    {
      return this->seat_;
    }

  private:
    BoundaryNode &owner_;
    const seat::SeatReservation *seat_;
  };

  class NestedRequestBoundary : public BoundaryNodeFor<NestedRequestBoundary>
  {
  public:
    explicit NestedRequestBoundary(const BoundaryPropsFor<NestedRequestBoundary> &p)
        : BoundaryNodeFor<NestedRequestBoundary>(p),
          declaring(0),
          discarded(0),
          leaves(0),
          failAttach(false)
    {
      this->state(key, 0);
    }
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(LazyScope(*this->key.state(), NestedRequestProps(this), NestedRequestReservation(*this)));
    }
    void declareNested(NodeComposition &c)
    {
      c.declare(Keyed(*this->declaring->inner.state(), this, &NestedRequestBoundary::declareLeaf, FragmentSeats()));
    }
    void declareLeaf(NodeComposition &c)
    {
      ++this->leaves;
      c.declare(Fragment());
    }
    virtual bool flushViewDirtyImmediately(NodeDirtyFlags) const
    {
      return false;
    }
    NodeState<int> key;
    NestedRequestGeneration *declaring;
    const StateBase *discarded;
    int leaves;
    bool failAttach;
  };

  void NestedRequestGeneration::declareScope(NodeComposition &c)
  {
    this->props.owner->declaring = this;
    c.declare(Keyed(*this->inner.state(), this->props.owner, &NestedRequestBoundary::declareNested, FragmentSeats()));
  }

  void NestedRequestGeneration::attachNode(NodeComposition &)
  {
    if (this->props.owner->key.get() == 1)
    {
      this->props.owner->discarded = this->inner.state();
      LOKA_VERIFY(RequestAccess::requestsObserving(*this->props.owner, this->props.owner->discarded) == 2);
      this->props.owner->key.set(0);
      if (this->props.owner->failAttach)
        this->props.owner->noteComposeAllocationFailure();
    }
  }

  void drainNestedRequests(Scene &scene)
  {
    for (int i = 0; i < 5; ++i)
      scene.flushInvalidation();
  }

  void checkDiscardedNestedRequests(bool failAttach)
  {
    NullScenePlatformController platform;
    Scene scene((Boundary<NestedRequestBoundary>()));
    scene.mount(&platform);
    SceneTestAccess::updateAttached(scene, true);
    scene.flushInvalidation();
    NestedRequestBoundary &owner = *static_cast<NestedRequestBoundary *>(SceneTestAccess::rootBoundary(scene));
    NestedRequestGeneration *installed = owner.declaring;
    owner.failAttach = failAttach;
    owner.key.set(1);
    drainNestedRequests(scene);
    LOKA_VERIFY(owner.discarded);
    LOKA_VERIFY(RequestAccess::requestsObserving(owner, owner.discarded) == 0);
    LOKA_VERIFY(RequestAccess::requestsObserving(owner, installed->inner.state()) == 2);

    owner.key.set(2);
    drainNestedRequests(scene);
    NestedRequestGeneration *current = owner.declaring;
    LOKA_VERIFY(current != installed && RequestAccess::requestsObserving(owner, current->inner.state()) == 2);
    const int before = owner.leaves;
    current->inner.set(1);
    drainNestedRequests(scene);
    LOKA_VERIFY(owner.leaves == before + 1);
    SceneTestAccess::unmount(scene);
    scene.flushInvalidation();
    platform.drainNativeRetirements();
  }
} // namespace

void testLazyScopeDiscardedNestedRequests()
{
  checkDiscardedNestedRequests(false);
  checkDiscardedNestedRequests(true);
}

namespace
{
  class DocumentRows : public BoundaryNodeFor<DocumentRows>
  {
  public:
    explicit DocumentRows(const BoundaryPropsFor<DocumentRows> &p)
        : BoundaryNodeFor<DocumentRows>(p)
    {
    }
    virtual void composeNode(NodeComposition &c)
    {
      typedef reservation::SeatNodes<
          reservation::Nodes<RowNode,
                             1,
                             reservation::Nodes<doc::ParagraphNode, 1, reservation::Nodes<AttributedTextNode, 1> > > >
          Seats;
      c.declare(Column() << LazyList(*model->source, Seats(), 4).viewport(*model->viewport)
                         << LazyList(*model->other, Seats(), 4).viewport(*model->viewport));
    }
  };
} // namespace

void testLazyTextDocumentRender()
{
  PushStateTracker tracker;
  List measured, fixed;
  LOKA_VERIFY(measured.attach(&tracker, 1) == ATTACH_OK && fixed.attach(&tracker, 1) == ATTACH_OK);
  LOKA_VERIFY(measured.insert(0, RowProps(MEASURE_TEXT)) == EDIT_OK && fixed.insert(0, RowProps(3)) == EDIT_OK);
  MutableState<Frame> view(Frame(0, 0, 32, 20));
  Model page = {&measured, &fixed, &view, 0, false, false};
  model = &page;
  documentRows = true;
  std::string markdown;
  LOKA_VERIFY(doc::RenderMarkdown(Boundary<DocumentRows>(), markdown));
  LOKA_VERIFY(markdown == "fixed\n");
  documentRows = false;
  model = 0;
}

void testLazyTextOwnerRefusal()
{
  using loka::app::testing::NullTextMeasurementAccess;
  Fixture f(12, false, false, 10, 5, false, false, MEASURE_TEXT);
  LOKA_VERIFY(f.canvas()->placement().extent.frame.height == 120);
  NullTextMeasurementAccess::failMeasure(3);
  calls = 0;
  f.scroll(Frame(0, 0, 11, 5));
  LOKA_VERIFY(calls == 3 && f.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
  f.window(0, 0);
  f.rebind(f.list);
  f.drain();
  f.drain();
  LOKA_VERIFY(calls == 3);
  f.scroll(Frame(0, 1, 11, 5));
  LOKA_VERIFY(calls == 8 && f.canvas()->placement().extent.frame.height == 120);
  for (unsigned i = 0; i < 5; ++i)
  {
    f.scroll(Frame(0, 24 * i, 11, 1));
    f.window(i, 1);
  }
  LOKA_VERIFY(calls == 8);
}

void testLazyTextDeltaRefusal()
{
  for (int insert = 0; insert <= 1; ++insert)
  {
    Fixture f;
    const ObservedOwner &owner = *static_cast<ObservedOwner *>(f.node());
    const unsigned wake = owner.layoutOnlyRequests;
    loka::app::testing::NullTextMeasurementAccess::failMeasure(1);
    calls = 0;
    LOKA_VERIFY(
        (insert ? f.list.insert(2, RowProps(MEASURE_TEXT)) : f.list.update(f.list.at(2).id, RowProps(MEASURE_TEXT)))
        == EDIT_OK);
    LOKA_VERIFY(owner.layoutOnlyRequests == wake + 1);
    f.drain();
    LOKA_VERIFY(calls == 1 && f.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
    f.scroll(Frame(0, 6, 10, 1));
    LOKA_VERIFY(f.canvas()->placement().extent.frame.height == (insert ? 39 : 36));
    f.window(2, 1);
  }
}

void testLazyTextMissingPredecessor()
{
  Fixture f;
  Props p(f.other, Nodes(), 16);
  lazy_view_detail::ListGeometry<RowProps> geometry(p);
  lazy_view_detail::EntryChanges changes;
  MutableState<LazyViewKey> prior;
  Frame view(0, 0, 10, 5);
  geometry.select(view, changes, prior);
  LOKA_VERIFY(geometry.extent().frame.height == 20);
  LOKA_VERIFY(f.other.update(f.other.at(1).id, RowProps(7)) == EDIT_OK);
  LOKA_VERIFY(f.other.update(f.other.at(3).id, RowProps(MEASURE_TEXT)) == EDIT_OK);
  calls = 0;
  geometry.select(view, changes, prior);
  LOKA_VERIFY(calls == 1 && geometry.extent().status == layout::LAZY_EXTENT_INVALID_INPUT);
  geometry.select(view, changes, prior);
  LOKA_VERIFY(calls == 1);
  ++view.y;
  geometry.select(view, changes, prior, &f.scene);
  LOKA_VERIFY(calls == 6 && geometry.extent().frame.height == 43);
  int end = 0;
  for (unsigned short i = 0; i < f.other.size(); ++i)
  {
    const layout::LazyWindow one = {i, 1};
    int base = -1;
    LOKA_VERIFY(geometry.currentBase(LazyViewKey(one, f.other.revision().get().structure), base) && base == end);
    const RowProps &row = f.other.at(i).value;
    end += row.height == MEASURE_TEXT ? 24 : row.pixels(view.width);
  }
  LOKA_VERIFY(geometry.extent().frame.height == end);
  // A successful delta sample also survives fallback to a full rebuild.
  LOKA_VERIFY(f.other.update(f.other.at(0).id, RowProps(6)) == EDIT_OK);
  LOKA_VERIFY(f.other.update(f.other.at(4).id, RowProps(MEASURE_TEXT)) == EDIT_OK);
  calls = 0;
  geometry.select(view, changes, prior, &f.scene);
  LOKA_VERIFY(calls == 5 && geometry.extent().frame.height == 65);
  calls = 0;
  LOKA_VERIFY(f.other.update(f.other.at(2).id, RowProps(BAD_WIDTH)) == EDIT_OK);
  geometry.select(view, changes, prior, &f.scene);
  LOKA_VERIFY(geometry.extent().status == layout::LAZY_EXTENT_INVALID_INPUT);
  ++view.y;
  geometry.select(view, changes, prior, &f.scene);
  LOKA_VERIFY(calls == 1);
}

void testLazyTextResidentRefusal()
{
  Fixture f(12, false, false, 10, 5, false, false, MEASURE_TEXT);
  setView(f, Frame(0, 2, 11, 5));
  CountVisits visits(*f.canvas());
  loka::app::testing::NullTextMeasurementAccess::failMeasure(1);
  LOKA_VERIFY(visits.run(*f.canvas()) == 120 && visits.visited == 0);
  LOKA_VERIFY(f.canvas()->placement().extent.status == layout::LAZY_EXTENT_READY);
  LOKA_VERIFY(visits.run(*f.canvas()) == 120 && visits.visited == 1);
  const int previous = residentCalls;
  LOKA_VERIFY(visits.run(*f.canvas()) == 120 && residentCalls == previous);
}

namespace
{
  struct HookMeasurement
  {
    int lazyHeight(const LazyItemOffer &offer) const
    {
      int out = -77;
      const bool answered = offer.queryTextHeight(String("x"), TextStyle(), BlockStyle(), 10, out);
      LOKA_VERIFY(!answered && out == -77);
      return 1;
    }
  };
  void checkDetachedMeasurement()
  {
    onDetach = 0;
    int height = -77;
    LOKA_VERIFY(!lazy_view_detail::ItemHeight<HookMeasurement>::read(HookMeasurement(), 10, &during->scene, height));
  }
  struct PaddedLabel
  {
    const char *label;
    loka::app::TextStyle style;
    loka::app::BlockStyle block;
    int lazyHeight(const loka::app::LazyItemOffer &offer) const
    {
      int leaf = -1;
      LOKA_VERIFY(
          offer.queryTextHeight(loka::core::String(this->label), this->style, this->block, offer.width - 16, leaf));
      return leaf + 16;
    }
  };
} // namespace
void testLazyTextSceneLifetime()
{
  Fixture f(12, false, false, 10, 1, false, false, MEASURE_TEXT);
  LOKA_VERIFY(f.canvas()->placement().extent.frame.height == 24);
  LOKA_VERIFY(!f.scene.textEnvironmentRevision());
  during = &f;
  onDetach = checkDetachedMeasurement;
  SceneTestAccess::updateAttached(f.scene, false);
  LOKA_VERIFY(!onDetach);
  checkDetachedMeasurement();
  SceneTestAccess::updateAttached(f.scene, true);
  f.drain();
  LOKA_VERIFY(f.canvas()->placement().extent.frame.height == 24);
  onDetach = checkDetachedMeasurement;
  SceneTestAccess::unmount(f.scene);
  LOKA_VERIFY(!onDetach);
  during = 0;
}

void testLazyTextMixedOutcomes()
{
  const QuerySequence cases[] = {REFUSE_THEN_INVALID, INVALID_THEN_REFUSE, INVALID_ONLY};
  for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
  {
    const bool retry = cases[i] != INVALID_ONLY;
    Fixture f(12, false, false, 10, 1, false, false, MEASURE_TEXT);
    nextSequence = cases[i];
    if (retry)
      loka::app::testing::NullTextMeasurementAccess::failMeasure(1);
    f.scroll(Frame(0, 0, 11, 5));
    LOKA_VERIFY(f.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
    const int before = calls;
    f.scroll(Frame(0, 1, 11, 5));
    if (retry)
      LOKA_VERIFY(calls == before + 1 && f.canvas()->placement().extent.frame.height == 24);
    else
      LOKA_VERIFY(calls == before && f.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);

    setView(f, Frame(0, 1, 12, 5));
    f.drain();
    setView(f, Frame(0, 1, 13, 5));
    CountVisits visits(*f.canvas());
    nextSequence = cases[i];
    if (retry)
      loka::app::testing::NullTextMeasurementAccess::failMeasure(1);
    LOKA_VERIFY(visits.run(*f.canvas()) == 24 && visits.visited == 0);
    const int prepared = residentCalls;
    LOKA_VERIFY(visits.run(*f.canvas()) == 24);
    LOKA_VERIFY(visits.visited == (retry ? 1u : 0u) && residentCalls == prepared + (retry ? 1 : 0));
  }
}

void testLazyTextNullParity()
{
  using namespace loka::app;
  struct Example
  {
    const char *label;
    int width;
    TextWrap wrap;
    int advance;
    int points;
  };
  const Example cases[] = {{"abcd", 31, TEXT_WRAP_CHAR, 24, 0},
                           {"abcd", 33, TEXT_WRAP_CHAR, 12, 0},
                           {"", 20, TEXT_WRAP_WORD, 12, 0},
                           {"a\nb", 40, TEXT_WRAP_NONE, 24, 0},
                           {"a\nb", 16, TEXT_WRAP_WORD, 24, 0},
                           {"a\nb", 10, TEXT_WRAP_WORD, 24, 0},
                           {"a\n", 16, TEXT_WRAP_NONE, 36, 18}};
  Fixture fixture;
  for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
  {
    const Example &e = cases[i];
    const PaddedLabel row = {
        e.label, e.points ? TextStyle(TextSizeValue::points(e.points)) : TextStyle(), BlockStyle().wrap(e.wrap)};
    int answer;
    LOKA_VERIFY(lazy_view_detail::ItemHeight<PaddedLabel>::read(row, e.width, &fixture.scene, answer));
    BoxNode box(Box().padding(8).props);
    TextProps text(e.label);
    text.textStyle_ = row.style;
    text.blockStyle_ = row.block;
    box.addChild(new TextNode(text));
    scene::LayoutState state;
    state.y = 7;
    state.width = static_cast<short>(e.width);
    const int advance = fixture.platform.projectLayoutForTesting(&box, state) - state.y;
    LOKA_VERIFY(advance == answer && advance == 16 + e.advance);
  }
}

namespace
{
  class EnvironmentProjection : public NullScenePlatformController
  {
  public:
    EnvironmentProjection()
        : scale(0),
          reads(0)
    {
    }
    virtual bool readTextEnvironment(TextEnvironmentStamp &out) const
    {
      ++this->reads;
      if (!this->scale)
        return false;
      out = TextEnvironmentStamp(this->scale, this);
      return true;
    }
    virtual bool queryTextHeight(const String &, const TextStyle &, const BlockStyle &, int width, int &out) const
    {
      out = this->scale == 4 ? SHRT_MAX : (this->scale < 2 ? 3 : (width == 1 ? 4 : 2));
      return true;
    }
    unsigned long scale;
    mutable unsigned reads;
  };

  class CountingViewport : public MutableState<Frame>
  {
  public:
    CountingViewport()
        : MutableState<Frame>(Frame(0, 0, 10, 6)),
          reads(0)
    {
    }
    virtual Frame get() const
    {
      ++this->reads;
      return MutableState<Frame>::get();
    }
    mutable unsigned reads;
  };

  struct EnvironmentModel
  {
    explicit EnvironmentModel(bool fixed = false)
    {
      LOKA_VERIFY(this->list.attach(&this->tracker, 4) == ATTACH_OK);
      for (unsigned short i = 0; i < 4; ++i)
        LOKA_VERIFY(this->list.insert(i, RowProps(i % 2 ? SHRINKING : GROWING)) == EDIT_OK);
      this->config.source = &this->list;
      this->config.viewport = &this->viewport;
      this->config.fixed = fixed;
      this->config.swap = 0;
      this->config.park = false;
      model = &this->config;
    }
    ~EnvironmentModel()
    {
      model = 0;
    }
    WindowProps props() const
    {
      WindowProps props;
      props.visible(true).scene(new Scene(Boundary<Root>()));
      return props;
    }
    Model config;
    PushStateTracker tracker;
    List list;
    CountingViewport viewport;
    NullPlatformContext context;
  };

  struct EnvironmentObserver
  {
    Window &window;
    unsigned writes;
    static void nestedCompletion(void *data)
    {
      LOKA_VERIFY(Operation::isSettling());
      static_cast<App *>(data)->reconcileAtCompletion();
    }
    static void changed(void *data)
    {
      EnvironmentObserver &self = *static_cast<EnvironmentObserver *>(data);
      LOKA_VERIFY(self.window.getTracker()->phase() != TRACKER_IDLE);
      LOKA_VERIFY(self.window.textEnvironmentRevision().trackerOwner() == self.window.getTracker());
      ++self.writes;
    }
  };

  class EnvironmentVisits : public CountVisits
  {
  public:
    explicit EnvironmentVisits(CanvasNode &canvas)
        : CountVisits(canvas)
    {
    }
    virtual int layoutChild(Node *, const LayoutState &state)
    {
      LOKA_VERIFY(this->visited < 2);
      this->frames[this->visited++] = Frame(state.x, state.y, state.width, state.height);
      return state.y + state.height;
    }
    Frame frames[2];
  };
  CanvasNode &environmentCanvas(Window &window)
  {
    Node *owner = SceneTestAccess::rootBoundary(*window.scene())->childrenHead();
    Node *generation = owner->asBoundary()->childrenHead();
    Node *fragment = generation ? generation->asNestable()->childrenHead() : 0;
    Node *installed = fragment ? fragment->asNestable()->childrenHead() : 0;
    LOKA_VERIFY(installed && installed->asCanvasNode());
    return *installed->asCanvasNode();
  }

  /** Inspects the first admission in the two-admission driver, immediately before publication. */
  class FirstEnvironmentCompletion : public WindowAdmissionTestApp
  {
  public:
    explicit FirstEnvironmentCompletion(Window &window)
        : WindowAdmissionTestApp(window),
          window_(window)
    {
    }
    void reconcileAtCompletion(App::CompletionEntry entry)
    {
      LOKA_VERIFY(this->window_.textEnvironmentRevision().get() == 0);
      CanvasNode &canvas = environmentCanvas(this->window_);
      LOKA_VERIFY(canvas.placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT && canvas.childrenCount() == 0);
      WindowAdmissionTestApp::reconcileAtCompletion(entry);
    }

  private:
    Window &window_;
  };
} // namespace

void testWindowTextEnvironmentCompletion()
{
  LOKA_VERIFY(!(TextEnvironmentStamp(0, 0) == TextEnvironmentStamp()));
  EnvironmentModel rows(true);
  EnvironmentProjection first, second;
  NullWindow a(&rows.context, rows.props(), &first);
  NullWindow *b = new NullWindow(&rows.context, rows.props(), &second);
  WindowAdmissionTestApp app(a, b);
  app.flush();
  LOKA_VERIFY(!first.reads && !second.reads);
  {
    PushStateTracker tracker;
    MutableState<int> trigger(0);
    tracker.addState(&trigger);
    tracker.setInvalidateCallback(&EnvironmentObserver::nestedCompletion, &app);
    Operation turn;
    {
      StateTrackerGuard guard(&tracker);
      trigger.set(1);
    }
    turn.close();
    LOKA_VERIFY(!first.reads && !second.reads);
  }
  EnvironmentObserver observer = {a, 0};
  a.textEnvironmentRevision().bind(&EnvironmentObserver::changed, &observer, false);
  app.reconcileAtCompletion();
  LOKA_VERIFY(first.reads == 1 && second.reads == 1 && observer.writes == 0);
  rows.viewport.reads = 0;
  {
    BorrowScope borrow(first);
    first.scale = 1;
    app.reconcileAtCompletion();
    first.scale = 2;
  }
  LOKA_VERIFY(first.reads == 1 && second.reads == 2 && observer.writes == 0);
  app.reconcileAtCompletion();
  LOKA_VERIFY(first.reads == 2 && second.reads == 3 && observer.writes == 1 && a.textEnvironmentRevision().get() == 1);
  app.reconcileAtCompletion();
  LOKA_VERIFY(first.reads == 3 && second.reads == 4 && observer.writes == 1);
  LOKA_VERIFY(rows.viewport.reads == 0);
  first.scale = 0;
  app.reconcileAtCompletion();
  LOKA_VERIFY(first.reads == 4 && observer.writes == 1);
  first.scale = second.scale = 3;
  a.teardownScene();
  app.requestWindowClose(b);
  app.reconcileAtCompletion();
  LOKA_VERIFY(first.reads == 4 && second.reads == 5 && observer.writes == 1 && !b->textEnvironmentRevision().get());
  a.textEnvironmentRevision().unbind(&EnvironmentObserver::changed, &observer);
}

void testWindowTextEnvironmentInheritedCompletion()
{
  EnvironmentModel rows(true);
  EnvironmentProjection rail;
  NullWindow window(&rows.context, rows.props(), &rail);
  WindowAdmissionTestApp app(window);
  app.flush();
  const App::CompletionEntry entry = App::completionEntry();
  Operation outer;
  rail.scale = 1;
  loka::app::testing::AppTestAccess::completeTurn(app);
  LOKA_VERIFY(rail.reads == 0 && window.textEnvironmentRevision().get() == 0);
  rail.scale = 2;
  outer.settle();
  app.admitAndApplyWindows();
  app.reconcileAtCompletion(entry);
  LOKA_VERIFY(rail.reads == 1 && window.textEnvironmentRevision().get() == 1);
  outer.close();
  app.reclaimWindows();
}

void testLazyTextEnvironmentLayout()
{
  EnvironmentModel rows;
  EnvironmentProjection rail;
  NullWindow window(&rows.context, rows.props(), &rail);
  WindowAdmissionTestApp app(window);
  app.flush();
  ObservedOwner &owner = *static_cast<ObservedOwner *>(SceneTestAccess::rootBoundary(*window.scene())->childrenHead());
  Node *generation = owner.childrenHead();
  CanvasNode &canvas = *generation->asNestable()->childrenHead()->asNestable()->childrenHead()->asCanvasNode();
  EnvironmentVisits visits(canvas);
  LOKA_VERIFY(visits.run(canvas) == 12 && visits.visited == 2 && visits.frames[1].y == 3);

  Props props(rows.list, Nodes(), 4);
  props.viewport = &rows.viewport;
  lazy_view_detail::ListGeometry<RowProps> snapshot(props);
  lazy_view_detail::EntryChanges changes;
  MutableState<LazyViewKey> prior;
  const LazyViewKey key = snapshot.select(rows.viewport.get(), changes, prior, window.scene());
  int base = -1;
  LOKA_VERIFY(snapshot.seed(key, rows.list.revision().get().content, base, window.scene()));
  calls = residentCalls = 0;
  const unsigned wake = owner.layoutOnlyRequests;
  rail.scale = 2;
  rail.reads = 0;
  LOKA_VERIFY(visits.run(canvas) == 12 && visits.frames[1].y == 3);
  LOKA_VERIFY(rail.reads == 0);
  app.reconcileAtCompletion();
  LOKA_VERIFY(calls == 4 && canvas.placement().extent.frame.height == 12);
  LOKA_VERIFY(!snapshot.seed(key, rows.list.revision().get().content, base, window.scene()));
  LOKA_VERIFY(owner.layoutOnlyRequests == wake + 1 && owner.childrenHead() == generation);
  LOKA_VERIFY(visits.run(canvas) == 12 && residentCalls == 2);
  LOKA_VERIFY(visits.frames[0] == Frame(0, 0, 10, 4) && visits.frames[1] == Frame(0, 4, 10, 2));
  app.reconcileAtCompletion();
  LOKA_VERIFY(visits.run(canvas) == 12 && residentCalls == 2 && calls == 4 && rail.reads == 8);

  rail.scale = 3;
  window.teardownScene();
  app.reconcileAtCompletion();
  LOKA_VERIFY(calls == 4 && rail.reads == 8);
}

void testLazyTextEnvironmentFirstAdmission()
{
  EnvironmentModel rows;
  EnvironmentProjection rail;
  rail.scale = 2;
  NullWindow window(&rows.context, rows.props(), &rail);
  FirstEnvironmentCompletion app(window);
  RunWindowAdmissionOperation(app);
  LOKA_VERIFY(window.textEnvironmentRevision().get() == 1);
  CanvasNode &canvas = environmentCanvas(window);
  EnvironmentVisits visits(canvas);
  LOKA_VERIFY(visits.run(canvas) == 12 && visits.visited == 2 && visits.frames[1] == Frame(0, 4, 10, 2));
}

void testLazyTextEnvironmentRoundTrip()
{
  EnvironmentModel rows;
  EnvironmentProjection rail;
  rail.scale = 1;
  NullWindow window(&rows.context, rows.props(), &rail);
  WindowAdmissionTestApp app(window);
  app.operationLoop();
  CanvasNode &canvas = environmentCanvas(window);
  EnvironmentVisits visits(canvas);
  LOKA_VERIFY(visits.run(canvas) == 12 && visits.frames[1].y == 3);
  calls = 0;
  {
    BorrowScope borrow(rail);
    rail.scale = 2;
    rows.viewport.set(Frame(0, 4, 11, 1));
    LOKA_VERIFY(canvas.placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
    rail.scale = 1;
  }
  app.reconcileAtCompletion();
  app.flush();
  CanvasNode &empty = environmentCanvas(window);
  LOKA_VERIFY(window.textEnvironmentRevision().get() == 1 && calls == 1);
  LOKA_VERIFY(empty.childrenCount() == 0 && empty.placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
  rows.viewport.set(Frame(0, 5, 11, 1));
  app.flush();
  CanvasNode &recovered = environmentCanvas(window);
  EnvironmentVisits second(recovered);
  LOKA_VERIFY(calls == 5 && recovered.placement().firstIndex == 1 && recovered.childrenCount() == 1);
  LOKA_VERIFY(second.run(recovered) == 12 && second.visited == 1 && second.frames[0] == Frame(0, 3, 11, 3));
}

void testLazyTextEnvironmentPaddedRefusal()
{
  for (unsigned edit = 0; edit < 3; ++edit)
  {
    EnvironmentModel rows;
    if (edit == 0)
      LOKA_VERIFY(rows.list.update(rows.list.at(0).id, RowProps(PADDED)) == EDIT_OK);
    if (edit == 2)
      LOKA_VERIFY(rows.list.remove(rows.list.at(3).id) == EDIT_OK);
    EnvironmentProjection rail;
    rail.scale = 1;
    NullWindow window(&rows.context, rows.props(), &rail);
    WindowAdmissionTestApp app(window);
    app.operationLoop();
    calls = 0;
    const int width = edit == 0 ? 11 : 10;
    {
      BorrowScope borrow(rail);
      // This successful native leaf would make the padded row exceed SHRT_MAX.
      rail.scale = 4;
      if (edit == 0)
        rows.viewport.set(Frame(0, 0, width, 6));
      else if (edit == 1)
        LOKA_VERIFY(rows.list.update(rows.list.at(0).id, RowProps(PADDED)) == EDIT_OK);
      else
        LOKA_VERIFY(rows.list.insert(0, RowProps(PADDED)) == EDIT_OK);
      LOKA_VERIFY(environmentCanvas(window).placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
      rail.scale = 1;
    }
    app.reconcileAtCompletion();
    app.flush();
    LOKA_VERIFY(calls == 1 && environmentCanvas(window).childrenCount() == 0);
    rows.viewport.set(Frame(0, 1, width, 6));
    app.flush();
    CanvasNode &recovered = environmentCanvas(window);
    EnvironmentVisits visits(recovered);
    LOKA_VERIFY(calls == 5 && recovered.childrenCount() == 2 && visits.run(recovered) == 13 && visits.frames[1].y == 4);
  }
}

void testLazyTextEnvironmentMissingReport()
{
  EnvironmentModel rows;
  EnvironmentProjection rail;
  rail.scale = 2;
  NullWindow window(&rows.context, rows.props(), &rail);
  WindowAdmissionTestApp app(window);
  app.operationLoop();
  CanvasNode &canvas = environmentCanvas(window);
  EnvironmentVisits visits(canvas);
  LOKA_VERIFY(visits.run(canvas) == 12 && visits.frames[1].y == 4);
  residentCalls = 0;
  {
    BorrowScope borrow(rail);
    // The owner has the new width. The first resident measurement at that width loses its report.
    rows.viewport.set(Frame(0, 0, 11, 6));
    rail.scale = 0;
    LOKA_VERIFY(visits.run(canvas) == 12 && visits.visited == 0 && residentCalls == 1);
    rail.scale = 2;
  }
  app.reconcileAtCompletion();
  LOKA_VERIFY(window.textEnvironmentRevision().get() == 1);
  LOKA_VERIFY(visits.run(canvas) == 12 && residentCalls == 3 && visits.frames[1] == Frame(0, 4, 11, 2));
  LOKA_VERIFY(visits.run(canvas) == 12 && residentCalls == 3);

  {
    BorrowScope borrow(rail);
    rail.scale = 0;
    rows.viewport.set(Frame(0, 0, 12, 6));
    LOKA_VERIFY(canvas.placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
    LOKA_VERIFY(visits.run(canvas) == 0 && visits.visited == 0);
    rail.scale = 2;
  }
  app.reconcileAtCompletion();
  app.flush();
  LOKA_VERIFY(window.textEnvironmentRevision().get() == 1 && environmentCanvas(window).childrenCount() == 0);
  rows.viewport.set(Frame(0, 1, 12, 5));
  app.flush();
  CanvasNode &recovered = environmentCanvas(window);
  EnvironmentVisits finalVisits(recovered);
  LOKA_VERIFY(finalVisits.run(recovered) == 12 && finalVisits.frames[1] == Frame(0, 4, 12, 2));
}

void testLazyTextEnvironmentGenerationSeed()
{
  EnvironmentModel rows;
  EnvironmentProjection rail;
  NullWindow window(&rows.context, rows.props(), &rail);
  WindowAdmissionTestApp app(window);
  app.flush();
  rail.scale = 2;
  app.reconcileAtCompletion();
  rows.viewport.set(Frame(0, 4, 10, 2));
  app.flush();
  Node *generation = SceneTestAccess::rootBoundary(*window.scene())->childrenHead()->asBoundary()->childrenHead();
  Node *fragment = generation ? generation->asNestable()->childrenHead() : 0;
  Node *installed = fragment ? fragment->asNestable()->childrenHead() : 0;
  LOKA_VERIFY(installed && installed->asCanvasNode());
  CanvasNode &canvas = *installed->asCanvasNode();
  LOKA_VERIFY(canvas.placement().firstIndex == 1 && canvas.childrenCount() == 1);
  EnvironmentVisits visits(canvas);
  LOKA_VERIFY(visits.run(canvas) == 12 && visits.visited == 1 && visits.frames[0] == Frame(0, 4, 10, 2));
}

void testLazyTextEnvironmentBindingLifetime()
{
  EnvironmentModel rows;
  rows.config.park = true;
  EnvironmentProjection rail;
  NullWindow window(&rows.context, rows.props(), &rail);
  WindowAdmissionTestApp app(window);
  app.flush();
  Root &root = *static_cast<Root *>(SceneTestAccess::rootBoundary(*window.scene()));
  Node *owner = root.childrenHead();
  while (owner && owner->propsTypeId() != Props::staticTypeId())
    owner = owner->asNestable() ? owner->asNestable()->childrenHead() : 0;
  LOKA_VERIFY(owner);
  Node *generation = owner->asBoundary()->childrenHead();
  CanvasNode &canvas = *generation->asNestable()->childrenHead()->asNestable()->childrenHead()->asCanvasNode();
  EnvironmentVisits visits(canvas);
  rail.scale = 2;
  rows.viewport.reads = 0;
  app.reconcileAtCompletion();
  LOKA_VERIFY(rows.viewport.reads == 1);
  LOKA_VERIFY(rows.config.definition(rows.list).applyPropsToNode(owner));
  app.flush();
  rail.scale = 1;
  rows.viewport.reads = 0;
  app.reconcileAtCompletion();
  LOKA_VERIFY(rows.viewport.reads == 1);
  LOKA_VERIFY(visits.run(canvas) == 12 && visits.frames[1].y == 3);

  rows.viewport.reads = 0;
  rows.viewport.set(Frame(0, 0, 10, 6), true);
  const unsigned liveViewport = rows.viewport.reads;
  LOKA_VERIFY(liveViewport == 1);
  root.shown.set(false);
  app.flush();
  rows.viewport.reads = 0;
  rows.viewport.set(Frame(0, 0, 10, 6), true);
  const unsigned parkedViewport = rows.viewport.reads;
  rows.viewport.reads = 0;
  rail.scale = 2;
  app.reconcileAtCompletion();
  LOKA_VERIFY(window.textEnvironmentRevision().get() == 3 && parkedViewport == liveViewport
              && rows.viewport.reads == parkedViewport);
  residentCalls = 0;
  root.shown.set(true);
  app.flush();
  LOKA_VERIFY(visits.run(canvas) == 12 && residentCalls == 2);
  LOKA_VERIFY(visits.frames[0] == Frame(0, 0, 10, 4) && visits.frames[1] == Frame(0, 4, 10, 2));
  LOKA_VERIFY(visits.run(canvas) == 12 && residentCalls == 2);

  rows.config.fixed = true;
  LOKA_VERIFY(window.sceneManager()->requestReplacement(new Scene(Boundary<Root>())));
  app.admitAndApplyWindows();
  rows.viewport.reads = 0;
  rail.scale = 3;
  app.reconcileAtCompletion();
  LOKA_VERIFY(window.textEnvironmentRevision().get() == 4 && rows.viewport.reads == 0);
  app.reclaimWindows();
  rail.scale = 4;
  app.reconcileAtCompletion();
  LOKA_VERIFY(window.textEnvironmentRevision().get() == 5 && rows.viewport.reads == 0);
}
