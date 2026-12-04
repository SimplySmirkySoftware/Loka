#include "LazyVariableListTests.hpp"
#include "app/layout/CanvasLayout.hpp"
#include "app/nodes/nestable/LazyList.hpp"
#include "app/nodes/nestable/Match.hpp"
#include "platform/null/NullScenePlatformController.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "support/LokaAllocFailure.hpp"
#include "support/TestVerify.hpp"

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
  int calls, binds;
  class RowNode;
  struct RowProps : NodePropsBase<RowProps>
  {
    typedef RowProps TypeTag;
    typedef RowNode NodeType;
    explicit RowProps(int h = 3)
        : height(h)
    {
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
      ++calls;
      return height == -1 ? offer.width : height;
    }
    int height;
  };
  class RowNode : public ComponentNodeWithProps<RowProps>
  {
  public:
    explicit RowNode(const RowProps &p)
        : ComponentNodeWithProps<RowProps>(p)
    {
    }
    virtual void composeChildren(NodeComposition &) {}
    virtual void declareBindings(BindingToken &)
    {
      ++binds;
    }
  };
  typedef ObservableList<RowProps> List;
  typedef reservation::SeatNodes<reservation::Nodes<RowNode, 1> > Nodes;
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
    bool fixed;
    Definition definition(List &list, unsigned maximum = 16) const
    {
      Props p(list, Nodes(), maximum);
      p.viewport = viewport;
      p.margin = 0;
      return Definition(p);
    }
  };
  Model *model;
  class Root : public BoundaryNodeFor<Root>
  {
  public:
    explicit Root(const BoundaryPropsFor<Root> &p)
        : BoundaryNodeFor<Root>(p)
    {
    }
    virtual void composeNode(NodeComposition &c)
    {
      if (model->fixed)
        c.declare(LazyColumn(*model->source, Nodes(), 16).cells(10, 3).viewport(*model->viewport));
      else if (model->swap)
        c.declare(Fragment() << Match(*model->swap)
                                    .arm(false, model->definition(*model->source))
                                    .otherwise(model->definition(*model->other)));
      else
        c.declare(BoundaryDefinition<Props, ObservedOwner>(model->definition(*model->source).props));
    }
  };
  struct Fixture
  {
    Fixture(
        unsigned short capacity = 12, bool swap = false, bool fixed = false, int width = 10, unsigned short count = 5)
        : view(Frame(0, 2, width, 5)),
          switchSource(false),
          scene((Boundary<Root>()))
    {
      calls = binds = 0;
      config.source = &list;
      config.other = &other;
      config.viewport = &view;
      config.swap = swap ? &switchSource : 0;
      config.fixed = fixed;
      model = &config;
      tracker.addState(&view);
      tracker.addState(&switchSource);
      LOKA_VERIFY(list.attach(&tracker, capacity) == ATTACH_OK);
      LOKA_VERIFY(other.attach(&tracker, 20) == ATTACH_OK);
      for (unsigned short i = 0; i < count; ++i)
      {
        LOKA_VERIFY(list.insert(i, RowProps()) == EDIT_OK);
        LOKA_VERIFY(other.insert(i, RowProps(4)) == EDIT_OK);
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
    NullScenePlatformController platform;
    Scene scene;
  };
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
  geometry.select(f.view.get(), cold);
  LOKA_VERIFY(f.other.update(f.other.at(1).id, RowProps(8)) == EDIT_OK);
  LOKA_VERIFY(f.other.update(f.other.at(4).id, RowProps(7)) == EDIT_OK);
  calls = 0;
  geometry.select(f.view.get(), gap);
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
  f.window(1, 1);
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
  capture.select(offer.get(), changes);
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
}

void testLazyListRecipeAndFixedGridControls()
{
  using namespace loka::core::testing;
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
