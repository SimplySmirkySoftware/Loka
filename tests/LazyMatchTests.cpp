#include "LazyMatchTests.hpp"
#include "platform/null/context/NullTextMetrics.hpp"
#include "app/nodes/nestable/LazyMatch.hpp"
#include "app/layout/CanvasLayout.hpp"
#include "platform/null/NullScenePlatformController.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "support/LokaAllocFailure.hpp"
#include "support/TestVerify.hpp"
#include "support/SeatBuildRequestAccess.hpp"
#include "support/ExpectRefusal.hpp"
#include "app/nodes/nestable/Show.hpp"

namespace loka
{
  namespace testing
  {
    class LazyMatchKeyAccess
    {
    public:
      static unsigned byte(const app::LazyMatchKey &key, unsigned index)
      {
        return key.ordinals_[index];
      }
    };
    void failLazyItemValueClone(int);
  } // namespace testing
} // namespace loka

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::core;
  using loka::dsl::testing::SceneTestAccess;
  namespace lv = lazy_view_detail;
  enum Kind
  {
    USER,
    BOT,
    TYPING,
    DAY
  };
  unsigned classifications, conversions, measurements, residentReads, instances, binds;
  void (*attached)() = 0;
  void (*bound)() = 0;
  void (*onAssignment)(bool) = 0;
  void (*detached)(int) = 0;

  struct Message
  {
    Message(Kind k = USER, int t = 0, int h = 3)
        : kind(k),
          text(t),
          height(h)
    {
    }
    Kind lazyKind() const
    {
      ++classifications;
      return kind;
    }
    bool operator!=(const Message &r) const
    {
      return kind != r.kind || text != r.text || height != r.height;
    }
    Kind kind;
    int text, height;
  };
  bool queryInstalledArm;
  template <int I> class Line;
  template <int I> struct Bubble : NodePropsBase<Bubble<I> >
  {
    typedef Bubble TypeTag;
    typedef Line<I> NodeType;
    explicit Bubble(const Message &m = Message())
        : text(m.text),
          height(m.height),
          resident(false)
    {
      ++conversions;
    }
    Bubble &operator=(const Bubble &other)
    {
      if (resident && onAssignment)
        onAssignment(false);
      text = other.text;
      height = other.height;
      if (resident && onAssignment)
        onAssignment(true);
      return *this;
    }
    bool operator<(const PropsBase &rhs) const
    {
      if (rhs.propsTypeId() != this->propsTypeId())
        return false;
      const Bubble &other = static_cast<const Bubble &>(rhs);
      return text != other.text ? text < other.text : height < other.height;
    }
    bool operator!=(const Bubble &other) const
    {
      return text != other.text || height != other.height;
    }
    int lazyHeight(const LazyItemOffer &)
    {
      return 19;
    }
    int lazyHeight(const LazyItemOffer &offer) const
    {
      if (resident)
        ++residentReads;
      else
        ++measurements;
      if (queryInstalledArm && resident && I == 0)
      {
        int ignored = 0;
        offer.queryTextHeight(String("old arm"), TextStyle(), BlockStyle(), offer.width, ignored);
      }
      return height < 0 ? (offer.width == 10 ? 3 : I) : height;
    }
    int text, height;
    bool resident;
  };
  template <int I> struct ArmStorage
  {
  };
  // A distinct slot class lets an omitted Bot arm exhaust its own reservation.
  template <> struct ArmStorage<1>
  {
    char storage[127];
  };
  template <int I> class Line : public ComponentNodeWithProps<Bubble<I> >, private ArmStorage<I>
  {
  public:
    explicit Line(const Bubble<I> &p)
        : ComponentNodeWithProps<Bubble<I> >(p),
          instance(++instances)
    {
      this->props.resident = true;
      this->state(this->local, 0);
    }
    virtual void composeChildren(NodeComposition &) {}
    virtual void attachNode(NodeComposition &)
    {
      if (attached)
        attached();
    }
    virtual void declareBindings(BindingToken &)
    {
      ++binds;
      if (bound)
        bound();
    }
    virtual void detachNode(NodeComposition &c)
    {
      if (detached)
        detached(static_cast<int>(this->instance));
      ComponentNodeWithProps<Bubble<I> >::detachNode(c);
    }
    unsigned instance;
    NodeState<int> local;
  };
  typedef Bubble<0> User;
  typedef Bubble<1> Bot;
  typedef Bubble<2> Header;
  typedef reservation::SeatNodes<
      reservation::Nodes<Line<0>, 1, reservation::Nodes<Line<1>, 2, reservation::Nodes<Line<2>, 1> > > >
      Seats;
  typedef lv::Case<lv::NoArms, Kind, User> First;
  typedef lv::Case<First, Kind, Bot> Second;
  typedef lv::Case<Second, Kind, Bot> Third;
  typedef lv::Otherwise<Third, Header> Mapping;
  typedef LazyMatchDefinition<Message, Mapping> Definition;
  typedef ObservableList<Message> List;

  struct Data
  {
    Data(unsigned short count, int height, unsigned short capacity = 80)
        : view(Frame(0, 0, 10, height))
    {
      tracker.addState(&view);
      LOKA_VERIFY(rows.attach(&tracker, capacity) == ATTACH_OK);
      for (unsigned short i = 0; i < count; ++i)
        LOKA_VERIFY(rows.insert(i, Message(USER, i)) == EDIT_OK);
    }
    ~Data()
    {
      tracker.removeState(&view);
    }
    Definition definition(unsigned maximum = 64, Kind first = USER)
    {
      return LazyMatch(rows, Seats(), maximum)
          .arm<User>(first)
          .arm<Bot>(BOT)
          .arm<Bot>(TYPING)
          .otherwise<Header>()
          .margin(0)
          .viewport(view);
    }
    void edit(unsigned short i, Kind k, int text = 9, int height = 3)
    {
      LOKA_VERIFY(rows.update(rows.at(i).id, Message(k, text, height)) == EDIT_OK);
    }
    void scroll(int y, int height, int width = 10)
    {
      StateTrackerGuard guard(&tracker);
      view.set(Frame(0, y, width, height));
    }
    PushStateTracker tracker;
    List rows;
    MutableState<Frame> view;
  };
  struct Mount
  {
    explicit Mount(const NodeDefinitionBase &d)
        : scene(d.clone())
    {
      scene.mount(&platform);
      SceneTestAccess::updateAttached(scene, true);
      drain();
    }
    ~Mount()
    {
      attached = 0;
      bound = 0;
      detached = 0;
      SceneTestAccess::unmount(scene);
      scene.flushInvalidation();
      platform.drainNativeRetirements();
    }
    void drain()
    {
      for (unsigned i = 0; i < 8 && scene.hasPendingInvalidation(); ++i)
        scene.flushInvalidation();
      platform.drainNativeRetirements();
    }
    BoundaryNode *owner()
    {
      return SceneTestAccess::rootBoundary(scene);
    }
    CanvasNode *canvas()
    {
      Node *generation = owner()->childrenHead();
      if (!generation)
        return 0;
      return generation->asNestable()->childrenHead()->asNestable()->childrenHead()->asCanvasNode();
    }
    Node *at(unsigned i = 0)
    {
      Node *row = canvas()->childrenHead();
      while (i-- && row)
        row = row->nextInComposition;
      return row;
    }
    template <int I> Line<I> *line(unsigned i = 0)
    {
      Node *node = at(i);
      LOKA_VERIFY(node && node->propsTypeId() == Bubble<I>::staticTypeId());
      return static_cast<Line<I> *>(node);
    }
    NullScenePlatformController platform;
    Scene scene;
  };
  struct Walk : IPlatformLayoutTraversal
  {
    Walk()
        : count(0),
          onFirst(0)
    {
    }
    virtual int layoutChild(Node *, const LayoutState &s)
    {
      LOKA_VERIFY(count < 64);
      frames[count++] = Frame(s.x, s.y, s.width, s.height);
      if (count == 1 && onFirst)
        onFirst();
      return s.y + s.height;
    }
    virtual void setLayoutResultY(short) {}
    virtual short layoutResultY() const
    {
      return 0;
    }
    int run(CanvasNode &canvas)
    {
      count = 0;
      LayoutState state;
      return layout::CanvasPlatformLayoutHandler().layoutNode(&canvas, state, this);
    }
    Frame frames[64];
    unsigned count;
    void (*onFirst)();
  };
  Mount *live;
  Data *data;
  unsigned original, cancelled, discarded, retired;
  bool returning;
  void redirect()
  {
    attached = 0;
    ++cancelled;
    LOKA_VERIFY(live->line<0>()->instance == original && live->line<0>()->local.get() == 42);
    if (returning)
    {
      data->edit(0, USER, 77);
      data->scroll(0, 3);
    }
    else
      data->edit(1, BOT);
  }
  void checkPublished(int leaving)
  {
    if (static_cast<unsigned>(leaving) == original + 1)
    {
      ++discarded;
      LOKA_VERIFY(live->line<0>()->instance == original && live->line<0>()->local.get() == 42);
    }
    if (static_cast<unsigned>(leaving) == original)
    {
      ++retired;
      LOKA_VERIFY(live->line<1>()->instance == original + 2);
    }
  }
  void checkRedirect(bool back)
  {
    Data d(3, 3);
    Mount m(d.definition());
    live = &m;
    data = &d;
    returning = back;
    discarded = retired = cancelled = 0;
    original = m.line<0>()->instance;
    m.line<0>()->local.set(42);
    d.scroll(3, 3);
    if (back)
      d.edit(0, BOT);
    attached = redirect;
    detached = checkPublished;
    m.drain();
    LOKA_VERIFY(cancelled == 1 && discarded == 1 && retired == (back ? 0u : 1u));
    if (back)
      LOKA_VERIFY(m.line<0>()->instance == original && m.line<0>()->local.get() == 42 && m.line<0>()->props.text == 77);
    else
      LOKA_VERIFY(m.line<1>()->instance == original + 2);
    LOKA_VERIFY(!m.scene.hasPendingInvalidation());
  }
} // namespace

namespace loka
{
  namespace app
  {
    namespace scene
    {
      template <> struct NodePropsCompatibility< ::Line<0>, ::User>
      {
        static bool accepts(const ::Line<0> *, const ::User &p)
        {
          return p.text >= 0;
        }
      };
    } // namespace scene
  } // namespace app
} // namespace loka

void testLazyMatchCandidateOnlyRedirect()
{
  checkRedirect(false);
}
void testLazyMatchInstalledOnlyReturn()
{
  checkRedirect(true);
  for (int restore = 0; restore < 2; ++restore)
  {
    Data d(2, 3);
    Mount m(d.definition());
    const unsigned a = m.line<0>()->instance;
    m.line<0>()->local.set(42);
    d.scroll(3, 3);
    d.edit(0, BOT, 14);
    if (restore)
      d.edit(0, USER, 15);
    d.scroll(0, 3);
    m.drain();
    if (restore)
      LOKA_VERIFY(m.line<0>()->instance == a && m.line<0>()->local.get() == 42 && m.line<0>()->props.text == 15);
    else
      LOKA_VERIFY(m.line<1>()->props.text == 14 && !m.line<1>()->local.get());
  }
}

void testLazyMatchEqualHeightIdentity()
{
  {
    Data d(1, 3);
    Mount m(d.definition());
    Walk walk;
    const int extent = m.canvas()->placement().extent.frame.height;
    LOKA_VERIFY(extent == 3 && walk.run(*m.canvas()) == extent && walk.count == 1 && walk.frames[0].height == extent);
  }
  Data d(4, 6);
  Mount m(d.definition());
  m.line<0>()->local.set(42);
  const unsigned a = m.line<0>()->instance;
  d.edit(0, USER, 7);
  LOKA_VERIFY(m.line<0>()->props.text == 7 && m.line<0>()->local.get() == 42);
  d.edit(3, BOT);
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance == a);
  d.edit(1, BOT);
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance != a && m.line<0>()->local.get() == 0);
  const unsigned bot = m.line<1>(1)->instance;
  d.edit(1, TYPING);
  m.drain();
  LOKA_VERIFY(m.line<1>(1)->instance != bot);
  const unsigned current = m.line<0>()->instance;
  d.edit(0, BOT);
  d.edit(0, USER, 17);
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance == current && m.line<0>()->props.text == 17);
  Data margin(4, 3);
  Mount margins(margin.definition().margin(1));
  const unsigned oldMargin = margins.line<0>()->instance;
  margin.edit(1, BOT);
  margins.drain();
  LOKA_VERIFY(margins.line<0>()->instance != oldMargin && margins.line<1>(1));
  d.edit(0, USER, 18, 7);
  m.drain();
  LOKA_VERIFY(m.canvas()->childrenCount() == 1 && m.line<0>()->instance != current);
}

namespace
{
  int expectedBase;
  unsigned observations;
  void returnToSource()
  {
    bound = 0;
    LOKA_VERIFY(data->definition().applyPropsToNode(live->owner()));
  }
  void checkReplayBase(bool)
  {
    Walk w;
    w.run(*live->canvas());
    LOKA_VERIFY(w.frames[0].y == expectedBase);
    ++observations;
  }
} // namespace
void testLazyMatchEqualRevisionRebind()
{
  Data a(4, 6), b(4, 6);
  a.edit(0, USER, 4);
  b.edit(0, USER, 8);
  Mount m(a.definition());
  const unsigned id = m.line<0>()->instance;
  LOKA_VERIFY(b.definition().applyPropsToNode(m.owner()));
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance == id && m.line<0>()->props.text == 8);
  b.edit(0, USER, 10);
  a.edit(0, BOT, 11);
  LOKA_VERIFY(a.definition().applyPropsToNode(m.owner()));
  m.drain();
  LOKA_VERIFY(m.line<1>()->props.text == 11);
  Data c(5, 3), e(5, 3);
  c.edit(0, USER, 1, 3);
  e.edit(0, USER, 2, 4);
  c.scroll(5, 1);
  e.scroll(5, 1);
  Mount origin(c.definition());
  live = &origin;
  expectedBase = 3;
  observations = 0;
  onAssignment = checkReplayBase;
  LOKA_VERIFY(e.definition().applyPropsToNode(origin.owner()));
  onAssignment = 0;
  LOKA_VERIFY(observations == 2);
  Walk after;
  LOKA_VERIFY(after.run(*origin.canvas()) == 16 && after.frames[0].y == 4);
  e.edit(0, USER, 2, 5);
  LOKA_VERIFY(after.run(*origin.canvas()) == 17 && after.frames[0].y == 5);
  data = &e;
  bound = returnToSource;
  LOKA_VERIFY(c.definition().applyPropsToNode(origin.owner()));
  origin.drain();
  LOKA_VERIFY(!bound && after.run(*origin.canvas()) == 17 && after.frames[0].y == 5);
#ifdef NDEBUG
  c.edit(1, USER, -1, 6);
  LOKA_VERIFY(c.definition().applyPropsToNode(origin.owner()));
  origin.drain();
  LOKA_VERIFY(after.run(*origin.canvas()) == 18 && after.frames[0] == Frame(0, 3, 10, 3));
#endif
}

void testLazyMatchFinalBatchOrdinals()
{
  Data d(3, 6);
  Mount m(d.definition());
  unsigned a = m.line<0>()->instance;
  const ListOp<Message> edits[] = {ListOp<Message>(UPDATE, d.rows.at(0).id, 0, Message(USER, 21)),
                                   ListOp<Message>(UPDATE, d.rows.at(1).id, 0, Message(BOT, 22))};
  ArrayListOpCursor<Message> batch(edits, 2);
  LOKA_VERIFY(d.rows.apply(batch) == EDIT_OK);
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance != a);
  LOKA_VERIFY(m.line<1>(1)->props.text == 22);
  a = m.line<0>()->instance;
  const ListOp<Message> restore[] = {ListOp<Message>(UPDATE, d.rows.at(1).id, 0, Message(USER)),
                                     ListOp<Message>(UPDATE, d.rows.at(1).id, 0, Message(BOT, 33))};
  ArrayListOpCursor<Message> same(restore, 2);
  LOKA_VERIFY(d.rows.apply(same) == EDIT_OK);
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance == a && m.line<1>(1)->props.text == 33);
  const ListOp<Message> outside[] = {ListOp<Message>(UPDATE, d.rows.at(2).id, 0, Message(USER, 12)),
                                     ListOp<Message>(UPDATE, d.rows.at(2).id, 0, Message(DAY, 13))};
  ArrayListOpCursor<Message> hidden(outside, 2);
  LOKA_VERIFY(d.rows.apply(hidden) == EDIT_OK);
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance == a);
  const ListOp<Message> structural[] = {ListOp<Message>(REMOVE, d.rows.at(2).id),
                                        ListOp<Message>(INSERT, ItemId::none(), 2, Message(DAY, 14))};
  ArrayListOpCursor<Message> mixed(structural, 2);
  LOKA_VERIFY(d.rows.apply(mixed) == EDIT_OK);
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance != a && m.line<1>(1)->props.text == 33);
}

void testLazyMatchSelectionCostAndStamps()
{
  Data d(8, 6);
  classifications = measurements = conversions = 0;
  Mount m(d.definition());
  LOKA_VERIFY(measurements == 8 && classifications == 10 && conversions == 10);
  d.scroll(0, 5);
  LOKA_VERIFY(classifications == 10);
  d.scroll(3, 6);
  LOKA_VERIFY(classifications == 12 && measurements == 8);
  m.drain();
  const unsigned before = conversions;
  d.edit(7, BOT);
  LOKA_VERIFY(classifications == 15 && measurements == 9 && conversions == before + 1);
  d.edit(1, USER, 8);
  LOKA_VERIFY(classifications == 18 && measurements == 10 && conversions == before + 3);
  LOKA_VERIFY(d.rows.insert(8, Message()) == EDIT_OK);
  LOKA_VERIFY(classifications == 21 && measurements == 11);
  LOKA_VERIFY(d.rows.remove(d.rows.at(8).id) == EDIT_OK);
  LOKA_VERIFY(classifications == 23 && measurements == 11);
  LOKA_VERIFY(d.rows.move(d.rows.at(7).id, 0) == EDIT_OK);
  LOKA_VERIFY(classifications == 33 && measurements == 19);
}

namespace
{
  struct KindValue
  {
    explicit KindValue(int value)
        : n(value)
    {
    }
    bool operator<(const KindValue &other) const
    {
      return n / 10 < other.n / 10;
    }
    int n;
  };
  void countPublication(void *p)
  {
    ++*static_cast<unsigned *>(p);
  }
} // namespace
void testLazyMatchMappingAndClones()
{
  Data d(2, 3);
  typedef lv::Case<lv::NoArms, KindValue, User> Ordered;
  KindValue k(10);
  const Ordered order(lv::NoArms(), k);
  k.n = 20;
  unsigned ordinal = 8;
  LOKA_VERIFY(order.classify(KindValue(19), ordinal) && ordinal == 0);
  LOKA_VERIFY(!order.classify(k, ordinal) && order.compare(Ordered(lv::NoArms(), KindValue(12))) == 0);
  Kind first = USER;
  Definition old = d.definition(4, first);
  Mount m(old);
  first = BOT;
  LOKA_VERIFY(old.isCompatibleWithNode(m.owner()) && !d.definition(4, first).isCompatibleWithNode(m.owner()));
  LOKA_VERIFY(!d.definition(5).isCompatibleWithNode(m.owner()));
  Mount duplicate(LazyMatch(d.rows, Seats(), 4).arm<User>(USER).arm<Bot>(USER).viewport(d.view));
  LOKA_VERIFY(duplicate.line<0>()->props.text == 0);
  Mount fallback(LazyMatch(d.rows, Seats(), 4).otherwise<Header>().viewport(d.view));
  LOKA_VERIFY(fallback.line<2>()->props.text == 0);
  const unsigned fallbackId = fallback.line<2>()->instance;
  d.edit(0, DAY, 80);
  fallback.drain();
  LOKA_VERIFY(fallback.line<2>()->instance == fallbackId && fallback.line<2>()->props.text == 80);
  typedef reservation::SeatNodes<reservation::Nodes<Line<0>, 4> > DifferentSeats;
  LOKA_VERIFY(!LazyMatch(d.rows, DifferentSeats(), 4)
                   .arm<User>(USER)
                   .arm<Bot>(BOT)
                   .arm<Bot>(TYPING)
                   .otherwise<Header>()
                   .isCompatibleWithNode(m.owner()));
  LOKA_VERIFY(!LazyMatch(d.rows, Seats(), 4)
                   .arm<Bot>(BOT)
                   .arm<User>(USER)
                   .arm<Bot>(TYPING)
                   .otherwise<Header>()
                   .isCompatibleWithNode(m.owner()));
  Mount eighth(LazyMatch(d.rows, Seats(), 4)
                   .arm<User>(USER)
                   .arm<User>(USER)
                   .arm<User>(USER)
                   .arm<User>(USER)
                   .arm<User>(USER)
                   .arm<User>(USER)
                   .arm<User>(USER)
                   .arm<Header>(DAY)
                   .margin(0)
                   .viewport(d.view));
  LOKA_VERIFY(eighth.line<2>()->props.text == 80);
}

void testLazyMatchPackedKeyValue()
{
  Data d(64, 192);
  typedef lv::Case<Third, Kind, Header> Fourth;
  typedef lv::Case<Fourth, Kind, Header> Fifth;
  typedef lv::Case<Fifth, Kind, Header> Sixth;
  typedef lv::Case<Sixth, Kind, Header> Seventh;
  typedef lv::Otherwise<Seventh, Header> Eight;
  typedef LazyMatchProps<Message, Eight> P;
  typedef lv::MatchRows<Message, Eight> Rows;
  const P p = LazyMatch(d.rows, Seats(), 64)
                  .arm<User>(USER)
                  .arm<Bot>(BOT)
                  .arm<Bot>(BOT)
                  .arm<Header>(DAY)
                  .arm<Header>(DAY)
                  .arm<Header>(DAY)
                  .arm<Header>(DAY)
                  .otherwise<Header>()
                  .props;
  MutableState<LazyMatchKey> prior;
  layout::LazyWindow w = {0, 64};
  const LazyViewKey full(w, 1);
  d.edit(63, TYPING);
  const LazyMatchKey saved = Rows::selection(p, full, false, prior);
  d.edit(63, USER);
  const LazyMatchKey zeros = Rows::selection(p, full, false, prior);
  LOKA_VERIFY(saved != zeros && !(saved == zeros));
  LOKA_VERIFY(saved.ordinal(63) == 7 && zeros.ordinal(63) == 0);
  d.edit(0, BOT);
  d.edit(1, TYPING);
  d.edit(2, DAY);
  prior.set(saved);
  w.count = 3;
  const LazyMatchKey small = Rows::selection(p, LazyViewKey(w, 1), false, prior);
  typedef loka::testing::LazyMatchKeyAccess Bytes;
  LOKA_VERIFY(Bytes::byte(small, 0) == 0x71 && Bytes::byte(small, 1) == 0x03);
  for (unsigned j = 2; j < 32; ++j)
    LOKA_VERIFY(Bytes::byte(small, j) == 0);
  LOKA_VERIFY(!(small != small) && small != saved && saved.ordinal(63) == 7);
  unsigned notifications = 0;
  prior.bind(countPublication, &notifications, false);
  prior.set(saved);
  prior.set(zeros);
  prior.set(zeros);
  LOKA_VERIFY(notifications == 1);
  prior.unbind(countPublication, &notifications);
  for (unsigned j = 0; j < 32; ++j)
    LOKA_VERIFY(Bytes::byte(LazyMatchKey(), j) == 0 && Bytes::byte(zeros, j) == 0);
  for (unsigned n = 0; n <= 2; ++n)
  {
    w.count = n;
    const unsigned reads = classifications;
    const LazyMatchKey fresh = Rows::selection(p, LazyViewKey(w, 1), false, prior);
    LOKA_VERIFY(classifications == reads + n && Bytes::byte(fresh, 0) == (n == 0 ? 0u : n == 1 ? 1u : 0x71u));
    LOKA_VERIFY(fresh != Rows::selection(p, LazyViewKey(w, 2), false, prior));
    layout::LazyWindow shifted = {1, n};
    LOKA_VERIFY(fresh != Rows::selection(p, LazyViewKey(shifted, 1), false, prior));
  }
  LOKA_VERIFY(prior.get().ordinal(63) == 0);
  Mount m(d.definition());
  const unsigned id = m.line<1>()->instance;
  d.edit(63, TYPING);
  m.drain();
  LOKA_VERIFY(m.line<1>()->instance != id && m.line<1>(63)->props.text == 9);
}

void testLazyMatchMissingArmAndAttemptStamp()
{
  Data d(6, 3);
  d.edit(5, BOT);
  classifications = conversions = 0;
  Mount m(LazyMatch(d.rows, Seats(), 8).arm<User>(USER).margin(0).viewport(d.view));
  LOKA_VERIFY(m.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
  LOKA_VERIFY(classifications == 6 && conversions == 5 && !m.at());
  d.scroll(1, 3);
  m.drain();
  LOKA_VERIFY(classifications == 6 && conversions == 5);
  d.edit(5, USER);
  m.drain();
  LOKA_VERIFY(classifications == 14 && m.canvas()->childrenCount() == 2);
  d.edit(2, BOT);
  m.drain();
  LOKA_VERIFY(m.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
  LOKA_VERIFY(!LazyMatch(d.rows, Seats(), 8).arm<User>(BOT).isCompatibleWithNode(m.owner()));
  d.edit(2, USER);
  m.drain();
  LOKA_VERIFY(d.rows.insert(6, Message(DAY)) == EDIT_OK);
  m.drain();
  LOKA_VERIFY(!m.at() && m.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
  Data onlyBot(1, 3);
  onlyBot.edit(0, BOT);
  Mount invalid(LazyMatch(onlyBot.rows, Seats(), 4).arm<User>(USER).viewport(onlyBot.view));
  typedef LazyMatchDefinition<Message, First> Single;
  const Single remap = LazyMatch(onlyBot.rows, Seats(), 4).arm<User>(BOT).viewport(onlyBot.view);
  LOKA_VERIFY(!invalid.at() && !remap.isCompatibleWithNode(invalid.owner()));
  Mount changed(remap);
  LOKA_VERIFY(changed.line<0>()->props.text == 9);
}

void testLazyMatchAllocThenInvalid()
{
  using namespace loka::core::testing;
  failLokaAllocRaw("LazySpans", "Prefix", 1);
  {
    Data d(4, 3);
    d.edit(3, BOT);
    classifications = conversions = 0;
    Mount m(LazyMatch(d.rows, Seats(), 8).arm<User>(USER).margin(0).viewport(d.view));
    LOKA_VERIFY(lokaAllocMatchingAttempts() == 1 && !classifications);
    m.drain();
    d.scroll(1, 3);
    LOKA_VERIFY(lokaAllocMatchingAttempts() == 2 && classifications == 4 && conversions == 3);
    d.scroll(2, 3);
    LOKA_VERIFY(classifications == 4 && !m.at());
    d.edit(3, USER);
    m.drain();
    LOKA_VERIFY(m.canvas()->placement().extent.status == layout::LAZY_EXTENT_READY && m.at());
  }
  LOKA_VERIFY(!lokaAllocRawLive());
  allowLokaAllocRaw();
  Data empty(0, 3, 2), large(1, 3, LOKA_LAZYFLEX_MAX_ITEMS + 1);
  classifications = 0;
  Mount m(empty.definition());
  LOKA_VERIFY(m.canvas()->placement().extent.status == layout::LAZY_EXTENT_READY && !m.at());
  LOKA_VERIFY(large.definition().applyPropsToNode(m.owner()));
  LOKA_VERIFY(m.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT && !classifications);
  large.scroll(0, 3, 0);
  LOKA_VERIFY(!classifications);
  LOKA_VERIFY(empty.definition().applyPropsToNode(m.owner()));
  LOKA_VERIFY(m.canvas()->placement().extent.status == layout::LAZY_EXTENT_READY);
  Data badWidth(3, 3);
  badWidth.scroll(0, 3, 0);
  Mount width(badWidth.definition());
  LOKA_VERIFY(width.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT && !classifications);
  // The normal admitted capacity cannot overflow the prefix sum on this host.
  layout::LazySpans spans;
  const layout::LazySpans::Stamp stamp = {&empty.rows, 0, 0, 10, 0, 0};
  spans.begin(stamp, UINT_MAX, 1);
  LOKA_VERIFY(spans.status() == layout::LazySpans::INT_RANGE && !spans.completedStamp());
}

namespace
{
#ifndef NDEBUG
  void zeroMaximum()
  {
    Data d(1, 3);
    LOKA_VERIFY(!d.definition(0).props.recipe.admitted());
  }
  void largeMaximum()
  {
    Data d(1, 3);
    LOKA_VERIFY(!d.definition(65).props.recipe.admitted());
  }
#endif
} // namespace
namespace
{
  int overlapBlocks;
  void sampleOverlap()
  {
    overlapBlocks = loka::core::testing::lokaAllocRawLive();
  }
  void omittedBotClass()
  {
    Data d(2, 3);
    typedef reservation::SeatNodes<reservation::Nodes<Line<0>, 1> > OnlyUser;
    Mount m(LazyMatch(d.rows, OnlyUser(), 2).arm<User>(USER).otherwise<Bot>().margin(0).viewport(d.view));
    const unsigned id = m.line<0>()->instance;
    d.edit(0, BOT);
    m.drain();
    LOKA_VERIFY(m.line<0>()->instance == id);
  }
} // namespace
namespace
{
  template <class Owner> class HeapStateWindow : public Owner
  {
  public:
    explicit HeapStateWindow(const typename Owner::PropsType &props)
        : Owner(props)
    {
    }
    virtual void *allocateStateMemory(size_t, size_t)
    {
      return 0;
    }
  };

  template <class Props> void checkWindowStateRefusals(const Props &props, Data &d)
  {
    using namespace loka::core::testing;
    BoundaryDefinition<Props, HeapStateWindow<typename Props::NodeType> > definition(props);
    for (int refused = 1; refused <= 2; ++refused)
    {
      failLokaAllocRaw("StateOwner", "MutableState", refused);
      {
        classifications = measurements = 0;
        Mount m(definition);
        LOKA_VERIFY(classifications == 0 && measurements == 0);
        LOKA_VERIFY(lokaAllocMatchingAttempts() == 2 && m.owner() && !m.canvas());
        {
          StateTrackerGuard guard(&d.tracker);
          d.view.set(d.view.get(), true);
        }
        m.drain();
        LOKA_VERIFY(!m.canvas());
        d.scroll(0, 3, d.view.get().width + 1);
        m.drain();
        LOKA_VERIFY(!m.canvas() && classifications == 0 && measurements == 0);
      }
      LOKA_VERIFY(lokaAllocRawLive() == 0);
      allowLokaAllocRaw();
    }
  }
} // namespace

void testLazyWindowOwnerStateRefusals()
{
  Data d(1, 3);
  checkWindowStateRefusals(d.definition().props, d);
  ObservableList<User> rows;
  LOKA_VERIFY(rows.attach(&d.tracker, 1) == ATTACH_OK);
  LOKA_VERIFY(rows.insert(0, User()) == EDIT_OK);
  checkWindowStateRefusals(LazyColumn(rows, Seats(), 4).cells(10, 3).viewport(d.view).props, d);
  checkWindowStateRefusals(LazyList(rows, Seats(), 4).viewport(d.view).props, d);
}

void testLazyMatchMaximumAndSeatSum()
{
  loka_test::expectRefusal(omittedBotClass, "seat node declaration incomplete");
  using namespace loka::core::testing;
  failLokaAllocRaw("LazyView", "ItemIndex", 0);
  {
    Data heavy(4, 12);
    for (unsigned short j = 0; j < 4; ++j)
      heavy.edit(j, BOT);
    const Definition def = heavy.definition(4);
    scene::detail::SeatLayoutTable table;
    LOKA_VERIFY(def.props.recipe.emit(table) && table.count() == 6);
    const unsigned counts[] = {4, 8, 4, 1, 1, 1};
    for (unsigned i = 0; i < table.count(); ++i)
      LOKA_VERIFY(table.layouts()[i].count() == counts[i]);
    Mount all(def);
    LOKA_VERIFY(all.canvas()->childrenCount() == 4 && all.line<1>(3));
    const int settled = lokaAllocRawLive();
    attached = sampleOverlap;
    heavy.edit(2, DAY);
    all.drain();
    attached = 0;
    LOKA_VERIFY(all.line<2>(2) && all.line<1>(3));
    LOKA_VERIFY(overlapBlocks > settled && overlapBlocks > lokaAllocRawLive() && lokaAllocMatchingAttempts() == 2);
    failLokaAllocRaw("LazyView", "ItemIndex", 1);
    const unsigned id = all.line<1>()->instance;
    heavy.edit(2, USER);
    all.scene.flushInvalidation();
    LOKA_VERIFY(lokaAllocMatchingAttempts() == 1 && all.line<1>()->instance == id && all.line<2>(2));
    std::fprintf(stderr,
                 "[match] gated live blocks settled=%d overlap=%d returned=%d\n",
                 settled,
                 overlapBlocks,
                 lokaAllocRawLive());
  }
  LOKA_VERIFY(!lokaAllocRawLive());
  allowLokaAllocRaw();
  Data d(65, 192);
  Mount m(d.definition());
  LOKA_VERIFY(m.canvas()->childrenCount() == 64);
  typedef lv::MatchRows<Message, Mapping> Rows;
  const layout::LazyWindow range = {0, 65};
  MutableState<LazyMatchKey> prior;
  classifications = 0;
  const LazyMatchKey key = Rows::selection(d.definition().props, LazyViewKey(range, 9), false, prior);
  LOKA_VERIFY(key.window.count == 65 && key.structure == 9 && classifications == 0);
  for (unsigned i = 0; i < 32; ++i)
    LOKA_VERIFY(loka::testing::LazyMatchKeyAccess::byte(key, i) == 0);
#ifdef NDEBUG
  const unsigned id = m.line<0>()->instance;
  d.scroll(0, 195);
  const State<LazyMatchKey> *desired =
      static_cast<State<LazyMatchKey> *>(loka::dsl::testing::SeatBuildRequestAccess::firstCondition(*m.owner()));
  LOKA_VERIFY(desired->getRef().window.count == 65 && desired->getRef().structure == d.rows.revision().get().structure
              && !classifications);
  for (unsigned i = 0; i < 32; ++i)
    LOKA_VERIFY(!loka::testing::LazyMatchKeyAccess::byte(desired->getRef(), i));
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance == id && m.canvas()->childrenCount() == 64);
  Mount cold(d.definition());
  LOKA_VERIFY(!cold.canvas());
  d.scroll(0, 3);
  cold.drain();
  m.drain();
  LOKA_VERIFY(cold.canvas()->childrenCount() == 1 && m.canvas()->childrenCount() == 1);
  const layout::LazyWindow single = {0, 1};
  const LazyViewKey prefix(single, 11);
  const LazyMatchKey empty = Rows::selection(d.definition().props, prefix, false, prior);
  d.edit(0, BOT);
  prior.set(Rows::selection(d.definition().props, prefix, false, prior));
  LOKA_VERIFY(prior.getRef().ordinal(0) == 1);
  const unsigned invalid[] = {0, 65};
  for (unsigned i = 0; i < 2; ++i)
  {
    classifications = 0;
    const Definition bad = d.definition(invalid[i]);
    LOKA_VERIFY(!bad.props.recipe.admitted());
    scene::detail::SeatLayoutTable table;
    LOKA_VERIFY(!bad.props.recipe.accepts(0) && !bad.props.recipe.emit(table));
    LOKA_VERIFY(Rows::selection(bad.props, prefix, false, prior) == empty && classifications == 0);
    LOKA_VERIFY(Rows::selection(bad.props, prefix, true, prior) == empty);
    LOKA_VERIFY(Rows::selection(bad.props, LazyViewKey(range, 9), false, prior) == key && classifications == 0);
    Mount failed(bad);
    LOKA_VERIFY(!failed.canvas() && classifications == 0);
  }
#else
  loka_test::expectRefusal(zeroMaximum, "positive maximum");
  loka_test::expectRefusal(largeMaximum, "positive maximum");
#endif
}

namespace
{
  void widen(void *context)
  {
    Data &d = *static_cast<Data *>(context);
    d.scroll(0, 6, 11);
  }
  void resizeDuringAttach()
  {
    attached = 0;
    data->scroll(3, 1, 11);
  }
  void freshEdit()
  {
    attached = 0;
    data->edit(1, USER, 81);
  }
  void editConsumed()
  {
    bound = 0;
    data->edit(0, USER, 63);
    data->edit(1, USER, 64);
  }
} // namespace
void testLazyMatchWidthAndRevisionWatchOrders()
{
  for (int before = 0; before < 2; ++before)
  {
    Data d(4, 6);
    State<ListRevision> &revision = const_cast<State<ListRevision> &>(d.rows.revision());
    if (before)
      revision.bind(widen, &d, false, true, 1);
    Mount m(d.definition());
    if (!before)
      revision.bind(widen, &d, false, true, 1);
    measurements = classifications = 0;
    d.edit(1, BOT);
    m.drain();
    LOKA_VERIFY(m.line<1>(1)->props.text == 9 && m.canvas()->placement().viewport.width == 11);
    LOKA_VERIFY(measurements >= 4 && measurements <= 5
                && classifications == measurements + (measurements == 4 ? 2u : 4u));
    const unsigned id = m.line<1>(1)->instance;
    d.scroll(0, 6, 12);
    m.drain();
    LOKA_VERIFY(m.line<1>(1)->instance == id);
  }
  Data resize(3, 1);
  resize.edit(1, BOT, 42, -1);
  Mount mounted(resize.definition());
  data = &resize;
  attached = resizeDuringAttach;
  resize.scroll(3, 1);
  mounted.drain();
  Walk layout;
  LOKA_VERIFY(!attached && layout.run(*mounted.canvas()) == 7 && layout.frames[0] == Frame(0, 3, 11, 1));
}

void testLazyMatchFreshAndSavedTail()
{
  Data d(4, 3), other(4, 6);
  Mount m(d.definition());
  data = &d;
  attached = freshEdit;
  d.scroll(3, 3);
  m.drain();
  LOKA_VERIFY(!attached && m.line<0>()->props.text == 81);
  d.scroll(0, 6);
  m.drain();
  data = &other;
  bound = editConsumed;
  LOKA_VERIFY(other.definition().applyPropsToNode(m.owner()));
  m.drain();
  LOKA_VERIFY(!bound && m.line<0>()->props.text == 63 && m.line<0>(1)->props.text == 64);
  const unsigned clean = binds;
  m.drain();
  LOKA_VERIFY(binds == clean);
}

void testLazyMatchRefusedCandidateMeasuresA()
{
  Data d(3, 3);
  d.edit(0, USER, 1, 5);
  Mount m(d.definition());
  original = m.line<0>()->instance;
  m.line<0>()->local.set(42);
  d.edit(0, BOT, 2, 7);
  loka::testing::failLazyItemValueClone(1);
  m.scene.flushInvalidation();
  LOKA_VERIFY(m.line<0>()->instance == original && m.line<0>()->local.get() == 42);
  d.scroll(0, 3, 11);
  Walk walk;
  queryInstalledArm = true;
  loka::app::testing::NullTextMeasurementAccess::failMeasure(1);
  LOKA_VERIFY(walk.run(*m.canvas()) == 13 && walk.count == 0);
  LOKA_VERIFY(walk.run(*m.canvas()) == 13 && walk.count == 1 && walk.frames[0].height == 5);
  queryInstalledArm = false;
  d.edit(0, USER, 3, 6);
  m.drain();
  LOKA_VERIFY(m.line<0>()->instance == original && m.line<0>()->props.text == 3);
  Data cold(2, 6);
  loka::testing::failLazyItemValueClone(2);
  NullScenePlatformController platform;
  Scene refused(cold.definition().clone());
  refused.mount(&platform);
  LOKA_VERIFY(!SceneTestAccess::rootBoundary(refused)->childrenHead());
  SceneTestAccess::updateAttached(refused, true);
  refused.flushInvalidation();
  LOKA_VERIFY(SceneTestAccess::rootBoundary(refused)->childrenHead());
  SceneTestAccess::unmount(refused);
  refused.flushInvalidation();
  platform.drainNativeRetirements();
}

namespace
{
  typedef LazyMatchNode<Message, Mapping> MatchOwner;
  class ObservedOwner : public MatchOwner
  {
  public:
    explicit ObservedOwner(const LazyMatchProps<Message, Mapping> &p)
        : MatchOwner(p),
          edges(0)
    {
    }
    virtual bool flushViewDirtyImmediately(NodeDirtyFlags flags) const
    {
      if (flags == NODE_DIRTY_LAYOUT)
        ++edges;
      return MatchOwner::flushViewDirtyImmediately(flags);
    }
    mutable unsigned edges;
  };
  int expectedBefore, expectedAfter;
  unsigned assignmentVisits;
  void layoutAroundAssignment(bool after)
  {
    Walk run;
    run.run(*live->canvas());
    LOKA_VERIFY(run.frames[0].height == (after ? expectedAfter : expectedBefore));
    ++assignmentVisits;
  }
  Walk *inner;
  void reenterLayout()
  {
    data->edit(1, BOT, 17, 5);
    data->scroll(0, 6, 12);
    inner->run(*live->canvas());
  }
} // namespace
void testLazyMatchPassLoanAndDirtyEdges()
{
  Data d(4, 6);
  d.edit(1, BOT);
  typedef BoundaryDefinition<LazyMatchProps<Message, Mapping>, ObservedOwner> Observed;
  Mount m(Observed(d.definition().props));
  const ObservedOwner &owner = *static_cast<ObservedOwner *>(m.owner());
  const unsigned startEdges = owner.edges;
  const unsigned startBinds = binds;
  d.edit(3, BOT);
  LOKA_VERIFY(owner.edges == startEdges && binds == startBinds);
  live = &m;
  data = &d;
  Frame extent;
  const unsigned before = residentReads;
  LOKA_VERIFY(layout::CanvasPlatformLayoutHandler::contentExtent(*m.canvas(), extent) == CANVAS_LAYOUT_READY);
  LOKA_VERIFY(residentReads == before && extent.height == 12);
  Walk outer, nested;
  inner = &nested;
  outer.onFirst = reenterLayout;
  LOKA_VERIFY(outer.run(*m.canvas()) == 12);
  LOKA_VERIFY(outer.count == 2 && nested.count == 2 && outer.frames[1] == Frame(0, 3, 10, 3)
              && nested.frames[1] == outer.frames[1]);
  outer.onFirst = 0;
  LOKA_VERIFY(outer.run(*m.canvas()) == 14 && outer.frames[1] == Frame(0, 3, 12, 5));
  const unsigned clean = residentReads;
  outer.run(*m.canvas());
  m.drain();
  LOKA_VERIFY(residentReads == clean && !m.scene.hasPendingInvalidation());
  expectedBefore = 3;
  expectedAfter = 4;
  assignmentVisits = 0;
  onAssignment = layoutAroundAssignment;
  const unsigned beforeApply = owner.edges;
  d.edit(0, USER, 81, 4);
  LOKA_VERIFY(owner.edges == beforeApply + 1);
  onAssignment = 0;
  LOKA_VERIFY(assignmentVisits == 2);
  const unsigned endWalk = residentReads;
  LOKA_VERIFY(outer.run(*m.canvas()) == 15 && residentReads == endWalk + 2);
  d.edit(3, USER, 5, SHRT_MAX);
  LayoutState state;
  Walk shortPass;
  const unsigned preflight = residentReads;
  layout::CanvasPlatformLayoutHandler::layoutShort(*m.canvas(), state, shortPass);
  LOKA_VERIFY(shortPass.count == 0 && residentReads == preflight
              && m.canvas()->layoutStatus() == CANVAS_LAYOUT_SHORT_RANGE_REFUSED);
  Data pending(5, 3);
  pending.scroll(7, 2);
  Mount retained(Observed(pending.definition().props));
  const ObservedOwner &retainedOwner = *static_cast<ObservedOwner *>(retained.owner());
  Walk positions;
  positions.run(*retained.canvas());
  LOKA_VERIFY(positions.frames[0].y == 6);
  pending.scroll(0, 2);
  loka::testing::failLazyItemValueClone(1);
  retained.scene.flushInvalidation();
  const unsigned oldReads = residentReads, oldBinds = binds, oldEdges = retainedOwner.edges;
  pending.edit(0, USER, 8, 4);
  LOKA_VERIFY(positions.run(*retained.canvas()) == 16 && positions.frames[0].y == 7);
  LOKA_VERIFY(residentReads == oldReads && binds == oldBinds && retainedOwner.edges == oldEdges + 1);
}

namespace
{
  void wrongType(bool apply)
  {
    Data d(2, 3);
    Mount m(d.definition());
    MutableState<LazyMatchKey> prior;
    const layout::LazyWindow window = {0, 1};
    typedef lv::MatchRows<Message, Mapping> Rows;
    const Definition definition = d.definition();
    const LazyMatchKey user = Rows::selection(definition.props, LazyViewKey(window, 1), false, prior);
    d.edit(0, BOT);
    m.drain();
    const unsigned before = conversions;
    if (apply)
      LOKA_VERIFY(!Rows::apply(m.at(), definition.props, user, 0, d.rows.at(0).value));
    else
    {
      int height = -1;
      LOKA_VERIFY(Rows::residentHeight(m.at(), user, 0, 11, 0, height) && height == 0);
    }
    LOKA_VERIFY(conversions == before && !m.scene.hasPendingInvalidation());
  }
  void wrongApply()
  {
    wrongType(true);
  }
  void wrongHeight()
  {
    wrongType(false);
  }
} // namespace
void testLazyMatchLocalRefusalAndTypeGuard()
{
  loka_test::expectRefusal(wrongApply, "captured arm type");
  loka_test::expectRefusal(wrongHeight, "captured arm type");
#ifdef NDEBUG
  Data d(2, 3);
  d.edit(0, USER, 0, -1);
  Mount m(d.definition());
  d.edit(0, USER, -1, 3);
  LOKA_VERIFY(m.line<0>()->props.height == -1);
  d.scroll(0, 3, 11);
  LOKA_VERIFY(m.canvas()->placement().extent.status == layout::LAZY_EXTENT_READY);
  Walk walk;
  const unsigned before = residentReads;
  LOKA_VERIFY(walk.run(*m.canvas()) == 6 && walk.count == 0);
  LOKA_VERIFY(m.canvas()->layoutStatus() == CANVAS_LAYOUT_INVALID_INPUT);
  LOKA_VERIFY(walk.run(*m.canvas()) == 6 && residentReads == before + 1);
  d.edit(0, USER, 0, 4);
  LOKA_VERIFY(walk.run(*m.canvas()) == 7 && walk.frames[0].height == 4);
#else
  std::fprintf(stderr, "[skip] refused retained apply asserts in Debug\n");
#endif
}

namespace
{
  // Count comparisons whose right operand is the installed root's own capture.
  // Seat queries compare against a temporary live value and are independent.
  struct CountedKey : LazyMatchKey
  {
    CountedKey() {}
    explicit CountedKey(const LazyMatchKey &value)
        : LazyMatchKey(value)
    {
    }
    bool operator==(const CountedKey &other) const
    {
      if (&other == root)
        ++matches;
      return LazyMatchKey::operator==(other);
    }
    bool operator!=(const CountedKey &other) const
    {
      return !(*this == other);
    }
    static const CountedKey *root;
    static unsigned matches;
  };
  const CountedKey *CountedKey::root;
  unsigned CountedKey::matches;
  class ProbeFamily;
  struct ProbeProps : LazyMatchProps<Message, Mapping>
  {
    explicit ProbeProps(const Definition &d)
        : LazyMatchProps<Message, Mapping>(d.props),
          recipe(Seats(), d.props.recipe.maximum())
    {
    }
    lv::WindowRecipe<Message, ProbeFamily> recipe;
  };
  struct ProbeRows : lv::MatchRows<Message, Mapping>
  {
    // GCC 4.2 does not find the base's injected class name here; name the base.
    typedef lv::MatchRows<Message, Mapping> Base;
    typedef CountedKey Key;
    static Key selection(const ProbeProps &p, const LazyViewKey &prefix, bool unchanged, const State<Key> &prior)
    {
      const MutableState<LazyMatchKey> previous(prior.getRef());
      return Key(Base::selection(p, prefix, unchanged, previous));
    }
    template <class Canvas>
    static void append(Canvas &canvas, const ProbeProps &p, const Key &key, unsigned j, const Message &row)
    {
      CountedKey::root = &key;
      Base::append(canvas, p, key, j, row);
    }
  };
  void (*emptyAttached)() = 0;
  class ProbeFamily : public lv::VariableFamily<Message, ProbeProps, ProbeRows, ProbeFamily>
  {
    typedef lv::VariableFamily<Message, ProbeProps, ProbeRows, ProbeFamily> Base;

  public:
    explicit ProbeFamily(const Props &p)
        : Base(p)
    {
    }
    class ResidentGeometry : public Base::ResidentGeometry
    {
    protected:
      void invalidate()
      {
        Base::ResidentGeometry::invalidate();
        if (emptyAttached)
          emptyAttached();
      }
    };
  };
  typedef lv::WindowOwner<Message, ProbeFamily> ProbeOwner;
  typedef BoundaryDefinition<ProbeProps, ProbeOwner> ProbeDefinition;
  bool changeDuringEmpty;
  void recoverDuringEmpty()
  {
    emptyAttached = 0;
    LOKA_VERIFY(live->line<0>()->instance == original && live->line<0>()->local.get() == 42);
    if (changeDuringEmpty)
      data->edit(0, BOT, 19);
    data->edit(1, USER);
  }
} // namespace
namespace
{
  void redirectReplay()
  {
    bound = 0;
    data->edit(63, BOT);
  }
} // namespace
void testLazyMatchFullWalkBudget()
{
  Data a(64, 192), b(64, 192);
  Mount m(ProbeDefinition(ProbeProps(a.definition())));
  CountedKey::matches = 0;
  measurements = classifications = binds = conversions = 0;
  LOKA_VERIFY(ProbeDefinition(ProbeProps(b.definition())).applyPropsToNode(m.owner()));
  LOKA_VERIFY(CountedKey::matches == 67);
  LOKA_VERIFY(classifications == 128 && measurements == 64 && conversions == 128 && binds == 64);
  LOKA_VERIFY(m.canvas()->childrenCount() == 64);
  data = &a;
  binds = 0;
  bound = redirectReplay;
  LOKA_VERIFY(ProbeDefinition(ProbeProps(a.definition())).applyPropsToNode(m.owner()));
  LOKA_VERIFY(binds == 1);
  m.drain();
  LOKA_VERIFY(m.line<1>(63)->props.text == 9);
}

namespace
{
  class ParkRoot : public BoundaryNodeFor<ParkRoot>
  {
  public:
    explicit ParkRoot(const BoundaryPropsFor<ParkRoot> &p)
        : BoundaryNodeFor<ParkRoot>(p)
    {
      this->state(shown, true);
    }
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(Show(*shown.state()) << data->definition());
    }
    NodeState<bool> shown;
    CanvasNode *canvas()
    {
      Node *n = childrenHead();
      while (n && !n->asCanvasNode())
        n = n->asNestable()->childrenHead();
      LOKA_VERIFY(n);
      return n->asCanvasNode();
    }
  };
} // namespace
void testLazyMatchMissedAndParkedPublication()
{
  Data d(5, 6);
  typedef lv::MatchFamily<Message, Mapping> Family;
  const Definition definition = d.definition();
  Family geometry(definition.props);
  lv::EntryChanges changes;
  MutableState<LazyMatchKey> prior;
  prior.set(geometry.select(definition.props, d.view.get(), changes, prior));
  d.edit(0, BOT);
  d.edit(4, USER, 14);
  classifications = measurements = 0;
  const LazyMatchKey final = geometry.select(definition.props, d.view.get(), changes, prior);
  LOKA_VERIFY(final.ordinal(0) == 1 && measurements == 5 && classifications == 7);
  Data missed(4, 3);
  typedef LazyMatchProps<Message, First> Single;
  const Single single = LazyMatch(missed.rows, Seats(), 4).arm<User>(USER).margin(0).viewport(missed.view).props;
  lv::MatchFamily<Message, First> singleGeometry(single);
  MutableState<LazyMatchKey> last;
  last.set(singleGeometry.select(single, missed.view.get(), changes, last));
  missed.edit(1, USER, 15);
  missed.edit(2, BOT);
  classifications = measurements = 0;
  const LazyMatchKey invalid = singleGeometry.select(single, missed.view.get(), changes, last);
  LOKA_VERIFY(!invalid.window.count && classifications == 3 && measurements == 2);
  data = &d;
  Mount parked((Boundary<ParkRoot>()));
  ParkRoot *root = static_cast<ParkRoot *>(parked.owner());
  Node *originalCanvas = root->canvas();
  root->shown.set(false);
  parked.drain();
  d.edit(1, USER, 36);
  root->shown.set(true);
  parked.drain();
  LOKA_VERIFY(root->canvas() == originalCanvas
              && static_cast<Line<0> *>(root->canvas()->childrenHead()->nextInComposition)->props.text == 36);
  root->shown.set(false);
  parked.drain();
  d.edit(1, TYPING, 41);
  root->shown.set(true);
  parked.drain();
  Node *second = root->canvas()->childrenHead()->nextInComposition;
  LOKA_VERIFY(second->propsTypeId() == Bot::staticTypeId() && static_cast<Line<1> *>(second)->props.text == 41);
}

void testLazyMatchEmptyRecoveryDuringAttach()
{
  using namespace loka::core::testing;
  failLokaAllocRaw("LazySpans", "Prefix", 0);
  for (int scenario = 0; scenario < 4; ++scenario)
  {
    const bool alloc = scenario >= 2;
    Data d(2, 3, 2), other(2, 3, 8);
    Mount m(ProbeDefinition(ProbeProps(d.definition())));
    live = &m;
    data = alloc ? &other : &d;
    original = m.line<0>()->instance;
    m.line<0>()->local.set(42);
    if (alloc)
    {
      failLokaAllocRaw("LazySpans", "Prefix", 1);
      LOKA_VERIFY(ProbeDefinition(ProbeProps(other.definition())).applyPropsToNode(m.owner()));
      LOKA_VERIFY(lokaAllocMatchingAttempts() == 1);
    }
    else
      d.edit(1, USER, 1, 0);
    LOKA_VERIFY(m.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT);
    changeDuringEmpty = scenario % 2 != 0;
    emptyAttached = recoverDuringEmpty;
    m.drain();
    LOKA_VERIFY(!emptyAttached);
    if (changeDuringEmpty)
      LOKA_VERIFY(m.line<1>()->props.text == 19);
    else
      LOKA_VERIFY(m.line<0>()->instance == original && m.line<0>()->local.get() == 42);
  }
  LOKA_VERIFY(!lokaAllocRawLive());
  allowLokaAllocRaw();
}
