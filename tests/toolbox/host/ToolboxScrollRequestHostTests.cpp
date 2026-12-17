#include "ToolboxNodeDispatch.hpp"
#include "ToolboxInputDoor.hpp"
#include "ToolboxBuiltInSupport.hpp"
#include "ToolboxPlatformLayoutHandlers.hpp"
#include "app/nodes/nestable/Box.hpp"
#include "app/nodes/nestable/ScrollViewSettlement.hpp"
#include "support/Headless.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "support/LifecycleFactTestAccess.hpp"
#include "support/WindowAdmissionTestApp.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "ToolboxLayoutMetrics.hpp"
#include "app/layout/LayoutHeuristics.hpp"
#include "context/ToolboxTextContext.hpp"
#include "app/nodes/controls/Card.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/nestable/Keyed.hpp"
#include "core/util/StateTrackerGuard.hpp"
namespace loka
{
  namespace testing
  {
    class ToolboxTextContextAccess
    {
    public:
      static Rect rect(const ToolboxTextContext &context)
      {
        return context.rect_;
      }
    };
  } // namespace testing
} // namespace loka
using namespace loka::app;
using namespace loka::app::scene;
using loka::core::Frame;
namespace
{
  class Storage : private HeadlessStateOwner
  {
  public:
    NodeState<Frame> viewport;
    Request<ScrollTarget> request;
    explicit Storage(bool immediate = true)
    {
      if (!immediate)
        return;
      StateBatchBase::CreateImmediateState(this, this->viewport, Frame());
      StateBatchBase::CreateImmediateState(this, this->request, ScrollTarget::None());
    }
  };
  typedef loka::app::testing::SettleTrace<ScrollTarget, Frame> Trace;

  struct Fixture
  {
    Storage storage;
    ToolboxWindow window;
    HostPortScope port;
    ToolboxScenePlatformController controller;
    ScrollViewNode node;
    BoxNode *content;
    unsigned writes;
    static void count(void *data)
    {
      Fixture &f = *static_cast<Fixture *>(data);
      ++f.writes;
      f.controller.batchEvents += "P";
    }
    Fixture()
        : port(window.window()),
          controller(&window),
          node(ScrollViewProps(storage.viewport).scrollTo(storage.request)),
          content(new BoxNode(Box().width(400).height(500).props)),
          writes(0)
    {
      LOKA_VERIFY(RegisterToolboxBuiltInSupport(controller));
      LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(controller.gapLayoutRegistry));
      node.addChild(content);
      storage.viewport.state()->bind(&count, this, false);
      Trace::instance().clear();
    }
    ~Fixture()
    {
      storage.viewport.state()->unbind(&count, this);
      LifecycleFactTestAccess::MarkSubtreeRetired(&node);
      LifecycleFactTestAccess::DeliverFacts(&node);
      controller.releaseNodeContexts(&node);
    }
    short visit(short width = 100, short height = 80)
    {
      LayoutState state;
      state.width = width;
      state.height = height;
      const short result = LayoutNode(&node, state, &controller, 0);
      LOKA_VERIFY(!controller.borrowPhase().open());
      return result;
    }
    void post(int x, int y)
    {
      storage.request.set(ScrollTarget::Origin(x, y));
    }
    void result(ScrollRequestResult expected)
    {
      LOKA_VERIFY(storage.request.get().isNone());
      LOKA_VERIFY(Trace::instance().size() != 0);
      const loka::app::testing::SettleTraceRow<ScrollTarget, Frame> &row =
          Trace::instance().at(Trace::instance().size() - 1);
      LOKA_VERIFY(row.count == 1 && row.seam[0] == expected);
    }
  };
  void delivery(bool clamp)
  {
    Fixture f;
    const Rect previous = {0, 0, 260, 370};
    ClipRect(&previous);
    // First visit creates both bars: the second push invalidates the first row pointer.
    f.post(clamp ? 30000 : 25, clamp ? 30000 : 40);
    f.visit();
    f.result(SCROLL_OK);
    LOKA_VERIFY(f.controller.scrollControls().size() == 2);
    LOKA_VERIFY(f.storage.viewport.get().x == (clamp ? f.controller.scrollControl(1).maximum : 25));
    LOKA_VERIFY(f.storage.viewport.get().y == (clamp ? f.controller.scrollControl(0).maximum : 40));
    LOKA_VERIFY(GetControlValue(f.controller.scrollControl(1).control) == f.storage.viewport.get().x);
    LOKA_VERIFY(GetControlValue(f.controller.scrollControl(0).control) == f.storage.viewport.get().y);
    LOKA_VERIFY(f.controller.pendingDirtyRects_.empty());
    LOKA_VERIFY(f.controller.batchEvents == "PP");
    for (unsigned i = 0; i != 2; ++i)
    {
      const toolbox_host::ControlCall &call = f.controller.scrollControl(i).control->calls.back();
      LOKA_VERIFY(call.operation == "value" && call.currentPort == f.window.window());
      LOKA_VERIFY(EmptyRect(&call.ownerClip) && !call.painted);
    }
    const Rect restored = toolbox_host::currentClip();
    LOKA_VERIFY(restored.top == previous.top && restored.left == previous.left && restored.bottom == previous.bottom
                && restored.right == previous.right);
    const unsigned writes = f.writes;
    f.visit();
    LOKA_VERIFY(f.writes == writes);
  }
  void verticalEnd(bool grow)
  {
    Fixture f;
    f.node.props.contentInsets(ScrollViewContentInsets::of(12, 5));
    f.post(25, 40);
    f.visit();
    f.result(SCROLL_OK);
    const Frame before = f.storage.viewport.get();
    LOKA_VERIFY(before.x == 25 && before.y == 40);
    ControlRef vertical = f.controller.scrollControl(0).control;
    const short previousMaximum = GetControlMaximum(vertical);
    if (grow)
      f.content->props = Box().width(400).height(700).props;
    const unsigned setters = toolbox_host::controlCalls.values;
    const unsigned writes = f.writes;
    f.storage.request.set(loka::app::testing::scrollEnd());
    f.visit();
    f.result(SCROLL_OK);
    const short maximum = GetControlMaximum(vertical);
    LOKA_VERIFY(!grow || maximum > previousMaximum);
    const toolbox_host::ControlCall &request = vertical->calls.back();
    LOKA_VERIFY(request.operation == "value" && request.requestedValue == maximum);
    LOKA_VERIFY(GetControlValue(vertical) == maximum);
    LOKA_VERIFY(GetControlValue(f.controller.scrollControl(1).control) == 25);
    LOKA_VERIFY(f.storage.viewport.get() == Frame(25, maximum - 12, before.width, before.height));
    LOKA_VERIFY(f.writes == writes + 1);
    // Layout and request each set both shown controls.
    LOKA_VERIFY(toolbox_host::controlCalls.values == setters + 4);
  }
  void endClipped(bool verticalShown)
  {
    Fixture f;
    f.post(25, 40);
    f.visit();
    f.result(SCROLL_OK);
    const Frame before = f.storage.viewport.get();
    ControlRef vertical = f.controller.scrollControl(0).control;
    const std::size_t horizontalCalls = f.controller.scrollControl(1).control->calls.size();
    ProjectionParentScope scope = f.controller.projectionParentScopes_.current();
    scope.clipRect = verticalShown ? Frame(vertical->rect.left, vertical->rect.top + 4, 2, 2) : Frame(0, 0, 20, 20);
    ProjectionClipScopeGuard guard(f.controller.projectionParentScopes_, scope);
    const unsigned setters = toolbox_host::controlCalls.values;
    const unsigned writes = f.writes;
    f.storage.request.set(loka::app::testing::scrollEnd());
    f.visit();
    LOKA_VERIFY(f.controller.scrollControl(1).control->calls.size() == horizontalCalls);
    if (verticalShown)
    {
      f.result(SCROLL_OK);
      LOKA_VERIFY(vertical->visible && GetControlValue(vertical) == GetControlMaximum(vertical));
      LOKA_VERIFY(f.storage.viewport.get() == Frame(25, GetControlMaximum(vertical), before.width, before.height));
      LOKA_VERIFY(f.writes == writes + 1 && toolbox_host::controlCalls.values == setters + 2);
    }
    else
    {
      f.result(SCROLL_UNAVAILABLE);
      LOKA_VERIFY(!vertical->visible && GetControlValue(vertical) == 40);
      LOKA_VERIFY(f.storage.viewport.get() == before && f.writes == writes);
      LOKA_VERIFY(toolbox_host::controlCalls.values == setters);
    }
  }
  void emptyRows()
  {
    Fixture f;
    f.visit(500);
    LOKA_VERIFY(f.controller.scrollControls().size() == 1);
    f.post(0, 40);
    f.visit(500);
    f.result(SCROLL_OK);
    LOKA_VERIFY(f.controller.scrollControls().size() == 1);
    LOKA_VERIFY(f.storage.viewport.get().x == 0 && f.storage.viewport.get().y == 40);
    LOKA_VERIFY(GetControlValue(f.controller.scrollControl(0).control) == 40);
  }
  void ownRows()
  {
    Storage first, second;
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    BoxNode root(Box().props);
    ScrollViewNode *a = new ScrollViewNode(ScrollViewProps(first.viewport).scrollTo(first.request));
    ScrollViewNode *b = new ScrollViewNode(ScrollViewProps(second.viewport).scrollTo(second.request));
    a->addChild(new BoxNode(Box().width(400).height(500).props));
    b->addChild(new BoxNode(Box().width(600).height(700).props));
    root.addChild(a);
    root.addChild(b);
    LOKA_VERIFY(RegisterToolboxBuiltInSupport(controller));
    LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(controller.gapLayoutRegistry));
    // Consecutive visits in one projection create distinct rows on both axes.
    first.request.set(ScrollTarget::Origin(25, 40));
    second.request.set(ScrollTarget::Origin(65, 90));
    LayoutState state;
    state.width = 100;
    state.height = 80;
    LayoutNode(&root, state, &controller, 0);
    LOKA_VERIFY(!controller.borrowPhase().open());
    LOKA_VERIFY(first.request.get().isNone() && second.request.get().isNone());
    LOKA_VERIFY(controller.scrollControls().size() == 4);
    LOKA_VERIFY(controller.scrollControl(1).maximum != controller.scrollControl(3).maximum);
    LOKA_VERIFY(first.viewport.get().x == 25 && first.viewport.get().y == 40);
    LOKA_VERIFY(second.viewport.get().x == 65 && second.viewport.get().y == 90);
    LOKA_VERIFY(GetControlValue(controller.scrollControl(0).control) == 40);
    LOKA_VERIFY(GetControlValue(controller.scrollControl(1).control) == 25);
    LOKA_VERIFY(GetControlValue(controller.scrollControl(2).control) == 90);
    LOKA_VERIFY(GetControlValue(controller.scrollControl(3).control) == 65);

    second.request.set(loka::app::testing::scrollEnd());
    LayoutNode(&root, state, &controller, 0);
    LOKA_VERIFY(second.request.get().isNone());
    const short secondMaximum = GetControlMaximum(controller.scrollControl(2).control);
    LOKA_VERIFY(secondMaximum > GetControlMaximum(controller.scrollControl(0).control));
    LOKA_VERIFY(second.viewport.get().y == secondMaximum);
    LOKA_VERIFY(GetControlValue(controller.scrollControl(2).control) == secondMaximum);
    LOKA_VERIFY(first.viewport.get().x == 25 && first.viewport.get().y == 40);
    LOKA_VERIFY(GetControlValue(controller.scrollControl(0).control) == 40);
    LOKA_VERIFY(GetControlValue(controller.scrollControl(1).control) == 25);
    LifecycleFactTestAccess::MarkSubtreeRetired(&root);
    LifecycleFactTestAccess::DeliverFacts(&root);
    controller.releaseNodeContexts(&root);
  }
  void lateRefusal()
  {
    Fixture f;
    f.content->props = Box().width(20).height(SHRT_MAX).props;
    f.node.props.contentInsets(ScrollViewContentInsets::of(1, 0));
    f.post(0, 20);
    LOKA_VERIFY(f.visit() == 100);
    f.result(SCROLL_UNAVAILABLE);
    LOKA_VERIFY(f.writes == 0 && f.controller.scrollControls().empty());
  }
  void zeroRange(bool end)
  {
    Fixture f;
    f.content->props = Box().width(20).height(10).props;
    f.visit();
    LOKA_VERIFY(f.controller.scrollControls().size() == 1 && f.controller.scrollControl(0).maximum == 0);
    const unsigned writes = f.writes;
    LOKA_VERIFY(f.controller.scrollControl(0).control->visible && f.controller.scrollControl(0).control->hilite == 255);
    if (end)
      f.storage.request.set(loka::app::testing::scrollEnd());
    else
      f.post(0, 50);
    f.visit();
    f.result(SCROLL_OK);
    LOKA_VERIFY(GetControlValue(f.controller.scrollControl(0).control) == 0);
    LOKA_VERIFY(f.storage.viewport.get().y == 0 && f.writes == writes);
  }
  void drag(bool cancelled)
  {
    Fixture f;
    f.visit();
    f.post(25, 40);
    f.visit();
    const unsigned writes = f.writes;
    ControlRef bar = f.controller.scrollControl(0).control;
    bar->tracking = toolbox_host::TrackScript(129, 129, cancelled ? 40 : 0);
    f.controller.publishFixturePressOrder();
    Point point = {static_cast<short>(bar->rect.top + 20), static_cast<short>(bar->rect.left + 3)};
    f.controller.batchEvents.clear();
    const unsigned tracks = toolbox_host::tracks;
    const unsigned requests = toolbox_host::invalidations;
    ToolboxInputDoor::mouseDown(f.controller, point);
    LOKA_VERIFY(toolbox_host::tracks == tracks + 1);
    LOKA_VERIFY(toolbox_host::invalidations == requests + (cancelled ? 0 : 1));
    LOKA_VERIFY(f.controller.batchEvents == (cancelled ? "" : "BPE"));
    LOKA_VERIFY(f.writes == writes + (cancelled ? 0 : 1));
    LOKA_VERIFY(f.storage.viewport.get().y == (cancelled ? 40 : 0));
    LOKA_VERIFY(f.storage.viewport.get().x == 25);
    LOKA_VERIFY(f.controller.pendingDirtyRects_.empty());
  }
  void absent(const char *kind)
  {
    Fixture f;
    if (!std::strcmp(kind, "creation"))
    {
      f.controller.observation_.reset();
      toolbox_host::refuseControls = 1;
      f.post(0, 40);
      f.visit();
      LOKA_VERIFY(f.controller.observation_.outsideRefusal().reason == TOOLBOX_PAINT_REFUSAL_NATIVE_ACQUISITION);
      f.result(SCROLL_UNAVAILABLE);
      LOKA_VERIFY(f.storage.viewport.get().x == 0 && f.storage.viewport.get().y == 0);
      LOKA_VERIFY(f.writes == 1); // The layout still publishes dimensions.
    }
    else if (!std::strcmp(kind, "heightless"))
    {
      f.post(20, 0);
      f.visit(100, 0);
      f.result(SCROLL_UNAVAILABLE);
    }
    else if (!std::strcmp(kind, "clipped"))
    {
      ProjectionParentScope scope = f.controller.projectionParentScopes_.current();
      scope.clipRect = Frame(0, 0, 20, 20);
      ProjectionClipScopeGuard guard(f.controller.projectionParentScopes_, scope);
      f.post(0, 40);
      f.visit();
      f.result(SCROLL_UNAVAILABLE);
    }
    else // "stale", or "no-horizontal" without the earlier wide visit.
    {
      if (!std::strcmp(kind, "stale"))
        f.visit();
      f.post(20, 0);
      f.visit(500);
      f.result(SCROLL_UNAVAILABLE);
      LOKA_VERIFY(f.storage.viewport.get().x == 0);
      if (!std::strcmp(kind, "stale"))
        LOKA_VERIFY(!f.controller.scrollControl(1).control->visible);
      f.post(0, 40);
      f.visit(500);
      f.result(SCROLL_OK);
      LOKA_VERIFY(f.storage.viewport.get().y == 40);
    }
  }
  class Root;
  struct RootProps : NodePropsBase<RootProps>
  {
    typedef Root NodeType;
    struct TypeTag
    {
    };
    Storage *storage;
    explicit RootProps(Storage *value = 0)
        : storage(value)
    {
    }
    bool operator<(const PropsBase &rhs) const
    {
      return this->storage < static_cast<const RootProps &>(rhs).storage;
    }
  };
  class Root : public StdCompositionBoundaryNodeBase<RootProps>
  {
  public:
    explicit Root(const RootProps &props)
        : StdCompositionBoundaryNodeBase<RootProps>(props)
    {
      this->state(this->props.storage->viewport, Frame());
      this->state(this->props.storage->request, ScrollTarget::None());
    }
    virtual bool flushViewDirtyImmediately(NodeDirtyFlags) const
    {
      return false;
    }
    virtual void composeNode(NodeComposition &composition)
    {
      composition.declare(
          ScrollView(ScrollViewProps(this->props.storage->viewport).scrollTo(this->props.storage->request))
          << (Box().width(400).height(500) << (Column() << Box().height(30) << Text("placement"))));
    }
  };
  /** Runs real dispatch from the Scene apply seam to exercise an active run. */
  class SceneController : public ToolboxScenePlatformController
  {
  public:
    bool projectInApply;
    unsigned visits, focusReads;
    explicit SceneController(ToolboxWindow &window)
        : ToolboxScenePlatformController(&window),
          projectInApply(true),
          visits(0),
          focusReads(0)
    {
      LOKA_VERIFY(RegisterToolboxBuiltInSupport(*this));
      LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(this->gapLayoutRegistry));
    }
    // Same host preparation as PresentController in ToolboxZStackUnitHostTests:
    // use real contexts so placement and hit registration consume layout inputs.
    virtual bool prepareProjectedLayout(Node *node, LayoutState &state)
    {
      if (this->refusePublicationLayout() || !node || !this->projectLayoutState(state))
        return false;
      IPlatformNodeHandler *handler = this->nodeHandlerRegistry_.find(node);
      LOKA_VERIFY(handler);
      NodeContext *context = handler->ensureContext(node, this, state);
      if (!context)
        return false;
      if (IBoundaryTaggedContext *tagged = context->asBoundaryTagged())
        tagged->setBoundary(this->activeLayoutBoundary());
      return true;
    }
    virtual void onBoundaryApply(Node *root,
                                 BoundaryNode *boundary,
                                 const BoundaryLocalApplyInfo &info,
                                 const PlatformApplyPlan &plan)
    {
      ToolboxScenePlatformController::onBoundaryApply(root, boundary, info, plan);
      if (this->projectInApply && (info.hasLayoutWork || plan.hasLayoutWork()))
      {
        ++this->visits;
        LayoutState state = this->layoutBounds();
        LayoutNode(root, state, this, boundary);
#ifdef LOKA_HOST_CLIP_PAINT
        // Present only when the ordinary Scene apply carries layout work.
        RenderNode(root, this);
#endif
      }
    }
    virtual LayoutState layoutBounds() const
    {
      LayoutState state;
      state.width = 100;
      state.height = 80;
      return state;
    }
    virtual bool readNativeFocus(NodeContext *&out)
    {
      ++this->focusReads;
      out = 0;
      return true;
    }
  };
  class LogicalWindow : public Window
  {
    ToolboxWindow &native_;

  public:
    unsigned syncs, admissions, drains;
    LogicalWindow(ToolboxWindow &native, Storage &storage)
        : Window(0, WindowProps().scene(new Scene(Boundary<Root>(RootProps(&storage))))),
          native_(native),
          syncs(0),
          admissions(0),
          drains(0)
    {
    }
    virtual ~LogicalWindow()
    {
      this->unmountSceneForTeardown(*this->scene());
    }
    virtual bool hasLiveScenePlatform() const
    {
      return true;
    }
    virtual ToolboxWindow *asToolboxWindow()
    {
      return &this->native_;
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
  struct SceneFixture
  {
    Storage storage;
    ToolboxWindow native;
    HostPortScope port;
    SceneController controller;
    LogicalWindow window;
    WindowAdmissionTestApp app;
    unsigned callbacks;
    bool probe, expectRun;
    SceneFixture()
        : storage(false),
          port(native.window()),
          controller(native),
          window(native, storage),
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
    ~SceneFixture()
    {
      storage.viewport.state()->unbind(&changed, this);
    }
    static void changed(void *data)
    {
      SceneFixture &f = *static_cast<SceneFixture *>(data);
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
    SceneFixture f;
    f.expectRun = true;
    f.probe = probe;
    const unsigned visits = f.controller.visits;
    f.storage.request.set(ScrollTarget::Origin(25, 40));
    while (f.window.scene()->hasPendingInvalidation())
      LOKA_VERIFY(f.window.scene()->flushInvalidation());
    LOKA_VERIFY(f.storage.request.get().isNone());
    LOKA_VERIFY(f.storage.viewport.get().x == 25 && f.storage.viewport.get().y == 40);
    LOKA_VERIFY(f.callbacks == 1);
    if (!probe)
      LOKA_VERIFY(f.controller.visits == visits + 2);
    f.probe = false;
    f.ordinaryFlush();
  }
  ScrollViewNode *sceneScroll(Scene &scene)
  {
    return loka::dsl::testing::SceneTestAccess::rootBoundary(scene)->childrenHead()->asScrollViewNode();
  }
  void inputNextFlush()
  {
    SceneFixture f;
    ScrollViewNode *scroll = sceneScroll(*f.window.scene());
    LOKA_VERIFY(scroll != 0);
    LOKA_VERIFY(!f.controller.textHits().empty());
    const Rect before = f.controller.textHits().back().rect;
    const unsigned visits = f.controller.visits;
    LOKA_VERIFY(scroll->takeLayoutInputs() == NODE_DIRTY_NONE);
    LOKA_VERIFY(f.storage.request.get().isNone());
    Trace::instance().clear();
    ControlRef bar = f.controller.scrollControl(0).control;
    bar->tracking = toolbox_host::TrackScript(129, 129, 20);
    f.controller.publishFixturePressOrder();
    Point point = {static_cast<short>(bar->rect.top + 20), static_cast<short>(bar->rect.left + 3)};
    ToolboxInputDoor::mouseDown(f.controller, point);
    LOKA_VERIFY(f.storage.viewport.get().y == 20);
    const NodeDirtyFlags inputs = scroll->takeLayoutInputs();
    LOKA_VERIFY(inputs == NODE_DIRTY_LAYOUT);
    scroll->requeueLayoutInputs(inputs);
    LOKA_VERIFY(f.window.scene()->hasPendingInvalidation());
    LOKA_VERIFY(f.controller.visits == visits);
    LOKA_VERIFY(f.controller.textHits().back().rect.top == before.top);
    f.ordinaryFlush();
    LOKA_VERIFY(f.controller.visits == visits + 1);
    LOKA_VERIFY(scroll->takeLayoutInputs() == NODE_DIRTY_NONE);
    LOKA_VERIFY(!f.controller.textHits().empty());
    const Rect after = f.controller.textHits().back().rect;
    LOKA_VERIFY(after.top == before.top - 20 && after.bottom == before.bottom - 20);
    const Rect child = loka::testing::ToolboxTextContextAccess::rect(*f.controller.textHits().back().context);
    LOKA_VERIFY(child.top == after.top && child.bottom == after.bottom);
    Point moved = {after.top, after.left};
    Point old = {static_cast<short>(before.bottom - 1), before.left};
    LOKA_VERIFY(PtInRect(moved, &after) && !PtInRect(moved, &before));
    LOKA_VERIFY(PtInRect(old, &before) && !PtInRect(old, &after));
    LOKA_VERIFY(f.storage.request.get().isNone());
    unsigned takes = 0;
    for (unsigned i = 0; i < Trace::instance().size(); ++i)
      takes += Trace::instance().at(i).count;
    LOKA_VERIFY(takes == 0);
  }
  /** Reuses the Scene apply fixture with an explicit offered seat. */
  class OfferedSceneController : public SceneController
  {
  public:
    Frame offer;
    explicit OfferedSceneController(ToolboxWindow &window)
        : SceneController(window),
          offer(0, 0, 421, 340)
    {
    }
    virtual LayoutState layoutBounds() const
    {
      LayoutState state;
      state.width = this->offer.width;
      state.height = this->offer.height;
      return state;
    }
  };
  void countSize(void *data)
  {
    ++*static_cast<unsigned *>(data);
  }
  void sizeOnly(bool sentinel)
  {
    Storage storage(false);
    ToolboxWindow native;
    HostPortScope port(native.window());
    OfferedSceneController controller(native);
    LogicalWindow window(native, storage);
    WindowAdmissionTestApp app(window);
    LOKA_VERIFY(window.scene()->mount(&controller));
    ScrollViewNode *scroll = sceneScroll(*window.scene());
    LOKA_VERIFY(scroll != 0);
    LOKA_VERIFY((NodePropsApplier<ScrollViewNode, ScrollViewProps>::apply(
        scroll,
        ScrollViewProps(storage.viewport)
            .scrollTo(storage.request)
            .contentInsets(ScrollViewContentInsets::of(30, 0)))));
    storage.viewport.set(Frame(0, sentinel ? -32768 : 10, 0, 0));
    const Frame origin = scroll->requestedOrigin();
    unsigned writes = 0;
    storage.viewport.state()->bind(&countSize, &writes, false);
    loka::dsl::testing::SceneTestAccess::updateAttached(*window.scene(), true);
    // The initial owner layout must not depend on viewport self-observation.
    window.scene()->requestInvalidate(NODE_DIRTY_LAYOUT);
    const unsigned visits = controller.visits;
    app.flush();
    for (int i = 0; window.scene()->hasPendingInvalidation() && i < 12; ++i)
      app.flush();
    LOKA_VERIFY(storage.viewport.get() == Frame(0, sentinel ? -30 : 10, 405, 340));
    LOKA_VERIFY(scroll->requestedOrigin().x == origin.x && scroll->requestedOrigin().y == origin.y);
    LOKA_VERIFY(writes == 1);
    LOKA_VERIFY(!window.scene()->hasPendingInvalidation());
    // One outside initial layout; no self-originated echo is permitted.
    LOKA_VERIFY(controller.visits == visits + 1);
    storage.viewport.state()->unbind(&countSize, &writes);
  }
  void yClamp(const char *mode)
  {
    Storage storage(false);
    ToolboxWindow native;
    HostPortScope port(native.window());
    OfferedSceneController controller(native);
    controller.offer = Frame(0, 0, 100, 80);
    LogicalWindow window(native, storage);
    WindowAdmissionTestApp app(window);
    LOKA_VERIFY(window.scene()->mount(&controller));
    ScrollViewNode *scroll = sceneScroll(*window.scene());
    LOKA_VERIFY(scroll != 0);
    BoxNode *content = static_cast<BoxNode *>(scroll->childrenHead());
    LOKA_VERIFY((NodePropsApplier<ScrollViewNode, ScrollViewProps>::apply(
        scroll,
        ScrollViewProps(storage.viewport)
            .scrollTo(storage.request)
            .contentInsets(ScrollViewContentInsets::of(30, 0)))));
    const bool shortStart = !std::strcmp(mode, "y-clamp-short");
    const bool grow = !std::strcmp(mode, "y-clamp-grow");
    if (shortStart || grow)
      LOKA_VERIFY((NodePropsApplier<BoxNode, BoxProps>::apply(
          content, Box().width(shortStart ? 10 : 400).height(shortStart ? 20 : 100).props)));
    storage.viewport.set(Frame(0, shortStart ? 50 : -30, 0, 0));
    loka::dsl::testing::SceneTestAccess::updateAttached(*window.scene(), true);
    // The initial owner layout must not depend on viewport self-observation.
    window.scene()->requestInvalidate(NODE_DIRTY_LAYOUT);
    unsigned before = controller.visits;
    if (!shortStart)
    {
      app.flush();
      ControlRef bar = controller.scrollControl(0).control;
      bar->tracking = toolbox_host::TrackScript(129, 129, 60);
      controller.publishFixturePressOrder();
      Point point = {static_cast<short>(bar->rect.top + 20), static_cast<short>(bar->rect.left + 3)};
      ToolboxInputDoor::mouseDown(controller, point);
      app.flush();
      LOKA_VERIFY(storage.viewport.get().y == 30);
      if (grow)
      {
        LOKA_VERIFY(controller.scrollControl(1).control->visible);
        controller.offer = Frame(0, 0, 421, 340);
      }
      else
        LOKA_VERIFY((NodePropsApplier<BoxNode, BoxProps>::apply(content, Box().width(10).height(20).props)));
      window.scene()->requestInvalidate(NODE_DIRTY_LAYOUT);
      before = controller.visits;
    }
    Trace::instance().clear();
    const int oldY = storage.viewport.get().y;
    app.flush();
    LOKA_VERIFY(storage.viewport.get().y == -30);
    LOKA_VERIFY(controller.visits == before + 1);
    LOKA_VERIFY(window.scene()->hasPendingInvalidation());
    Node *text = content->childrenHead()->asNestable()->childrenHead()->nextInComposition;
    LOKA_VERIFY(text && text->getContext());
    ToolboxTextContext *context = static_cast<ToolboxTextContext *>(text->getContext());
    const Rect first = loka::testing::ToolboxTextContextAccess::rect(*context);
    app.flush();
    const Rect corrected = loka::testing::ToolboxTextContextAccess::rect(*context);
    LOKA_VERIFY(corrected.top == first.top + oldY + 30);
    LOKA_VERIFY(corrected.bottom == first.bottom + oldY + 30);
    LOKA_VERIFY(controller.visits == before + 2);
    LOKA_VERIFY(!window.scene()->hasPendingInvalidation());
    if (grow)
      LOKA_VERIFY(!controller.scrollControl(1).control->visible);
    // A third ordinary flush must do no layout work.
    app.flush();
    LOKA_VERIFY(controller.visits == before + 2);
    LOKA_VERIFY(storage.request.get().isNone());
    unsigned takes = 0;
    for (unsigned i = 0; i < Trace::instance().size(); ++i)
      takes += Trace::instance().at(i).count;
    LOKA_VERIFY(takes == 0);
  }
  struct MountProbe
  {
    Scene &scene;
    SceneController &controller;
    unsigned calls;
    MountProbe(Scene &s, SceneController &c)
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
    Storage storage(false);
    ToolboxWindow native;
    HostPortScope port(native.window());
    SceneController controller(native);
    LogicalWindow window(native, storage);
    WindowAdmissionTestApp app(window);
    LOKA_VERIFY(window.scene()->mount(&controller));
    loka::dsl::testing::SceneTestAccess::updateAttached(*window.scene(), true);
    MountProbe probe(*window.scene(), controller);
    storage.viewport.state()->bind(&MountProbe::changed, &probe, false);
    // Initial projection of the mounted tree, before its first ordinary flush.
    LayoutState state;
    state.width = 100;
    state.height = 80;
    LayoutNode(loka::dsl::testing::SceneTestAccess::rootNode(*window.scene()), state, &controller, 0);
    LOKA_VERIFY(probe.calls == 1);
    LOKA_VERIFY(window.scene()->hasPendingInvalidation() && !controller.borrowPhase().open());
    storage.viewport.state()->unbind(&MountProbe::changed, &probe);
    app.flush();
    LOKA_VERIFY(!window.scene()->hasPendingInvalidation());
  }
  template <bool Refused> class ShrinkRoot : public BoundaryNodeFor<ShrinkRoot<Refused> >
  {
  public:
    NodeState<Frame> viewport;
    Request<ScrollTarget> request;
    NodeState<bool> shrink;
    explicit ShrinkRoot(const BoundaryPropsFor<ShrinkRoot<Refused> > &props)
        : BoundaryNodeFor<ShrinkRoot<Refused> >(props)
    {
      this->declareStates(3)
          .state(this->viewport, Frame())
          .state(this->request, ScrollTarget::None())
          .state(this->shrink, false);
    }
    virtual bool flushViewDirtyImmediately(NodeDirtyFlags) const
    {
      return false;
    }
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(ScrollView(this->viewport).scrollTo(this->request)
                << (Row().naturalWidth() << Keyed(
                        *this->shrink.state(),
                        this,
                        &ShrinkRoot::arm,
                        reservation::SeatNodes<
                            reservation::Nodes<TextNode, 1, reservation::Nodes<BoxNode, 1, reservation::End> > >())));
    }
    void arm(NodeComposition &c)
    {
      if (!this->shrink.get())
        c.declare(Box().width(400).height(20));
      else
        c.declare(Text(Refused ? "refused\nwidth" : "A very long title that must shrink to the available width")
                  + BlockStyle().truncation(TEXT_TRUNCATION_ELLIPSIS));
    }
  };
  template <bool Refused> void shrinkSettlement()
  {
    ToolboxWindow native;
    HostPortScope port(native.window());
    SceneController controller(native);
    Scene scene((Boundary<ShrinkRoot<Refused> >()));
    LOKA_VERIFY(scene.mount(&controller));
    loka::dsl::testing::SceneTestAccess::updateAttached(scene, true);
    ShrinkRoot<Refused> *root =
        static_cast<ShrinkRoot<Refused> *>(loka::dsl::testing::SceneTestAccess::rootBoundary(scene));
    scene.requestInvalidate(NODE_DIRTY_LAYOUT);
    for (int i = 0; scene.hasPendingInvalidation() && i < 12; ++i)
      LOKA_VERIFY(scene.flushInvalidation());
    root->request.set(ScrollTarget::Origin(200, 0));
    for (int i = 0; scene.hasPendingInvalidation() && i < 12; ++i)
      LOKA_VERIFY(scene.flushInvalidation());
    LOKA_VERIFY(root->viewport.get().x == 200);
    Trace::instance().clear();
    {
      loka::core::StateTrackerGuard transaction(root->tracker());
      root->shrink.set(true);
      root->request.set(ScrollTarget::Origin(300, 0));
    }
    const unsigned before = controller.visits;
    for (int i = 0; scene.hasPendingInvalidation() && i < 12; ++i)
      LOKA_VERIFY(scene.flushInvalidation());
    LOKA_VERIFY(!scene.hasPendingInvalidation());
    LOKA_VERIFY(root->request.get().isNone());
    LOKA_VERIFY(root->viewport.get().x == 0);
    LOKA_VERIFY(controller.visits - before <= 3);
    unsigned takes = 0;
    for (unsigned i = 0; i < Trace::instance().size(); ++i)
      takes += Trace::instance().at(i).count;
    LOKA_VERIFY(takes == 1);
    loka::dsl::testing::SceneTestAccess::unmount(scene);
  }
  /** Host equivalent of ReplayEditor: keep real Text projection and renderer. */
  class RangeText : public TextNode
  {
  public:
    RangeText()
        : TextNode(Text("A long title that would formerly create empty scrolling space").props)
    {
      this->props.blockStyle_ = BlockStyle().truncation(TEXT_TRUNCATION_ELLIPSIS);
    }
    virtual short layoutProjected(IPlatformController *platform, LayoutState &state)
    {
      ToolboxScenePlatformController *controller = static_cast<ToolboxScenePlatformController *>(platform);
      return controller->projectLayoutState(state) ? this->Node::layout(platform, state) : 0;
    }
  };
  void shrinkRange(const char *mode)
  {
    const bool framed = !std::strcmp(mode, "range-frame");
    const bool carousel = !std::strcmp(mode, "range-carousel");
    Storage storage;
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    LOKA_VERIFY(RegisterToolboxBuiltInSupport(controller));
    LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(controller.gapLayoutRegistry));
    ScrollViewNode scroll(ScrollViewProps(storage.viewport).scrollTo(storage.request));
    StackNode *row = new StackNode(Row().naturalWidth().props);
    RangeText *title = new RangeText();
    title->setContext(new ToolboxTextContext(title, &controller));
    RangeText *rightmost = title;
    short titleNatural = 0;
    LOKA_VERIFY(controller.queryNaturalWidth(title, titleNatural));
    int estimate = 0;
    if (carousel)
    {
      // Cards are opaque natural seats. Their labels do not shrink the outer Row.
      CardNode *first = new CardNode(CardProps(CardStyle(CARD_SHADOW_DROP)));
      first->addChild(title);
      row->addChild(first);
      CardNode *second = new CardNode(CardProps(CardStyle(CARD_SHADOW_DROP)));
      RangeText *last = new RangeText();
      last->setContext(new ToolboxTextContext(last, &controller));
      second->addChild(last);
      rightmost = last;
      row->addChild(second);
      const int cardWidth = titleNatural + 9;
      estimate = 2 * cardWidth + ToolboxLayoutMetrics::kDefaultGap;
      scroll.addChild(row);
    }
    else
    {
      if (!framed)
        row->addChild(new BoxNode(Box().width(120).height(20).props));
      row->addChild(title);
      estimate = framed ? 1 : 120 + ToolboxLayoutMetrics::kDefaultGap + 1;
      if (framed)
      {
        StackNode *column = new StackNode(Column().props);
        CardNode *card = new CardNode(CardProps(CardStyle(CARD_SHADOW_DROP)));
        card->addChild(row);
        column->addChild(card);
        scroll.addChild(column);
        estimate += 9;
        if (estimate < 17)
          estimate = 17;
        LOKA_VERIFY(titleNatural + 9 > 100); // Pre-B-2 frame natural estimate had a range.
      }
      else
        scroll.addChild(row);
    }
    const int offers[] = {100, 700};
    for (unsigned pass = 0; pass != 2; ++pass)
    {
      LayoutState state;
      state.width = offers[pass];
      state.height = 80;
      state.spacing = ToolboxLayoutMetrics::kDefaultGap;
      state.inputs = NODE_DIRTY_LAYOUT;
      LayoutNode(&scroll, state, &controller, 0);
      short actual = 0;
      LOKA_VERIFY(layout::queryContentOverflowWidth(&scroll, ToolboxLayoutMetrics::spacing(), &controller, actual));
      LOKA_VERIFY(actual == estimate);
      const Rect visible = controller.viewportScroll().contentRect;
      const int width = visible.right - visible.left;
      const int maximum = estimate > width ? estimate - width : 0;
      bool bar = false;
      for (unsigned i = 0; i < controller.scrollControls().size(); ++i)
      {
        const ToolboxScrollBarLedger::ScrollBarControlBinding &binding = controller.scrollControl(i);
        if (binding.resourceId == controller.viewportScroll().barId[SCROLL_BAR_HORIZONTAL])
        {
          bar = binding.control->visible;
          if (bar)
            LOKA_VERIFY(binding.maximum == maximum);
        }
      }
      LOKA_VERIFY(bar == (estimate > width));
      if (maximum)
      {
        storage.request.set(ScrollTarget::Origin(maximum, 0));
        state.width = offers[pass];
        state.height = 80;
        state.y = 0;
        LayoutNode(&scroll, state, &controller, 0);
        LOKA_VERIFY(storage.viewport.get().x == maximum);
        // Delivery completes the entry; the next layout applies the reported origin.
        state.y = 0;
        state.width = offers[pass];
        state.height = 80;
        LayoutNode(&scroll, state, &controller, 0);
        // At maximum the estimated right edge reaches the viewport edge.
        // Card's known right inset is part of that estimate (page 2.5).
        LOKA_VERIFY(estimate - storage.viewport.get().x == width);
        const Rect edge =
            loka::testing::ToolboxTextContextAccess::rect(*static_cast<ToolboxTextContext *>(rightmost->getContext()));
        LOKA_VERIFY(edge.right == visible.right - (carousel ? 6 : 0));
      }
      else
      {
        LOKA_VERIFY(storage.viewport.get().x == 0);
        if (framed && pass == 0)
        {
          const Rect edge =
              loka::testing::ToolboxTextContextAccess::rect(*static_cast<ToolboxTextContext *>(title->getContext()));
          LOKA_VERIFY(edge.right == visible.right - 6);
        }
      }
    }
    LifecycleFactTestAccess::MarkSubtreeRetired(&scroll);
    LifecycleFactTestAccess::DeliverFacts(&scroll);
    controller.releaseNodeContexts(&scroll);
  }
  class OuterProbe : public NodeContext
  {
    SceneController &controller_;

  public:
    unsigned calls;
    explicit OuterProbe(SceneController &controller)
        : controller_(controller),
          calls(0)
    {
    }
    virtual void render(IPlatformController *)
    {
      ++this->calls;
      LOKA_VERIFY(this->controller_.borrowPhase().open());
    }
  };
  void renderBorrow()
  {
    SceneFixture f;
    f.controller.projectInApply = false;
    f.probe = true;
    f.storage.request.set(ScrollTarget::Origin(25, 40));
    const Rect dirty = {0, 0, 260, 370};
    OuterProbe outer(f.controller);
    f.controller.renderContext = &outer;
    ToolboxInputDoor::renderDirty(f.controller, dirty);
    f.controller.renderContext = 0;
    LOKA_VERIFY(f.storage.request.get().isNone());
    LOKA_VERIFY(f.storage.viewport.get().x == 25 && f.storage.viewport.get().y == 40);
    LOKA_VERIFY(f.callbacks >= 1);
    LOKA_VERIFY(!f.controller.borrowPhase().open());
    LOKA_VERIFY(outer.calls == 1 && !f.controller.borrowPhase().open());
    f.probe = false;
    f.ordinaryFlush();
  }

} // namespace
#include "ToolboxTextHeightPins.hpp"

int main(int argc, char **argv)
{
  LOKA_VERIFY(argc == 2);
  const char *name = argv[1];
  if (!std::strcmp(name, "testToolboxScrollSizeOnlySentinel1513")
      || !std::strcmp(name, "testToolboxScrollSizeOnlyOrdinary1513"))
  {
    sizeOnly(!std::strcmp(name, "testToolboxScrollSizeOnlySentinel1513"));
  }
  else if (!std::strcmp(name, "text-height"))
  {
    heightRefusals();
    heightAgreement();
    measuredRows();
  }
  else if (!std::strncmp(name, "y-clamp-", 8))
    yClamp(name);
  else if (!std::strcmp(name, "input-next-flush"))
    inputNextFlush();
  else if (!std::strncmp(name, "range-", 6))
    shrinkRange(name);
  else if (!std::strcmp(name, "delivery"))
    delivery(false);
  else if (!std::strcmp(name, "end") || !std::strcmp(name, "end-grow"))
    verticalEnd(!std::strcmp(name, "end-grow"));
  else if (!std::strcmp(name, "end-clipped") || !std::strcmp(name, "end-y-only"))
    endClipped(!std::strcmp(name, "end-y-only"));
  else if (!std::strcmp(name, "end-zero-range"))
    zeroRange(true);
  else if (!std::strcmp(name, "empty-rows"))
    emptyRows();
  else if (!std::strcmp(name, "own-rows"))
    ownRows();
  else if (!std::strcmp(name, "late-refusal"))
    lateRefusal();
  else if (!std::strcmp(name, "zero-range"))
  {
    zeroRange(false);
    shrinkSettlement<false>();
    shrinkSettlement<true>();
  }
  else if (!std::strcmp(name, "clamp"))
    delivery(true);
  else if (!std::strcmp(name, "cancel"))
    drag(true);
  else if (!std::strcmp(name, "input"))
    drag(false);
  else if (!std::strcmp(name, "borrow"))
    sceneBorrow(true);
  else if (!std::strcmp(name, "two-visits"))
    sceneBorrow(false);
  else if (!std::strcmp(name, "render"))
    renderBorrow();
  else if (!std::strcmp(name, "mount"))
    deferredMount();
  else if (!std::strcmp(name, "creation") || !std::strcmp(name, "heightless") || !std::strcmp(name, "clipped")
           || !std::strcmp(name, "stale") || !std::strcmp(name, "no-horizontal"))
    absent(name);
  else
    LOKA_VERIFY(false);
}
