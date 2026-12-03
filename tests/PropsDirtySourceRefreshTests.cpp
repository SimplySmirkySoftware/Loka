#include "PropsDirtySourceRefreshTests.hpp"
#include "support/TestVerify.hpp"
#include "support/LifecycleFactTestAccess.hpp"
#include "testing/scene/NodeObservedUsesTestAccess.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "platform/null/NullScenePlatformController.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/Show.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/nestable/PolicyScope.hpp"
#include "app/nodes/nestable/LazyView.hpp"
#include "support/LokaAllocFailure.hpp"

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::core;
  using loka::app::testing::NodeObservedUsesTestAccess;
  using loka::dsl::testing::SceneTestAccess;

  struct Inputs
  {
    MutableState<String> a, b;
    MutableState<resource::Image> imageA, imageB;
    MutableState<bool> shown;
    Inputs()
        : a(String("a")),
          b(String("b")),
          imageA(resource::Image::Empty()),
          imageB(resource::Image::Empty()),
          shown(true)
    {
    }
  };
  Node *firstText(Node *node)
  {
    if (node->asTextNode())
      return node;
    for (Node *child = node->asNestable() ? node->asNestable()->childrenHead() : 0; child;
         child = child->nextInComposition)
    {
      Node *found = firstText(child);
      if (found)
        return found;
    }
    return 0;
  }
  class ParkedText : public TextDefinition
  {
  public:
    explicit ParkedText(State<String> *source)
        : TextDefinition(source)
    {
    }
    virtual NodeDefinitionBase *clone() const
    {
      return new ParkedText(*this);
    }
    virtual bool applyPropsToNode(Node *node) const
    {
      const bool applied = TextDefinition::applyPropsToNode(node);
      if (applied && node->lifecycleFact() == NODE_FACT_DETACHED_RETAINED)
      {
        ++deliveries;
        LOKA_VERIFY(NodeObservedUsesTestAccess::useCount(*node) == 0);
      }
      return applied;
    }
    static unsigned deliveries;
  };
  unsigned ParkedText::deliveries;
  enum Content
  {
    IMAGE,
    SHARED,
    LITERAL,
    SHOW,
    PARKED
  };
  template <Content C> class Root : public BoundaryNodeFor<Root<C> >
  {
  public:
    static Inputs *inputs;
    explicit Root(const BoundaryPropsFor<Root<C> > &p)
        : BoundaryNodeFor<Root<C> >(p)
    {
    }
    virtual bool flushViewDirtyImmediately(NodeDirtyFlags) const
    {
      return false;
    }
    virtual void composeNode(NodeComposition &c)
    {
      switch (C)
      {
      case IMAGE:
        c.declare(ImageView().image(&inputs->imageA));
        break;
      case SHARED:
        c.declare(Column() << Text(&inputs->a) << (Text(&inputs->a) + BlockStyle().wrap(TEXT_WRAP_WORD)));
        break;
      case LITERAL:
        c.declare(Text("literal"));
        break;
      case PARKED:
      {
        PolicyScopeDefinition scope;
        scope.deliverWhileDetached() << ParkedText(&inputs->b);
        c.declare(Show(inputs->shown) << scope);
        break;
      }
      case SHOW:
        c.declare(Show(inputs->shown) << Text(&inputs->a));
        break;
      }
    }
  };
  template <Content C> Inputs *Root<C>::inputs = 0;

  template <Content C> struct Mounted : Inputs
  {
    Mounted()
        : scene((Boundary<Root<C> >()))
    {
      Root<C>::inputs = this;
      this->scene.mount(&this->rail);
      SceneTestAccess::updateAttached(this->scene, true);
      this->root = SceneTestAccess::rootBoundary(this->scene);
      this->leaf = C == IMAGE ? this->root->childrenHead() : firstText(this->root);
      LOKA_VERIFY(this->leaf);
    }
    ~Mounted()
    {
      SceneTestAccess::unmount(this->scene);
      Root<C>::inputs = 0;
    }
    NullScenePlatformController rail;
    Scene scene;
    BoundaryNode *root;
    Node *leaf;
  };
} // namespace

void testDirtyRefreshImageSwap()
{
  Mounted<IMAGE> f;
  int native = 0;
  const unsigned rows = NodeObservedUsesTestAccess::storageCount(*f.leaf);
  LOKA_VERIFY(ImageView().image(&f.imageB).applyPropsToNode(f.leaf));
  LOKA_VERIFY(NodeObservedUsesTestAccess::storageCount(*f.leaf) == rows);
  f.leaf->takeLayoutInputs();
  const unsigned long before = f.rail.onChangeCallCount();
  f.imageB.set(resource::Image::FromNative(&native, 1, 1, 0, 0));
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*f.leaf) & NODE_DIRTY_LAYOUT);
  f.scene.flushInvalidation();
  LOKA_VERIFY(f.rail.onChangeCallCount() == before + 1);
  LOKA_VERIFY(f.rail.lastOnChangeFlags() & NODE_DIRTY_LAYOUT);
  f.leaf->takeLayoutInputs();
  f.imageA.set(resource::Image::FromNative(&native, 2, 2, 0, 0));
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*f.leaf) == NODE_DIRTY_NONE);
  f.scene.flushInvalidation();
  LOKA_VERIFY(f.rail.onChangeCallCount() == before + 1);
}

void testDirtyRefreshWrap()
{
  Mounted<SHOW> f;
  LOKA_VERIFY((Text(&f.a) + BlockStyle().wrap(TEXT_WRAP_WORD)).applyPropsToNode(f.leaf));
  f.leaf->takeLayoutInputs();
  unsigned long before = f.rail.onChangeCallCount();
  f.a.set(String("wrapped"));
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*f.leaf) & NODE_DIRTY_LAYOUT);
  f.scene.flushInvalidation();
  LOKA_VERIFY(f.rail.onChangeCallCount() == before + 1);
  LOKA_VERIFY(f.rail.lastOnChangeFlags() & NODE_DIRTY_LAYOUT);
  LOKA_VERIFY(Text(&f.a).applyPropsToNode(f.leaf));
  f.leaf->takeLayoutInputs();
  f.a.set(String("unwrapped"));
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*f.leaf) == NODE_DIRTY_PROPS);
  f.scene.flushInvalidation();
  LOKA_VERIFY(f.rail.onChangeCallCount() == before + 1);
}

void testDirtyRefreshLiteral()
{
  Mounted<LITERAL> f;
  LOKA_VERIFY(Text(&f.b).applyPropsToNode(f.leaf));
  f.leaf->takeLayoutInputs();
  f.b.set(String("first write"));
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*f.leaf) == NODE_DIRTY_PROPS);
}

namespace
{
  void verifyShared(bool retire)
  {
    Mounted<SHARED> f;
    Node *wrapped = f.leaf->nextInComposition;
    LOKA_VERIFY(wrapped);
    if (retire)
      LifecycleFactTestAccess::MarkSubtreeRetired(wrapped);
    else
      LOKA_VERIFY(Text(&f.b).applyPropsToNode(wrapped));
    wrapped->takeLayoutInputs();
    f.leaf->takeLayoutInputs();
    unsigned long before = f.rail.onChangeCallCount();
    f.a.set(String("surviving consumer"));
    LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*f.leaf) == NODE_DIRTY_PROPS);
    LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*wrapped) == NODE_DIRTY_NONE);
    f.scene.flushInvalidation();
    LOKA_VERIFY(f.rail.onChangeCallCount() == before);
  }
} // namespace
void testDirtyRefreshShared()
{
  verifyShared(false);
}
void testDirtyRefreshRetireUnion()
{
  verifyShared(true);
}

namespace
{
  class SelectorRoot;
  struct SelectorProps : NodePropsBase<SelectorProps>
  {
    typedef SelectorRoot NodeType;
    typedef SelectorProps TypeTag;
    SelectorProps(State<bool> *s = 0, StateBase *value = 0)
        : selector(s),
          source(value)
    {
    }
    bool operator<(const PropsBase &rhs) const
    {
      if (rhs.propsTypeId() != this->propsTypeId())
        return false;
      const SelectorProps &other = static_cast<const SelectorProps &>(rhs);
      return this->selector == other.selector ? this->source < other.source : this->selector < other.selector;
    }
    State<bool> *selector;
    StateBase *source;
  };
  class SelectorRoot : public StdCompositionBoundaryNodeBase<SelectorProps>
  {
  public:
    explicit SelectorRoot(const SelectorProps &p)
        : StdCompositionBoundaryNodeBase<SelectorProps>(p)
    {
    }
    virtual void declareDirtySources(DirtySourceRegistrar &r)
    {
      r.markDirtyOnChange(this->props.source, NODE_DIRTY_PROPS);
    }
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(Show(*this->props.selector) << Text("shown"));
    }
  };
} // namespace
void testDirtyRefreshSelector()
{
  MutableState<bool> shown(true);
  MutableState<int> b(0);
  NullScenePlatformController rail;
  Scene scene(Boundary<SelectorRoot>(SelectorProps(&shown, &shown)));
  scene.mount(&rail);
  SceneTestAccess::updateAttached(scene, true);
  BoundaryNode *root = SceneTestAccess::rootBoundary(scene);
  LOKA_VERIFY(Boundary<SelectorRoot>(SelectorProps(&shown, &b)).applyPropsToNode(root));
  LOKA_VERIFY(NodeObservedUsesTestAccess::flagsFor(*root, &b) == NODE_DIRTY_PROPS);
  LOKA_VERIFY(NodeObservedUsesTestAccess::flagsFor(*root, &shown) == (NODE_DIRTY_CHILD | NODE_DIRTY_LAYOUT));
  shown.set(false);
  scene.flushInvalidation();
  LOKA_VERIFY(firstText(root) == 0);
  SceneTestAccess::unmount(scene);
}

void testDirtyRefreshParked()
{
  Mounted<PARKED> f;
  ParkedText::deliveries = 0;
  LOKA_VERIFY(Text(&f.a).applyPropsToNode(f.leaf));
  // Establish A on the base as well. The stored Show declaration delivers B.
  f.scene.requestBoundaryUpdate(f.root, NODE_DIRTY_PROPS, false);
  f.scene.flushInvalidation();
  LOKA_VERIFY(NodeObservedUsesTestAccess::flagsFor(*f.leaf, &f.a) == NODE_DIRTY_PROPS);
  f.shown.set(false);
  f.scene.flushInvalidation();
  LOKA_VERIFY(ParkedText::deliveries > 0);
  f.leaf->takeLayoutInputs();
  f.a.set(String("while parked"));
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*f.leaf) == NODE_DIRTY_NONE);
  f.shown.set(true);
  f.scene.flushInvalidation();
  LOKA_VERIFY(firstText(f.root) == f.leaf);
  f.leaf->takeLayoutInputs();
  f.b.set(String("after attach"));
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*f.leaf) == NODE_DIRTY_PROPS);
}

void testDirtyRefreshGrowthRefusal()
{
  MutableState<TextStyle> style((TextStyle()));
  Mounted<SHOW> f;
  loka::core::testing::failLokaAllocRaw("Node", "ObservedUse", 1);
  const bool applied = (Text(&f.b) + &style).applyPropsToNode(f.leaf);
  loka::core::testing::allowLokaAllocRaw();
  LOKA_VERIFY(applied && f.leaf->asTextNode()->props.text_ == &f.b);
  LOKA_VERIFY(NodeObservedUsesTestAccess::useCount(*f.leaf) == 0);
  f.scene.flushInvalidation();
  f.leaf->takeLayoutInputs();
  f.b.set(String("after recovery"));
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*f.leaf) == NODE_DIRTY_PROPS);
}

void testDirtyRefreshGrowthRefusalInPass()
{
  MutableState<TextStyle> style((TextStyle()));
  Mounted<SHOW> f;
  {
    BoundaryNode::ObservedStatePassScope pass(f.root, COMPOSE_EVENT_UPDATE);
    f.root->beginComposeResult(COMPOSE_EVENT_UPDATE, NODE_DIRTY_PROPS);
    loka::core::testing::failLokaAllocRaw("Node", "ObservedUse", 1);
    const bool applied = (Text(&f.b) + &style).applyPropsToNode(f.leaf);
    loka::core::testing::allowLokaAllocRaw();
    LOKA_VERIFY(applied && f.root->composeResult().allocationFailed);
    LOKA_VERIFY(NodeObservedUsesTestAccess::useCount(*f.leaf) == 0);
    f.root->completeComposeResult();
  }
}

void testDirtyRefreshPersistentRefusal()
{
  MutableState<TextStyle> style((TextStyle()));
  Mounted<SHOW> f;
  // Refuse growth again in the owner pass admitted by the first refusal.
  loka::core::testing::failLokaAllocRaw("Node", "ObservedUse", 1);
  LOKA_VERIFY((Text(&f.b) + &style).applyPropsToNode(f.leaf));
  LOKA_VERIFY(!f.root->composeResult().allocationFailed);
  LOKA_VERIFY(loka::core::testing::lokaAllocRawAttempts() == 1);
  loka::core::testing::failLokaAllocRaw("Node", "ObservedUse", 1);
  f.scene.flushInvalidation();
  LOKA_VERIFY(loka::core::testing::lokaAllocRawAttempts() == 1);
  loka::core::testing::allowLokaAllocRaw();
  LOKA_VERIFY(f.root->composeResult().allocationFailed);
}

void testDirtyRefreshRetiredOwner()
{
  Text definition("no rows");
  Node *child = definition.create();
  LOKA_VERIFY(child);
  MutableState<String> b(String("next"));
  {
    Root<LITERAL> owner((BoundaryPropsFor<Root<LITERAL> >()));
    owner.addChild(child);
    BoundaryNode::declareBoundaryDirtySources(child, &owner);
    LOKA_VERIFY(Text(&b).applyPropsToNode(child));
    LOKA_VERIFY(NodeObservedUsesTestAccess::useCount(*child) == 1);
    LifecycleFactTestAccess::MarkSubtreeRetired(&owner);
    LOKA_VERIFY(NodeObservedUsesTestAccess::useCount(*child) == 0);
    LOKA_VERIFY(owner.detachChildren() == child);
  }
  const unsigned long before = scene::testing::paintBaselineStats().registeredRefreshCalls;
  LOKA_VERIFY(Text(&b).applyPropsToNode(child));
  LOKA_VERIFY(scene::testing::paintBaselineStats().registeredRefreshCalls == before);
  LOKA_VERIFY(NodeObservedUsesTestAccess::useCount(*child) == 0);
  DestroyHeapNode(child);
}

void testDirtyRefreshPlainWriteCost()
{
  Mounted<SHARED> f;
  LOKA_VERIFY(Text(&f.b).applyPropsToNode(f.leaf->nextInComposition));
  const scene::testing::PaintBaselineStats before = scene::testing::paintBaselineStats();
  f.a.set(String("shared write"));
  const scene::testing::PaintBaselineStats after = scene::testing::paintBaselineStats();
  LOKA_VERIFY(after.notificationRowsVisited == before.notificationRowsVisited + 1);
  LOKA_VERIFY(after.unionRowsVisited == before.unionRowsVisited);
  LOKA_VERIFY(after.dirtySourceDeclarations == before.dirtySourceDeclarations);
  LOKA_VERIFY(after.registeredRefreshCalls == before.registeredRefreshCalls);
  LOKA_VERIFY(after.unlinkRowsVisited == before.unlinkRowsVisited);
}

namespace
{
  const unsigned windowItems = 6;
  const unsigned largestWindow = 128;
  class Item;
  struct ItemProps : NodePropsBase<ItemProps>
  {
    typedef ItemProps TypeTag;
    typedef Item NodeType;
    ItemProps(StateBase *s = 0, unsigned slot = 0, unsigned version = 0, NodeDirtyFlags mask = NODE_DIRTY_PROPS)
        : source(s),
          index(slot),
          revision(version),
          flags(mask)
    {
    }
    bool operator<(const PropsBase &rhs) const
    {
      if (rhs.propsTypeId() != this->propsTypeId())
        return false;
      const ItemProps &other = static_cast<const ItemProps &>(rhs);
      if (this->index != other.index)
        return this->index < other.index;
      if (this->revision != other.revision)
        return this->revision < other.revision;
      if (this->flags != other.flags)
        return this->flags < other.flags;
      return this->source < other.source;
    }
    bool operator!=(const ItemProps &rhs) const
    {
      return this->source != rhs.source || this->index != rhs.index || this->revision != rhs.revision
             || this->flags != rhs.flags;
    }
    StateBase *source;
    unsigned index, revision;
    NodeDirtyFlags flags;
  };
  class Item : public ComponentNodeWithProps<ItemProps>
  {
  public:
    explicit Item(const ItemProps &p)
        : ComponentNodeWithProps<ItemProps>(p),
          observationOwner(0),
          atBinding(NODE_DIRTY_NONE)
    {
    }
    virtual void declareDirtySources(DirtySourceRegistrar &r)
    {
      r.markDirtyOnChange(this->props.source, this->props.flags);
    }
    virtual void declareBindings(BindingToken &)
    {
      residents[this->props.index] = this;
      this->atBinding = NodeObservedUsesTestAccess::flagsFor(*this, this->props.source);
    }
    virtual void composeChildren(NodeComposition &c)
    {
      this->observationOwner = c.boundary();
      c.declare(Text("item"));
    }
    BoundaryNode *observationOwner;
    static Item *residents[largestWindow];
    NodeDirtyFlags atBinding;
  };
  Item *Item::residents[largestWindow];

  class ListRoot : public BoundaryNodeFor<ListRoot>
  {
  public:
    explicit ListRoot(const BoundaryPropsFor<ListRoot> &p)
        : BoundaryNodeFor<ListRoot>(p)
    {
    }
    virtual void composeNode(NodeComposition &c)
    {
      typedef reservation::Nodes<Item, 1, reservation::Nodes<TextNode, 1> > Nodes;
      c.declare(LazyColumn(*list, reservation::SeatNodes<Nodes>(), list->size()).cells(100, 20).viewport(*view));
    }
    static ObservableList<ItemProps> *list;
    static State<Frame> *view;
  };
  ObservableList<ItemProps> *ListRoot::list;
  State<Frame> *ListRoot::view;

  struct ItemSource : MutableState<int>
  {
    ItemSource()
        : MutableState<int>(0)
    {
    }
    size_t subscriptions() const
    {
      return this->handlers.size();
    }
  };

  struct Items
  {
    explicit Items(bool observesRevision = false, unsigned short width = windowItems)
        : view(Frame(0, 0, 100, 20 * width)),
          scene((Boundary<ListRoot>()))
    {
      ListRoot::list = &this->list;
      ListRoot::view = &this->view;
      LOKA_VERIFY(this->list.attach(&this->tracker, width) == ATTACH_OK);
      for (unsigned short i = 0; i < width; ++i)
      {
        Item::residents[i] = 0;
        StateBase *source = &this->a;
        if (i == 0 && observesRevision)
          source = &const_cast<State<ListRevision> &>(this->list.revision());
        LOKA_VERIFY(this->list.insert(i, ItemProps(source, i)) == EDIT_OK);
      }
      this->scene.mount(&this->rail);
      SceneTestAccess::updateAttached(this->scene, true);
      this->scene.flushInvalidation();
      for (unsigned i = 0; i < width; ++i)
        LOKA_VERIFY(Item::residents[i]);
    }
    ~Items()
    {
      SceneTestAccess::unmount(this->scene);
    }
    void swapFirst()
    {
      LOKA_VERIFY(this->list.update(this->list.at(0).id, ItemProps(&this->b, 0, 1)) == EDIT_OK);
    }
    PushStateTracker tracker;
    ObservableList<ItemProps> list;
    ItemSource a, b;
    MutableState<Frame> view;
    NullScenePlatformController rail;
    Scene scene;
  };
} // namespace

void testDirtyRefreshLazyContent()
{
  Items f;
  Item *item = Item::residents[0];
  f.swapFirst();
  LOKA_VERIFY(item == Item::residents[0] && item->props.source == &f.b);
  item->takeLayoutInputs();
  f.b.set(1);
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*item) == NODE_DIRTY_PROPS);
}

void testDirtyRefreshBeforeBindings()
{
  Items f;
  f.swapFirst();
  LOKA_VERIFY(Item::residents[0]->atBinding == NODE_DIRTY_PROPS);
}

void testDirtyRefreshDuringNotification()
{
  Items f(true);
  Item *item = Item::residents[0];
  StateBase *revision = item->props.source;
  LOKA_VERIFY(NodeObservedUsesTestAccess::flagsFor(*item, revision) == NODE_DIRTY_PROPS);
  f.swapFirst();
  LOKA_VERIFY(NodeObservedUsesTestAccess::flagsFor(*item, revision) == NODE_DIRTY_NONE);
  item->takeLayoutInputs();
  f.b.set(1);
  LOKA_VERIFY(NodeObservedUsesTestAccess::mark(*item) == NODE_DIRTY_PROPS);
}

void testDirtyRefreshLazyCost()
{
  MutableState<int> distinct[windowItems];
  Items f;
  ListOp<ItemProps> ops[windowItems];
  for (unsigned short i = 0; i < windowItems; ++i)
    ops[i] = ListOp<ItemProps>(UPDATE, f.list.at(i).id, 0, ItemProps(&f.a, i, 1));
  ArrayListOpCursor<ItemProps> updates(ops, windowItems);
  const unsigned long beforeSwap = scene::testing::paintBaselineStats().unionRowsVisited;
  for (unsigned i = 0; i < windowItems; ++i)
    ops[i].after.source = &f.b;
  LOKA_VERIFY(f.list.apply(updates) == EDIT_OK);
  LOKA_VERIFY(scene::testing::paintBaselineStats().unionRowsVisited - beforeSwap == windowItems - 1);
  for (unsigned i = 0; i < windowItems; ++i)
    ops[i].after.revision = 2;
  const scene::testing::PaintBaselineStats before = scene::testing::paintBaselineStats();
  LOKA_VERIFY(f.list.apply(updates) == EDIT_OK);
  for (unsigned i = 0; i < windowItems; ++i)
  {
    LOKA_VERIFY(Item::residents[i]->props.revision == 2);
    LOKA_VERIFY(Item::residents[i]->atBinding == NODE_DIRTY_PROPS);
  }
  const scene::testing::PaintBaselineStats after = scene::testing::paintBaselineStats();
  LOKA_VERIFY(after.registeredRefreshCalls == before.registeredRefreshCalls + windowItems);
  LOKA_VERIFY(after.unionRowsVisited == before.unionRowsVisited);
  LOKA_VERIFY(after.unlinkRowsVisited == before.unlinkRowsVisited);

  for (unsigned i = 0; i < windowItems; ++i)
    ops[i].after.source = &distinct[i];
  LOKA_VERIFY(f.list.apply(updates) == EDIT_OK);
  for (unsigned i = 0; i < windowItems; ++i)
    ++ops[i].after.revision;
  BoundaryNode *owner = Item::residents[0]->observationOwner;
  owner->clearObservedDirtyFlags();
  const unsigned long beforeDistinct = scene::testing::paintBaselineStats().registrationEntryComparisons;
  LOKA_VERIFY(f.list.apply(updates) == EDIT_OK);
  LOKA_VERIFY(scene::testing::paintBaselineStats().registrationEntryComparisons == beforeDistinct);
  LOKA_VERIFY(owner->observedDirtyFlags() == NODE_DIRTY_PROPS);
  for (unsigned i = 0; i < windowItems; ++i)
    LOKA_VERIFY(Item::residents[i]->props.revision == 3 && Item::residents[i]->atBinding == NODE_DIRTY_PROPS);
}

namespace
{
  template <unsigned Width> unsigned long retirementVisits(bool installReplacement)
  {
    Items f(false, Width);
    ListOp<ItemProps> ops[Width];
    ArrayListOpCursor<ItemProps> edits(ops, Width);
    const scene::testing::PaintBaselineStats &stats = scene::testing::paintBaselineStats();
    LOKA_VERIFY(f.a.subscriptions() == 1 && f.b.subscriptions() == 0);
    for (unsigned i = 0; i < Width; ++i)
      ops[i] = ListOp<ItemProps>(
          UPDATE, f.list.at(static_cast<unsigned short>(i)).id, 0, ItemProps(installReplacement ? &f.b : 0, i, 1));
    unsigned long before = stats.unlinkRowsVisited;
    LOKA_VERIFY(f.list.apply(edits) == EDIT_OK);
    LOKA_VERIFY(stats.unlinkRowsVisited - before == Width);
    LOKA_VERIFY(f.a.subscriptions() == 0 && f.b.subscriptions() == (installReplacement ? 1u : 0u));

    for (unsigned i = 0; i < Width; ++i)
      ++ops[i].after.revision;
    before = stats.unlinkRowsVisited;
    LOKA_VERIFY(f.list.apply(edits) == EDIT_OK);
    LOKA_VERIFY(stats.unlinkRowsVisited == before);
    for (unsigned i = 0; i < Width; ++i)
    {
      LOKA_VERIFY(Item::residents[i]->props.revision == 2);
      Item::residents[i]->takeLayoutInputs();
    }
    f.b.set(1);
    for (unsigned i = 0; i < Width; ++i)
    {
      LOKA_VERIFY(Item::residents[i]->takeLayoutInputs() == (installReplacement ? NODE_DIRTY_PROPS : NODE_DIRTY_NONE));
      ops[i] = ListOp<ItemProps>(REMOVE, f.list.at(static_cast<unsigned short>(i)).id);
    }
    before = stats.unlinkRowsVisited;
    LOKA_VERIFY(f.list.apply(edits) == EDIT_OK);
    f.scene.flushInvalidation();
    LOKA_VERIFY(f.b.subscriptions() == 0);
    return stats.unlinkRowsVisited - before;
  }

  template <unsigned Width> void verifyRetirementCost()
  {
    const unsigned long subscribed = retirementVisits<Width>(true);
    const unsigned long background = retirementVisits<Width>(false);
    std::printf("W=%u retirement visits=%lu background=%lu\n", Width, subscribed, background);
    LOKA_VERIFY(subscribed - background == Width);
  }
} // namespace

void testObservedUseLazyUnlinkCost()
{
  verifyRetirementCost<8>();
  verifyRetirementCost<32>();
  verifyRetirementCost<largestWindow>();
}

void testDirtyRefreshLazyInPass()
{
  Items f;
  BoundaryNode *owner = Item::residents[0]->observationOwner;
  LOKA_VERIFY(owner);
  TextNode unvisited((TextProps("previous generation")));
  LOKA_VERIFY(owner->registerObservedState(&f.a, NODE_DIRTY_LAYOUT, &unvisited));
  {
    BoundaryNode::ObservedStatePassScope pass(owner, COMPOSE_EVENT_UPDATE);
    for (unsigned i = 1; i < windowItems; ++i)
      BoundaryNode::declareBoundaryDirtySources(Item::residents[i], owner);
    f.swapFirst();
    f.a.set(1);
    LOKA_VERIFY(SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS);
  }
  LOKA_VERIFY(NodeObservedUsesTestAccess::flagsFor(*Item::residents[0], &f.b) == NODE_DIRTY_PROPS);
  LOKA_VERIFY(NodeObservedUsesTestAccess::useCount(unvisited) == 0);
  f.a.set(2);
  LOKA_VERIFY(SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS);
}

void testDirtyRefreshPreviouslyVisited()
{
  Items f;
  Item *changing = Item::residents[0];
  BoundaryNode *owner = changing->observationOwner;
  LOKA_VERIFY(f.list.update(f.list.at(0).id, ItemProps(&f.a, 0, 2, NODE_DIRTY_LAYOUT)) == EDIT_OK);
  f.scene.flushInvalidation();
  {
    BoundaryNode::ObservedStatePassScope pass(owner, COMPOSE_EVENT_UPDATE);
    for (unsigned i = 0; i < windowItems; ++i)
      BoundaryNode::declareBoundaryDirtySources(Item::residents[i], owner);
    f.swapFirst();
    LOKA_VERIFY(NodeObservedUsesTestAccess::flagsFor(*changing, &f.b) == NODE_DIRTY_PROPS);
    f.a.set(2);
    LOKA_VERIFY(SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS);
  }
  f.a.set(1);
  LOKA_VERIFY(SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS);
}

void testDirtyRefreshPruneUnion()
{
  Items f;
  BoundaryNode *owner = Item::residents[0]->observationOwner;
  TextNode unvisited((TextProps("previous generation")));
  LOKA_VERIFY(owner->registerObservedState(&f.a, NODE_DIRTY_LAYOUT, &unvisited));
  // Exercise registration finalization independently of compose-phase repair.
  owner->beginObservedStatePass();
  BoundaryNode::declareBoundaryDirtySources(Item::residents[1], owner);
  LOKA_VERIFY(owner->registerObservedState(&f.a, NODE_DIRTY_LAYOUT, Item::residents[0]));
  f.swapFirst();
  owner->completeObservedStatePass();
  f.a.set(1);
  LOKA_VERIFY(SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS);
}

namespace
{
  class DirectPassRoot : public BoundaryNodeFor<DirectPassRoot>
  {
  public:
    explicit DirectPassRoot(const BoundaryPropsFor<DirectPassRoot> &p)
        : BoundaryNodeFor<DirectPassRoot>(p),
          a(String("A")),
          b(String("B")),
          swap(false),
          duringWrite(NODE_DIRTY_NONE)
    {
    }
    virtual bool flushViewDirtyImmediately(NodeDirtyFlags flags) const
    {
      this->duringWrite = flags;
      return false;
    }
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(Column() << Text(&this->a) << Text(&this->a) << (Text(&this->a) + BlockStyle().wrap(TEXT_WRAP_WORD)));
    }
    virtual void composeWithContext(ComponentContext &context, ComposeEvent event)
    {
      if (event == COMPOSE_EVENT_UPDATE && this->swap)
      {
        this->swap = false;
        Node *first = firstText(this);
        BoundaryNode::declareBoundaryDirtySources(first, this);
        LOKA_VERIFY(Text(&this->b).applyPropsToNode(first->nextInComposition));
        this->duringWrite = NODE_DIRTY_NONE;
        this->a.set(String("during root pass"));
        LOKA_VERIFY(this->duringWrite == NODE_DIRTY_PROPS);
        LOKA_VERIFY(NodeObservedUsesTestAccess::flagsFor(*first->nextInComposition, &this->b) == NODE_DIRTY_PROPS);
      }
      BoundaryNodeFor<DirectPassRoot>::composeWithContext(context, event);
    }
    MutableState<String> a, b;
    bool swap;
    mutable NodeDirtyFlags duringWrite;
  };
} // namespace

void testDirtyRefreshDirectRootPass()
{
  NullScenePlatformController rail;
  Scene scene((Boundary<DirectPassRoot>()));
  scene.mount(&rail);
  SceneTestAccess::updateAttached(scene, true);
  DirectPassRoot *root = static_cast<DirectPassRoot *>(SceneTestAccess::rootBoundary(scene));
  root->swap = true;
  scene.requestBoundaryUpdate(root, NODE_DIRTY_PROPS, false);
  scene.flushInvalidation();
  LOKA_VERIFY(!root->swap);
  SceneTestAccess::unmount(scene);
}
