#include "support/ScrollViewSeat.hpp"
#include "support/TextBufferFixture.hpp"
#include "support/LokaAllocFailure.hpp"
#include "app/layout/ColumnLayout.hpp"
#include "ToolboxUpdateEvidence.hpp"
#include "ToolboxPaintResultText.hpp"
#include "ToolboxUnitHairline.hpp"
#include "ToolboxHost.hpp"
#include "context/ToolboxTextContext.hpp"
#include "context/ToolboxCardBandContext.hpp"
#include "context/ToolboxAttributedTextContext.hpp"
#include "context/ToolboxClipBoxContext.hpp"
#include "ToolboxNodeDispatch.hpp"
#include "ToolboxInputDoor.hpp"
#include "ToolboxDirtyReplay.hpp"
#include "ToolboxPlatformLayoutHandlers.hpp"
#include "app/nodes/nestable/Box.hpp"
#include "app/nodes/controls/Card.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/nestable/Show.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include <cstring>
#include <cstdio>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include "support/TextEditorStateOwner.hpp"
#include "ToolboxBuiltInSupport.hpp"
#include "toolbox/ToolboxTextEditorAccess.hpp"

namespace loka
{
  namespace testing
  {
    class ToolboxBandPolicyAccess
    {
    public:
      static const ToolboxBandPaintPolicy *borrowed(const ToolboxScenePlatformController &controller)
      {
        return controller.borrowedPaintPass_ ? &controller.borrowedPaintPass_->bandPolicy : 0;
      }
    };
    class ToolboxTextContextAccess
    {
    public:
      static Rect rect(const ToolboxTextContext &c)
      {
        return c.rect_;
      }
      static Rect paintRect(const ToolboxTextContext &c)
      {
        return c.paintRect_;
      }
      static short baseline(const ToolboxTextContext &c)
      {
        return c.textY_;
      }
    };
  } // namespace testing
} // namespace loka
using namespace loka::app;
using namespace loka::app::scene;
using namespace loka::core;
class ToolboxErasedPassInspection
{
public:
  static ToolboxErasedEvidence::Kind kind(const ToolboxErasedPass &pass)
  {
    return pass.descriptor_ ? pass.descriptor_->erased.kind() : ToolboxErasedEvidence::NONE;
  }
};
class ToolboxBlurSnapshotInspection
{
public:
  template <ToolboxBlurKind K> static typename ToolboxBlurSnapshot<K>::Phase phase(const ToolboxBlurSnapshot<K> &owner)
  {
    return owner.phase();
  }
  template <ToolboxBlurKind K> static bool hasPixels(const ToolboxBlurSnapshot<K> &owner)
  {
    return owner.pixels_.image_ != 0;
  }
};
namespace
{
  void nativePlacement()
  {
    const Rect full = {1, 2, 31, 42};
    const Rect visible = {5, 6, 21, 32};
    const ToolboxNativePlacement placement(full, visible);
    LOKA_VERIFY(EqualRect(&placement.full(), &full));
    Rect out;
    LOKA_VERIFY(placement.queryVisible(out));
    LOKA_VERIFY(EqualRect(&out, &visible));
    const ToolboxNativePlacement emptyVisible(full, Rect());
    LOKA_VERIFY(EqualRect(&emptyVisible.full(), &full));
    LOKA_VERIFY(!emptyVisible.queryVisible(out));
    const Rect zeroWidth = {1, 2, 31, 2};
    LOKA_VERIFY(!ToolboxNativePlacement(full, zeroWidth).queryVisible(out));
    const Rect zeroHeight = {1, 2, 1, 42};
    LOKA_VERIFY(!ToolboxNativePlacement(full, zeroHeight).queryVisible(out));
    const ToolboxNativePlacement empty;
    LOKA_VERIFY(EmptyRect(&empty.full()));
    LOKA_VERIFY(!empty.queryVisible(out));
  }

  /** Pins record operations and bounding-box clips, never pixel/region verdicts. */
  class Probe : public RectSurfaceNode, public IProjectedLayoutNode
  {
  public:
    const char *name;
    short height;
    unsigned layouts, renders;
    Rect clip;
    bool refuse;
    Probe(const char *value, short extent)
        : RectSurfaceNode(RectSurfaceProps()),
          name(value),
          height(extent),
          layouts(0),
          renders(0),
          clip(),
          refuse(false)
    {
    }
    virtual IProjectedLayoutNode *asProjectedLayoutNode()
    {
      return this;
    }
    virtual short layoutProjected(IPlatformController *platform, LayoutState &state)
    {
      ToolboxScenePlatformController &controller = *static_cast<ToolboxScenePlatformController *>(platform);
      ++layouts;
      if (!controller.projectLayoutState(state))
        return 0;
      if (refuse)
        controller.refuseScrollViewShortRange();
      state.y = static_cast<short>(state.y + height);
      return state.width;
    }
    virtual void render(IPlatformController *)
    {
      ++renders;
      clip = toolbox_host::currentClip();
      toolbox_host::paintOperations.push_back(name);
    }
  };
  LayoutState seat()
  {
    LayoutState s;
    s.x = 10;
    s.y = 20;
    s.width = 100;
    s.height = 80;
    s.spacing = 0;
    return s;
  }
  void clipFrameProjection()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    loka::testing::ScrollViewSeat scrollSeat;
    ScrollViewNode scroll(ScrollViewProps(scrollSeat.state()));
    Probe *child = new Probe("clip-scroll-child", 30);
    scroll.addChild(child);
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    ProjectionParentScope clip(window.window(), 123, 456, Frame(0, 0, 300, 200));
    {
      ProjectionClipScopeGuard guard(controller.projectionParentScopes_, clip);
      LOKA_VERIFY(guard.isActive());
      LOKA_VERIFY(!controller.refuseNarrowingInScrollScope(SHRT_MAX + 1));
      controller.refuseScrollViewShortRange();
      LOKA_VERIFY(!controller.projectionParentScopes_.current().hasShortRangeRefusal());
      LayoutState state = seat();
      LOKA_VERIFY(controller.projectLayoutState(state));
      LOKA_VERIFY(state.x == 10 && state.y == 20);
      LOKA_VERIFY(controller.restoreProjectedLayoutState(state));
      LOKA_VERIFY(state.x == 10 && state.y == 20);
      controller.layoutScrollView(&scroll, state, 0);
      LOKA_VERIFY(child->layouts == 1);
      controller.renderScrollView(&scroll);
      LOKA_VERIFY(child->renders == 1);
      ProjectionParentScope viewport(window.window(), -7, -11, Frame(0, 0, 100, 80));
      ProjectionViewportScopeGuard viewportGuard(controller.projectionParentScopes_, viewport);
      LOKA_VERIFY(viewportGuard.isActive());
      state = seat();
      LOKA_VERIFY(controller.projectLayoutState(state));
      LOKA_VERIFY(state.x == 3 && state.y == 9);
      LOKA_VERIFY(controller.restoreProjectedLayoutState(state));
      LOKA_VERIFY(state.x == 10 && state.y == 20);
      LOKA_VERIFY(!controller.refuseNarrowingInScrollScope(20));
      LOKA_VERIFY(controller.refuseNarrowingInScrollScope(SHRT_MAX + 1));
      LOKA_VERIFY(controller.projectionParentScopes_.current().hasShortRangeRefusal());
      LOKA_VERIFY(controller.refuseNarrowingInScrollScope(20));
    }
    LOKA_VERIFY(controller.projectionParentScopes_.activeDepth() == 0);
    controller.destroy();
  }
  void equal(const Rect &a, const Rect &b)
  {
    LOKA_VERIFY(EqualRect(&a, &b));
  }
  const ToolboxUnitLedger::UnitSeat *
  unitRow(const ToolboxScenePlatformController &controller, ZStackNode *stack, unsigned index)
  {
    ToolboxUnitLedger::Mark cursor = 0;
    return controller.unitLedger_.find(stack, index, cursor);
  }
  class ShowingNode;
  typedef BoundaryPropsFor<ShowingNode> ShowingProps;
  class ShowingNode : public StdCompositionBoundaryNodeBase<ShowingProps>
  {
  public:
    typedef ShowingProps::TypeTag TypeTag;
    NodeState<bool> visible;
    explicit ShowingNode(const ShowingProps &props)
        : StdCompositionBoundaryNodeBase<ShowingProps>(props)
    {
      this->state(this->visible, true);
    }
    virtual void composeNode(NodeComposition &composition)
    {
      composition.declare(ZStack() << Box().size(100, 70) << (Show(*this->visible.state()) << Box().size(100, 40)));
    }
  };
  /** Native storage is doubled, but phase/layout/erase/flush routing is production. */
  class StaticFixture
  {
  public:
    ToolboxWindow window;
    HostPortScope port;
    ToolboxScenePlatformController controller;
    ZStackNode stack;
    Probe *unit;
    StaticFixture(Probe *ground = 0, Probe *upper = 0)
        : port(window.window()),
          controller(&window),
          stack(ZStackProps()),
          unit(upper ? upper : new Probe("unit", 30))
    {
      this->stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_STATIC_BLUR;
      this->stack.addChild(ground ? ground : new Probe("ground", 70));
      this->stack.addChild(this->unit);
      this->controller.rootNode_ = &this->stack;
      this->window.scenePlatformController_ = &this->controller;
      toolbox_host::staticCaptures = toolbox_host::staticCopies = toolbox_host::staticReleases = 0;
      toolbox_host::bandCaptures = toolbox_host::bandCopies = toolbox_host::bandReleases = toolbox_host::bandHairlines =
          0;
      toolbox_host::staticEligible = toolbox_host::staticCaptureSucceeds = true;
      toolbox_host::staticCopySucceeds = true;
    }
    ~StaticFixture()
    {
      this->controller.rootNode_ = 0;
      this->window.scenePlatformController_ = 0;
    }
    void update(bool covered = true)
    {
      Region region = {sizeof(Region), this->window.port.portRect};
      Region *pointer = &region;
      this->window.port.updateRgn = covered ? &pointer : 0;
      this->window.drawForUpdate();
      this->window.port.updateRgn = 0;
    }
    Rect rect()
    {
      const ToolboxUnitLedger::UnitSeat *row = unitRow(this->controller, &this->stack, 1);
      LOKA_VERIFY(row != 0);
      return row->rect;
    }
    void ready()
    {
      this->window.requestInvalidate();
      this->window.flushInvalidate();
      LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(this->controller.staticBlur_)
                  == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY);
    }
  };
  /** A render-time writer exercises the real window request doors. */
  class RequestingProbe : public Probe
  {
  public:
    enum Request
    {
      NONE,
      RECT_ONCE,
      FULL_ONCE,
      RECT_ALWAYS
    };
    Request request;
    explicit RequestingProbe()
        : Probe("requesting", 70),
          request(NONE)
    {
    }
    virtual void render(IPlatformController *platform)
    {
      Probe::render(platform);
      ToolboxWindow *window = static_cast<ToolboxScenePlatformController *>(platform)->window_;
      const Request current = this->request;
      if (current != RECT_ALWAYS)
        this->request = NONE;
      const Rect rect = {20, 10, 40, 40};
      if (current == RECT_ONCE || current == RECT_ALWAYS)
        window->requestInvalidateRect(rect);
      else if (current == FULL_ONCE)
        window->requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    }
  };
  void presentBatchRequests()
  {
    std::fprintf(stderr,
                 "[pin] sizeof(ToolboxPresentBatch)=%lu bool+vector=%lu\n",
                 static_cast<unsigned long>(sizeof(ToolboxPresentBatch)),
                 static_cast<unsigned long>(sizeof(bool) + sizeof(std::vector<Rect>)));
    RequestingProbe *writer = new RequestingProbe;
    StaticFixture f(writer);
    f.ready();
    f.controller.resetDebugStats();
    writer->request = RequestingProbe::RECT_ONCE;
    f.window.requestInvalidate();
    f.window.flushInvalidate();
    LOKA_VERIFY(f.window.hasPendingInvalidate());
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushFullCount == 1);
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowRectRequestCount == 1);
    f.window.flushInvalidate();
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushDirtyCount == 1);
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushFullCount == 1);

    f.controller.resetDebugStats();
    writer->request = RequestingProbe::FULL_ONCE;
    f.window.requestInvalidate();
    f.window.flushInvalidate();
    LOKA_VERIFY(f.window.hasPendingInvalidate());
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFullRequestCount == 2);
    LOKA_VERIFY(std::strcmp(f.controller.debugStatsForTesting().windowFullRequestSource, "layout_dirty") == 0);
    f.window.flushInvalidate();
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushFullCount == 2);

    const Rect first = {20, 10, 40, 40};
    const Rect second = {50, 10, 60, 40};
    f.controller.resetDebugStats();
    writer->request = RequestingProbe::RECT_ONCE;
    f.window.requestInvalidateRect(first);
    f.window.requestInvalidateRect(second);
    f.window.flushInvalidate();
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushDirtyCount == 2);
    LOKA_VERIFY(f.window.hasPendingInvalidate());
    f.window.flushInvalidate();
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushDirtyCount == 3);
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowRectRequestCount == 3);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());

    for (unsigned order = 0; order != 2; ++order)
    {
      f.controller.resetDebugStats();
      if (order == 0)
        f.window.requestInvalidateRect(first);
      f.window.requestInvalidate();
      if (order == 1)
        f.window.requestInvalidateRect(first);
      LOKA_VERIFY(f.window.next_.full());
      LOKA_VERIFY(f.window.next_.rects().size() == 1);
      equal(f.window.next_.rects()[0], first);
      f.window.flushInvalidate();
      LOKA_VERIFY(!f.window.hasPendingInvalidate());
      LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushFullCount == 1);
      LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushDirtyCount == 0);
      LOKA_VERIFY(f.controller.debugStatsForTesting().windowRectRequestCount == 1);
    }
    f.controller.resetDebugStats();
    f.window.requestInvalidateRect(first);
    f.update();
    LOKA_VERIFY(f.window.hasPendingInvalidate());
    f.window.flushInvalidate();
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushDirtyCount == 1);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());

    // A writer must request only on change: self-requests stay bounded per present.
    writer->request = RequestingProbe::RECT_ALWAYS;
    f.controller.resetDebugStats();
    f.window.requestInvalidateRect(first);
    for (int present = 1; present <= 3; ++present)
    {
      f.window.flushInvalidate();
      LOKA_VERIFY(f.window.hasPendingInvalidate());
      LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushDirtyCount == present);
      LOKA_VERIFY(f.controller.debugStatsForTesting().windowRectRequestCount == present + 1);
    }
    writer->request = RequestingProbe::NONE;
    f.window.flushInvalidate();
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    // Destruction of a non-empty batch must never paint.
    const unsigned draws = writer->renders;
    {
      ToolboxWindow dying;
      dying.requestInvalidateRect(first);
    }
    LOKA_VERIFY(writer->renders == draws);
  }
  void flushFirstCapture();
  void staticNoRequests()
  {
    StaticFixture f;
    const unsigned before = toolbox_host::invalidations;
    f.update(false);
    LOKA_VERIFY(toolbox_host::invalidations == before);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    for (unsigned i = 0; i < 3; ++i)
    {
      f.window.flushInvalidate();
      LOKA_VERIFY(toolbox_host::invalidations == before);
      LOKA_VERIFY(!f.window.hasPendingInvalidate());
      toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
      f.window.flushInvalidate();
      toolbox_host::refuseRegionAttempt = 0;
      std::printf("no-request iteration=%u before=%u after=%u captures=%u pending=%lu\n",
                  i,
                  before,
                  toolbox_host::invalidations,
                  toolbox_host::staticCaptures,
                  static_cast<unsigned long>(f.window.next_.rects().size()));
      std::fflush(stdout);
      LOKA_VERIFY(toolbox_host::invalidations == before);
      LOKA_VERIFY(!f.window.hasPendingInvalidate());
    }
  }
  void staticRefusedReplay()
  {
    StaticFixture f;
    ToolboxInputDoor::render(f.controller);
    for (unsigned i = 0; i < 3; ++i)
    {
      f.window.requestInvalidateRect(f.rect());
      const unsigned before = toolbox_host::invalidations;
      toolbox_host::refuseRegionAttempt = toolbox_host::regions + 2;
      f.window.flushInvalidate();
      toolbox_host::refuseRegionAttempt = 0;
      LOKA_VERIFY(toolbox_host::invalidations == before);
      LOKA_VERIFY(!f.window.hasPendingInvalidate());
      LOKA_VERIFY(toolbox_host::staticCaptures == 0);
      LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                  == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::EMPTY);
    }
    ToolboxRenderDirtyInCompositionOrder(f.controller, f.rect());
    LOKA_VERIFY(toolbox_host::staticCaptures == 1);
  }
  void staticAdmission()
  {
    flushFirstCapture();
    StaticFixture f;
    f.update(false);
    LOKA_VERIFY(toolbox_host::staticCaptures == 0);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::EMPTY);
    Rect small = f.rect();
    --small.right;
    ToolboxRenderDirtyInCompositionOrder(f.controller, small);
    LOKA_VERIFY(toolbox_host::staticCaptures == 0);
    LOKA_VERIFY(f.window.next_.rects().empty());
    const unsigned before = toolbox_host::invalidations;
    f.window.flushInvalidate();
    LOKA_VERIFY(toolbox_host::invalidations == before);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::EMPTY);
    ToolboxRenderDirtyInCompositionOrder(f.controller, f.rect());
    LOKA_VERIFY(toolbox_host::staticCaptures == 1);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    f.update(false);
    LOKA_VERIFY(toolbox_host::staticCaptures == 1);
    ToolboxRenderDirtyInCompositionOrder(f.controller, f.rect());
    LOKA_VERIFY(toolbox_host::staticCaptures == 1);
    toolbox_host::staticEligible = false;
    const unsigned copies = toolbox_host::staticCopies;
    f.update(false);
    LOKA_VERIFY(toolbox_host::staticCopies == copies);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY);
    toolbox_host::staticEligible = true;
    f.update(false);
    LOKA_VERIFY(toolbox_host::staticCopies == copies + 1);
    LOKA_VERIFY(toolbox_host::invalidations == before);
  }
  void flushFirstCapture()
  {
    for (unsigned live = 0; live != 2; ++live)
      for (unsigned route = 0; route != 3; ++route)
      {
        StaticFixture f;
        if (live)
          f.stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
        const unsigned &captures = live ? toolbox_host::bandCaptures : toolbox_host::staticCaptures;
        ToolboxInputDoor::render(f.controller); // Establish the unit without erase evidence.
        LOKA_VERIFY(captures == 0);
        if (route == 0)
        {
          f.window.requestInvalidate();
          f.window.flushInvalidate();
        }
        else
        {
          if (route == 2)
            toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
          ToolboxRenderDirtyInCompositionOrder(f.controller, f.rect());
          toolbox_host::refuseRegionAttempt = 0;
        }
        LOKA_VERIFY(captures == (route == 2 ? 0u : 1u));
        LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                    == (!live && route != 2 ? ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY
                                            : ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::EMPTY));
        LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.bandBlur_)
                    == (live && route != 2 ? ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE>::READY
                                           : ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE>::EMPTY));
        LOKA_VERIFY(!f.controller.erasedPass().isOpen());
        LOKA_VERIFY(!f.window.hasPendingInvalidate());
        const unsigned renders = f.unit->renders;
        f.window.flushInvalidate();
        LOKA_VERIFY(f.unit->renders == renders);
      }
  }
  /** EMPTY admission matrix, followed by READY on every later opportunity. */
  void staticOpportunities()
  {
    for (unsigned o = 0; o < 3; ++o)
      for (unsigned open = 0; open < 2; ++open)
        for (unsigned contains = 0; contains < 3; ++contains)
          for (unsigned covers = 0; covers < 2; ++covers)
          {
            StaticFixture f;
            ToolboxInputDoor::render(f.controller); // Layout with no erase evidence.
            const Rect rect = f.rect();
            Rect area = rect;
            if (!contains)
              --area.right;
            if (contains == 2)
              area = Rect();
            if (o == 2 && !covers)
              area = Rect();
            const unsigned before = toolbox_host::invalidations;
            const ToolboxUnitLedger::UnitSeat row = {&f.stack, 1, rect, rect};
            ToolboxErasedPass pass;
            bool painted;
            if (open)
            {
              ToolboxErasedPass::Guard guard(pass, area);
              guard.noteErased(area);
              painted = f.controller.staticBlur_.paint(f.window.window(), row, pass, true, toolbox_host::staticEligible)
                        == BLUR_PICTURE;
            }
            else
              painted = f.controller.staticBlur_.paint(f.window.window(), row, pass, true, toolbox_host::staticEligible)
                        == BLUR_PICTURE;
            const bool admitted = open && contains == 1 && (o != 2 || covers);
            LOKA_VERIFY(painted == admitted);
            LOKA_VERIFY(toolbox_host::staticCaptures == (admitted ? 1u : 0u));
            LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                        == (admitted ? ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY
                                     : ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::EMPTY));
            for (unsigned later = 0; later < 3; ++later)
            {
              ToolboxErasedPass::Guard guard(pass, rect);
              guard.noteErased(rect);
              const bool copied =
                  f.controller.staticBlur_.paint(f.window.window(), row, pass, true, toolbox_host::staticEligible)
                  == BLUR_PICTURE;
              LOKA_VERIFY(copied);
              LOKA_VERIFY(toolbox_host::staticCaptures == 1);
            }
            LOKA_VERIFY(!f.window.hasPendingInvalidate());
            LOKA_VERIFY(toolbox_host::invalidations == before);
          }
  }
  void erasedAdmissionMatrix()
  {
    ToolboxErasedPass pass;
    ToolboxWindow unrelated;
    HostPortScope unrelatedPort(unrelated.window());
    SetRect(&unrelated.port.portBits.bounds, 1000, 2000, 3000, 4000);
    const Rect unit = {10, 10, 30, 30};
    const Rect empty = {0, 0, 0, 0};
    const Rect areas[] = {{0, 0, 40, 40}, {10, 10, 20, 20}, {0, 0, 0, 0}, {50, 50, 60, 60}};
    for (unsigned a = 0; a < 4; ++a)
      for (unsigned e = 0; e < 4; ++e)
      {
        LOKA_VERIFY(!pass.admitsCapture(unit));
        for (unsigned o = 0; o < 3; ++o)
        {
          const Rect evidence = o == 0 ? ToolboxCaptureEvidence(areas[a], areas[e]) : areas[a];
          ToolboxErasedPass::Guard guard(pass, evidence);
          LOKA_VERIFY(!pass.admitsCapture(unit));
          LOKA_VERIFY(pass.dischargesDamage(unit) == (a == 0 && (o != 0 || e == 0)));
          guard.noteErased(evidence);
          LOKA_VERIFY(pass.isOpen());
          LOKA_VERIFY(!pass.admitsCapture(empty));
          LOKA_VERIFY(pass.admitsCapture(unit) == (a == 0 && (o != 0 || e == 0)));
        }
        LOKA_VERIFY(!pass.isOpen());
      }
#ifdef NDEBUG
    {
      ToolboxErasedPass::Guard outer(pass, areas[0]);
      LOKA_VERIFY(pass.dischargesDamage(unit) && !pass.admitsCapture(unit));
      {
        ToolboxErasedPass::Guard refused(pass, areas[1]);
        refused.noteErased(areas[1]);
        LOKA_VERIFY(pass.dischargesDamage(unit) && !pass.admitsCapture(unit));
      }
      outer.noteErased(areas[0]);
      {
        ToolboxErasedPass::Guard refused(pass, areas[1]);
        refused.noteErased(areas[1]);
        LOKA_VERIFY(pass.admitsCapture(unit));
      }
      outer.noteErased(areas[1]); // First note is preserved in release builds.
      LOKA_VERIFY(pass.admitsCapture(unit));
    }
    {
      ToolboxErasedPass::Guard clipped(pass, areas[1]);
      clipped.noteErased(areas[0]);
      LOKA_VERIFY(pass.admitsCapture(areas[1]));
      LOKA_VERIFY(!pass.admitsCapture(unit));
    }
#else
    std::printf("[skip] refused nested notes, repeated notes and clipping require NDEBUG.\n");
#endif
    equal(ToolboxCaptureEvidence(areas[0], areas[3]), empty);
    for (short offset = -50; offset <= 50; offset += 100)
    {
      const Rect bounds = {offset, offset, 200, 200};
      Region region = {sizeof(Region), unit};
      Region *pointer = &region;
      Rect expected = unit;
      OffsetRect(&expected, offset, offset);
      equal(ToolboxUpdateEvidence(&pointer, bounds), expected);
      region.rgnSize += 2;
      equal(ToolboxUpdateEvidence(&pointer, bounds), empty);
      pointer = 0;
      equal(ToolboxUpdateEvidence(&pointer, bounds), empty);
      equal(ToolboxUpdateEvidence(0, bounds), empty);
    }
    for (unsigned e = 0; e < 4; ++e)
      for (unsigned route = 0; route < 3; ++route)
      {
        StaticFixture f;
        ToolboxInputDoor::render(f.controller);
        Region region = {sizeof(Region), f.rect()};
        if (e == 1)
          --region.rgnBBox.right;
        if (e == 2)
          region.rgnBBox = empty;
        if (e == 3)
          region.rgnSize += 2;
        Region *pointer = &region;
        f.window.port.updateRgn = &pointer;
        const unsigned before = toolbox_host::invalidations;
        if (route == 0)
          f.window.drawForUpdate();
        if (route == 1)
          f.window.drawForFlush();
        if (route == 2)
          ToolboxRenderDirtyInCompositionOrder(f.controller, f.rect());
        LOKA_VERIFY(toolbox_host::staticCaptures == ((route != 0 || e == 0) ? 1u : 0u));
        LOKA_VERIFY(toolbox_host::invalidations == before);
        LOKA_VERIFY(!f.window.hasPendingInvalidate());
        if (route == 0)
          equal(region.rgnBBox, empty); // BeginUpdate consumed the source.
      }
    {
      ToolboxWindow window;
      Region region = {sizeof(Region), window.port.portRect};
      Region *pointer = &region;
      window.port.updateRgn = &pointer;
      const unsigned before = toolbox_host::invalidations;
      window.drawForUpdate(); // A controller is not required to consume an OS update.
      equal(region.rgnBBox, empty);
      LOKA_VERIFY(toolbox_host::invalidations == before);
    }
#if !defined(NDEBUG) && !defined(__SANITIZE_ADDRESS__)
    for (unsigned misuse = 0; misuse != 2; ++misuse)
    {
      const pid_t noteChild = fork();
      LOKA_VERIFY(noteChild >= 0);
      if (!noteChild)
      {
        ToolboxErasedPass notePass;
        ToolboxErasedPass::Guard guard(notePass, areas[1]);
        if (misuse == 0)
          guard.noteErased(areas[0]);
        else
        {
          guard.noteErased(areas[1]);
          guard.noteErased(areas[1]);
        }
        _exit(0);
      }
      int noteStatus = 0;
      LOKA_VERIFY(waitpid(noteChild, &noteStatus, 0) == noteChild);
      LOKA_VERIFY(WIFSIGNALED(noteStatus) && WTERMSIG(noteStatus) == SIGABRT);
    }
    const pid_t child = fork();
    LOKA_VERIFY(child >= 0);
    if (!child)
    {
      StaticFixture nested;
      ToolboxErasedPass::Guard guard(nested.controller.erasedPass(), empty);
      nested.window.drawForUpdate();
      _exit(0);
    }
    int status = 0;
    LOKA_VERIFY(waitpid(child, &status, 0) == child);
    LOKA_VERIFY(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
#else
    std::printf("[skip] nested-update assertion requires a debug build without ASan.\n");
#endif
    StaticFixture f;
    Region region = {sizeof(Region), f.window.port.portRect};
    Region *pointer = &region;
    f.window.port.updateRgn = &pointer;
    const unsigned before = toolbox_host::invalidations;
    toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
    f.window.drawForUpdate();
    toolbox_host::refuseRegionAttempt = 0;
    LOKA_VERIFY(toolbox_host::staticCaptures == 0);
    LOKA_VERIFY(toolbox_host::invalidations == before);
  }
  void staticCopyFailure()
  {
    StaticFixture f;
    f.ready();
    toolbox_host::staticCopySucceeds = false;
    toolbox_host::erasedRects.clear();
    const unsigned copies = toolbox_host::staticCopies;
    f.update();
    LOKA_VERIFY(toolbox_host::staticCopies == copies + 1);
    LOKA_VERIFY(!toolbox_host::erasedRects.empty());
    equal(toolbox_host::erasedRects.back(), f.rect());
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::hasPixels(f.controller.staticBlur_));
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY);
    toolbox_host::staticCopySucceeds = true;
    toolbox_host::erasedRects.clear();
    f.update();
    LOKA_VERIFY(toolbox_host::staticCopies == copies + 2);
    LOKA_VERIFY(toolbox_host::staticCaptures == 1 && toolbox_host::staticReleases == 0);
    // The full draw erases the port; a successful copy adds no unit fallback erase.
    LOKA_VERIFY(toolbox_host::erasedRects.size() == 1);
    equal(toolbox_host::erasedRects.front(), f.window.port.portRect);
  }
  void staticBandGeometry()
  {
    const ZStackUnitGround grounds[] = {
        ZSTACK_UNIT_GROUND_WINDOW, ZSTACK_UNIT_GROUND_EXP_BLUR, ZSTACK_UNIT_GROUND_EXP_STATIC_BLUR};
    const short heights[] = {0, 30, 90};
    for (unsigned g = 0; g < 3; ++g)
      for (unsigned h = 0; h < 3; ++h)
      {
        ToolboxWindow window;
        HostPortScope port(window.window());
        ToolboxScenePlatformController controller(&window);
        ZStackProps props;
        props.unitGround = grounds[g];
        ZStackNode stack(props);
        Probe *unit = new Probe("unit", heights[h]);
        stack.addChild(new Probe("ground", 70));
        stack.addChild(unit);
        stack.addChild(new Probe("later", 10));
        LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
        LayoutState state = seat();
        LayoutNode(&stack, state, &controller, 0);
        LOKA_VERIFY(state.y == (heights[h] > 70 ? 110 : 90));
        ToolboxUnitLedger::Mark cursor = 0;
        const ToolboxUnitLedger::UnitSeat *row = controller.unitLedger_.find(&stack, 1, cursor);
        if (!heights[h])
          LOKA_VERIFY(!row);
        else
        {
          const short height = g == 2 && heights[h] < 70 ? 70 : heights[h];
          const Rect expected = {20, 10, static_cast<short>(20 + height), 110};
          LOKA_VERIFY(row);
          equal(row->unit, expected);
          equal(row->rect, expected);
          LOKA_VERIFY(unit->height == heights[h] && unit->layouts == 1);
        }
        row = controller.unitLedger_.find(&stack, 2, cursor);
        LOKA_VERIFY(row && row->unit.bottom == 30);
      }
  }
  void staticFirstUnit()
  {
    staticBandGeometry();
    StaticFixture f;
    f.update(false);
    ZStackNode other(f.stack.props);
    const Rect rect = f.rect();
    const ToolboxUnitLedger::UnitSeat first = {&f.stack, 1, rect, rect};
    const ToolboxUnitLedger::UnitSeat second = {&other, 1, rect, rect};
    ToolboxUnitLedger ledger;
    ledger.push(first);
    ledger.push(second);
    f.controller.staticBlur_.reconcile(ledger.firstBlurUnits());
    ToolboxErasedPass::Guard pass(f.controller.erasedPass(), rect);
    pass.noteErased(rect);
    const bool laterPainted =
        f.controller.staticBlur_.paint(
            f.window.window(), second, f.controller.erasedPass(), true, toolbox_host::staticEligible)
        == BLUR_PICTURE;
    LOKA_VERIFY(!laterPainted);
    LOKA_VERIFY(toolbox_host::staticCaptures == 0);
    const bool firstPainted =
        f.controller.staticBlur_.paint(
            f.window.window(), first, f.controller.erasedPass(), true, toolbox_host::staticEligible)
        == BLUR_PICTURE;
    LOKA_VERIFY(firstPainted);
    LOKA_VERIFY(toolbox_host::staticCaptures == 1);
  }
  void staticExternalDraw()
  {
    StaticFixture f;
    ToolboxInputDoor::render(f.controller);
    f.window.flushInvalidate();
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    f.window.requestInvalidate();
    const unsigned before = toolbox_host::invalidations;
    f.window.flushInvalidate();
    LOKA_VERIFY(toolbox_host::invalidations == before);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    LOKA_VERIFY(toolbox_host::staticCaptures == 1);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY);
  }
  void staticIneligible(bool live)
  {
    StaticFixture f;
    if (live)
      f.stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    toolbox_host::staticEligible = false;
    toolbox_host::erasedRects.clear();
    f.update();
    f.window.drawForFlush();
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::EMPTY);
    const ToolboxPresentResult &result = f.controller.debugStatsForTesting().lastPresentObservation;
    LOKA_VERIFY(!result.firstRefusal().refused());
    LOKA_VERIFY(result.eligibility() == TOOLBOX_PAINT_CLEAN);
    LOKA_VERIFY(toolbox_host::bandCaptures == 0 && toolbox_host::staticCaptures == 0);
    bool groundSeen = false;
    const Rect unit = f.rect();
    for (std::size_t i = 0; i < toolbox_host::erasedRects.size(); ++i)
      groundSeen = groundSeen || EqualRect(&toolbox_host::erasedRects[i], &unit);
    LOKA_VERIFY(groundSeen);
    const unsigned before = toolbox_host::invalidations;
    toolbox_host::staticEligible = true;
    f.window.flushInvalidate();
    f.window.flushInvalidate();
    LOKA_VERIFY(toolbox_host::invalidations == before);
    LOKA_VERIFY(toolbox_host::staticCaptures == 0);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    f.update();
    LOKA_VERIFY((live ? toolbox_host::bandCaptures : toolbox_host::staticCaptures) == 1);
    if (!live)
      LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                  == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY);
  }
  void staticFailure()
  {
    StaticFixture f;
    toolbox_host::staticCaptureSucceeds = false;
    f.window.requestInvalidate();
    f.window.flushInvalidate();
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::DISABLED);
    LOKA_VERIFY(toolbox_host::staticCaptures == 1);
    toolbox_host::staticCaptureSucceeds = true;
    const unsigned before = toolbox_host::invalidations;
    f.update(false);
    LOKA_VERIFY(f.controller.debugStats_.lastPresentObservation.firstRefusal().reason
                == TOOLBOX_PAINT_REFUSAL_CAPTURE_REFUSED);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::DISABLED);
    LOKA_VERIFY(toolbox_host::invalidations == before);
    f.update();
    f.window.drawForFlush();
    ToolboxRenderDirtyInCompositionOrder(f.controller, f.rect());
    f.window.flushInvalidate();
    LOKA_VERIFY(toolbox_host::staticCaptures == 1);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
  }
  void staticReconcile(const char *reason)
  {
    StaticFixture f;
    f.ready();
    f.update();
    LOKA_VERIFY(toolbox_host::staticReleases == 0);
    if (std::strcmp(reason, "StaticMissingRow") == 0)
      f.unit->height = 0;
    if (std::strcmp(reason, "StaticChangedRect") == 0)
    {
      ++f.unit->height;
      f.update();
      // A short child's growth leaves the ground-filled band unchanged.
      LOKA_VERIFY(toolbox_host::staticReleases == 0);
      f.unit->height = 71; // Now the band itself grows beyond the 70-high ground.
    }
    if (std::strcmp(reason, "StaticChangedGround") == 0)
      f.stack.props.unitGround = ZSTACK_UNIT_GROUND_WINDOW;
    if (std::strcmp(reason, "StaticAbortedLayout") == 0)
      f.controller.rootNode_ = 0;
    f.update();
    LOKA_VERIFY(toolbox_host::staticReleases == 1);
    const bool changedRect = std::strcmp(reason, "StaticChangedRect") == 0;
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::hasPixels(f.controller.staticBlur_) == changedRect);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == (changedRect ? ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY
                                : ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::EMPTY));
    LOKA_VERIFY(toolbox_host::staticCaptures == (changedRect ? 2u : 1u));
    f.window.drawForFlush();
    LOKA_VERIFY(toolbox_host::staticCaptures == (changedRect ? 2u : 1u));
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::hasPixels(f.controller.staticBlur_) == changedRect);
    if (changedRect)
    {
      LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                  == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY);
      f.unit->height = 72;
      f.window.drawForFlush();
      LOKA_VERIFY(toolbox_host::staticReleases == 2);
      LOKA_VERIFY(toolbox_host::staticCaptures == 3);
      LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                  == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::READY);
      return;
    }
    f.unit->height = 30;
    f.stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_STATIC_BLUR;
    f.controller.rootNode_ = &f.stack;
    f.ready();
    LOKA_VERIFY(toolbox_host::staticCaptures == 2);
  }
  void bandGeometry()
  {
    const Rect key = {10, 10, 30, 30};
    const Rect cases[] = {{0, 0, 0, 0},
                          {10, 0, 30, 10},
                          {10, 30, 30, 40},
                          {0, 10, 10, 30},
                          {30, 10, 40, 30},
                          {40, 40, 50, 50},
                          {0, 0, 40, 40},
                          {15, 15, 20, 20},
                          {15, 5, 20, 20},
                          {5, 15, 20, 20},
                          {15, 20, 20, 35},
                          {20, 15, 35, 20},
                          {-32768, -32768, 20, 20},
                          {20, 20, 32767, 32767}};
    const Rect expected[] = {{0, 0, 0, 0},
                             {10, 0, 30, 10},
                             {10, 30, 30, 40},
                             {0, 10, 10, 30},
                             {30, 10, 40, 30},
                             {40, 40, 50, 50},
                             {0, 0, 40, 40},
                             {10, 10, 30, 30},
                             {10, 5, 30, 30},
                             {5, 10, 30, 30},
                             {10, 10, 30, 35},
                             {10, 10, 35, 30},
                             {-32768, -32768, 30, 30},
                             {10, 10, 32767, 32767}};
    const Rect empty = {15, 15, 15, 20};
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
      equal(ToolboxBlurDirtyExtent(cases[i], key), expected[i]);
      equal(ToolboxBlurDirtyExtent(cases[i], empty), cases[i]);
    }
    const Rect stale = {0, 0, 30, 200}, dirty = {10, 90, 20, 100}, widened = {0, 0, 30, 200};
    equal(ToolboxBlurDirtyExtent(dirty, stale), widened);
    const Rect visible[] = {key, {10, 10, 29, 30}, {20, 15, 30, 25}, {29, 10, 30, 30}, empty};
    const bool draws[] = {true, false, true, true, false};
    for (unsigned i = 0; i < 5; ++i)
    {
      Rect line;
      const bool drawn = ToolboxUnitHairlineRect(visible[i], key, line);
      LOKA_VERIFY(drawn == draws[i]);
      if (drawn)
      {
        const Rect expectedLine = {29, visible[i].left, 30, visible[i].right};
        equal(line, expectedLine);
      }
    }
  }
  void bandLifetime()
  {
    StaticFixture f;
    f.stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    ToolboxInputDoor::render(f.controller);
    LOKA_VERIFY(toolbox_host::bandCaptures == 0 && f.controller.frostCache_.paints == 0);
    f.update(false);
    LOKA_VERIFY(f.controller.frostCache_.paints == 1 && toolbox_host::bandCaptures == 0);
    f.window.drawForFlush();
    LOKA_VERIFY(toolbox_host::bandCaptures == 1 && toolbox_host::bandHairlines == 1);
    f.window.drawForFlush();
    LOKA_VERIFY(toolbox_host::bandCaptures == 2);
    f.update();
    LOKA_VERIFY(toolbox_host::bandCaptures == 3);
    const Rect row = f.rect();
    Rect partial = row;
    --partial.bottom;
    ToolboxRenderDirtyInCompositionOrder(f.controller, partial);
    LOKA_VERIFY(toolbox_host::bandCaptures == 3 && toolbox_host::bandCopies == 4);
    Region update = {sizeof(Region), partial};
    Region *pointer = &update;
    f.window.port.updateRgn = &pointer;
    f.window.drawForUpdate();
    f.window.port.updateRgn = 0;
    f.update(false);
    LOKA_VERIFY(toolbox_host::bandCaptures == 3 && toolbox_host::bandCopies == 6);
    ToolboxRenderDirtyInCompositionOrder(f.controller, row);
    LOKA_VERIFY(toolbox_host::bandCaptures == 4);
    const unsigned requests = toolbox_host::invalidations;
    for (unsigned i = 0; i < 5; ++i)
      ToolboxInputDoor::render(f.controller);
    LOKA_VERIFY(toolbox_host::bandCaptures == 4 && toolbox_host::bandCopies == 12);
    LOKA_VERIFY(toolbox_host::invalidations == requests);
    const unsigned lines = toolbox_host::bandHairlines;
    const unsigned milk = f.controller.frostCache_.paints;
    toolbox_host::staticCopySucceeds = false;
    f.update(false);
    LOKA_VERIFY(f.controller.frostCache_.paints == milk && toolbox_host::bandHairlines == lines);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::hasPixels(f.controller.bandBlur_));
    toolbox_host::staticCopySucceeds = true;
    toolbox_host::staticEligible = false;
    f.window.drawForFlush();
    LOKA_VERIFY(toolbox_host::bandCaptures == 4 && toolbox_host::bandHairlines == lines);
    LOKA_VERIFY(f.controller.frostCache_.paints == milk);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.bandBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE>::READY);
    toolbox_host::staticEligible = true;
    toolbox_host::staticCaptureSucceeds = false;
    f.window.drawForFlush();
    LOKA_VERIFY(toolbox_host::bandCaptures == 5 && f.controller.frostCache_.paints == milk + 1);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.bandBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE>::DISABLED);
    toolbox_host::staticCaptureSucceeds = true;
    f.window.drawForFlush();
    f.update();
    LOKA_VERIFY(toolbox_host::bandCaptures == 5 && f.controller.frostCache_.paints == milk + 3);
    ToolboxInputDoor::render(f.controller);
    LOKA_VERIFY(f.controller.frostCache_.paints == milk + 3);
    f.unit->height = 31;
    f.window.drawForFlush();
    LOKA_VERIFY(toolbox_host::bandCaptures == 6);
    f.controller.destroy();
    Rect absent;
    LOKA_VERIFY(!f.controller.bandBlur_.queryKeyRect(absent));
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.bandBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE>::EMPTY);
    equal(f.controller.dirtyExtent(partial), partial);
    f.controller.rootNode_ = &f.stack;
    f.window.drawForFlush();
    LOKA_VERIFY(toolbox_host::bandCaptures == 7);
  }
  void bandDelivery()
  {
    StaticFixture f;
    const Rect dirty = {5, 5, 10, 10};
    equal(f.controller.dirtyExtent(dirty), dirty);
    f.stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    f.window.drawForFlush();
    const Rect band = f.rect();
    Rect partial = band;
    --partial.right;
    --partial.bottom;
    f.window.requestInvalidateRect(partial);
    f.window.flushInvalidate();
    LOKA_VERIFY(toolbox_host::bandCaptures == 2);
    equal(f.controller.dirtyExtent(partial), band);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
  }
  /** Host controller has no prepareProjectedLayout door; retain the real
      editor context but project its layout explicitly, as editorIdleRepair does. */
  class ReplayEditor : public TextEditorNode
  {
  public:
    explicit ReplayEditor(const TextEditorProps &props)
        : TextEditorNode(props)
    {
    }
    virtual short layoutProjected(IPlatformController *platform, LayoutState &state)
    {
      ToolboxScenePlatformController *controller = static_cast<ToolboxScenePlatformController *>(platform);
      if (!controller->projectLayoutState(state))
        return 0;
      return this->Node::layout(platform, state);
    }
  };
  void bandRepairSettles()
  {
    loka::app::testing::TextEditorStateOwner owner;
    loka::testing::TextBufferFixture lines;
    LOKA_VERIFY(lines.attach(&owner.tracker, 16) == ATTACH_OK);
    LOKA_VERIFY(lines.insert(0, String("a partly covered editor")) == EDIT_OK);
    StaticFixture f;
    LOKA_VERIFY(RegisterToolboxBuiltInSupport(f.controller));
    ZStackNode stack((ZStackProps()));
    stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    TextEditorNode *editor = new ReplayEditor(TextEditorProps(lines, owner.cursor));
    stack.addChild(editor);
    stack.addChild(new Probe("band", 30));
    f.controller.rootNode_ = &stack;
    IPlatformNodeHandler *handler = f.controller.nodeHandlerRegistry_.find(editor);
    LOKA_VERIFY(handler);
    NodeContext *context = handler->ensureContext(editor, &f.controller, seat());
    LOKA_VERIFY(context);
    f.window.drawForFlush();
    LOKA_VERIFY(f.controller.editControls_.size() == 1);
    const Rect band = unitRow(f.controller, &stack, 1)->rect;
    const Rect editorRect = f.controller.editControls_[0].placement.visible();
    LOKA_VERIFY(editorRect.bottom > band.bottom && editorRect.top < band.bottom);
    Rect dirty = band;
    --dirty.right;
    --dirty.bottom;
    const unsigned captures = toolbox_host::bandCaptures;
    f.window.requestInvalidateRect(dirty);
    for (unsigned i = 0; i < 4 && f.window.hasPendingInvalidate(); ++i)
      f.window.flushInvalidate();
    LOKA_VERIFY(toolbox_host::bandCaptures > captures);
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    const unsigned settled = toolbox_host::invalidations;
    f.window.flushInvalidate();
    LOKA_VERIFY(toolbox_host::invalidations == settled);
    // Retained node owns the context; detach through its regular fact door.
    context->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    f.controller.rootNode_ = 0;
    f.controller.flushTE();
  }
  void bandSecondUnit()
  {
    StaticFixture f;
    StackNode root((StackProps(STACK_AXIS_COLUMN)));
    ZStackNode *first = new ZStackNode(ZStackProps());
    ZStackNode *second = new ZStackNode(ZStackProps());
    first->props.unitGround = second->props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    first->addChild(new Probe("ground", 70));
    first->addChild(new Probe("unit", 30));
    second->addChild(new Probe("ground2", 70));
    second->addChild(new Probe("unit2", 30));
    root.addChild(first);
    root.addChild(second);
    f.controller.rootNode_ = &root;
    f.window.drawForFlush();
    LOKA_VERIFY(toolbox_host::bandCaptures == 1 && f.controller.frostCache_.paints == 1);
    LOKA_VERIFY(toolbox_host::bandHairlines == 1);
    f.controller.rootNode_ = 0;
  }
  void bandSelection()
  {
    StaticFixture f;
    ZStackNode band((ZStackProps())), later((ZStackProps()));
    band.props.unitGround = later.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    const Rect frozenRect = {80, 80, 100, 100}, bandRect = {10, 10, 30, 30}, laterRect = {40, 40, 60, 60};
    ToolboxUnitLedger ledger;
    ToolboxUnitLedger::UnitSeat frozen = {&f.stack, 1, frozenRect, frozenRect};
    ToolboxUnitLedger::UnitSeat first = {&band, 1, bandRect, bandRect};
    ToolboxUnitLedger::UnitSeat last = {&later, 1, laterRect, laterRect};
    ledger.push(frozen);
    ledger.push(first);
    ledger.push(last);
    const ToolboxUnitLedger::FirstBlurUnits selection = ledger.firstBlurUnits();
    f.controller.staticBlur_.reconcile(selection);
    f.controller.bandBlur_.reconcile(selection);
    Rect actual;
    LOKA_VERIFY(f.controller.staticBlur_.queryKeyRect(actual));
    equal(actual, frozenRect);
    LOKA_VERIFY(f.controller.bandBlur_.queryKeyRect(actual));
    equal(actual, bandRect);
    const Rect dirty = {15, 15, 20, 20};
    equal(f.controller.dirtyExtent(dirty), bandRect);
    equal(f.controller.dirtyExtent(frozenRect), frozenRect);
    {
      ToolboxErasedPass::Guard pass(f.controller.erasedPass(), f.window.port.portRect);
      pass.noteErased(f.window.port.portRect);
      const ToolboxBlurPaint a = f.controller.staticBlur_.paint(
          f.window.window(), frozen, f.controller.erasedPass(), true, toolbox_host::staticEligible);
      const ToolboxBlurPaint b = f.controller.bandBlur_.paint(
          f.window.window(), first, f.controller.erasedPass(), true, toolbox_host::staticEligible);
      const ToolboxBlurPaint c = f.controller.bandBlur_.paint(
          f.window.window(), last, f.controller.erasedPass(), true, toolbox_host::staticEligible);
      LOKA_VERIFY(a == BLUR_PICTURE && b == BLUR_PICTURE && c == BLUR_ABSENT);
    }
    const unsigned requests = toolbox_host::invalidations;
    for (unsigned i = 0; i < 5; ++i)
    {
      const ToolboxBlurPaint a = f.controller.staticBlur_.paint(
          f.window.window(), frozen, f.controller.erasedPass(), true, toolbox_host::staticEligible);
      const ToolboxBlurPaint b = f.controller.bandBlur_.paint(
          f.window.window(), first, f.controller.erasedPass(), true, toolbox_host::staticEligible);
      LOKA_VERIFY(a == BLUR_PICTURE && b == BLUR_PICTURE);
    }
    LOKA_VERIFY(toolbox_host::invalidations == requests);
    LOKA_VERIFY(toolbox_host::bandCaptures == 1 && toolbox_host::staticCaptures == 1);
    f.controller.destroy();
    LOKA_VERIFY(!f.controller.staticBlur_.queryKeyRect(actual) && !f.controller.bandBlur_.queryKeyRect(actual));
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.staticBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN>::EMPTY);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(f.controller.bandBlur_)
                == ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE>::EMPTY);
    equal(f.controller.dirtyExtent(dirty), dirty);
  }
  void erasedFrostAdmission()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    ZStackProps props;
    props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    ZStackNode stack(props);
    stack.addChild(new Probe("ground", 70));
    stack.addChild(new Probe("first", 30));
    stack.addChild(new Probe("later", 20));
    controller.rootNode_ = &stack;
    ToolboxInputDoor::render(controller);
    LOKA_VERIFY(controller.frostCache_.paints == 0);
    {
      window.scenePlatformController_ = &controller;
      const unsigned before = toolbox_host::invalidations;
      window.drawForUpdate(); // Empty evidence must still paint frost L.
      LOKA_VERIFY(toolbox_host::invalidations == before);
      LOKA_VERIFY(controller.frostCache_.paints == 1);
    }
    LOKA_VERIFY(!controller.erasedPass().isOpen());
    ToolboxInputDoor::render(controller);
    LOKA_VERIFY(controller.frostCache_.paints == 1);
    const Rect dirty = {20, 10, 25, 20};
    ToolboxRenderDirtyInCompositionOrder(controller, dirty);
    LOKA_VERIFY(controller.frostCache_.paints == 2);
    LOKA_VERIFY(!controller.erasedPass().isOpen());
    toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
    ToolboxRenderDirtyInCompositionOrder(controller, dirty);
    toolbox_host::refuseRegionAttempt = 0;
    LOKA_VERIFY(controller.frostCache_.paints == 2);
    LOKA_VERIFY(!controller.erasedPass().isOpen());
    stack.props.unitGround = ZSTACK_UNIT_GROUND_WINDOW;
    ToolboxRenderDirtyInCompositionOrder(controller, dirty);
    LOKA_VERIFY(controller.frostCache_.paints == 2);
    stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    {
      ToolboxErasedPass::Guard erased(controller.erasedPass(), window.window()->portRect);
      erased.noteErased(window.window()->portRect);
      ToolboxInputDoor::render(controller);
      LOKA_VERIFY(controller.frostCache_.paints == 2);
      LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(controller.bandBlur_)
                  == ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE>::READY);
    }
    controller.rootNode_ = 0;
  }
  void rebuilt()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(controller.gapLayoutRegistry));
    Scene scene((Boundary<ShowingNode>(ShowingProps())));
    scene.mount(&controller);
    typedef loka::dsl::testing::SceneTestAccess Access;
    Access::updateAttached(scene, true);
    ShowingNode *root = static_cast<ShowingNode *>(Access::rootBoundary(scene));
    controller.rootNode_ = root;
    ToolboxInputDoor::render(controller);
    LOKA_VERIFY(controller.unitLedger_.mark() == 1);
    BoundaryLocalApplyInfo info;
    info.paintKind = LOCAL_APPLY_PAINT_COMPOSITED;
    PlatformApplyPlan plan;
    plan.paintKind = PlatformApplyPlan::PAINT_LOCAL;
    plan.setPrimaryRoot(root);
    const unsigned before = toolbox_host::invalidations;
    controller.onBoundaryApply(root, root, info, plan);
    LOKA_VERIFY(toolbox_host::invalidations > before);
    {
      StateTrackerGuard guard(root->tracker());
      root->visible.set(false);
    }
    Access::flushInvalidation(scene);
    ToolboxInputDoor::render(controller);
    LOKA_VERIFY(controller.unitLedger_.mark() == 0);
    controller.rootNode_ = 0;
    Access::unmount(scene);
  }
  class PlacedButton : public ButtonNode
  {
  public:
    PlacedButton()
        : ButtonNode(ButtonProps().text("Inside"))
    {
    }
    virtual short layoutProjected(IPlatformController *platform, LayoutState &state)
    {
      ToolboxScenePlatformController *controller = static_cast<ToolboxScenePlatformController *>(platform);
      if (!controller->projectLayoutState(state))
        return 0;
      return this->getContext()->layout(platform, state);
    }
  };
  void inheritedButton()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 70));
    ButtonNode *button = new PlacedButton();
    button->setContext(new ToolboxButtonContext(button, &controller));
    stack.addChild(button);
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    const Rect outer = {25, 15, 55, 90};
    ClipRect(&outer);
    ProjectionParentScope viewport(window.window(), -7, -9, Frame(15, 25, 75, 30));
    ProjectionViewportScopeGuard guard(controller.projectionParentScopes_, viewport);
    LayoutState state = seat();
    state.height = 0;
    state.lineHeight = 40;
    LayoutNode(&stack, state, &controller, 0);
    LOKA_VERIFY(controller.unitLedger_.mark() == 1);
    RenderNode(&stack, &controller);
    LOKA_VERIFY(controller.buttonControls_.size() == 1);
    const Rect rect = controller.buttonControls_[0].placement.full();
    LOKA_VERIFY(rect.left == 3 && rect.right == 103 && rect.top == 11 && rect.bottom == 55);
    Rect visible;
    LOKA_VERIFY(controller.buttonControls_[0].placement.queryVisible(visible));
    LOKA_VERIFY(visible.left == 15 && visible.right == 90 && visible.top == 25 && visible.bottom == 55);
    const toolbox_host::ControlCall &draw = controller.buttonControls_[0].control->calls.back();
    LOKA_VERIFY(draw.operation == "show" && draw.painted);
    LOKA_VERIFY(draw.ownerClip.left >= outer.left && draw.ownerClip.right <= outer.right);
    State<bool> enabled(false);
    controller.buttonControls_[0].enabled = &enabled;
    ControlRef native = controller.buttonControls_[0].control;
    native->calls.clear();
    const unsigned beforeInvalidation = toolbox_host::invalidations;
    {
      ToolboxWindow other;
      HostPortScope otherPort(other.window());
      controller.refreshButtonEnabled(controller.buttonControls_[0]);
      GrafPtr current;
      GetPort(&current);
      LOKA_VERIFY(current == other.window());
    }
    LOKA_VERIFY(toolbox_host::invalidations == beforeInvalidation + 1);
    LOKA_VERIFY(native->hilite == 255);
    controller.pendingDirtyRects_.clear();
    controller.inBatchUpdate_ = true;
    controller.refreshButtonEnabled(controller.buttonControls_[0]);
    LOKA_VERIFY(toolbox_host::invalidations == beforeInvalidation + 1);
    LOKA_VERIFY(controller.pendingDirtyRects_.size() == 1);
    equal(controller.pendingDirtyRects_[0], visible);
    controller.inBatchUpdate_ = false;
    for (size_t i = 0; i < native->calls.size(); ++i)
      LOKA_VERIFY(!native->calls[i].painted);
    controller.clearControls();
  }
  void refusedControlCleanup()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 70));
    PlacedButton *button = new PlacedButton();
    button->setContext(new ToolboxButtonContext(button, &controller));
    stack.addChild(button);
    stack.addChild(new Probe("later-unit", 40));
    controller.rootNode_ = &stack;
    ToolboxInputDoor::render(controller);
    LOKA_VERIFY(controller.buttonControls_.size() == 1);
    ControlRef control = controller.buttonControls_[0].control;
    LOKA_VERIFY(control->visible);
    control->calls.clear();
    toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
    ToolboxInputDoor::render(controller);
    toolbox_host::refuseRegionAttempt = 0;
    LOKA_VERIFY(!control->visible);
    for (size_t i = 0; i < control->calls.size(); ++i)
      LOKA_VERIFY(!control->calls[i].painted);
    controller.clearControls();
    controller.rootNode_ = 0;
  }
  void viewportRow()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    MutableState<Frame> origin(Frame(0, 9, 0, 0));
    NodeState<Frame> viewportState(&origin, 0);
    ScrollViewNode viewport((ScrollViewProps(viewportState)));
    ZStackNode *stack = new ZStackNode(ZStackProps());
    stack->addChild(new Probe("ground", 200));
    Probe *upper = new Probe("upper", 40);
    stack->addChild(upper);
    viewport.addChild(stack);
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    LayoutState state = seat();
    LayoutNode(&viewport, state, &controller, 0);
    LOKA_VERIFY(controller.unitLedger_.mark() == 1);
    const Rect row = unitRow(controller, stack, 1)->rect;
    const Rect clip = controller.viewportScroll().contentRect;
    LOKA_VERIFY(row.top == clip.top && row.bottom == 51);
    LOKA_VERIFY(row.left >= clip.left && row.right <= clip.right);
    LOKA_VERIFY(row.bottom != 60); // An unprojected seat would end here.
    // The row also keeps the projected unit before the cut: scrolled 9 up.
    const Rect unit = unitRow(controller, stack, 1)->unit;
    LOKA_VERIFY(unit.bottom == row.bottom && unit.top == row.top - 9);
    Probe *refused = new Probe("refused-after-unit", 40);
    refused->refuse = true;
    stack->addChild(refused);
    controller.unitLedger_.clear();
    state = seat();
    LayoutNode(&viewport, state, &controller, 0);
    LOKA_VERIFY(controller.unitLedger_.mark() == 0);
    controller.clearControls();
  }
  /** Real dispatch/layout/render with an app-origin state and optional foreground unit. */
  /** The host base omits projected preparation; mirror the production door so
      Text really owns a context and consumes its pre-layout inputs. */
  class PresentController : public ToolboxScenePlatformController
  {
  public:
    explicit PresentController(ToolboxWindow *window)
        : ToolboxScenePlatformController(window)
    {
    }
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
  };
  struct PresentFixture
  {
    ToolboxWindow window;
    HostPortScope port;
    PresentController controller;
    MutableState<Frame> origin;
    NodeState<Frame> viewportState;
    ZStackNode stack;
    ScrollViewNode &viewport;
    PresentFixture(bool foreground = false,
                   int initialOrigin = 0,
                   Node *content = 0,
                   bool enclosed = false,
                   int fixedHeight = 0,
                   Node *outside = 0)
        : port(window.window()),
          controller(&window),
          origin(Frame(0, initialOrigin, 0, 0)),
          viewportState(&origin, 0),
          stack(ZStackProps()),
          viewport(*new ScrollViewNode(ScrollViewProps(viewportState)))
    {
      LOKA_VERIFY(RegisterToolboxBuiltInSupport(this->controller));
      LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(this->controller.gapLayoutRegistry));
      if (!content)
      {
        BoxNode *box = new BoxNode(Box().size(180, 600).props);
        box->addChild(new TextNode(TextProps("content")));
        content = box;
      }
      this->viewport.addChild(content);
      Node *root = &this->viewport;
      if (enclosed || fixedHeight)
      {
        BoxNode *wrapper =
            new BoxNode((enclosed ? Box().size(300, fixedHeight).clipChildren() : Box().size(300, fixedHeight)).props);
        wrapper->addChild(root);
        root = wrapper;
      }
      if (outside)
      {
        BoxNode *viewSeat = new BoxNode(Box().height(100).props);
        viewSeat->addChild(root);
        StackNode *column = new StackNode(Column().gap(0).props);
        column->addChild(viewSeat);
        column->addChild(outside);
        root = column;
      }
      this->stack.addChild(root);
      if (foreground)
        this->stack.addChild(new Probe("observation-foreground", 80));
      this->controller.rootNode_ = foreground ? static_cast<Node *>(&this->stack) : root;
      this->window.scenePlatformController_ = &this->controller;
      this->window.requestInvalidate();
      this->window.flushInvalidate();
      LOKA_VERIFY(this->last().viewports() == 0);
    }
    ~PresentFixture()
    {
      this->controller.rootNode_ = 0;
      this->window.scenePlatformController_ = 0;
      this->controller.clearControls();
    }
    const ToolboxPresentObservation &last() const
    {
      return this->controller.debugStatsForTesting().lastPresentObservation;
    }
    const ToolboxPresentObservation &lastMoved() const
    {
      return this->controller.debugStatsForTesting().lastMovedPresentObservation;
    }
    void scroll(int dy)
    {
      this->origin.set(Frame(0, dy, 0, 0));
      this->window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
      this->window.flushInvalidate();
    }
  };
  class UnknownPresentLeaf : public Probe
  {
  public:
    UnknownPresentLeaf()
        : Probe("unknown", 600)
    {
    }
    explicit UnknownPresentLeaf(const RectSurfaceProps &)
        : Probe("unknown", 600)
    {
    }
    virtual NodeKind kind() const
    {
      return NODE_KIND_UNKNOWN;
    }
  };
  class TransparentPresentNode : public NestableNode
  {
  };
  void presentUnsupportedKind()
  {
    for (int kind = 0; kind < 2; ++kind)
    {
      MutableState<int> barValue(0);
      NodeState<int> barState(&barValue, 0);
      BoxNode *box = new BoxNode(Box().size(180, 600).props);
      box->addChild(kind == 0 ? static_cast<Node *>(new CellNode(CellProps().text("cell")))
                              : static_cast<Node *>(new ScrollBarNode(ScrollBarProps(barState).range(0, 100))));
      PresentFixture refused(false, 0, box);
      refused.scroll(16);
      std::fprintf(stderr,
                   "[pin] refused kind=%d refusal=%s content=%u unsupported=%u eligibility=%s\n",
                   kind,
                   ToolboxPresentRefusalName(refused.last().refusal()),
                   refused.last().contentInputs(),
                   refused.last().unsupportedKinds(),
                   ToolboxPaintEligibilityName(refused.last().eligibility()));
      LOKA_VERIFY(refused.last().unsupportedKinds() == 1);
      // The standalone-bar host seam refuses native acquisition. Pin its
      // earlier paint refusal as well as the raw classifier fact above.
      LOKA_VERIFY(refused.last().refusal()
                  == (kind == 0 ? TOOLBOX_PRESENT_UNSUPPORTED_KIND : TOOLBOX_PRESENT_PAINT_REFUSED));
    }
    PresentFixture leaf(false, 0, new UnknownPresentLeaf());
    leaf.scroll(17);
    LOKA_VERIFY(leaf.last().unsupportedKinds() >= 1);
    LOKA_VERIFY(leaf.last().refusal() == TOOLBOX_PRESENT_UNSUPPORTED_KIND);
    // An unaudited foreground painter can cover a button without a UNIT seat.
    // Admission, not the per-button shortcut, must refuse this whole copy.
    BoxNode *overlap = new BoxNode(Box().size(180, 600).props);
    class OverlapButton : public PlacedButton
    {
    public:
      virtual short layoutProjected(IPlatformController *platform, LayoutState &state)
      {
        if (!this->getContext())
          this->setContext(new ToolboxButtonContext(this, static_cast<ToolboxScenePlatformController *>(platform)));
        return PlacedButton::layoutProjected(platform, state);
      }
    };
    overlap->addChild(new OverlapButton());
    UnknownPresentLeaf *foreground = new UnknownPresentLeaf;
    overlap->addChild(foreground);
    PresentFixture covered(false, 0, overlap);
    covered.scroll(16);
    Rect intersection;
    LOKA_VERIFY(!covered.controller.buttonControls_.empty());
    LOKA_VERIFY(SectRect(&foreground->clip, &covered.controller.buttonControls_[0].placement.full(), &intersection));
    LOKA_VERIFY(covered.controller.unitLedger_.mark() == 0);
    LOKA_VERIFY(covered.last().refusal() == TOOLBOX_PRESENT_UNSUPPORTED_KIND);
    LOKA_VERIFY(covered.controller.debugStatsForTesting().lastMovedPresentObservation.executed()
                == TOOLBOX_PRESENT_ERASED);
    TransparentPresentNode *component = new TransparentPresentNode();
    BoxNode *box = new BoxNode(Box().size(180, 600).props);
    box->addChild(new TextNode(TextProps("transparent content")));
    component->addChild(box);
    PresentFixture transparent(false, 0, component);
    transparent.scroll(17);
    LOKA_VERIFY(transparent.last().unsupportedKinds() == 0);
    LOKA_VERIFY(transparent.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
  }
  void presentRefusedVisit()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    PresentController controller(&window);
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    ProjectionParentScope viewport(window.window(), 0, -1000, Frame(0, 0, 300, 200));
    ProjectionViewportScopeGuard viewportScope(controller.projectionParentScopes_, viewport);
    ToolboxViewportContentObservation content(ToolboxExpectedMotion(0, Frame()), false);
    {
      ToolboxViewportContentObservation::Scope scope(controller.activeViewportContent_, content);
      UnknownPresentLeaf leaf;
      // Native Y fits, but restoring the content Y crosses SHRT_MAX.
      leaf.requeueLayoutInputs(NODE_DIRTY_PROPS);
      LayoutState state = seat();
      state.y = SHRT_MAX - 100;
      LayoutNode(&leaf, state, &controller, 0);
      LOKA_VERIFY(content.complete().contentInputs == 0 && content.complete().unsupportedKinds == 0);
      LOKA_VERIFY(Node::LayoutInputsCheckpoint(leaf).inputs() == NODE_DIRTY_PROPS);
    }
    LOKA_VERIFY(controller.activeViewportContent_ == 0);
  }
  void presentClipBoxRefused()
  {
    BoxNode *box = new BoxNode(Box().size(180, 600).clipChildren().props);
    box->addChild(new TextNode(TextProps("clipped")));
    PresentFixture f(false, 0, box);
    f.scroll(17);
    LOKA_VERIFY(f.last().unsupportedKinds() == 0);
    LOKA_VERIFY(f.last().notTranslated() == 0);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
  }
  void presentCardBandPhase()
  {
    CardNode *card = new CardNode(CardProps());
    card->addChild(new CardBandNode(CardBandProps(CARD_BAND_TOP)));
    card->addChild(new BoxNode(Box().size(180, 600).props));
    PresentFixture f(false, 0, card);
    f.scroll(17);
    LOKA_VERIFY(f.last().phaseBound() >= 1);
    LOKA_VERIFY(f.last().unsupportedKinds() == 0);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_DITHER_PHASE);
    f.scroll(33);
    LOKA_VERIFY(f.last().dy() == 16);
    LOKA_VERIFY(f.last().phaseBound() >= 1);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
  }
  template <int Mode> class PresentLiveNode;
  template <int Mode>
  class PresentLiveNode : public StdCompositionBoundaryNodeBase<BoundaryPropsFor<PresentLiveNode<Mode> > >
  {
  public:
    typedef BoundaryPropsFor<PresentLiveNode<Mode> > PresentLiveProps;
    typedef typename PresentLiveProps::TypeTag TypeTag;
    NodeState<Frame> viewport;
    NodeState<String> text;
    NodeState<TextStyle> style;
    NodeState<int> width;
    NodeState<bool> shown;
    NodeState<Frame> stationaryViewport;
    Request<ScrollTarget> request;
    explicit PresentLiveNode(const PresentLiveProps &props)
        : StdCompositionBoundaryNodeBase<PresentLiveProps>(props)
    {
      this->state(this->viewport, Frame());
      this->state(this->text, String("before"));
      this->state(this->style, TextStyle());
      this->state(this->width, 180);
      if (Mode == 3 || Mode == 4 || Mode == 5)
        this->state(this->shown, true);
      this->state(this->stationaryViewport, Frame());
      this->state(this->request, ScrollTarget::None());
    }
    virtual bool flushViewDirtyImmediately(NodeDirtyFlags) const
    {
      return false;
    }
    virtual void composeNode(NodeComposition &c)
    {
      if (Mode == 4)
        c.declare(Column().gap(0) << (Box().height(100)
                                      << (ScrollView(this->viewport) << (Box().height(600) << Text("moving"))))
                                  << (Show(*this->shown.state())
                                      << (Box().height(100) << (ScrollView(this->stationaryViewport)
                                                                << (Box().height(600) << Text("sibling"))))));
      else if (Mode == 5)
        c.declare(Column().gap(0) << (Box().height(100)
                                      << (ScrollView(this->viewport) << (Box().height(600) << Text("moving"))))
                                  << (ZStack() << Box().height(40)
                                               << (Show(*this->shown.state()) << (Box().height(20) << Text("unit")))));
      else if (Mode == 3)
        c.declare(ScrollView(this->viewport)
                  << (Box().size(180, 600) << (Show(*this->shown.state()) << Text("shown"))));
      else if (Mode == 1)
        c.declare(
            Column().gap(0) << (Box().size(180, 100)
                                << (ScrollView(this->stationaryViewport)
                                    << (Box().size(180, 600)
                                        << Text(this->text.state())
                                        << NodeDefinition<RectSurfaceProps, UnknownPresentLeaf>(RectSurfaceProps()))))
                            << (Box().size(180, 100)
                                << (ScrollView(this->viewport) << (Box().size(180, 600) << Text("clean")))));
      else
        c.declare(
            ScrollView(this->viewport).scrollTo(this->request)
            << (Box().width(this->width.state()).height(600) << (Text(this->text.state()) + this->style.state())));
    }
    virtual void declareBindings(BindingToken &token)
    {
      if (Mode == 2)
        token.watch(*this->viewport.state(), this, &PresentLiveNode::published);
    }
    void published()
    {
      if (this->viewport.get().y)
      {
        StateTrackerGuard transaction(this->tracker());
        this->style.set(TextStyle().color(TEXT_COLOR_RED));
      }
    }
  };
  /** Mirror production context-admission notification; the host base omits it. */
  class MaterializingController : public PresentController
  {
  public:
    explicit MaterializingController(ToolboxWindow *window)
        : PresentController(window)
    {
    }
    virtual bool prepareProjectedLayout(Node *node, LayoutState &state)
    {
      NodeContext *previous = node ? node->getContext() : 0;
      if (!PresentController::prepareProjectedLayout(node, state))
        return false;
      if (node->getContext() != previous)
        this->requestStructurePresent();
      return true;
    }
  };
  template <int Mode, class Controller = PresentController> struct PresentLiveFixture
  {
    ToolboxWindow window;
    HostPortScope port;
    Controller controller;
    Scene scene;
    PresentLiveNode<Mode> *root;
    PresentLiveFixture()
        : port(window.window()),
          controller(&window),
          scene((Boundary<PresentLiveNode<Mode> >()))
    {
      LOKA_VERIFY(RegisterToolboxBuiltInSupport(this->controller));
      LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(this->controller.gapLayoutRegistry));
      LOKA_VERIFY(this->scene.mount(&this->controller));
      loka::dsl::testing::SceneTestAccess::updateAttached(this->scene, true);
      this->root = static_cast<PresentLiveNode<Mode> *>(loka::dsl::testing::SceneTestAccess::rootBoundary(this->scene));
      this->controller.rootNode_ = this->root;
      this->window.scenePlatformController_ = &this->controller;
      this->draw();
    }
    ~PresentLiveFixture()
    {
      this->controller.rootNode_ = 0;
      this->window.scenePlatformController_ = 0;
      loka::dsl::testing::SceneTestAccess::unmount(this->scene);
    }
    void draw()
    {
      loka::dsl::testing::SceneTestAccess::flushInvalidation(this->scene);
      this->window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
      this->window.flushInvalidate();
    }
    const ToolboxPresentObservation &last() const
    {
      return this->controller.debugStatsForTesting().lastMovedPresentObservation;
    }
  };
  class CopyPaintProbe : public TextNode
  {
  public:
    enum Action
    {
      PAINT,
      REFUSE,
      FAIL_GROW
    };
    Action action;
    unsigned paints;
    ToolboxErasedEvidence::Kind erasedKind;
    bool copyProof;
    CopyPaintProbe()
        : TextNode(TextProps("copy probe")),
          action(PAINT),
          paints(0),
          erasedKind(ToolboxErasedEvidence::NONE),
          copyProof(false)
    {
    }
    virtual void render(IPlatformController *controller)
    {
      ++this->paints;
      this->copyProof = static_cast<ToolboxScenePlatformController *>(controller)->borrowedPaintPass_->copiedPlan != 0;
      this->erasedKind =
          ToolboxErasedPassInspection::kind(static_cast<ToolboxScenePlatformController *>(controller)->erasedPass());
      TextNode::render(controller);
      if (this->action == REFUSE)
        LOKA_PAINT_REFUSE(*static_cast<ToolboxScenePlatformController *>(controller),
                          TOOLBOX_PAINT_REFUSAL_PARTIAL_DRAW);
      if (this->action == FAIL_GROW)
        toolbox_host::refuseRegionAttempt = toolbox_host::regions + 2;
      this->action = PAINT;
    }
  };
  void copyOversizedCorner()
  {
    PresentFixture f(false, 0, 0, false, 400);
    SetRect(&f.window.port.portRect, 0, 0, 200, 260);
    f.window.port.native.visibleRegion.rgnBBox = f.window.port.portRect;
    f.window.requestInvalidate();
    f.window.flushInvalidate();
    const Rect viewport = f.controller.viewportScroll().rect;
    LOKA_VERIFY(viewport.right - viewport.left == 300 && viewport.bottom - viewport.top == 400);
    toolbox_host::repairUnions.clear();
    toolbox_host::scrollRects.clear();
    f.scroll(16);
    LOKA_VERIFY(f.last().verdict() == TOOLBOX_PRESENT_COPY);
    LOKA_VERIFY(f.controller.debugStatsForTesting().lastMovedPresentObservation.executed() == TOOLBOX_PRESENT_COPIED);
    LOKA_VERIFY(toolbox_host::scrollRects.size() == 1);
    const Rect corner = ToolboxWindowSizeBoxRect(f.window.port.portRect);
    Rect moved = corner;
    OffsetRect(&moved, 0, -16);
    bool originalSeen = false, movedSeen = false;
    for (std::size_t i = 0; i < toolbox_host::repairUnions.size(); ++i)
    {
      originalSeen = originalSeen || EqualRect(&toolbox_host::repairUnions[i], &corner);
      movedSeen = movedSeen || EqualRect(&toolbox_host::repairUnions[i], &moved);
    }
    LOKA_VERIFY(originalSeen && movedSeen);
    LOKA_VERIFY(ToolboxErasedEvidence::contains(toolbox_host::scrollRects[0], corner));
  }
  void viewportBarRepair()
  {
    PresentFixture f;
    const Rect content = f.controller.viewportScroll().contentRect;
    const ToolboxViewportBarRepair bars = f.controller.scrollBarLedger_.queryBarRepair(content);
    Rect vertical;
    LOKA_VERIFY(!bars.refused() && !bars.horizontalUsed() && bars.queryVertical(vertical));
    LOKA_VERIFY(EqualRect(&vertical, &f.controller.scrollControl(0).placement.full()));
    f.controller.scrollControl(0).usedThisFrame = false;
    LOKA_VERIFY(f.controller.scrollBarLedger_.queryBarRepair(content).refused());
    LOKA_VERIFY(!f.controller.scrollBarLedger_.queryBarRepair(content).queryVertical(vertical));
    f.controller.scrollControl(0).usedThisFrame = true;
    ControlRef installed = f.controller.scrollControl(0).control;
    f.controller.scrollControl(0).control = 0;
    LOKA_VERIFY(f.controller.scrollBarLedger_.queryBarRepair(content).refused());
    LOKA_VERIFY(!bars.refused() && bars.queryVertical(vertical)); // Completed value remains independent.
    f.controller.scrollControl(0).control = installed;
    f.controller.viewportScroll().usedThisFrame = false;
    LOKA_VERIFY(f.controller.scrollBarLedger_.queryBarRepair(content).refused());
    BoxNode *wide = new BoxNode(Box().size(500, 600).props);
    wide->addChild(new TextNode(TextProps("wide")));
    PresentFixture horizontal(false, 0, wide);
    const ToolboxViewportBarRepair both =
        horizontal.controller.scrollBarLedger_.queryBarRepair(horizontal.controller.viewportScroll().contentRect);
    LOKA_VERIFY(both.horizontalUsed() && both.refused() && both.queryVertical(vertical));
    PresentLiveFixture<1> duplicate;
    const Rect original = duplicate.controller.viewportScroll(1).contentRect;
    const Rect same = duplicate.controller.viewportScroll(0).contentRect;
    duplicate.controller.viewportScroll(1).contentRect = same;
    LOKA_VERIFY(duplicate.controller.scrollBarLedger_.queryBarRepair(same).refused());
    duplicate.controller.viewportScroll(1).contentRect = original;
  }
  void requireRepairPair(const Rect &rect, int dv, const Rect &port)
  {
    Rect clipped, moved = rect;
    OffsetRect(&moved, 0, static_cast<short>(dv));
    LOKA_VERIFY(SectRect(&rect, &port, &clipped));
    LOKA_VERIFY(SectRect(&moved, &port, &moved));
    bool originalSeen = false, movedSeen = false;
    for (std::size_t i = 0; i < toolbox_host::repairUnions.size(); ++i)
    {
      originalSeen = originalSeen || EqualRect(&toolbox_host::repairUnions[i], &clipped);
      movedSeen = movedSeen || EqualRect(&toolbox_host::repairUnions[i], &moved);
    }
    LOKA_VERIFY(originalSeen && movedSeen);
  }
  void copySealedRects(unsigned count)
  {
    PresentFixture f;
    toolbox_host::scrollRects.clear();
    toolbox_host::repairUnions.clear();
    const Rect rect = {40, -3, 44, 9}; // Both footprints clip at the port's left edge.
    for (unsigned i = 0; i < count; ++i)
    {
      Rect next = rect;
      OffsetRect(&next, 0, static_cast<short>(i * 10));
      f.window.requestInvalidateRect(next);
    }
    f.scroll(16);
    LOKA_VERIFY(f.last().rectRequests());
    if (count > 4)
    {
      LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_RECT_REQUESTS);
      LOKA_VERIFY(toolbox_host::scrollRects.empty());
      return;
    }
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
    LOKA_VERIFY(f.controller.debugStatsForTesting().lastPresentObservation.executed() == TOOLBOX_PRESENT_COPIED);
    LOKA_VERIFY(toolbox_host::scrollRects.size() == 1);
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_CLEAN);
    for (unsigned i = 0; i < count; ++i)
    {
      Rect next = rect;
      OffsetRect(&next, 0, static_cast<short>(i * 10));
      requireRepairPair(next, -16, f.window.port.portRect);
    }
    // Completed observation keeps a copy after the sealed stack batch has gone.
    LOKA_VERIFY(f.last().sealedRects().count() == count);
  }
  void bandPolicyFacts()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ZStackNode stack((ZStackProps())), other((ZStackProps()));
    const Rect rect = {0, 0, 40, 100};
    const ToolboxUnitLedger::UnitSeat row = {&stack, 1, rect, rect};
    ToolboxUnitLedger::UnitSeat foreign = {&other, 1, rect, rect};
    ToolboxUnitLedger::FirstBlurUnits selection = {0, 0};
    ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE> live;
    ToolboxBandGround ground = BAND_WINDOW_GROUND_OVER_PICTURE;
    LOKA_VERIFY(!ToolboxBandPaintPolicy::resolve(window.window(), selection, live).querySelectedGround(ground));
    LOKA_VERIFY(ground == BAND_WINDOW_GROUND_OVER_PICTURE);
    selection.band = &row;
    toolbox_host::staticEligible = true;
    LOKA_VERIFY(ToolboxBandPaintPolicy::resolve(window.window(), selection, live).querySelectedGround(ground));
    LOKA_VERIFY(ground == BAND_BLUR);
    toolbox_host::staticEligible = false;
    LOKA_VERIFY(ToolboxBandPaintPolicy::resolve(window.window(), selection, live).querySelectedGround(ground));
    LOKA_VERIFY(ground == BAND_WINDOW_GROUND);
    live.reconcile(selection);
    ToolboxErasedPass pass;
    ToolboxErasedPass::Guard guard(pass, rect);
    guard.noteErased(rect);
    LOKA_VERIFY(live.paint(window.window(), row, pass, true, false) == BLUR_GROUND);
    LOKA_VERIFY(live.paint(window.window(), foreign, pass, true, false) == BLUR_ABSENT);
    toolbox_host::staticEligible = true;
    LOKA_VERIFY(live.paint(window.window(), row, pass, true, true) == BLUR_PICTURE);
    toolbox_host::staticEligible = false;
    LOKA_VERIFY(ToolboxBandPaintPolicy::resolve(window.window(), selection, live).querySelectedGround(ground));
    LOKA_VERIFY(ground == BAND_WINDOW_GROUND_OVER_PICTURE);
    LOKA_VERIFY(live.paint(window.window(), row, pass, true, false) == BLUR_GROUND);
    selection.band = &foreign;
    LOKA_VERIFY(ToolboxBandPaintPolicy::resolve(window.window(), selection, live).querySelectedGround(ground));
    LOKA_VERIFY(ground == BAND_WINDOW_GROUND);
    foreign = row;
    ++foreign.rect.bottom;
    LOKA_VERIFY(!live.holdsPicture(foreign));
    foreign = row;
    foreign.index = 2;
    LOKA_VERIFY(!live.holdsPicture(foreign));
    toolbox_host::staticEligible = true;
    const unsigned captures = toolbox_host::bandCaptures;
    LOKA_VERIFY(live.paint(window.window(), row, pass, false, true) == BLUR_PICTURE);
    LOKA_VERIFY(toolbox_host::bandCaptures == captures);
    ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN> frozen;
    selection.staticBlur = &row;
    frozen.reconcile(selection);
    LOKA_VERIFY(frozen.paint(window.window(), row, pass, true, true) == BLUR_PICTURE);
    LOKA_VERIFY(frozen.paint(window.window(), row, pass, true, false) == BLUR_GROUND);
    LOKA_VERIFY(frozen.holdsPicture(row));
    LOKA_VERIFY(frozen.paint(window.window(), row, pass, false, true) == BLUR_PICTURE);
  }
  class PolicyPaintProbe : public TextNode
  {
  public:
    bool flip;
    unsigned reads;
    PolicyPaintProbe()
        : TextNode(TextProps("policy probe")),
          flip(false),
          reads(0)
    {
    }
    virtual void render(IPlatformController *controller)
    {
      ToolboxScenePlatformController &owner = *static_cast<ToolboxScenePlatformController *>(controller);
      LOKA_VERIFY(loka::testing::ToolboxBandPolicyAccess::borrowed(owner) != 0);
      ++this->reads;
      TextNode::render(controller);
      if (this->flip)
        toolbox_host::staticEligible = false;
    }
  };
  class PassFactsProbe : public TextNode
  {
  public:
    const ToolboxPresentPlan *expected;
    unsigned paints;
    PassFactsProbe()
        : TextNode(TextProps("facts")),
          expected(0),
          paints(0)
    {
    }
    virtual void render(IPlatformController *controller)
    {
      ToolboxScenePlatformController &owner = *static_cast<ToolboxScenePlatformController *>(controller);
      LOKA_VERIFY(owner.borrowedPaintPass_);
      LOKA_VERIFY(owner.borrowedPaintPass_->copiedPlan == this->expected);
      if (this->expected)
      {
#ifdef LOKA_LIFECYCLE_AUDIT
        const pid_t child = fork();
        LOKA_VERIFY(child >= 0);
        if (!child)
        {
          ToolboxInputDoor::render(owner);
          _exit(0);
        }
        int status = 0;
        LOKA_VERIFY(waitpid(child, &status, 0) == child);
        LOKA_VERIFY(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
#else
        const ToolboxPaintPassFacts *outer = owner.borrowedPaintPass_;
        LOKA_VERIFY(ToolboxInputDoor::render(owner) == TOOLBOX_PRESENT_ERASED);
        LOKA_VERIFY(owner.borrowedPaintPass_ == outer && outer->copiedPlan == this->expected);
#endif
      }
      ++this->paints;
      TextNode::render(controller);
    }
  };
  class FactsPresenter : public ToolboxFullDrawPresenter
  {
  public:
    ToolboxScenePlatformController &owner;
    PassFactsProbe &probe;
    const ToolboxPresentExecuted result;
    FactsPresenter(ToolboxScenePlatformController &c, PassFactsProbe &p, ToolboxPresentExecuted r)
        : owner(c),
          probe(p),
          result(r)
    {
    }
    virtual ToolboxPresentExecuted eraseBeforePaint(const ToolboxPresentPlan &plan)
    {
      LOKA_VERIFY(!this->owner.borrowedPaintPass_);
      this->probe.expected = this->result == TOOLBOX_PRESENT_COPIED ? &plan : 0;
      return this->result;
    }
  };
  void passFacts()
  {
    PassFactsProbe *probe = new PassFactsProbe;
    BoxNode *content = new BoxNode(Box().size(180, 600).props);
    content->addChild(probe);
    PresentFixture f(false, 0, content);
    const ToolboxPresentExecuted results[] = {
        TOOLBOX_PRESENT_COPIED, TOOLBOX_PRESENT_ERASED, TOOLBOX_PRESENT_COPY_FAILED};
    for (unsigned i = 0; i < 3; ++i)
    {
      FactsPresenter presenter(f.controller, *probe, results[i]);
      const unsigned paints = probe->paints;
      LOKA_VERIFY(ToolboxInputDoor::render(f.controller, &presenter) == results[i]);
      LOKA_VERIFY(!f.controller.borrowedPaintPass_);
      LOKA_VERIFY(probe->paints == paints + (i == 2 ? 0u : 1u));
    }
    probe->expected = 0;
    ToolboxInputDoor::render(f.controller); // Dirty replay has policy but no copy proof.
    LOKA_VERIFY(!f.controller.borrowedPaintPass_);
  }
  void bandPolicyBorrow()
  {
    passFacts();
    PolicyPaintProbe *probe = new PolicyPaintProbe;
    BoxNode *content = new BoxNode(Box().size(180, 600).props);
    content->addChild(probe);
    PresentFixture f(true, 0, content);
    LOKA_VERIFY(loka::testing::ToolboxBandPolicyAccess::borrowed(f.controller) == 0);
    f.stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    probe->flip = true;
    toolbox_host::staticEligible = true;
    const unsigned captures = toolbox_host::bandCaptures;
    f.window.requestInvalidate();
    f.window.flushInvalidate();
    LOKA_VERIFY(probe->reads > 1);
    LOKA_VERIFY(toolbox_host::bandCaptures == captures + 1);
    LOKA_VERIFY(loka::testing::ToolboxBandPolicyAccess::borrowed(f.controller) == 0);
    LOKA_VERIFY(!toolbox_host::staticEligible);
    toolbox_host::staticEligible = true;
  }
  void foregroundTreatments()
  {
    for (unsigned kind = 0; kind < 3; ++kind)
    {
      for (unsigned eligible = 0; eligible < 2; ++eligible)
      {
        toolbox_host::staticEligible = eligible != 0;
        PresentFixture f(true);
        f.stack.props.unitGround = kind == 0   ? ZSTACK_UNIT_GROUND_WINDOW
                                   : kind == 1 ? ZSTACK_UNIT_GROUND_EXP_BLUR
                                               : ZSTACK_UNIT_GROUND_EXP_STATIC_BLUR;
        f.scroll(16);
        LOKA_VERIFY(f.last().foreground().count() == 1);
        const bool preserve = kind == 0 || (kind == 1 && !eligible);
        LOKA_VERIFY(f.last().foreground().preservedCount() == (preserve ? 1U : 0U));
        LOKA_VERIFY(f.last().foreground().repairUnitCount() == (preserve ? 0U : 1U));
        if (kind == 1 && eligible)
        {
          toolbox_host::staticEligible = false;
          f.scroll(32);
          LOKA_VERIFY(f.last().foreground().repairUnitCount() == 1);
        }
      }
    }
    toolbox_host::staticEligible = false;
    PresentFixture f(true);
    f.stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    f.stack.addChild(new Probe("index-two", 40));
    f.scroll(16);
    LOKA_VERIFY(f.last().foreground().preservedCount() == 2);
    toolbox_host::staticEligible = true;
  }
  void unselectedBandTreatment()
  {
    toolbox_host::staticEligible = false;
    ZStackNode *inner = new ZStackNode(ZStackProps());
    inner->props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    inner->addChild(new BoxNode(Box().size(180, 600).props));
    inner->addChild(new Probe("selected-inner-band", 80));
    PresentFixture f(true, 0, inner);
    f.stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    const unsigned frosts = f.controller.frostCache_.paints;
    f.scroll(16);
    LOKA_VERIFY(f.last().foreground().count() == 2);
    LOKA_VERIFY(f.last().foreground().preservedCount() == 1);
    LOKA_VERIFY(f.last().foreground().repairUnitCount() == 1);
    LOKA_VERIFY(f.controller.frostCache_.paints > frosts);
    // The fake frost renderer refuses paint, so the erased pass records PARTIAL_DRAW first.
    LOKA_VERIFY(f.last().firstRefusal().refused());
    // With the erase interval closed, the same unselected row reports its capture
    // obligation directly, even on an ineligible screen.
    f.controller.observation_.reset();
    const ToolboxBandPaintPolicy policy = ToolboxBandPaintPolicy::resolve(
        f.window.window(), f.controller.unitLedger_.firstBlurUnits(), f.controller.bandBlur_);
    {
      const ToolboxPaintPassFacts facts(policy, 0);
      ToolboxScenePlatformController::PaintPassScope scope(f.controller, facts);
      f.controller.renderZStack(&f.stack);
    }
    LOKA_VERIFY(f.controller.observation_.outsideRefusal().reason == TOOLBOX_PAINT_REFUSAL_CAPTURE_REFUSED);
    toolbox_host::staticEligible = true;
  }
  bool regionHas(const toolbox_host::RegionGeometry &region, const Rect &rect)
  {
    return toolbox_host::regionIntersects(region, rect);
  }
  ToolboxPresentPlan preservedPlan(const Rect &domain, int dv, bool pair = false)
  {
    ToolboxPresentObservation observation;
    ToolboxSceneDebugStats stats;
    ToolboxScrollBarLedger ledger(1);
    {
      ToolboxPresentObservation::Interval warm(observation, true, stats, ledger);
      observation.complete(0);
      observation.markPaintFinished();
    }
    observation.noteReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    observation.noteViewportMove(domain, domain, 0, -dv, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    ToolboxPresentInputs inputs;
    const ToolboxForegroundUnits::Entry entries[] = {
        {{70, 40, 100, 100}, TOOLBOX_SCROLL_PRESERVE_DURING_SCROLL},
        {{130, 120, 140, 160}, pair ? TOOLBOX_SCROLL_REPAIR_PAIR : TOOLBOX_SCROLL_PRESERVE_DURING_SCROLL}};
    inputs.foreground = ToolboxForegroundUnits(entries, 2, Rect(), false);
    inputs.suppressionCapable = true;
    observation.complete(2, inputs);
    LOKA_VERIFY(observation.verdict() == TOOLBOX_PRESENT_COPY);
    return ToolboxPresentPlan(observation);
  }
  ToolboxPresentExecuted runPreservedPresenter(const ToolboxPresentPlan &plan, unsigned fail = 0, unsigned corrupt = 0)
  {
    ToolboxWindow window;
    HostPortScope selected(window.window());
    const Rect port = window.port.portRect;
    ClipRect(&port);
    ToolboxErasedPass pass;
    ToolboxErasedPass::Guard guard(pass, port);
    ToolboxPortErasePresenter presenter(port, ToolboxPortErasePresenter::COPY_ALLOWED);
    presenter.setErasedGuard(guard);
    toolbox_host::scrollRects.clear();
    toolbox_host::scrollClips.clear();
    toolbox_host::exposedRegions.clear();
    toolbox_host::erasedClips.clear();
    toolbox_host::repairUnions.clear();
    toolbox_host::failRegionOperation(fail);
    toolbox_host::corruptGetClipOperation(corrupt);
    const ToolboxPresentExecuted result = presenter.eraseBeforePaint(plan);
    toolbox_host::corruptGetClipOperation(0);
    return result;
  }
  void preservedPresenter()
  {
    const Rect domain = {0, 0, 240, 320};
    for (int sign = -1; sign <= 1; sign += 2)
    {
      const ToolboxPresentPlan plan = preservedPlan(domain, sign * 16, true);
      LOKA_VERIFY(runPreservedPresenter(plan) == TOOLBOX_PRESENT_COPIED);
      LOKA_VERIFY(toolbox_host::scrollRects.size() == 1);
      const Rect p = {80, 50, 81, 51};
      const Rect pair = {130, 120, 131, 121};
      const Rect translated = {static_cast<short>(130 + sign * 16), 120, static_cast<short>(131 + sign * 16), 121};
      const Rect strip = {static_cast<short>(sign < 0 ? 60 : 105), 50, static_cast<short>(sign < 0 ? 61 : 106), 51};
      LOKA_VERIFY(!regionHas(toolbox_host::scrollClips[0], p));
      LOKA_VERIFY(!regionHas(toolbox_host::erasedClips[0], p));
      LOKA_VERIFY(regionHas(toolbox_host::exposedRegions[0], strip));
      LOKA_VERIFY(regionHas(toolbox_host::erasedClips[0], strip));
      LOKA_VERIFY(regionHas(toolbox_host::erasedClips[0], pair));
      LOKA_VERIFY(regionHas(toolbox_host::erasedClips[0], translated));
      const std::vector<std::string> operations = toolbox_host::regionOperations;
      unsigned firstClip = 0, scroll = 0, lastClip = 0, exclusion = 0;
      for (unsigned i = 0; i < operations.size(); ++i)
      {
        if (operations[i] == "SetClip")
        {
          if (!firstClip)
            firstClip = i + 1;
          lastClip = i + 1;
        }
        if (operations[i] == "ScrollRect")
          scroll = i + 1;
        if (!firstClip && operations[i] == "DiffRgn")
          exclusion = i + 1;
      }
      LOKA_VERIFY(exclusion < firstClip && firstClip < scroll && scroll < lastClip);
      // A wrong hole has the same bbox and modeled size; only region equality distinguishes it.
      LOKA_VERIFY(runPreservedPresenter(plan, 0, firstClip + 1) == TOOLBOX_PRESENT_ERASED);
      LOKA_VERIFY(toolbox_host::scrollRects.empty());
      LOKA_VERIFY(runPreservedPresenter(plan, 0, lastClip + 1) == TOOLBOX_PRESENT_ERASED);
      LOKA_VERIFY(toolbox_host::scrollRects.size() == 1);
      for (unsigned i = exclusion; i < scroll - 1; ++i)
        LOKA_VERIFY(operations[i] != "UnionRgn");
      // Every operation failure after the first SetClip must restore the full port.
      for (unsigned op = firstClip; op <= lastClip + 2; ++op)
      {
        LOKA_VERIFY(runPreservedPresenter(plan, op) == TOOLBOX_PRESENT_ERASED);
        LOKA_VERIFY(toolbox_host::scrollRects.size() == (op < scroll ? 0U : 1U));
        const Rect full = {0, 0, 260, 360};
        equal(toolbox_host::erasedClips.back().rgnBBox, full);
        LOKA_VERIFY(toolbox_host::erasedClips.back().rgnSize == 10);
      }
      LOKA_VERIFY(runPreservedPresenter(plan, exclusion) == TOOLBOX_PRESENT_ERASED);
      LOKA_VERIFY(toolbox_host::scrollRects.empty());
      // Corrupt GetClip at exclusion, then refuse recovery's ClipRect.
      LOKA_VERIFY(runPreservedPresenter(plan, firstClip + 3, firstClip + 1) == TOOLBOX_PRESENT_COPY_FAILED);
      LOKA_VERIFY(toolbox_host::scrollRects.empty());
      LOKA_VERIFY(toolbox_host::erasedClips.empty());
    }
    const ToolboxPresentPlan two = preservedPlan(domain, -16);
    LOKA_VERIFY(runPreservedPresenter(two) == TOOLBOX_PRESENT_COPIED);
    const Rect second = {132, 125, 133, 126};
    LOKA_VERIFY(!regionHas(toolbox_host::scrollClips[0], second));
    LOKA_VERIFY(!regionHas(toolbox_host::erasedClips[0], second));
    toolbox_host::failRegionOperation(0);
  }
  /** A paint-time state write exercises the real enabled observer after admission. */
  class LateEnabledText : public TextNode
  {
  public:
    MutableState<bool> *pending;
    LateEnabledText()
        : TextNode(TextProps("late enabled")),
          pending(0)
    {
    }
    virtual void render(IPlatformController *platform)
    {
      TextNode::render(platform);
      if (this->pending)
      {
        MutableState<bool> *state = this->pending;
        this->pending = 0;
        state->set(false);
      }
    }
  };
  void preservedLateEnabled()
  {
    MutableState<bool> enabled(true);
    LateEnabledText *text = new LateEnabledText;
    BoxNode *content = new BoxNode(Box().size(180, 600).props);
    content->addChild(text);
    PresentFixture f(false, 0, content);
    PlacedButton *button = new PlacedButton;
    button->props.enabled(&enabled);
    button->setContext(new ToolboxButtonContext(button, &f.controller));
    f.stack.addChild(button);
    f.controller.rootNode_ = &f.stack;
    f.window.requestInvalidate();
    f.window.flushInvalidate();
    f.window.requestInvalidate();
    f.window.flushInvalidate();
    text->pending = &enabled;
    toolbox_host::erasedClips.clear();
    f.scroll(16);
    const ToolboxPresentResult first = f.controller.debugStatsForTesting().lastMovedPresentObservation;
    LOKA_VERIFY(first.executed() == TOOLBOX_PRESENT_COPIED);
    LOKA_VERIFY(first.foreground().preservedCount() == 1);
    LOKA_VERIFY(!first.rectRequests());
    LOKA_VERIFY(f.window.next_.rectRequested());
    LOKA_VERIFY(!enabled.get());
    Rect p = first.foreground().preservedUnit(0);
    p.top += 5;
    p.left += 5;
    p.bottom = p.top + 1;
    p.right = p.left + 1;
    LOKA_VERIFY(!regionHas(toolbox_host::erasedClips.front(), p));
    // Observe the first frame before the next delivery; no settle in between.
    toolbox_host::erasedClips.clear();
    f.window.flushInvalidate();
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    bool repainted = false;
    for (size_t i = 0; i < toolbox_host::erasedClips.size(); ++i)
      repainted = repainted || regionHas(toolbox_host::erasedClips[i], p);
    LOKA_VERIFY(repainted);
  }
  void foregroundArithmetic()
  {
    const Rect domain = {0, 0, 100, 100};
    ToolboxForegroundUnits::Entry entries[3] = {{{20, 10, 50, 90}, TOOLBOX_SCROLL_PRESERVE_DURING_SCROLL},
                                                {{60, 20, 80, 70}, TOOLBOX_SCROLL_REPAIR_PAIR},
                                                {{0, 0, 10, 10}, TOOLBOX_SCROLL_PRESERVE_DURING_SCROLL}};
    const ToolboxForegroundUnits mixed(entries, 2, Rect(), false);
    LOKA_VERIFY(mixed.count() == 2 && mixed.preservedCount() == 1 && mixed.repairUnitCount() == 1);
    equal(mixed.unit(0), entries[0].rect);
    equal(mixed.preservedUnit(0), entries[0].rect);
    equal(mixed.repairUnit(0), entries[1].rect);
    LOKA_VERIFY(ToolboxForegroundUnits(entries, 3, Rect(), false).refused());
    LOKA_VERIFY(ToolboxForegroundUnits(entries, 3, Rect(), false).count() == 0);
    const ToolboxForegroundUnits one(entries, 1, Rect(), false);
    // 1280 hole strip + 1600 exposed + 450 corners = 3330.
    LOKA_VERIFY(!one.tooLarge(domain, 16, Rect()));
    LOKA_VERIFY(!one.tooLarge(domain, -16, Rect()));
    for (int sign = -1; sign <= 1; sign += 2)
    {
      // Exact threshold: 3330 + 2*835 = 5000; two fewer pixels admits.
      const Rect at = {0, 0, 5, 167}, below = {0, 0, 6, 139};
      LOKA_VERIFY(one.tooLarge(domain, sign * 16, at));
      LOKA_VERIFY(!one.tooLarge(domain, sign * 16, below));
      entries[0].rect = Rect();
      entries[0].rect.top = -10;
      entries[0].rect.bottom = 5;
      entries[0].rect.left = -100;
      entries[0].rect.right = 200;
      const ToolboxForegroundUnits clipped(entries, 1, Rect(), false);
      const Rect edgeAt = {0, 0, 35, 35}, edgeBelow = {0, 0, 34, 36};
      LOKA_VERIFY(clipped.tooLarge(domain, sign * 16, edgeAt));
      LOKA_VERIFY(!clipped.tooLarge(domain, sign * 16, edgeBelow));
    }
    const Rect huge = {-32768, -32768, 32767, 32767};
    entries[0].rect = huge;
    LOKA_VERIFY(ToolboxForegroundUnits(entries, 1, Rect(), false).tooLarge(huge, 32767, Rect()));
    LOKA_VERIFY(ToolboxForegroundUnits(entries, 1, Rect(), false).tooLarge(huge, -32767, Rect()));
    const Rect interior = {20, 10, 50, 90};
    entries[0].rect = interior;
    entries[1].treatment = TOOLBOX_SCROLL_PRESERVE_DURING_SCROLL;
    const ToolboxForegroundUnits preserved(entries, 2, Rect(), false);
    LOKA_VERIFY(preserved.preservedCount() == 2 && preserved.repairUnitCount() == 0);
    equal(preserved.preservedUnit(1), entries[1].rect);
    const Rect atTwo = {0, 0, 5, 87}, belowTwo = {0, 0, 7, 62};
    for (int sign = -1; sign <= 1; sign += 2)
    {
      LOKA_VERIFY(preserved.tooLarge(domain, sign * 16, atTwo));
      LOKA_VERIFY(!preserved.tooLarge(domain, sign * 16, belowTwo));
    }
    const Rect outside = {110, 0, 150, 80};
    entries[0].rect = outside;
    const Rect emptyAt = {0, 0, 25, 59}, emptyBelow = {0, 0, 22, 67};
    const ToolboxForegroundUnits empty(entries, 1, Rect(), false);
    LOKA_VERIFY(empty.tooLarge(domain, 16, emptyAt));
    LOKA_VERIFY(!empty.tooLarge(domain, -16, emptyBelow));
  }

  void sealedRepairBudget()
  {
    const Rect domain = {0, 0, 100, 100}, rect = {0, 0, 30, 50};
    const ToolboxPresentRects sealed(&rect, 1);
    LOKA_VERIFY(!ToolboxForegroundUnits().tooLarge(domain, 16, Rect()));
    LOKA_VERIFY(ToolboxForegroundUnits().tooLarge(domain, 16, Rect(), sealed));
  }
  void presentCopy(const char *which)
  {
    BoxNode *content = new BoxNode(Box().size(180, 600).props);
    CopyPaintProbe *probe = new CopyPaintProbe;
    content->addChild(probe);
    PresentFixture f(false, 0, content);
    f.window.flushInvalidate();
    toolbox_host::scrollRects.clear();
    toolbox_host::scrollOffsets.clear();
    toolbox_host::repairUnions.clear();
    const bool allocation = std::strcmp(which, "CopyAllocation") == 0;
    const bool visibility = std::strcmp(which, "CopyVisibility") == 0;
    const bool exposed = std::strcmp(which, "CopyExposedRecovery") == 0;
    const bool clip = std::strcmp(which, "CopyClipFailure") == 0;
    const bool refuse = std::strcmp(which, "CopyPaintRefusal") == 0;
    const bool grow = std::strcmp(which, "CopyGrowFailure") == 0;
    if (refuse)
      probe->action = CopyPaintProbe::REFUSE;
    if (grow)
      probe->action = CopyPaintProbe::FAIL_GROW;
    const unsigned paints = probe->paints;
    const bool update = std::strcmp(which, "CopyUpdate") == 0;
    if (visibility)
      f.window.port.native.visibleRegion.rgnBBox = Rect();
    f.origin.set(Frame(0, 16, 0, 0));
    f.window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    if (allocation)
      toolbox_host::refuseRegionAttempt = toolbox_host::regions + 3;
    toolbox_host::refuseExposedUnion = exposed;
    toolbox_host::refuseCopiedClip = clip;
    if (update)
      f.window.drawForUpdate();
    else
      f.window.flushInvalidate();
    toolbox_host::refuseRegionAttempt = 0;
    toolbox_host::refuseCopiedClip = false;
    toolbox_host::refuseExposedUnion = false;
    const ToolboxPresentResult &result = f.controller.debugStatsForTesting().lastMovedPresentObservation;
    LOKA_VERIFY(loka::testing::ToolboxBandPolicyAccess::borrowed(f.controller) == 0);
    LOKA_VERIFY(result.verdict() == TOOLBOX_PRESENT_COPY);
    LOKA_VERIFY(result.refusal() == TOOLBOX_PRESENT_ADMITTED);
    if (allocation || visibility || update)
    {
      LOKA_VERIFY(result.executed() == TOOLBOX_PRESENT_ERASED);
      LOKA_VERIFY(toolbox_host::scrollRects.empty());
    }
    else
    {
      LOKA_VERIFY(toolbox_host::scrollRects.size() == 1);
      LOKA_VERIFY(EqualRect(&toolbox_host::scrollRects[0], &result.copyDomain()));
      LOKA_VERIFY(toolbox_host::scrollOffsets[0].h == 0 && toolbox_host::scrollOffsets[0].v == -16);
      LOKA_VERIFY(result.executed()
                  == (clip      ? TOOLBOX_PRESENT_COPY_FAILED
                      : exposed ? TOOLBOX_PRESENT_ERASED
                                : TOOLBOX_PRESENT_COPIED));
    }
    if (result.executed() != TOOLBOX_PRESENT_COPY_FAILED)
      LOKA_VERIFY(probe->copyProof == (result.executed() == TOOLBOX_PRESENT_COPIED));
    if (result.executed() == TOOLBOX_PRESENT_COPIED)
      LOKA_VERIFY(probe->erasedKind == ToolboxErasedEvidence::REGION);
    if (clip || refuse || grow)
    {
      LOKA_VERIFY(f.controller.observation().eligibility() == TOOLBOX_PAINT_REFUSED);
      if (grow)
        LOKA_VERIFY(result.eligibility() == TOOLBOX_PAINT_CLEAN);
      else
        LOKA_VERIFY(result.eligibility() == TOOLBOX_PAINT_REFUSED);
      if (clip)
        LOKA_VERIFY(probe->paints == paints);
      LOKA_VERIFY(f.window.hasPendingInvalidate());
      LOKA_VERIFY(std::strcmp(f.controller.debugStatsForTesting().windowFullRequestSource, "present_failed") == 0);
      f.window.flushInvalidate();
      LOKA_VERIFY(f.controller.observation().eligibility() == TOOLBOX_PAINT_CLEAN);
      LOKA_VERIFY(f.controller.debugStatsForTesting().lastPresentObservation.executed() == TOOLBOX_PRESENT_ERASED);
    }
    else if (!update)
      LOKA_VERIFY(result.eligibility() == TOOLBOX_PAINT_CLEAN);
    if (!allocation && !visibility && !update && !exposed && !clip)
    {
      const Rect corner = ToolboxWindowSizeBoxRect(f.window.port.portRect);
      bool erasedCorner = false;
      for (std::size_t i = 0; i < toolbox_host::repairUnions.size(); ++i)
        if (EqualRect(&toolbox_host::repairUnions[i], &corner))
          erasedCorner = true;
      LOKA_VERIFY(erasedCorner);
      if (!refuse && !grow)
      {
        const ToolboxScrollBarLedger::ViewportScrollBarBinding &row = f.controller.viewportScroll();
        LOKA_VERIFY(row.presented.evaluate(row.placedOrigin, row.contentRect, row.copyDomain)
                    == TOOLBOX_BASELINE_VALID);
        const unsigned long copiedAt = result.totalRenderCalls();
        LOKA_VERIFY(copiedAt == static_cast<unsigned long>(f.controller.debugStatsForTesting().totalRenderCalls));
        f.window.requestInvalidate();
        f.window.flushInvalidate();
        const ToolboxSceneDebugStats &after = f.controller.debugStatsForTesting();
        LOKA_VERIFY(after.lastMovedPresentObservation.executed() == TOOLBOX_PRESENT_COPIED);
        LOKA_VERIFY(after.lastMovedPresentObservation.totalRenderCalls() == copiedAt);
        LOKA_VERIFY(static_cast<unsigned long>(after.totalRenderCalls) == copiedAt + 1);
        LOKA_VERIFY(after.lastPresentObservation.executed() == TOOLBOX_PRESENT_ERASED);
      }
    }
  }
  void repairBudget()
  {
    // 1600 exposed + 450 corner pair + 3000 damage exceeds half of 10000.
    // Counting only the original corner would incorrectly admit 4825 pixels.
    const Rect domain = {0, 0, 100, 100}, damageLimit = {0, 0, 30, 50};
    LOKA_VERIFY(ToolboxForegroundUnits().tooLarge(domain, 16, damageLimit));
    PresentFixture f;
    const Rect damage = f.controller.viewportScroll().contentRect;
    Region region = {10, damage};
    Region *pointer = &region;
    f.window.port.updateRgn = &pointer;
    f.scroll(16);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_REPAIR_TOO_LARGE);
    f.window.port.updateRgn = 0;
  }
  void buttonRepairRequest()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    ButtonNode node(Button("before").props);
    ToolboxButtonContext context(&node, &controller);
    LayoutState state = seat();
    context.layout(&controller, state);
    context.render(&controller);
    toolbox_host::invalidatedRects.clear();
    State<String> next(String("after"));
    node.props.text_ = &next;
    context.onPropsApplied();
    toolbox_host::invalidatedRects.clear();
    const Rect full = window.port.portRect;
    ClipRect(&full);
    context.render(&controller);
    LOKA_VERIFY(toolbox_host::invalidatedRects.empty());
    State<String> last(String("outside"));
    node.props.text_ = &last;
    context.onPropsApplied();
    toolbox_host::invalidatedRects.clear();
    const Rect disjoint = {200, 200, 220, 220};
    ClipRect(&disjoint);
    context.render(&controller);
    LOKA_VERIFY(toolbox_host::invalidatedRects.size() == 1);
    const Rect own = {20, 10, 40, 110};
    LOKA_VERIFY(toolbox_host::invalidatedRects[0].left == own.left);
    LOKA_VERIFY(toolbox_host::invalidatedRects[0].top == own.top);
    context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  }
  void regionEvidence()
  {
    const Rect shown = {0, 0, 100, 100}, repair = {10, 10, 30, 30};
    const Rect inside = {12, 12, 20, 20}, outside = {40, 40, 50, 50};
    RgnHandle region = NewRgn(), scratch = NewRgn();
    LOKA_VERIFY(region && scratch);
    RectRgn(region, &repair);
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxErasedPass pass;
    ZStackNode stack((ZStackProps()));
    const ToolboxUnitLedger::UnitSeat frozenRow = {&stack, 1, inside, inside};
    const ToolboxUnitLedger::UnitSeat liveRow = {&stack, 1, outside, outside};
    const ToolboxUnitLedger::FirstBlurUnits selection = {&frozenRow, &liveRow};
    ToolboxBlurSnapshot<TOOLBOX_BLUR_FROZEN> frozen;
    ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE> live;
    frozen.reconcile(selection);
    live.reconcile(selection);
    {
      ToolboxErasedPass::Guard guard(pass, shown);
      guard.noteErased(shown);
      LOKA_VERIFY(live.paint(window.window(), liveRow, pass, true, toolbox_host::staticEligible) == BLUR_PICTURE);
    }
    const unsigned captures = toolbox_host::bandCaptures;
    const unsigned frozenCaptures = toolbox_host::staticCaptures;
    {
      ToolboxErasedPass::Guard guard(pass, shown);
      guard.noteErased(region, scratch);
      LOKA_VERIFY(pass.dischargesDamage(outside));
      LOKA_VERIFY(pass.admitsCapture(inside));
      LOKA_VERIFY(!pass.admitsCapture(outside));
      LOKA_VERIFY(frozen.paint(window.window(), frozenRow, pass, true, toolbox_host::staticEligible) == BLUR_PICTURE);
      LOKA_VERIFY(toolbox_host::staticCaptures == frozenCaptures + 1);
      LOKA_VERIFY(live.paint(window.window(), liveRow, pass, true, toolbox_host::staticEligible) == BLUR_PICTURE);
      LOKA_VERIFY(toolbox_host::bandCaptures == captures);
      LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(live) == ToolboxBlurSnapshot<TOOLBOX_BLUR_LIVE>::READY);
    }
    DisposeRgn(scratch);
    DisposeRgn(region);
  }
  void presentBatchMaterialization()
  {
    PresentLiveFixture<3, MaterializingController> f;
    // The ScrollView's Show arm creates contexts during the first layout.
    // Accept one coalesced follow-up full draw for that creation wave.
    LOKA_VERIFY(f.window.hasPendingInvalidate());
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushFullCount == 1);
    LOKA_VERIFY(std::strcmp(f.controller.debugStatsForTesting().windowFullRequestSource, "structure-swap") == 0);
    f.window.flushInvalidate();
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    LOKA_VERIFY(f.controller.debugStatsForTesting().windowFlushFullCount == 2);
    PresentLiveFixture<0> later;
    later.window.flushInvalidate();
    LOKA_VERIFY(!later.window.hasPendingInvalidate());
    {
      StateTrackerGuard transaction(later.root->tracker());
      later.root->width.set(170);
    }
    // #1513: a later layout publication is a new attempt, never part of sealed.
    loka::dsl::testing::SceneTestAccess::flushInvalidation(later.scene);
    LOKA_VERIFY(later.window.hasPendingInvalidate());
    later.window.flushInvalidate();
    LOKA_VERIFY(!later.window.hasPendingInvalidate());
  }
  void viewportInput(const char *which)
  {
    PresentLiveFixture<0> f;
    // Drain the first layout creation wave: it belongs to the previous present.
    f.window.flushInvalidate();
    LOKA_VERIFY(!f.window.hasPendingInvalidate());
    f.controller.resetDebugStats();
    const ToolboxSceneDebugStats before = f.controller.debugStatsForTesting();
    ControlRef bar = f.controller.scrollControl(0).control;
    bar->tracking = toolbox_host::TrackScript(21, 21, 0);
    bar->tracking.callbacks.assign(1, 21);
    const Point point = {static_cast<short>(bar->rect.top + 4), static_cast<short>(bar->rect.left + 3)};
    LOKA_VERIFY(!ToolboxInputDoor::mouseDown(f.controller, point));
    LOKA_VERIFY(f.controller.debugStats_.windowRectRequestCount == before.windowRectRequestCount);
    const bool fullPending = f.window.next_.full();
    const char *firstRequest = f.controller.debugStatsForTesting().windowFullRequestSource;
    const bool followUp = std::strcmp(which, "ViewportInputFollowUp") == 0;
    if (followUp)
    {
      // The old dirty seat skipped the follow-up. Its replacement reaches the
      // production no-op door once; the count precedes its NONE/false return.
      LOKA_VERIFY(f.controller.debugStatsForTesting().requestInvalidateCallCount == 1);
      LOKA_VERIFY(f.controller.debugStatsForTesting().requestInvalidateFlags == NODE_DIRTY_NONE);
      LOKA_VERIFY(!f.controller.debugStatsForTesting().requestInvalidateFullRebuild);
      LOKA_VERIFY(f.controller.debugStatsForTesting().batchAccumOnChangeCount == 0);
    }
    std::printf("door: calls=%d rects=%d batch-flags=%d batch-full=%d\n",
                f.controller.debugStats_.requestInvalidateCallCount,
                f.controller.debugStats_.windowRectRequestCount,
                f.controller.pendingInvalidateFlags_,
                f.controller.pendingFullInvalidate_);
    loka::dsl::testing::SceneTestAccess::flushInvalidation(f.scene);
    f.window.flushInvalidate();
    const ToolboxSceneDebugStats &after = f.controller.debugStatsForTesting();
    std::printf("viewport input: calls %lu -> %lu, rects %lu -> %lu, full %lu -> %lu, dirty %lu -> %lu, reasons=%s "
                "refusal=%s\n",
                (unsigned long)before.requestInvalidateCallCount,
                (unsigned long)after.requestInvalidateCallCount,
                (unsigned long)before.windowRectRequestCount,
                (unsigned long)after.windowRectRequestCount,
                (unsigned long)before.windowFlushFullCount,
                (unsigned long)after.windowFlushFullCount,
                (unsigned long)before.windowFlushDirtyCount,
                (unsigned long)after.windowFlushDirtyCount,
                f.last().reasonNames().c_str(),
                ToolboxPresentRefusalName(f.last().refusal()));
    const ToolboxPresentObservation &observation = after.lastPresentObservation;
    LOKA_VERIFY(observation.reasonNames() == "layout_dirty+viewport_input");
    LOKA_VERIFY(observation.reasons()
                == ((1U << TOOLBOX_FULL_DRAW_LAYOUT_DIRTY) | (1U << TOOLBOX_FULL_DRAW_VIEWPORT_INPUT)));
    // The whole-boundary fallback rectangle is no longer posted behind the pending full request, so the
    // sealed batch carries no rectangle and the viewport input attempt is a copy candidate.
    LOKA_VERIFY(!observation.rectRequests() && observation.refusal() == TOOLBOX_PRESENT_ADMITTED
                && observation.verdict() == TOOLBOX_PRESENT_COPY);
    LOKA_VERIFY(fullPending);
    LOKA_VERIFY(firstRequest && std::strcmp(firstRequest, "viewport_input") == 0);
    LOKA_VERIFY(after.windowFlushFullCount == before.windowFlushFullCount + 1);
    LOKA_VERIFY(after.windowFlushDirtyCount == before.windowFlushDirtyCount);
    // Scene's later global layout no longer posts its rectangle fallback: the full request already in the
    // next batch covers it, so the sealed batch stays rectangle-free for copy admission.
    LOKA_VERIFY(after.windowRectRequestCount == 0);
    if (followUp)
      LOKA_VERIFY(after.requestInvalidateCallCount == 1);
  }
  void presentSiblingViewport()
  {
    PresentLiveFixture<1> f;
    {
      StateTrackerGuard transaction(f.root->tracker());
      f.root->text.set(String("stationary dirty text"));
      f.root->viewport.set(Frame(0, 17, 0, 0));
    }
    f.draw();
    LOKA_VERIFY(f.last().viewports() == 1 && f.last().dy() == 17);
    LOKA_VERIFY(f.last().unsupportedKinds() == 0 && f.last().contentInputs() == 0);
  }
  void presentLatePublication()
  {
    PresentLiveFixture<2> f;
    {
      StateTrackerGuard transaction(f.root->tracker());
      f.root->request.set(ScrollTarget::Origin(0, 17));
    }
    f.draw();
    const ToolboxPresentObservation moved = f.controller.debugStatsForTesting().lastPresentObservation;
    f.draw();
    const ToolboxPresentObservation next = f.controller.debugStatsForTesting().lastPresentObservation;
    std::printf("late publication: moved inputs=%u walk=%u; next inputs=%u walk=%u\n",
                moved.contentInputs(),
                moved.walkReasons(),
                next.contentInputs(),
                next.walkReasons());
    // Publication writes the style after child layout. Boundary apply is deferred:
    // the request settles first, then the next full pass sees the Text input and move.
    LOKA_VERIFY(moved.contentInputs() == 0 && moved.walkReasons() == 0);
    LOKA_VERIFY(next.contentInputs() == 1 && next.walkReasons() == 0);
    LOKA_VERIFY(next.dy() == 17 && next.refusal() == TOOLBOX_PRESENT_CONTENT_INPUTS);
  }

  void presentContentInputs()
  {
    for (unsigned variant = 0; variant < 2; ++variant)
    {
      PresentLiveFixture<0> f;
      {
        StateTrackerGuard transaction(f.root->tracker());
        if (variant)
          f.root->text.set(String("after"));
        else
          f.root->style.set(TextStyle().color(TEXT_COLOR_RED));
        f.root->viewport.set(Frame(0, 17, 0, 0));
      }
      f.draw();
      LOKA_VERIFY(f.last().contentInputs() == 1);
      LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_CONTENT_INPUTS);
      {
        StateTrackerGuard transaction(f.root->tracker());
        f.root->viewport.set(Frame(0, 34, 0, 0));
      }
      f.draw();
      LOKA_VERIFY(f.last().contentInputs() == 0);
      LOKA_VERIFY(!f.last().rectRequests() && f.last().refusal() == TOOLBOX_PRESENT_ADMITTED
                  && f.last().verdict() == TOOLBOX_PRESENT_COPY);
    }
  }
  void presentContainerInputNotCounted()
  {
    // Known gap: Box never takes its mark despite moved descendant geometry.
    // PR 2's per-leaf translation check (T1 placement facts) closes this gap.
    PresentLiveFixture<0> f;
    {
      StateTrackerGuard transaction(f.root->tracker());
      f.root->width.set(170);
      f.root->viewport.set(Frame(0, 17, 0, 0));
    }
    f.draw();
    LOKA_VERIFY(f.last().contentInputs() == 0);
    LOKA_VERIFY(f.last().unsupportedKinds() == 0);
  }
  void presentReasons()
  {
    PresentFixture f;
    f.window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    f.window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_TEXT_RELAYOUT);
    f.window.flushInvalidate();
    LOKA_VERIFY(f.last().reasons()
                == ((1U << TOOLBOX_FULL_DRAW_LAYOUT_DIRTY) | (1U << TOOLBOX_FULL_DRAW_TEXT_RELAYOUT)));
    LOKA_VERIFY(f.last().reasonNames() == "layout_dirty+text_relayout");
  }
  void presentMove()
  {
    PresentFixture f;
    f.scroll(17);
    // One vertical layout move, only layout reason, empty entry damage, no units.
    // Native-control paint suppression is the remaining unproved capability.
    LOKA_VERIFY(f.last().dy() == 17);
    LOKA_VERIFY(f.last().viewports() == 1);
    LOKA_VERIFY(f.last().verdict() == TOOLBOX_PRESENT_COPY);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
    // #1513 republishes the viewport and can present a second, unmoved full layout.
    f.window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    f.window.flushInvalidate();
    LOKA_VERIFY(f.last().viewports() == 0);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_NO_VIEWPORT_MOVED);
    LOKA_VERIFY(f.lastMoved().dy() == 17);
    LOKA_VERIFY(f.lastMoved().viewports() == 1);
    f.scroll(29);
    LOKA_VERIFY(f.last().dy() == 12);
    // Native input has already changed appliedValue; placedOrigin must still see the move.
    f.controller.scrollControl(0).appliedValue = 45;
    f.scroll(45);
    LOKA_VERIFY(f.last().dy() == 16);
    PresentFixture initiallyScrolled(false, 9);
    initiallyScrolled.scroll(26);
    LOKA_VERIFY(initiallyScrolled.last().dy() == 17);
  }
  void presentSiblingMove()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    PresentController controller(&window);
    MutableState<Frame> firstOrigin((Frame()));
    MutableState<Frame> secondOrigin((Frame()));
    NodeState<Frame> firstState(&firstOrigin, 0), secondState(&secondOrigin, 0);
    StackNode column(Column().gap(0).props);
    for (unsigned i = 0; i < 2; ++i)
    {
      BoxNode *box = new BoxNode(Box().size(180, 100).props);
      ScrollViewNode *scroll = new ScrollViewNode(ScrollViewProps(i ? secondState : firstState));
      BoxNode *content = new BoxNode(Box().size(150, 600).props);
      content->addChild(new TextNode(TextProps("sibling content")));
      scroll->addChild(content);
      box->addChild(scroll);
      column.addChild(box);
    }
    LOKA_VERIFY(RegisterToolboxBuiltInSupport(controller));
    controller.rootNode_ = &column;
    window.scenePlatformController_ = &controller;
    window.requestInvalidate();
    window.flushInvalidate();
    const Rect first = controller.viewportScroll().contentRect;
    secondOrigin.set(Frame(0, 17, 0, 0));
    window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    window.flushInvalidate();
    const ToolboxPresentObservation &second = controller.debugStatsForTesting().lastPresentObservation;
    LOKA_VERIFY(second.viewports() == 1 && second.dy() == 17);
    LOKA_VERIFY(second.viewport().top >= first.bottom);
    LOKA_VERIFY(second.usedViewports() == 2);
    LOKA_VERIFY(second.refusal() == TOOLBOX_PRESENT_SEVERAL_VIEWPORTS_MOVED);
    LOKA_VERIFY(std::strcmp(ToolboxPresentRefusalName(second.refusal()), "several_viewports") == 0);
    firstOrigin.set(Frame(0, 17, 0, 0));
    secondOrigin.set(Frame(0, 34, 0, 0));
    window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    window.flushInvalidate();
    const ToolboxPresentObservation &both = controller.debugStatsForTesting().lastPresentObservation;
    LOKA_VERIFY(both.viewports() == 2 && both.dy() == 17);
    LOKA_VERIFY(both.refusal() == TOOLBOX_PRESENT_SEVERAL_VIEWPORTS_MOVED);
    controller.rootNode_ = 0;
    window.scenePlatformController_ = 0;
    controller.clearControls();
  }

  void presentBatchSummary()
  {
    const Rect rect = {1, 2, 30, 40};
    ToolboxPresentBatch a, b;
    LOKA_VERIFY(a.empty() && !a.full() && !a.rectRequested());
    a.addFull();
    LOKA_VERIFY(a.full() && !a.rectRequested());
    a.add(rect);
    a.add(rect); // Overlap merging remains active after full.
    LOKA_VERIFY(a.full() && a.rectRequested() && a.rects().size() == 1);
    equal(a.rects()[0], rect);
    a.swap(b);
    LOKA_VERIFY(a.empty() && b.full() && b.rectRequested());
    LOKA_VERIFY(b.rects().size() == 1);
    equal(b.rects()[0], rect);
    a.addFull();
    a.swap(b);
    LOKA_VERIFY(a.rectRequested() && b.full() && !b.rectRequested());
    a.clear();
    LOKA_VERIFY(a.empty() && !a.rectRequested());
    a.add(rect);
    LOKA_VERIFY(a.rectRequested() && !a.full());
    a.addFull();
    a.addFull();
    LOKA_VERIFY(a.full() && a.rectRequested() && a.rects().size() == 1);
    equal(a.rects()[0], rect);
    a.swap(b);
    LOKA_VERIFY(!a.rectRequested() && b.rectRequested());
    LOKA_VERIFY(b.rects().size() == 1);
    equal(b.rects()[0], rect);
  }
  class RectPresentText : public TextNode
  {
  public:
    ToolboxWindow *window;
    bool request;
    RectPresentText()
        : TextNode(TextProps("rect writer")),
          window(0),
          request(false)
    {
    }
    virtual void render(IPlatformController *c)
    {
      TextNode::render(c);
      if (this->request)
      {
        this->request = false;
        const Rect rect = {10, 10, 30, 50};
        this->window->requestInvalidateRect(rect);
      }
    }
  };
  void presentRectAttempts()
  {
    RectPresentText *text = new RectPresentText;
    BoxNode *content = new BoxNode(Box().size(180, 600).props);
    content->addChild(text);
    PresentFixture f(false, 0, content);
    text->window = &f.window;
    text->request = true;
    f.scroll(16);
    LOKA_VERIFY(!f.last().rectRequests()); // paint-time request belongs to next_
    LOKA_VERIFY(f.window.next_.rectRequested());
    f.window.drawForUpdate();
    const Rect dirty = {10, 10, 30, 50};
    f.window.drawDirty(dirty);
    LOKA_VERIFY(f.window.next_.rectRequested());
    f.window.drawForFlush(); // Restore CLEAN after the partial dirty replay; next_ stays sealed later.
    f.origin.set(Frame(0, 32, 0, 0));
    f.window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    LOKA_VERIFY(f.window.next_.full() && f.window.next_.rectRequested());
    toolbox_host::repairUnions.clear();
    toolbox_host::scrollRects.clear();
    f.window.flushInvalidate();
    LOKA_VERIFY(f.last().rectRequests());
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
    LOKA_VERIFY(f.controller.debugStatsForTesting().lastPresentObservation.executed() == TOOLBOX_PRESENT_COPIED);
    LOKA_VERIFY(toolbox_host::scrollRects.size() == 1);
    requireRepairPair(dirty, -16, f.window.port.portRect);
    f.scroll(48);
    LOKA_VERIFY(!f.last().rectRequests());
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
  }
  struct ExtentWatcher
  {
    PresentFixture &fixture;
    int action;
    unsigned calls;
    ExtentWatcher(PresentFixture &f, int a)
        : fixture(f),
          action(a),
          calls(0)
    {
    }
    static void changed(void *raw)
    {
      ExtentWatcher &self = *static_cast<ExtentWatcher *>(raw);
      ++self.calls;
      PresentController &c = self.fixture.controller;
      const ToolboxUnitLedger::Mark rows = c.unitLedger_.mark();
      const int renders = c.debugStats_.renderCalls;
      if (self.action == 0)
      {
        const Rect rect = {10, 10, 30, 50};
        self.fixture.window.requestInvalidateRect(rect);
      }
      else if (self.action == 1)
        ToolboxInputDoor::render(c);
      else
      {
        LayoutState state = seat();
        Node *text = self.fixture.viewport.childrenHead()->asNestable()->childrenHead();
        LOKA_VERIFY(text && text->asProjectedLayoutNode());
        LOKA_VERIFY(!c.prepareProjectedLayout(text, state));
        LOKA_VERIFY(LayoutNode(&self.fixture.viewport, state, &c, 0) == 0);
      }
      LOKA_VERIFY(c.unitLedger_.mark() == rows && c.debugStats_.renderCalls == renders);
    }
  };
  void presentPublication(int action)
  {
#ifdef LOKA_LIFECYCLE_AUDIT
    // Diagnostic builds assert before returning; release pins below inspect the refusal and rows.
    const pid_t child = action ? fork() : 0;
    LOKA_VERIFY(child >= 0);
    if (child)
    {
      int status = 0;
      LOKA_VERIFY(waitpid(child, &status, 0) == child);
      LOKA_VERIFY(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
      return;
    }
#endif
    PresentFixture f(action != 0);
    if (action)
      LOKA_VERIFY(f.controller.unitLedger_.mark() > 0);
    MutableState<Frame> extent((Frame()));
    NodeState<Frame> result(&extent, 0);
    RectSurfaceNode surface(RectSurfaceProps().laidOutExtent(result));
    ExtentWatcher watcher(f, action);
    extent.bind(&ExtentWatcher::changed, &watcher, false);
    f.controller.recordRectSurfaceExtent(&surface, Frame(0, 0, 10, 20));
    f.scroll(16);
    extent.unbind(&ExtentWatcher::changed, &watcher);
    LOKA_VERIFY(watcher.calls == 1);
    if (!action)
    {
      LOKA_VERIFY(f.last().rectRequests());
      LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_RECT_REQUESTS);
    }
    else
    {
      LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_REFUSED);
      LOKA_VERIFY(f.last().firstRefusal().reason == TOOLBOX_PAINT_REFUSAL_OBLIGATION_UNMET);
    }
#ifdef LOKA_LIFECYCLE_AUDIT
    if (action)
      _exit(0); // Reaching here means the audit fence failed to assert.
#endif
  }
  void presentViewportReentry()
  {
#ifdef LOKA_LIFECYCLE_AUDIT
    const pid_t child = fork();
    LOKA_VERIFY(child >= 0);
    if (child)
    {
      int status = 0;
      LOKA_VERIFY(waitpid(child, &status, 0) == child);
      LOKA_VERIFY(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
      return;
    }
#endif
    PresentFixture f;
    ExtentWatcher watcher(f, 2);
    // App writes a request with omitted extent; layout republishes the measured extent.
    f.origin.set(Frame(0, 16, 0, 0));
    f.origin.bind(&ExtentWatcher::changed, &watcher, false);
    f.window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    f.window.flushInvalidate();
    f.origin.unbind(&ExtentWatcher::changed, &watcher);
    LOKA_VERIFY(watcher.calls == 1);
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_REFUSED);
    LOKA_VERIFY(f.last().firstRefusal().reason == TOOLBOX_PAINT_REFUSAL_OBLIGATION_UNMET);
#ifdef LOKA_LIFECYCLE_AUDIT
    _exit(0);
#endif
  }
  void presentHiddenViewport()
  {
    PresentLiveFixture<4> f;
    f.window.flushInvalidate();
    LOKA_VERIFY(f.controller.scrollBarLedger_.usedViewportCount() == 2);
    {
      StateTrackerGuard transaction(f.root->tracker());
      f.root->shown.set(false);
    }
    f.draw();
    f.draw();
    {
      StateTrackerGuard transaction(f.root->tracker());
      f.root->viewport.set(Frame(0, 16, 0, 0));
    }
    f.draw();
    LOKA_VERIFY(f.last().usedViewports() == 1);
    LOKA_VERIFY(f.last().refusal() != TOOLBOX_PRESENT_SEVERAL_VIEWPORTS_MOVED);
  }
  void presentUnitDeparted()
  {
    PresentLiveFixture<5> f;
    f.window.flushInvalidate();
    LOKA_VERIFY(f.controller.unitLedger_.mark() == 1);
    {
      StateTrackerGuard transaction(f.root->tracker());
      f.root->shown.set(false);
      f.root->viewport.set(Frame(0, 16, 0, 0));
    }
    loka::dsl::testing::SceneTestAccess::flushInvalidation(f.scene);
    // Isolate admission's outside gate from the earlier structure-reason gate.
    // Debug-stat reset must leave the previous-row baseline intact.
    f.controller.resetDebugStats();
    f.window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    f.window.flushInvalidate();
    LOKA_VERIFY(f.last().unitChanged() && f.controller.unitLedger_.mark() == 0);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_OUTSIDE_CHANGED);
  }
  void presentBatchFence()
  {
#ifdef LOKA_LIFECYCLE_AUDIT
    const pid_t child = fork();
    LOKA_VERIFY(child >= 0);
    if (child)
    {
      int status = 0;
      LOKA_VERIFY(waitpid(child, &status, 0) == child);
      LOKA_VERIFY(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
      return;
    }
#endif
    PresentFixture f;
    const int renders = f.controller.debugStats_.renderCalls;
    f.controller.beginBatchUpdate();
    ToolboxInputDoor::render(f.controller);
    LOKA_VERIFY(f.controller.debugStats_.renderCalls == renders);
    LOKA_VERIFY(f.controller.observation_.eligibility() == TOOLBOX_PAINT_REFUSED);
    f.controller.endBatchUpdate();
#ifdef LOKA_LIFECYCLE_AUDIT
    _exit(0);
#endif
  }
  void presentOutsideText()
  {
    TextNode *text = new TextNode(TextProps("before"));
    PresentFixture f(false, 0, 0, false, 0, text);
    NodeDefinition<TextProps, TextNode> changed(TextProps("after"));
    text->setPropsTypeId(TextProps::staticTypeId());
    LOKA_VERIFY(changed.applyPropsToNode(text));
    f.scroll(16);
    LOKA_VERIFY(f.last().outsideInputs() == 1);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_OUTSIDE_CHANGED);
    f.scroll(32);
    LOKA_VERIFY(f.last().outsideInputs() == 0 && f.last().outsideNotTranslated() == 0);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
  }
  void presentOutsideEdit()
  {
    MutableState<String> value(String("outside"));
    NodeState<String> textState(&value, 0);
    PresentFixture f(false, 0, 0, false, 0, new EditTextNode(EditTextProps(textState)));
    f.scroll(16);
    LOKA_VERIFY(f.last().outsideKinds() == 1);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_OUTSIDE_CHANGED);
  }
  void presentOutsideBox()
  {
    BoxNode *box = new BoxNode(Box().height(30).props);
    box->addChild(new TextNode(TextProps("stationary")));
    PresentFixture f(false, 0, 0, false, 0, box);
    NodeDefinition<BoxProps, BoxNode> changed(Box().height(50).props);
    box->setPropsTypeId(BoxProps::staticTypeId());
    LOKA_VERIFY(changed.applyPropsToNode(box));
    f.scroll(16);
    LOKA_VERIFY(f.last().outsideInputs() == 0 && f.last().outsideKinds() == 0);
    LOKA_VERIFY(f.last().outsideNotTranslated() == 0 && !f.last().unitChanged());
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
  }
  void presentOutsideUnit(bool ground)
  {
    ZStackNode *stack = new ZStackNode(ZStackProps());
    stack->addChild(new BoxNode(Box().height(40).props));
    BoxNode *fixed = new BoxNode(Box().size(60, 20).props);
    fixed->addChild(new TextNode(TextProps("fixed")));
    stack->addChild(fixed);
    BoxNode *box = new BoxNode(Box().width(180).props);
    box->addChild(stack);
    PresentFixture f(false, 0, 0, false, 0, box);
    if (ground)
    {
      ZStackProps props = stack->props;
      props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
      NodeDefinition<ZStackProps, ZStackNode> changed(props);
      stack->setPropsTypeId(ZStackProps::staticTypeId());
      LOKA_VERIFY(changed.applyPropsToNode(stack));
    }
    else
    {
      NodeDefinition<BoxProps, BoxNode> changed(Box().width(170).props);
      box->setPropsTypeId(BoxProps::staticTypeId());
      LOKA_VERIFY(changed.applyPropsToNode(box));
    }
    f.scroll(16);
    LOKA_VERIFY(f.last().foregroundUnits() == 0);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_OUTSIDE_CHANGED);
    if (ground)
      LOKA_VERIFY(f.last().outsideInputs() == 1);
    else
    {
      LOKA_VERIFY(f.last().unitChanged());
      LOKA_VERIFY(f.last().outsideNotTranslated() == 0);
    }
  }
  void presentUnitComparison()
  {
    ToolboxUnitLedger ledger;
    ZStackNode stack((ZStackProps()));
    const Rect rect = {1, 2, 10, 20};
    ToolboxUnitLedger::UnitSeat row = {&stack, 1, rect, rect};
    ledger.push(row);
    LOKA_VERIFY(ledger.compareFinalRows().addedRows() == 1);
    ledger.clear();
    ledger.push(row);
    ledger.push(row);
    ledger.discard(1);
    LOKA_VERIFY(!ledger.compareFinalRows().changed());
    ledger.clear();
    LOKA_VERIFY(ledger.compareFinalRows().departedRows() == 1);
    ledger.push(row);
    row.unit.bottom++;
    ledger.clear();
    ledger.push(row);
    LOKA_VERIFY(ledger.compareFinalRows().changedRows() == 1);
    ledger.clear();
    row.rect.right++;
    ledger.push(row);
    LOKA_VERIFY(ledger.compareFinalRows().changedRows() == 1); // rect-only change
    ledger.clear();
    row.index++;
    ledger.push(row);
    LOKA_VERIFY(ledger.compareFinalRows().addedRows() == 1 && ledger.compareFinalRows().departedRows() == 1);
    ledger.reset();
    LOKA_VERIFY(!ledger.compareFinalRows().changed());
    ToolboxWindow window;
    ToolboxScenePlatformController controller(&window);
    controller.unitLedger_.push(row);
    controller.unitLedger_.clear();
    controller.clearControls();
    LOKA_VERIFY(!controller.unitLedger_.compareFinalRows().changed());

    union StackStorage
    {
      long double alignment;
      char bytes[sizeof(ZStackNode)];
    } storage;
    ZStackNode *old = new (storage.bytes) ZStackNode(ZStackProps());
    row.stack = old;
    ledger.push(row);
    ledger.clear();
    old->~ZStackNode();
    // Previous identities may outlive the node. A comparison must never follow them.
    LOKA_VERIFY(ledger.compareFinalRows().departedRows() == 1);
    ZStackNode *replacement = new (storage.bytes) ZStackNode(ZStackProps());
    row.stack = replacement;
    ledger.push(row);
    LOKA_VERIFY(!ledger.compareFinalRows().changed());
    ToolboxPresentObservation observation;
    observation.noteReason(TOOLBOX_FULL_DRAW_STRUCTURE_SWAP);
    const ToolboxViewportContentResult content = {0, 0, 0, 0, false};
    observation.noteViewportMove(rect, rect, 0, 16, content, TOOLBOX_BASELINE_VALID);
    observation.complete(0);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_REASONS_BEYOND_LAYOUT);
    replacement->~ZStackNode();
  }

  void presentForeground()
  {
    PresentFixture f(true);
    f.scroll(17);
    LOKA_VERIFY(f.last().dy() == 17 && f.last().viewports() == 1);
    LOKA_VERIFY(f.last().foregroundUnits() >= 1);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_OUTSIDE_CHANGED);
  }
  void presentDamage(bool flush)
  {
    PresentFixture f;
    const Rect local = {25, 31, 70, 93};
    Rect global = local;
    f.window.port.portBits.bounds.left = -11;
    f.window.port.portBits.bounds.top = -19;
    OffsetRect(&global, 11, 19);
    // A nonrectangular OS region still has an observation bbox, although it
    // cannot provide the rectangular erased-pass capture evidence.
    Region region = {sizeof(Region) + 2, global};
    Region *pointer = &region;
    f.window.port.updateRgn = &pointer;
    f.window.port.native.update.push_back(local);
    if (flush)
      f.window.drawForFlush();
    else
      f.window.drawForUpdate();
    const Rect damage = f.last().damage();
    LOKA_VERIFY(damage.top == local.top && damage.left == local.left && damage.bottom == local.bottom
                && damage.right == local.right);
    const Rect emptyBounds[] = {{0, 0, 0, 0}, {20, 10, 40, 10}, {40, 10, 20, 30}};
    for (unsigned i = 0; i < sizeof(emptyBounds) / sizeof(emptyBounds[0]); ++i)
    {
      region.rgnBBox = emptyBounds[i];
      if (flush)
        f.window.drawForFlush();
      else
        f.window.drawForUpdate();
      const Rect emptyDamage = f.last().damage();
      LOKA_VERIFY(emptyDamage.top == 0 && emptyDamage.left == 0 && emptyDamage.bottom == 0 && emptyDamage.right == 0);
    }
    f.window.port.updateRgn = 0;
  }
  void presentReset()
  {
    PresentFixture f;
    f.scroll(17);
    f.window.drawForFlush();
    LOKA_VERIFY(f.last().reasons() == 0);
    LOKA_VERIFY(f.last().viewports() == 0);
    LOKA_VERIFY(f.last().refusal() == TOOLBOX_PRESENT_NO_VIEWPORT_MOVED);
    f.window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_CHILD_DIRTY);
    f.controller.resetDebugStats();
    LOKA_VERIFY(f.lastMoved().viewports() == 0);
    f.window.flushInvalidate();
    LOKA_VERIFY(f.last().reasons() == 0);
    // The no-root early exit must consume its interval too.
    f.window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_CHILD_DIRTY);
    f.controller.rootNode_ = 0;
    f.window.flushInvalidate();
    f.controller.rootNode_ = &f.viewport;
    f.window.drawForFlush();
    LOKA_VERIFY(f.last().reasons() == 0);
  }
  void paintEarlyReturn(bool overflow)
  {
    PresentFixture f;
    f.scroll(16);
    LOKA_VERIFY(f.last().viewports() == 1);
    const Rect saved = f.window.port.portRect;
    if (overflow)
    {
      f.window.port.portRect.left = SHRT_MIN;
      f.window.port.portRect.right = SHRT_MAX;
    }
    else
      f.controller.rootNode_ = 0;
    f.window.drawForFlush();
    LOKA_VERIFY(f.last().viewports() == 0);
    LOKA_VERIFY(!f.last().paintFinished());
    LOKA_VERIFY(!f.last().firstRefusal().refused());
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_REFUSED);
    f.window.port.portRect = saved;
    f.controller.rootNode_ = &f.viewport;
  }
  void paintResetRootEarlyReturn()
  {
#ifdef NDEBUG
    PresentFixture f;
    // A distinct root clip makes an accidental overwrite observable after pop.
    LOKA_VERIFY(f.controller.projectionParentScopes_.resetRoot(f.window.window(), Frame(7, 9, 111, 123)));
    const ProjectionParentScope root = f.controller.projectionParentScopes_.current();
    ToolboxErasedPass::Guard erased(f.controller.erasedPass(), f.window.port.portRect);
    ToolboxPortErasePresenter presenter(f.window.port.portRect, ToolboxPortErasePresenter::COPY_ALLOWED);
    presenter.setErasedGuard(erased);
    toolbox_host::erasedRects.clear();
    LOKA_VERIFY(f.controller.projectionParentScopes_.pushClip(root));
    const ToolboxPresentExecuted result = ToolboxInputDoor::render(f.controller, &presenter);
    const bool popped = f.controller.projectionParentScopes_.pop();
    // Balance the deliberately leaked scope before checking the refused pass.
    LOKA_VERIFY(popped);
    LOKA_VERIFY(result == TOOLBOX_PRESENT_ERASED);
    const std::string text = ToolboxPaintResultText(f.last());
    std::fprintf(stderr, "[pin] resetRoot early-return under NDEBUG: %s\n", text.c_str());
    LOKA_VERIFY(text == "paint_result=refused rule=2 first=none site=- coverage=-");
    LOKA_VERIFY(f.controller.projectionParentScopes_.activeDepth() == 0);
    const ProjectionParentScope &after = f.controller.projectionParentScopes_.current();
    LOKA_VERIFY(after.nativeParent == root.nativeParent);
    LOKA_VERIFY(after.translationX == root.translationX && after.translationY == root.translationY);
    LOKA_VERIFY(after.clipRect == root.clipRect);
    LOKA_VERIFY(after.channel == root.channel);
    LOKA_VERIFY(toolbox_host::erasedRects.size() == 1);
    equal(toolbox_host::erasedRects.front(), f.window.port.portRect);
    LOKA_VERIFY(ToolboxInputDoor::render(f.controller, &presenter) == TOOLBOX_PRESENT_ERASED);
    LOKA_VERIFY(f.last().paintFinished());
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_CLEAN);
#else
    std::puts("[skip] resetRoot early-return pin requires NDEBUG (the assert precedes the return)");
#endif
  }
  template <ToolboxBlurKind K> void paintCaptureGate()
  {
    StaticFixture f;
    const Rect rect = {10, 10, 40, 110};
    ToolboxUnitLedger::UnitSeat row = {&f.stack, 1, rect, rect};
    ToolboxUnitLedger::FirstBlurUnits selection = {&row, &row};
    ToolboxBlurSnapshot<K> snapshot;
    snapshot.reconcile(selection);
    ToolboxErasedPass pass;
    ToolboxErasedPass::Guard guard(pass, rect);
    guard.noteErased(rect);
    const unsigned &captureCount = K == TOOLBOX_BLUR_FROZEN ? toolbox_host::staticCaptures : toolbox_host::bandCaptures;
    const unsigned requests = toolbox_host::invalidations;
    LOKA_VERIFY(snapshot.paint(f.window.window(), row, pass, false, toolbox_host::staticEligible) == BLUR_ABSENT);
    LOKA_VERIFY(captureCount == 0);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(snapshot) == ToolboxBlurSnapshot<K>::EMPTY);
    LOKA_VERIFY(snapshot.paint(f.window.window(), row, pass, true, toolbox_host::staticEligible) == BLUR_PICTURE);
    LOKA_VERIFY(captureCount == 1);
    LOKA_VERIFY(snapshot.paint(f.window.window(), row, pass, false, toolbox_host::staticEligible) == BLUR_PICTURE);
    LOKA_VERIFY(captureCount == 1);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(snapshot) == ToolboxBlurSnapshot<K>::READY);
    toolbox_host::staticCopySucceeds = false;
    LOKA_VERIFY(snapshot.paint(f.window.window(), row, pass, false, toolbox_host::staticEligible) == BLUR_PARTIAL);
    LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(snapshot) == ToolboxBlurSnapshot<K>::READY);
    toolbox_host::staticCopySucceeds = true;
    if (K == TOOLBOX_BLUR_LIVE)
    {
      toolbox_host::staticCaptureSucceeds = false;
      LOKA_VERIFY(snapshot.paint(f.window.window(), row, pass, true, toolbox_host::staticEligible) == BLUR_ABSENT);
      LOKA_VERIFY(!ToolboxBlurSnapshotInspection::hasPixels(snapshot));
      LOKA_VERIFY(ToolboxBlurSnapshotInspection::phase(snapshot) == ToolboxBlurSnapshot<K>::DISABLED);
      toolbox_host::staticCaptureSucceeds = true;
      const unsigned captures = captureCount;
      LOKA_VERIFY(snapshot.paint(f.window.window(), row, pass, true, toolbox_host::staticEligible) == BLUR_ABSENT);
      LOKA_VERIFY(captureCount == captures);
      --row.rect.bottom;
      snapshot.reconcile(selection);
      LOKA_VERIFY(snapshot.paint(f.window.window(), row, pass, true, toolbox_host::staticEligible) == BLUR_PICTURE);
    }
    LOKA_VERIFY(toolbox_host::invalidations == requests);
  }

  class RefusingPaintProbe : public Probe
  {
  public:
    bool refuses;
    RefusingPaintProbe(const char *name, short height)
        : Probe(name, height),
          refuses(true)
    {
    }
    virtual void render(IPlatformController *platform)
    {
      Probe::render(platform);
      if (this->refuses)
        LOKA_PAINT_REFUSE(ToolboxPaintRefusals(static_cast<ToolboxScenePlatformController *>(platform)),
                          TOOLBOX_PAINT_REFUSAL_PARTIAL_DRAW);
    }
  };
  void paintGroundGate(bool live, bool foreground)
  {
    RefusingPaintProbe *refusal = new RefusingPaintProbe("refusing-paint", foreground ? 30 : 70);
    StaticFixture f(foreground ? 0 : refusal, foreground ? refusal : 0);
    if (live)
      f.stack.props.unitGround = ZSTACK_UNIT_GROUND_EXP_BLUR;
    const unsigned &captures = live ? toolbox_host::bandCaptures : toolbox_host::staticCaptures;
    f.window.drawForFlush();
    LOKA_VERIFY(captures == (foreground ? 1u : 0u));
    LOKA_VERIFY(f.controller.debugStats_.lastPresentObservation.firstRefusal().reason
                == TOOLBOX_PAINT_REFUSAL_PARTIAL_DRAW);
    LOKA_VERIFY(f.controller.debugStats_.lastPresentObservation.eligibility() == TOOLBOX_PAINT_REFUSED);
    refusal->refuses = false;
    f.window.drawForFlush();
    LOKA_VERIFY(captures == (foreground && live ? 2u : 1u));
    LOKA_VERIFY(f.controller.debugStats_.lastPresentObservation.eligibility() == TOOLBOX_PAINT_CLEAN);
  }
  void paintConstructorRegion()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
    ToolboxScenePlatformController controller(&window);
    toolbox_host::refuseRegionAttempt = 0;
    Probe root("healthy", 30);
    controller.rootNode_ = &root;
    window.scenePlatformController_ = &controller;
    for (unsigned pass = 0; pass < 2; ++pass)
    {
      window.drawForFlush();
      LOKA_VERIFY(controller.debugStats_.lastPresentObservation.firstRefusal().reason
                  == TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
      LOKA_VERIFY(controller.debugStats_.lastPresentObservation.eligibility() == TOOLBOX_PAINT_REFUSED);
    }
    controller.rootNode_ = 0;
    window.scenePlatformController_ = 0;
  }

  void paintShellGrow()
  {
    PresentFixture f;
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_CLEAN);
    toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
    f.window.drawGrowBox();
    toolbox_host::refuseRegionAttempt = 0;
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_CLEAN);
    LOKA_VERIFY(f.controller.observation_.eligibility() == TOOLBOX_PAINT_REFUSED);
    f.scroll(16);
    LOKA_VERIFY(f.controller.debugStats_.lastPresentEntryEligibility == TOOLBOX_PAINT_REFUSED);
    LOKA_VERIFY(f.last().outsideRefusal().reason == TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_CLEAN);
  }
  void paintShellDirty(bool nested)
  {
    StaticFixture f;
    class DirectRoot : public Node
    {
    public:
      virtual void render(IPlatformController *) {}
    } direct;
    if (!nested)
      f.controller.rootNode_ = &direct;
    f.window.drawForFlush();
    LOKA_VERIFY(f.controller.debugStats_.lastPresentObservation.eligibility() == TOOLBOX_PAINT_CLEAN);
    if (!nested)
    {
      // An offscreen hit selects direct replay without a visible leaf obligation.
      const Rect offscreen = {1000, 1000, 1020, 1080};
      ToolboxScenePlatformController::CellHit hit = {offscreen, 0, 0, 0, 0};
      f.controller.installHit(hit);
    }
    const int renders = f.controller.debugStats_.totalRenderCalls;
    toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
    f.window.drawDirty(f.window.port.portRect);
    toolbox_host::refuseRegionAttempt = 0;
    LOKA_VERIFY(f.controller.debugStats_.totalRenderCalls == renders + (nested ? 1 : 0));
    LOKA_VERIFY(f.controller.debugStats_.lastPresentObservation.eligibility() == TOOLBOX_PAINT_CLEAN);
    LOKA_VERIFY(f.controller.observation_.eligibility() == TOOLBOX_PAINT_REFUSED);
    LOKA_VERIFY(f.controller.observation_.outsideRefusal().reason == TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
    f.controller.rootNode_ = &f.stack;
  }

  void paintEligibilityRules()
  {
    ToolboxPresentObservation observation;
    ToolboxSceneDebugStats stats;
    ToolboxScrollBarLedger ledger(1);
    LOKA_VERIFY(observation.eligibility() == TOOLBOX_PAINT_REFUSED);
    const Rect viewport = {0, 0, 100, 100};
    observation.noteReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    observation.noteViewportMove(viewport, viewport, 0, 8, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    observation.complete(0);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_PAINT_REFUSED);
    observation.reset();
    {
      ToolboxPresentObservation::Interval interval(observation, true, stats, ledger);
      observation.complete(0);
      observation.markPaintFinished();
    }
    LOKA_VERIFY(stats.lastPresentEntryEligibility == TOOLBOX_PAINT_REFUSED);
    LOKA_VERIFY(stats.lastPresentObservation.eligibility() == TOOLBOX_PAINT_CLEAN);
    LOKA_VERIFY(observation.eligibility() == TOOLBOX_PAINT_CLEAN);
    unsigned expectedSiteLine = 0;
    {
      ToolboxPresentObservation::Interval interval(observation, true, stats, ledger);
      observation.complete(0);
      expectedSiteLine = __LINE__ + 1;
      LOKA_PAINT_REFUSE(observation, TOOLBOX_PAINT_REFUSAL_PARTIAL_DRAW);
      LOKA_PAINT_REFUSE(observation, TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
      observation.markPaintFinished();
      observation.noteReason(TOOLBOX_FULL_DRAW_CHILD_DIRTY);
    }
    LOKA_VERIFY(stats.lastPresentEntryEligibility == TOOLBOX_PAINT_CLEAN);
#if defined(LOKA_DIAG) || defined(LOKA_RETRO68_DIAGNOSTICS)
    char suffix[96];
    std::sprintf(suffix, "ToolboxZStackUnitHostTests.cpp:%u", expectedSiteLine);
    const char *site = stats.lastPresentObservation.firstRefusal().site;
    LOKA_VERIFY(site && std::strlen(site) >= std::strlen(suffix));
    LOKA_VERIFY(std::strcmp(site + std::strlen(site) - std::strlen(suffix), suffix) == 0);
#else
    (void)expectedSiteLine;
    LOKA_VERIFY(stats.lastPresentObservation.firstRefusal().site == 0);
#endif
    LOKA_VERIFY(stats.lastPresentObservation.firstRefusal().reason == TOOLBOX_PAINT_REFUSAL_PARTIAL_DRAW);
    LOKA_VERIFY(stats.lastPresentObservation.eligibility() == TOOLBOX_PAINT_REFUSED);
    LOKA_VERIFY(observation.reasons() == (1U << TOOLBOX_FULL_DRAW_CHILD_DIRTY));
    LOKA_VERIFY(!observation.firstRefusal().refused());
    {
      ToolboxPresentObservation::Interval interval(observation, false, stats, ledger);
      observation.complete(0);
      observation.markPaintFinished();
    }
    LOKA_VERIFY(stats.lastPresentObservation.paintFinished());
    LOKA_VERIFY(stats.lastPresentObservation.eligibility() == TOOLBOX_PAINT_REFUSED);
    {
      ToolboxPresentObservation::Interval interval(observation, true, stats, ledger);
      observation.complete(0);
      observation.markPaintFinished();
    }
    LOKA_PAINT_REFUSE(observation, TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
    LOKA_VERIFY(stats.lastPresentObservation.eligibility() == TOOLBOX_PAINT_CLEAN);
    LOKA_VERIFY(observation.eligibility() == TOOLBOX_PAINT_REFUSED);
    {
      ToolboxPresentObservation::Interval interval(observation, true, stats, ledger);
    }
    LOKA_VERIFY(!stats.lastPresentObservation.paintFinished());
    LOKA_VERIFY(!stats.lastPresentObservation.firstRefusal().refused());
    LOKA_VERIFY(stats.lastPresentObservation.outsideRefusal().reason == TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
    LOKA_VERIFY(!observation.outsideRefusal().refused());
    LOKA_VERIFY(stats.lastPresentObservation.eligibility() == TOOLBOX_PAINT_REFUSED);
  }

  template <class Context> void translatedLeafPin(Context &context, PresentController &controller)
  {
    LayoutState initial = seat();
    initial.x = 20;
    initial.y = 100;
    initial.width = 60;
    initial.height = 20;
    const Frame origin(0, 0, 0, 0);
    ToolboxViewportContentObservation first(ToolboxExpectedMotion(&origin, origin), false);
    {
      ToolboxViewportContentObservation::Scope scope(controller.activeViewportContent_, first);
      context.layout(&controller, initial);
    }
    LOKA_VERIFY(first.complete().notTranslated == 1);
    ToolboxViewportContentObservation moved(ToolboxExpectedMotion(&origin, Frame(0, 16, 0, 0)), false);
    {
      ToolboxViewportContentObservation::Scope scope(controller.activeViewportContent_, moved);
      LayoutState next = seat();
      next.x = 20;
      next.y = 84;
      next.width = 60;
      next.height = 20;
      context.layout(&controller, next);
    }
    LOKA_VERIFY(moved.complete().notTranslated == 0);
    ToolboxViewportContentObservation resized(ToolboxExpectedMotion(&origin, origin), false);
    {
      ToolboxViewportContentObservation::Scope scope(controller.activeViewportContent_, resized);
      LayoutState next = seat();
      next.x = 20;
      next.y = 84;
      next.width = 61;
      next.height = 20;
      context.layout(&controller, next);
    }
    LOKA_VERIFY(resized.complete().notTranslated == 1);
  }
  LayoutState resumeSeat(short y = 100)
  {
    LayoutState state = seat();
    state.x = 20;
    state.y = y;
    state.width = 60;
    state.height = 20;
    return state;
  }
  template <class Context> unsigned resumeMove(Context &context, PresentController &controller)
  {
    const Frame origin(0, 0, 0, 0);
    ToolboxViewportContentObservation content(ToolboxExpectedMotion(&origin, Frame(0, 16, 0, 0)), false);
    ToolboxViewportContentObservation::Scope scope(controller.activeViewportContent_, content);
    LayoutState state = resumeSeat(84);
    context.layout(&controller, state);
    return content.complete().notTranslated;
  }
  void resumeTextInvalidation(const char *mode)
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    PresentController controller(&window);
    MutableState<String> value(String("before"));
    TextNode node((TextProps(&value)));
    ToolboxTextContext context(&node, &controller);
    LayoutState state = resumeSeat();
    context.layout(&controller, state);
    const Rect before = loka::testing::ToolboxTextContextAccess::rect(context);
    if (!std::strcmp(mode, "ResumeTextClear"))
    {
      controller.window_ = 0;
      context.repaint();
      controller.window_ = &window;
      const Rect cleared = loka::testing::ToolboxTextContextAccess::rect(context);
      LOKA_VERIFY(EmptyRect(&cleared));
      LOKA_VERIFY(controller.observation_.outsideRefusal().reason == TOOLBOX_PAINT_REFUSAL_MEASUREMENT);
    }
    else if (!std::strcmp(mode, "ResumeTextProjection"))
    {
      value.set(String(std::string(300, 'x')));
      loka::core::testing::failLokaAllocRaw("TextLineBreaker", "Table", 1);
      context.repaint();
      loka::core::testing::failLokaAllocRaw("TextLineBreaker", "Table", 0);
      const Rect retained = loka::testing::ToolboxTextContextAccess::rect(context);
      LOKA_VERIFY(EqualRect(&before, &retained));
      LOKA_VERIFY(controller.observation_.outsideRefusal().reason == TOOLBOX_PAINT_REFUSAL_OBLIGATION_UNMET);
    }
    else
      context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
    const unsigned mismatches = resumeMove(context, controller);
    std::fprintf(stderr, "[pin] %s not_translated=%u\n", mode, mismatches);
    LOKA_VERIFY(mismatches == 1);
    context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  }
  void resumeAttributedInvalidation(const char *mode)
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    PresentController controller(&window);
    AttributedTextNode node(AttributedTextProps(Styled(String(std::string(300, 'x')), TextStyle())));
    ToolboxAttributedTextContext context(&node, &controller);
    LayoutState state = resumeSeat();
    context.layout(&controller, state);
    if (!std::strcmp(mode, "ResumeAttributedMissing"))
    {
      State<AttributedString> *text = node.props.text_;
      node.props.text_ = 0;
      state = resumeSeat();
      LOKA_VERIFY(context.layout(&controller, state) == 0);
      node.props.text_ = text;
    }
    else if (!std::strcmp(mode, "ResumeAttributedFailure"))
    {
      state = resumeSeat();
      state.inputs = NODE_DIRTY_PROPS;
      loka::core::testing::failLokaAllocRaw("TextLineBreaker", "Table", 1);
      LOKA_VERIFY(context.layout(&controller, state) == 0);
      loka::core::testing::failLokaAllocRaw("TextLineBreaker", "Table", 0);
      LOKA_VERIFY(controller.observation_.outsideRefusal().reason == TOOLBOX_PAINT_REFUSAL_OBLIGATION_UNMET);
    }
    else
      context.onPropsApplied();
    const unsigned mismatches = resumeMove(context, controller);
    std::fprintf(stderr, "[pin] %s not_translated=%u\n", mode, mismatches);
    LOKA_VERIFY(mismatches == 1);
    context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  }
  void resumeButtonInvalidation()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    PresentController controller(&window);
    ButtonNode node(Button("button").props);
    ToolboxButtonContext context(&node, &controller);
    LayoutState state = resumeSeat();
    context.layout(&controller, state);
    controller.setButtonNodeForTesting(context, 0);
    state = resumeSeat();
    LOKA_VERIFY(context.layout(&controller, state) == 0);
    controller.setButtonNodeForTesting(context, &node);
    LOKA_VERIFY(resumeMove(context, controller) == 1);
    context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  }
  void resumeTextEdge()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    PresentController controller(&window);
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 102)));
    ProjectionParentScope clip(window.window(), 0, 0, Frame(0, 0, 300, 102));
    ProjectionClipScopeGuard guard(controller.projectionParentScopes_, clip);
    LOKA_VERIFY(guard.isActive());
    TextNode node(TextProps("crossing"));
    ToolboxTextContext context(&node, &controller);
    LayoutState state = resumeSeat();
    context.layout(&controller, state);
    const Rect before = loka::testing::ToolboxTextContextAccess::rect(context);
    const Rect clipped = loka::testing::ToolboxTextContextAccess::paintRect(context);
    std::fprintf(stderr, "[pin] edge full=%d,%d paint=%d,%d\n", before.top, before.bottom, clipped.top, clipped.bottom);
    LOKA_VERIFY(before.top == 100 && before.bottom > 102 && clipped.bottom == 102);
    LOKA_VERIFY(resumeMove(context, controller) == 0);
    const Rect after = loka::testing::ToolboxTextContextAccess::rect(context);
    LOKA_VERIFY(after.top == before.top - 16 && after.bottom == before.bottom - 16);
    context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  }
  ToolboxBaselineStatus resumeCertificate(ToolboxScrollBarLedger::ViewportScrollBarBinding &row)
  {
    return row.presented.evaluate(row.placedOrigin, row.contentRect, row.copyDomain);
  }
  void resumeEnclosingClip()
  {
    for (unsigned clipped = 0; clipped != 2; ++clipped)
    {
      PresentFixture f(false, 0, 0, clipped != 0, 200);
      f.scroll(16);
      LOKA_VERIFY(f.lastMoved().enclosingClip() == (clipped != 0));
      LOKA_VERIFY(f.lastMoved().notTranslated() == 0);
      LOKA_VERIFY(f.lastMoved().baseline() == TOOLBOX_BASELINE_VALID);
      LOKA_VERIFY(f.lastMoved().refusal() == (clipped ? TOOLBOX_PRESENT_ENCLOSING_CLIP : TOOLBOX_PRESENT_ADMITTED));
    }
  }
  void resumePortCertificate(bool absent)
  {
    PresentFixture f(false, 0, 0, false, 400);
    f.window.port.portRect.bottom = 300;
    f.window.answersPort = !absent;
    f.scroll(0);
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_CLEAN);
    const Rect content = f.controller.viewportScroll().contentRect;
    Rect domain;
    LOKA_VERIFY(f.controller.viewportScroll().copyDomain.query(domain) == !absent);
    if (!absent)
      LOKA_VERIFY(domain.bottom == 300 && content.bottom > 320);
    LOKA_VERIFY(resumeCertificate(f.controller.viewportScroll())
                == (absent ? TOOLBOX_BASELINE_NONE : TOOLBOX_BASELINE_VALID));
    if (!absent)
      f.window.port.portRect.bottom = 320;
    f.scroll(16);
    LOKA_VERIFY(EqualRect(&content, &f.controller.viewportScroll().contentRect));
    LOKA_VERIFY(f.lastMoved().baseline() == (absent ? TOOLBOX_BASELINE_NONE : TOOLBOX_BASELINE_STALE));
    LOKA_VERIFY(f.lastMoved().refusal() == TOOLBOX_PRESENT_NO_PRESENTED_BASELINE);
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_CLEAN);
    LOKA_VERIFY(resumeCertificate(f.controller.viewportScroll())
                == (absent ? TOOLBOX_BASELINE_NONE : TOOLBOX_BASELINE_VALID));
  }
  class ResumePaintText : public TextNode
  {
  public:
    bool refusePaint;
    explicit ResumePaintText()
        : TextNode(TextProps("content")),
          refusePaint(false)
    {
    }
    virtual void render(IPlatformController *platform)
    {
      TextNode::render(platform);
      if (this->refusePaint)
        LOKA_PAINT_REFUSE(*static_cast<ToolboxScenePlatformController *>(platform), TOOLBOX_PAINT_REFUSAL_PARTIAL_DRAW);
    }
  };
  void resumeCertificateABC()
  {
    BoxNode *box = new BoxNode(Box().size(180, 600).props);
    ResumePaintText *text = new ResumePaintText;
    box->addChild(text);
    PresentFixture f(false, 0, box);
    LOKA_VERIFY(resumeCertificate(f.controller.viewportScroll()) == TOOLBOX_BASELINE_VALID);
    text->refusePaint = true;
    f.scroll(16);
    LOKA_VERIFY(f.lastMoved().baseline() == TOOLBOX_BASELINE_VALID);
    LOKA_VERIFY(f.last().eligibility() == TOOLBOX_PAINT_REFUSED);
    LOKA_VERIFY(resumeCertificate(f.controller.viewportScroll()) == TOOLBOX_BASELINE_NONE);
    text->refusePaint = false;
    f.scroll(32);
    LOKA_VERIFY(f.lastMoved().baseline() == TOOLBOX_BASELINE_NONE);
    LOKA_VERIFY(f.lastMoved().refusal() == TOOLBOX_PRESENT_REASONS_BEYOND_LAYOUT);
    LOKA_VERIFY(resumeCertificate(f.controller.viewportScroll()) == TOOLBOX_BASELINE_VALID);
  }
  void resumeSiblings(bool paintFailure)
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    PresentController controller(&window);
    LOKA_VERIFY(RegisterToolboxBuiltInSupport(controller));
    LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(controller.gapLayoutRegistry));
    MutableState<Frame> origins[2];
    NodeState<Frame> states[2] = {NodeState<Frame>(&origins[0], 0), NodeState<Frame>(&origins[1], 0)};
    StackNode column(Column().gap(0).props);
    Probe *probe = 0;
    ResumePaintText *text = 0;
    for (unsigned i = 0; i != 2; ++i)
    {
      BoxNode *box = new BoxNode(Box().size(180, 100).props);
      ScrollViewNode *scroll = new ScrollViewNode(ScrollViewProps(states[i]));
      BoxNode *content = new BoxNode(Box().size(180, 600).props);
      if (i && !paintFailure)
      {
        probe = new Probe("short range", 600);
        content->addChild(probe);
      }
      else
      {
        ResumePaintText *child = new ResumePaintText;
        content->addChild(child);
        if (i)
          text = child;
      }
      scroll->addChild(content);
      box->addChild(scroll);
      column.addChild(box);
    }
    controller.rootNode_ = &column;
    window.scenePlatformController_ = &controller;
    window.requestInvalidate();
    window.flushInvalidate();
    LOKA_VERIFY(resumeCertificate(controller.viewportScroll(0)) == TOOLBOX_BASELINE_VALID);
    LOKA_VERIFY(resumeCertificate(controller.viewportScroll(1)) == TOOLBOX_BASELINE_VALID);
    if (probe)
      probe->refuse = true;
    if (text)
      text->refusePaint = true;
    origins[0].set(Frame(0, 16, 0, 0));
    origins[1].set(Frame(0, 16, 0, 0));
    window.requestInvalidateWithReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    window.flushInvalidate();
    const ToolboxPresentObservation &last = controller.debugStatsForTesting().lastPresentObservation;
    std::fprintf(stderr,
                 "[pin] sibling paint=%u eligibility=%u used=%u,%u certificates=%u,%u baseline=%u\n",
                 paintFailure,
                 last.eligibility(),
                 controller.viewportScroll(0).usedThisFrame,
                 controller.viewportScroll(1).usedThisFrame,
                 resumeCertificate(controller.viewportScroll(0)),
                 resumeCertificate(controller.viewportScroll(1)),
                 last.baseline());
    // A refused layout has no render obligation receipt; renderScrollView refuses the pass.
    LOKA_VERIFY(last.eligibility() == TOOLBOX_PAINT_REFUSED);
    LOKA_VERIFY(last.firstRefusal().reason
                == (paintFailure ? TOOLBOX_PAINT_REFUSAL_PARTIAL_DRAW : TOOLBOX_PAINT_REFUSAL_OBLIGATION_UNMET));
    LOKA_VERIFY(controller.viewportScroll(0).usedThisFrame);
    LOKA_VERIFY(controller.viewportScroll(1).usedThisFrame == paintFailure);
    LOKA_VERIFY(resumeCertificate(controller.viewportScroll(0)) == TOOLBOX_BASELINE_NONE);
    LOKA_VERIFY(resumeCertificate(controller.viewportScroll(1)) == TOOLBOX_BASELINE_NONE);
    LOKA_VERIFY(last.baseline() == TOOLBOX_BASELINE_VALID);
    controller.rootNode_ = 0;
    window.scenePlatformController_ = 0;
    controller.clearControls();
  }
  /** Run the real ColumnLayout repair/band walk with real Text placement doors.
      The callback adds one unannounced extent unit to trigger height repair. */
  struct ResumeColumn
  {
    ToolboxWindow window;
    HostPortScope port;
    PresentController controller;
    StackNode column;
    loka::app::layout::StackSpans spans;
    unsigned firstVisits;
    unsigned firstMismatch[4];
    bool grow;
    ResumeColumn()
        : port(window.window()),
          controller(&window),
          column(Column().gap(0).props),
          firstVisits(0),
          grow(false)
    {
      for (unsigned i = 0; i != 2; ++i)
      {
        TextNode *text = new TextNode(TextProps("band leaf"));
        text->setContext(new ToolboxTextContext(text, &controller));
        column.addChild(text);
      }
      LayoutState state = resumeSeat();
      loka::app::layout::computeColumnLayoutResultY(&column, state, this, visit, 0, 0, 0, &spans);
      LOKA_VERIFY(spans.valid());
    }
    ~ResumeColumn()
    {
      controller.releaseNodeContexts(&column);
    }
    static int visit(void *opaque, Node *node, const LayoutState &seat)
    {
      ResumeColumn &self = *static_cast<ResumeColumn *>(opaque);
      ToolboxViewportContentObservation *content = self.controller.activeViewportContent_;
      const unsigned before = content ? content->complete().notTranslated : 0;
      LayoutState state = seat;
      node->getContext()->layout(&self.controller, state);
      if (node == self.column.childrenHead())
      {
        if (content)
        {
          LOKA_VERIFY(self.firstVisits < 4);
          self.firstMismatch[self.firstVisits++] = content->complete().notTranslated - before;
        }
        if (self.grow)
          ++state.y;
      }
      return state.y;
    }
    unsigned move(int oldY, int newY, unsigned first, unsigned count)
    {
      firstVisits = 0;
      const Frame oldOrigin(0, oldY, 0, 0);
      ToolboxViewportContentObservation content(ToolboxExpectedMotion(&oldOrigin, Frame(0, newY, 0, 0)), false);
      ToolboxViewportContentObservation::Scope observation(controller.activeViewportContent_, content);
      LayoutState state = resumeSeat(static_cast<short>(100 - newY));
      loka::app::layout::LazyWindow range;
      range.first = first;
      range.count = count;
      loka::app::layout::computeColumnLayoutResultY(&column, state, this, visit, 0, 0, &range, &spans);
      return content.complete().notTranslated;
    }
  };
  class ResumeBandText : public TextNode
  {
  public:
    unsigned visits, mismatches;
    ResumeBandText()
        : TextNode(TextProps("leaving band")),
          visits(0),
          mismatches(0)
    {
    }
    virtual short layoutProjected(IPlatformController *platform, LayoutState &state)
    {
      ToolboxViewportContentObservation *content =
          static_cast<ToolboxScenePlatformController *>(platform)->activeViewportContent_;
      LOKA_VERIFY(content);
      const unsigned before = content->complete().notTranslated;
      const short result = TextNode::layoutProjected(platform, state);
      ++this->visits;
      this->mismatches += content->complete().notTranslated - before;
      return result;
    }
  };
  void resumeViewportBandRevisit()
  {
    StackNode *column = new StackNode(Column().gap(36).props);
    ResumeBandText *leaf = new ResumeBandText;
    for (unsigned i = 0; i != 20; ++i)
    {
      column->addChild(i ? new TextNode(TextProps("band sibling")) : leaf);
    }
    PresentFixture f(false, 0, column, false, 100);
    ToolboxTextContext &context = *static_cast<ToolboxTextContext *>(leaf->getContext());
    const Rect initial = loka::testing::ToolboxTextContextAccess::rect(context);
    const int origins[] = {120, 240, 120, 0};
    const unsigned mismatches[] = {0, 2, 0, 0};
    Rect leaving;
    for (unsigned i = 0; i != 4; ++i)
    {
      leaf->visits = leaf->mismatches = 0;
      f.viewport.requeueLayoutInputs(NODE_DIRTY_LAYOUT);
      f.scroll(origins[i]);
      LOKA_VERIFY(f.controller.scrollSpans() && f.controller.scrollSpans()->valid());
      const Rect placed = loka::testing::ToolboxTextContextAccess::rect(context);
      std::fprintf(stderr,
                   "[pin] viewport band origin=%d placedTop=%d not_translated=%u\n",
                   origins[i],
                   placed.top,
                   f.lastMoved().notTranslated());
      LOKA_VERIFY(f.lastMoved().notTranslated() == mismatches[i]);
      LOKA_VERIFY(f.lastMoved().refusal()
                  == (mismatches[i] ? TOOLBOX_PRESENT_NOT_TRANSLATED : TOOLBOX_PRESENT_REPAIR_TOO_LARGE));
      LOKA_VERIFY(leaf->mismatches == 0);
      LOKA_VERIFY(leaf->visits == ((i == 0 || i == 3) ? 1u : 0u));
      if (i == 0)
      {
        leaving = placed;
        LOKA_VERIFY(placed.top == initial.top - 120);
      }
      else if (i < 3)
        LOKA_VERIFY(EqualRect(&placed, &leaving));
      else
        LOKA_VERIFY(EqualRect(&placed, &initial));
    }
  }
  void resumeColumn(bool repair)
  {
    ResumeColumn f;
    if (repair)
    {
      f.grow = true;
      const unsigned mismatches = f.move(0, 16, 0, 1);
      std::fprintf(stderr,
                   "[pin] height repair first visits=%u mismatch=%u,%u total=%u\n",
                   f.firstVisits,
                   f.firstMismatch[0],
                   f.firstMismatch[1],
                   mismatches);
      LOKA_VERIFY(f.firstVisits == 2 && f.firstMismatch[0] == 0 && f.firstMismatch[1] == 1);
      LOKA_VERIFY(mismatches == 2); // The following leaf also moved by the repaired extra unit.
    }
    else
    {
      LOKA_VERIFY(f.move(0, 40, 0, 1) == 0);
      f.move(40, 80, 1, 1);
      LOKA_VERIFY(f.firstVisits == 0);
      LOKA_VERIFY(f.move(80, 40, 0, 1) == 1);
      LOKA_VERIFY(f.firstVisits == 1 && f.firstMismatch[0] == 1);
      LOKA_VERIFY(f.move(40, 0, 0, 1) == 0);
      LOKA_VERIFY(f.firstVisits == 1 && f.firstMismatch[0] == 0);
    }
  }
  void resumeShow()
  {
    PresentLiveFixture<3> f;
    {
      StateTrackerGuard transaction(f.root->tracker());
      f.root->shown.set(false);
    }
    f.draw();
    {
      StateTrackerGuard transaction(f.root->tracker());
      f.root->shown.set(true);
      f.root->viewport.set(Frame(0, 16, 0, 0));
    }
    f.draw();
    std::fprintf(stderr,
                 "[pin] Show reveal not_translated=%u baseline=%s refusal=%s\n",
                 f.last().notTranslated(),
                 ToolboxBaselineStatusName(f.last().baseline()),
                 ToolboxPresentRefusalName(f.last().refusal()));
    LOKA_VERIFY(f.last().notTranslated() >= 1);
  }
  void runResumePins(const char *mode)
  {
    if (!std::strcmp(mode, "ResumeTextClear") || !std::strcmp(mode, "ResumeTextProjection")
        || !std::strcmp(mode, "ResumeBaseDetach"))
      resumeTextInvalidation(mode);
    else if (!std::strncmp(mode, "ResumeAttributed", 16))
      resumeAttributedInvalidation(mode);
    else if (!std::strcmp(mode, "ResumeButtonNull"))
      resumeButtonInvalidation();
    else if (!std::strcmp(mode, "ResumeTextEdge"))
      resumeTextEdge();
    else if (!std::strcmp(mode, "ResumeEnclosing"))
      resumeEnclosingClip();
    else if (!std::strcmp(mode, "ResumePortAbsent"))
      resumePortCertificate(true);
    else if (!std::strcmp(mode, "ResumePortResize"))
      resumePortCertificate(false);
    else if (!std::strcmp(mode, "ResumeCertificateABC"))
      resumeCertificateABC();
    else if (!std::strcmp(mode, "ResumeSiblingShortRange"))
      resumeSiblings(false);
    else if (!std::strcmp(mode, "ResumeSiblingPaint"))
      resumeSiblings(true);
    else if (!std::strcmp(mode, "ResumeColumnRepair"))
      resumeColumn(true);
    else if (!std::strcmp(mode, "ResumeViewportBandRevisit"))
      resumeViewportBandRevisit();
    else if (!std::strcmp(mode, "ResumeBandRevisit"))
      resumeColumn(false);
    else if (!std::strcmp(mode, "ResumeShow"))
      resumeShow();
    else
      LOKA_VERIFY(false && "unknown resume pin");
  }

  void actualLeafPlacementPins()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    PresentController controller(&window);
    TextNode text(TextProps("text"));
    ToolboxTextContext textContext(&text, &controller);
    translatedLeafPin(textContext, controller);
    const Rect textRect = loka::testing::ToolboxTextContextAccess::rect(textContext);
    textContext.updateRect(textRect, textRect.left, loka::testing::ToolboxTextContextAccess::baseline(textContext) + 1);
    const Frame origin(0, 0, 0, 0);
    ToolboxViewportContentObservation anchor(ToolboxExpectedMotion(&origin, origin), false);
    {
      ToolboxViewportContentObservation::Scope scope(controller.activeViewportContent_, anchor);
      LayoutState next = seat();
      next.x = 20;
      next.y = 84;
      next.width = 61;
      next.height = 20;
      textContext.layout(&controller, next);
    }
    LOKA_VERIFY(anchor.complete().notTranslated == 1);
    LayoutState naturalText = seat();
    naturalText.x = 20;
    naturalText.y = 100;
    naturalText.width = 0;
    textContext.layout(&controller, naturalText);
    ToolboxTextContext fresh(&text, &controller);
    const Rect naturalRect = loka::testing::ToolboxTextContextAccess::rect(textContext);
    fresh.updateRect(naturalRect, naturalRect.left, loka::testing::ToolboxTextContextAccess::baseline(textContext));
    ToolboxViewportContentObservation firstEqual(ToolboxExpectedMotion(&origin, origin), false);
    {
      ToolboxViewportContentObservation::Scope scope(controller.activeViewportContent_, firstEqual);
      LayoutState next = seat();
      next.x = 20;
      next.y = 100;
      next.width = 0;
      fresh.layout(&controller, next);
    }
    LOKA_VERIFY(firstEqual.complete().notTranslated == 1);
    fresh.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    textContext.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    ButtonNode button(Button("button").props);
    ToolboxButtonContext buttonContext(&button, &controller);
    translatedLeafPin(buttonContext, controller);
    buttonContext.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    CardBandNode band((CardBandProps(CARD_BAND_TOP)));
    ToolboxCardBandContext bandContext(&band, &controller);
    translatedLeafPin(bandContext, controller);
    bandContext.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    AttributedTextNode attributed(AttributedTextProps(Styled(String(std::string(300, 'x')), TextStyle())));
    ToolboxAttributedTextContext attributedContext(&attributed, &controller);
    translatedLeafPin(attributedContext, controller);
    LayoutState intrinsic = seat();
    intrinsic.x = 20;
    intrinsic.y = 84;
    intrinsic.width = 0;
    const short natural = attributedContext.layout(&controller, intrinsic);
    LOKA_VERIFY(natural > 0);
    ToolboxViewportContentObservation constraint(ToolboxExpectedMotion(&origin, origin), false);
    {
      ToolboxViewportContentObservation::Scope scope(controller.activeViewportContent_, constraint);
      LayoutState constrained = seat();
      constrained.x = 20;
      constrained.y = 84;
      constrained.width = natural;
      LOKA_VERIFY(attributedContext.layout(&controller, constrained) == natural);
    }
    LOKA_VERIFY(constraint.complete().notTranslated == 1);
    attributedContext.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  }

  void placementObservationPins()
  {
    std::fprintf(stderr,
                 "[pin] sizes row=%lu projected=%lu text=%lu\n",
                 static_cast<unsigned long>(sizeof(ToolboxScrollBarLedger::ViewportScrollBarBinding)),
                 static_cast<unsigned long>(sizeof(ToolboxProjectedNodeContext)),
                 static_cast<unsigned long>(sizeof(ToolboxTextContext)));
    const Frame oldOrigin(0, 0, 0, 0);
    const ToolboxExpectedMotion motion(&oldOrigin, Frame(0, 16, 0, 0));
    const ToolboxLeafGeometry before = {{100, 20, 120, 80}, {116, 20}, 60};
    const ToolboxLeafGeometry after = {{84, 20, 104, 80}, {100, 20}, 60};
    LOKA_VERIFY(motion.pixelDelta.v == -16 && motion.pixelDelta.h == 0);
    LOKA_VERIFY(before.translated(motion.pixelDelta).equals(after));
    ToolboxLeafGeometry anchorOnly = after;
    ++anchorOnly.anchor.v;
    LOKA_VERIFY(!before.translated(motion.pixelDelta).equals(anchorOnly));
    ToolboxPlacementValidity validity;
    LOKA_VERIFY(!validity.present());
    validity.complete();
    LOKA_VERIFY(validity.present());
    validity.invalidate();
    LOKA_VERIFY(!validity.present());

    PresentFixture translated;
    translated.scroll(16);
    LOKA_VERIFY(translated.last().notTranslated() == 0);
    LOKA_VERIFY(translated.last().baseline() == TOOLBOX_BASELINE_VALID);
    LOKA_VERIFY(!translated.last().enclosingClip());
    LOKA_VERIFY(translated.last().refusal() == TOOLBOX_PRESENT_ADMITTED);
    {
      ToolboxPresentObservation::Interval failed(translated.controller.observation_,
                                                 true,
                                                 translated.controller.debugStats_,
                                                 translated.controller.scrollBarLedger_);
      translated.controller.observation_.complete(0);
      LOKA_PAINT_REFUSE(translated.controller.observation_, TOOLBOX_PAINT_REFUSAL_PARTIAL_DRAW);
      translated.controller.observation_.markPaintFinished();
    }
    translated.scroll(32);
    LOKA_VERIFY(translated.last().baseline() == TOOLBOX_BASELINE_NONE);
    LOKA_VERIFY(translated.last().refusal() == TOOLBOX_PRESENT_PAINT_REFUSED);
    translated.scroll(48);
    LOKA_VERIFY(translated.last().baseline() == TOOLBOX_BASELINE_VALID);
    LOKA_VERIFY(translated.last().notTranslated() == 0);

    ToolboxScrollBarLedger::ViewportScrollBarBinding &row = translated.controller.viewportScroll();
    LOKA_VERIFY(row.presented.evaluate(row.placedOrigin, row.contentRect, row.copyDomain) == TOOLBOX_BASELINE_VALID);
    LOKA_PAINT_REFUSE(translated.controller.observation_, TOOLBOX_PAINT_REFUSAL_PARTIAL_DRAW);
    LOKA_VERIFY(row.presented.evaluate(row.placedOrigin, row.contentRect, row.copyDomain) == TOOLBOX_BASELINE_VALID);
    row.usedThisFrame = false;
    translated.controller.scrollBarLedger_.settlePresented(TOOLBOX_PAINT_CLEAN);
    LOKA_VERIFY(row.presented.evaluate(row.placedOrigin, row.contentRect, row.copyDomain) == TOOLBOX_BASELINE_NONE);
    row.usedThisFrame = true;
    row.copyDomain = ToolboxOptionalRect();
    translated.controller.scrollBarLedger_.settlePresented(TOOLBOX_PAINT_CLEAN);
    LOKA_VERIFY(row.presented.evaluate(row.placedOrigin, row.contentRect, row.copyDomain) == TOOLBOX_BASELINE_NONE);

    const Rect content = {0, 0, 400, 200};
    const Rect domain = {0, 0, 300, 200};
    const Rect resized = {0, 0, 320, 200};
    const ToolboxViewportCertificate certificate(oldOrigin, content, domain);
    LOKA_VERIFY(certificate.evaluate(oldOrigin, content, ToolboxOptionalRect(domain)) == TOOLBOX_BASELINE_VALID);
    LOKA_VERIFY(certificate.evaluate(oldOrigin, content, ToolboxOptionalRect(resized)) == TOOLBOX_BASELINE_STALE);
    LOKA_VERIFY(certificate.evaluate(oldOrigin, resized, ToolboxOptionalRect(domain)) == TOOLBOX_BASELINE_STALE);
    LOKA_VERIFY(certificate.evaluate(Frame(0, 16, 0, 0), content, ToolboxOptionalRect(domain))
                == TOOLBOX_BASELINE_STALE);
    LOKA_VERIFY(certificate.evaluate(oldOrigin, content, ToolboxOptionalRect()) == TOOLBOX_BASELINE_STALE);
    LOKA_VERIFY(ToolboxViewportCertificate().evaluate(oldOrigin, content, ToolboxOptionalRect(domain))
                == TOOLBOX_BASELINE_NONE);

    ToolboxClipBoxContext clip;
    clip.setPlacement(ToolboxClipPlacement(before.rect));
    ToolboxViewportContentObservation clipping(motion, false);
    clip.setPlacement(ToolboxClipPlacement(after.rect), &clipping);
    LOKA_VERIFY(clipping.complete().notTranslated == 0);
    clip.refusePlacement();
    clip.setPlacement(ToolboxClipPlacement(after.rect), &clipping);
    LOKA_VERIFY(clipping.complete().notTranslated == 1);
    clip.setPlacement(ToolboxClipPlacement());
    ToolboxViewportContentObservation emptyClip(motion, false);
    clip.setPlacement(ToolboxClipPlacement(), &emptyClip);
    LOKA_VERIFY(emptyClip.complete().notTranslated == 0);

    ToolboxPresentObservation observation;
    ToolboxSceneDebugStats stats;
    ToolboxScrollBarLedger ledger(1);
    {
      ToolboxPresentObservation::Interval warm(observation, true, stats, ledger);
      observation.complete(0);
      observation.markPaintFinished();
    }
    for (unsigned gate = 0; gate < 4; ++gate)
    {
      observation.reset();
      observation.noteReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
      ToolboxViewportContentObservation contentObservation(motion, true);
      if (gate == 0)
        contentObservation.noteUnsupportedKind();
      if (gate < 2)
        contentObservation.noteNotTranslated();
      observation.noteViewportMove(content,
                                   content,
                                   0,
                                   16,
                                   contentObservation.complete(),
                                   gate < 3 ? TOOLBOX_BASELINE_NONE : TOOLBOX_BASELINE_VALID);
      observation.complete(0);
      LOKA_VERIFY(observation.notTranslated() == (gate < 2 ? 1U : 0U));
      LOKA_VERIFY(observation.enclosingClip());
      LOKA_VERIFY(observation.baseline() == (gate < 3 ? TOOLBOX_BASELINE_NONE : TOOLBOX_BASELINE_VALID));
      LOKA_VERIFY(observation.refusal()
                  == (gate == 0   ? TOOLBOX_PRESENT_UNSUPPORTED_KIND
                      : gate == 1 ? TOOLBOX_PRESENT_NOT_TRANSLATED
                      : gate == 2 ? TOOLBOX_PRESENT_NO_PRESENTED_BASELINE
                                  : TOOLBOX_PRESENT_ENCLOSING_CLIP));
    }
  }

  void presentOrder()
  {
    actualLeafPlacementPins();
    placementObservationPins();
    const Rect viewport = {10, 10, 100, 100};
    const Rect outside = {0, 0, 200, 200};
    ToolboxPresentObservation observation;
    ToolboxSceneDebugStats warmStats;
    ToolboxScrollBarLedger ledger(1);
    {
      ToolboxPresentObservation::Interval warm(observation, true, warmStats, ledger);
      observation.complete(0);
      observation.markPaintFinished();
    }
    observation.noteReason(TOOLBOX_FULL_DRAW_UNKNOWN);
    observation.noteDamage(outside);
    observation.complete(1);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_NO_VIEWPORT_MOVED);
    observation.reset();
    observation.noteViewportMove(viewport, viewport, 2, 3, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    observation.noteViewportMove(viewport, viewport, 0, 4, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    observation.complete(1);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_HORIZONTAL_MOVE);
    observation.reset();
    observation.noteViewportMove(viewport, viewport, 2, 3, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    observation.complete(1);
    LOKA_VERIFY(observation.viewports() == 1);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_HORIZONTAL_MOVE);
    observation.reset();
    observation.noteViewportMove(viewport, viewport, 0, 3, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    observation.complete(1);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_REASONS_BEYOND_LAYOUT);
    observation.reset();
    observation.noteViewportMove(viewport, viewport, 0, 3, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    observation.noteReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    observation.noteDamage(outside);
    observation.complete(1);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_DAMAGE_OUTSIDE_VIEWPORT);
    observation.reset();
    observation.noteReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    observation.noteReason(TOOLBOX_FULL_DRAW_VIEWPORT_INPUT);
    observation.noteViewportMove(viewport, viewport, 0, 3, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    observation.complete(0);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_NO_SUPPRESSION_CAPABILITY);
    observation.reset();
    observation.noteReason(TOOLBOX_FULL_DRAW_VIEWPORT_INPUT);
    observation.complete(0);
    // No movement precedes the reason gate, even for an admitted input reason.
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_NO_VIEWPORT_MOVED);
    observation.noteViewportMove(viewport, viewport, 0, 3, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    observation.complete(0);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_NO_SUPPRESSION_CAPABILITY);
    observation.reset();
    observation.noteReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
    observation.noteReason(TOOLBOX_FULL_DRAW_VIEWPORT_INPUT);
    observation.noteReason(TOOLBOX_FULL_DRAW_TEXT_RELAYOUT);
    observation.noteViewportMove(viewport, viewport, 0, 3, ToolboxViewportContentResult(), TOOLBOX_BASELINE_VALID);
    observation.complete(0);
    LOKA_VERIFY(observation.refusal() == TOOLBOX_PRESENT_REASONS_BEYOND_LAYOUT);
    // Each later refusal remains present while the earlier one wins.
    for (unsigned gate = 0; gate < 4; ++gate)
    {
      observation.reset();
      observation.noteReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
      ToolboxSceneDebugStats stats;
      ToolboxScrollBarLedger ledger(1);
      ToolboxPresentObservation::Interval interval(observation, true, stats, ledger);
      ToolboxViewportContentObservation content(ToolboxExpectedMotion(0, Frame()), false);
      if (gate == 0)
        content.noteContentInputs();
      if (gate < 2)
        observation.noteReason(TOOLBOX_FULL_DRAW_CHILD_DIRTY);
      if (gate < 3)
        content.noteUnsupportedKind();
      content.notePhaseBound();
      observation.noteViewportMove(viewport, viewport, 0, 3, content.complete(), TOOLBOX_BASELINE_VALID);
      observation.noteDamage(outside);
      observation.complete(1);
      LOKA_VERIFY(observation.refusal()
                  == (gate == 0   ? TOOLBOX_PRESENT_CONTENT_INPUTS
                      : gate == 1 ? TOOLBOX_PRESENT_REQUESTS_DURING_WALK
                      : gate == 2 ? TOOLBOX_PRESENT_UNSUPPORTED_KIND
                                  : TOOLBOX_PRESENT_DITHER_PHASE));
      LOKA_VERIFY(observation.reasons() == (1U << TOOLBOX_FULL_DRAW_LAYOUT_DIRTY));
      LOKA_VERIFY(observation.walkReasonNames() == (gate < 2 ? "child_dirty" : "none"));
      observation.markPaintFinished();
    }
    LOKA_VERIFY(observation.contentInputs() == 0 && observation.unsupportedKinds() == 0);
    LOKA_VERIFY(observation.walkReasons() == 0);
    LOKA_VERIFY(observation.phaseBound() == 0);
    observation.reset();
    {
      ToolboxSceneDebugStats stats;
      ToolboxScrollBarLedger ledger(1);
      ToolboxPresentObservation::Interval interval(observation, true, stats, ledger);
      observation.noteReason(TOOLBOX_FULL_DRAW_LAYOUT_DIRTY);
      observation.complete(0);
      observation.noteReason(TOOLBOX_FULL_DRAW_CHILD_DIRTY);
    }
    observation.complete(0);
    LOKA_VERIFY(observation.reasons() == (1U << TOOLBOX_FULL_DRAW_CHILD_DIRTY));
  }
  void clippedUnitExtent()
  {
    ToolboxWindow window;
    ToolboxScenePlatformController controller(&window);
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 10));
    stack.addChild(new Probe("offscreen-unit", 40));
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 300)));
    ProjectionParentScope viewport(window.window(), 0, 0, Frame(0, 100, 100, 100));
    ProjectionViewportScopeGuard guard(controller.projectionParentScopes_, viewport);
    LayoutState state = seat();
    LayoutNode(&stack, state, &controller, 0);
    LOKA_VERIFY(controller.unitLedger_.mark() == 0);
    LOKA_VERIFY(state.y == 60);
  }
  void rootOverflowRepro()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(controller.gapLayoutRegistry));
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 70));
    StackNode *column = new StackNode(Column().gap(0).props);
    column->addChild(new Probe("first", 10));
    column->addChild(new BoxNode(Box().size(100, SHRT_MAX).props));
    column->addChild(new Probe("after-refusal", 40));
    stack.addChild(column);
    LayoutState state = seat();
    LayoutNode(&stack, state, &controller, 0);
    LOKA_VERIFY(controller.unitLedger_.mark() == 0);
  }
  void toggleCaret(TEHandle te)
  {
    (**te).caretState = (**te).caretState ? 0 : -1;
  }
  bool requested(const Rect &rect)
  {
    for (std::size_t i = 0; i < toolbox_host::invalidatedRects.size(); ++i)
      if (EqualRect(&rect, &toolbox_host::invalidatedRects[i]))
        return true;
    return false;
  }
  void editorIdleRepair()
  {
    loka::app::testing::TextEditorStateOwner owner;
    loka::testing::TextBufferFixture lines;
    LOKA_VERIFY(lines.attach(&owner.tracker, 16) == ATTACH_OK);
    LOKA_VERIFY(lines.insert(0, String("abcd")) == EDIT_OK);
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    LOKA_VERIFY(RegisterToolboxBuiltInSupport(controller));
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 70));
    stack.addChild(new Probe("unit", 40));
    stack.addChild(new Probe("second-unit", 30));
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    LayoutState state = seat();
    LayoutNode(&stack, state, &controller, 0);
    TextEditorNode node(TextEditorProps(lines, owner.cursor));
    state.x = 5;
    state.y = 25;
    state.width = 85;
    state.height = 50;
    IPlatformNodeHandler *handler = controller.nodeHandlerRegistry_.find(&node);
    LOKA_VERIFY(handler);
    ToolboxTextEditorContext *context =
        static_cast<ToolboxTextEditorContext *>(handler->ensureContext(&node, &controller, state));
    LOKA_VERIFY(context);
    context->layout(&controller, state);
    context->render(&controller);
    LOKA_VERIFY(controller.editControls_.size() == 1);
    State<bool> barEnabled(false);
    ToolboxScrollBarLedger::ScrollBarControlBinding &bar = controller.scrollControl(0);
    bar.enabled = &barEnabled;
    const unsigned beforeBar = toolbox_host::invalidations;
    controller.pendingDirtyRects_.clear();
    controller.inBatchUpdate_ = true;
    controller.refreshScrollBarEnabled(bar);
    LOKA_VERIFY(toolbox_host::invalidations == beforeBar);
    LOKA_VERIFY(controller.pendingDirtyRects_.size() == 1);
    Rect visible;
    LOKA_VERIFY(bar.placement.queryVisible(visible));
    equal(controller.pendingDirtyRects_[0], visible);
    controller.inBatchUpdate_ = false;
    controller.refreshScrollBarEnabled(bar);
    LOKA_VERIFY(toolbox_host::invalidations == beforeBar + 1);
    controller.editControls_.focus(0);
    TEHandle te = loka::testing::ToolboxTextEditorAccess::te(*context);
    LOKA_VERIFY(te);
    const Point point = {(**te).viewRect.top, (**te).viewRect.left};
    LOKA_VERIFY(context->click(point) == EDITOR_OK);
    toolbox_host::invalidatedRects.clear();
    ToolboxInputDoor::idleTextEdits(controller);
    ToolboxInputDoor::idleTextEdits(controller);
    LOKA_VERIFY(toolbox_host::invalidatedRects.empty());
    toolbox_host::afterIdle = toggleCaret;
    ToolboxInputDoor::idleTextEdits(controller);
    const Rect first = {25, 10, 60, 90};
    const Rect second = {25, 10, 50, 90};
    LOKA_VERIFY(toolbox_host::invalidatedRects.size() == 2);
    equal(toolbox_host::invalidatedRects[0], first);
    equal(toolbox_host::invalidatedRects[1], second);
    toolbox_host::afterIdle = 0;
    toolbox_host::invalidatedRects.clear();
    LOKA_VERIFY(context->key('x') == EDITOR_OK);
    LOKA_VERIFY(requested(first) && requested(second));
    toolbox_host::invalidatedRects.clear();
    LOKA_VERIFY(context->click(point) == EDITOR_OK);
    LOKA_VERIFY(requested(first) && requested(second));
    state = seat();
    state.x = 15;
    state.y = 25;
    state.width = 75;
    state.height = 20;
    context->layout(&controller, state);
    context->render(&controller);
    toolbox_host::invalidatedRects.clear();
    toolbox_host::afterIdle = toggleCaret;
    ToolboxInputDoor::idleTextEdits(controller);
    LOKA_VERIFY(toolbox_host::invalidatedRects.empty());
    toolbox_host::afterIdle = 0;
    context->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    controller.flushTE();
  }
  void idleRepair()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 70));
    stack.addChild(new Probe("unit", 40));
    stack.addChild(new Probe("second-unit", 30));
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    LayoutState state = seat();
    LayoutNode(&stack, state, &controller, 0);
    ToolboxScenePlatformController::EditTextControlBinding binding(0, 0, 0);
    binding.ownerContext = 0;
    binding.editor = 0;
    binding.text = 0;
    const Rect bindingRect = {25, 5, 75, 90};
    binding.placement = ToolboxNativePlacement(bindingRect, bindingRect);
    binding.te = TENew(&binding.placement.full(), &binding.placement.full());
    binding.usedThisFrame = true;
    binding.lifetimeHint = NATIVE_HINT_EAGER_RELEASE;
    LOKA_VERIFY(controller.editControls_.prepareAppend());
    controller.editControls_.commitAppend(binding);
    controller.editControls_.focus(0);
    toolbox_host::invalidatedRects.clear();
    ToolboxInputDoor::idleTextEdits(controller);
    LOKA_VERIFY(toolbox_host::invalidatedRects.empty());
    toolbox_host::afterIdle = toggleCaret;
    ToolboxInputDoor::idleTextEdits(controller);
    LOKA_VERIFY(toolbox_host::invalidatedRects.size() == 2);
    const Rect first = {25, 10, 60, 90};
    const Rect second = {25, 10, 50, 90};
    equal(toolbox_host::invalidatedRects[0], first);
    equal(toolbox_host::invalidatedRects[1], second);
    toolbox_host::invalidatedRects.clear();
    // Unit A contains the editor, but the shorter later unit B crosses it.
    // A caret toggle must repair B without requesting anything for A.
    const Rect insideAOverlappingB = {25, 15, 55, 90};
    controller.editControls_[0].placement = ToolboxNativePlacement(insideAOverlappingB, insideAOverlappingB);
    ToolboxInputDoor::idleTextEdits(controller);
    LOKA_VERIFY(toolbox_host::invalidatedRects.size() == 1);
    const Rect overlapB = {25, 15, 50, 90};
    equal(toolbox_host::invalidatedRects[0], overlapB);
    toolbox_host::invalidatedRects.clear();
    const Rect contained = {25, 15, 45, 90};
    controller.editControls_[0].placement = ToolboxNativePlacement(contained, contained);
    ToolboxInputDoor::idleTextEdits(controller);
    LOKA_VERIFY(toolbox_host::invalidatedRects.empty());
    const Rect touching = {60, 10, 80, 90};
    controller.editControls_[0].placement = ToolboxNativePlacement(touching, touching);
    ToolboxInputDoor::idleTextEdits(controller);
    LOKA_VERIFY(toolbox_host::invalidatedRects.empty());
    controller.rootNode_ = &stack;
    const int before = controller.debugStats_.totalRenderCalls;
    ToolboxInputDoor::renderDirty(controller, touching);
    LOKA_VERIFY(controller.debugStats_.totalRenderCalls == before);
    controller.rootNode_ = 0;
    toolbox_host::afterIdle = 0;
    controller.clearControls();
    // A vanished window cannot supply a safe deactivation port. Its active
    // record must retire eagerly instead of entering the EditText churn pool.
    binding.te = TENew(&binding.placement.full(), &binding.placement.full());
    TEActivate(binding.te);
    controller.window_ = 0;
    controller.retireEditTextBinding(binding, NATIVE_HINT_DEFAULT);
    LOKA_VERIFY(!binding.te);
    LOKA_VERIFY(controller.retiredTextEdits_.back().lifetimeHint == NATIVE_HINT_EAGER_RELEASE);
    controller.window_ = &window;
  }
  void textDirtyClip()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 70));
    stack.addChild(new Probe("unit", 40));
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    LayoutState state = seat();
    LayoutNode(&stack, state, &controller, 0);
    State<String> text(String("Ground text partly below unit"));
    ToolboxScenePlatformController::TextHit hit;
    hit.context = 0;
    hit.rect = Rect();
    hit.rect.left = 10;
    hit.rect.top = 50;
    hit.rect.right = 110;
    hit.rect.bottom = 80;
    hit.x = 10;
    hit.y = 65;
    hit.text = &text;
    hit.boundary = 0;
    hit.lastMeasuredWidth = 100;
    hit.needsRelayoutOnChange = false;
    controller.recordTextHit(hit.rect, hit.x, hit.y, hit.text, hit.boundary, false, hit.lastMeasuredWidth, 0);
    controller.rootNode_ = &stack;
    const Rect dirty = {65, 10, 80, 110};
    ClipRect(&dirty); // drawDirty's outer clip, supplied by the native window.
    toolbox_host::draws.clear();
    const int before = controller.debugStats_.totalRenderCalls;
    ToolboxInputDoor::renderDirty(controller, dirty);
    LOKA_VERIFY(controller.debugStats_.totalRenderCalls == before);
    LOKA_VERIFY(toolbox_host::draws.size() == 1);
    equal(toolbox_host::draws[0].clip, dirty);
    toolbox_host::draws.clear();
    toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
    ToolboxInputDoor::renderDirty(controller, dirty);
    toolbox_host::refuseRegionAttempt = 0;
    LOKA_VERIFY(toolbox_host::draws.empty());
    State<String> shorter(String("x"));
    hit.text = &shorter;
    hit.lastMeasuredWidth = 100;
    toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
    controller.redrawTextHit(hit);
    toolbox_host::refuseRegionAttempt = 0;
    LOKA_VERIFY(hit.lastMeasuredWidth == 100);
    toolbox_host::erasedRects.clear();
    controller.redrawTextHit(hit);
    LOKA_VERIFY(toolbox_host::erasedRects.size() == 1);
    LOKA_VERIFY(toolbox_host::erasedRects[0].right == 110);
    LOKA_VERIFY(hit.lastMeasuredWidth < 100);
    controller.rootNode_ = 0;
  }
  class WidthOfferProbe : public Probe
  {
  public:
    WidthOfferProbe()
        : Probe("width-offer", 7)
    {
    }
    virtual short layoutProjected(IPlatformController *platform, LayoutState &state)
    {
      // Reuse the fixture's rectangle for the offered frame before projection.
      this->clip.left = state.x;
      this->clip.top = state.y;
      this->clip.right = static_cast<short>(state.x + state.width);
      this->clip.bottom = static_cast<short>(state.y + state.height);
      return Probe::layoutProjected(platform, state);
    }
  };
  class WidthLayoutBoundary : public BoundaryNode
  {
  public:
    virtual void composeWithContext(ComponentContext &, ComposeEvent) {}
  };
  void widthOnlyDispatch(bool registered)
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    if (registered)
      LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(controller.gapLayoutRegistry));
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 500, 200)));
    MutableState<int> liveWidth(300);
    WidthLayoutBoundary outer;
    WidthLayoutBoundary *inner = new WidthLayoutBoundary();
    outer.addChild(inner);
    BoxNode *box = new BoxNode(Box().padding(5).width(&liveWidth).props);
    WidthOfferProbe *probe = new WidthOfferProbe();
    box->addChild(probe);
    inner->addChild(box);
    for (int i = 0; i < 2; ++i)
    {
      if (i == 1)
        liveWidth.set(180);
      LayoutState state = seat();
      const short width = LayoutNode(&outer, state, &controller, 0);
      LOKA_VERIFY(width == (i == 0 ? 300 : 180));
      LOKA_VERIFY(state.y == 37);
      LOKA_VERIFY(probe->clip.left == 15);
      LOKA_VERIFY(probe->clip.top == 25);
      LOKA_VERIFY(probe->clip.right - probe->clip.left == (i == 0 ? 290 : 170));
      LOKA_VERIFY(probe->clip.bottom - probe->clip.top == 70);
    }
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 70));
    BoxNode *upper = new BoxNode(Box().padding(5).width(300).props);
    WidthOfferProbe *upperProbe = new WidthOfferProbe();
    upper->addChild(upperProbe);
    stack.addChild(upper);
    LayoutState state = seat();
    LayoutNode(&stack, state, &controller, 0);
    LOKA_VERIFY(controller.unitLedger_.mark() == 1);
    const Rect row = unitRow(controller, &stack, 1)->rect;
    // The upper unit retains its parent seat even though Box offers wider content.
    LOKA_VERIFY(row.left == 10);
    LOKA_VERIFY(row.top == 20);
    LOKA_VERIFY(row.right - row.left == 100);
    LOKA_VERIFY(row.bottom - row.top == 17);
    LOKA_VERIFY(upperProbe->clip.left == 15);
    LOKA_VERIFY(upperProbe->clip.top == 25);
    LOKA_VERIFY(upperProbe->clip.right - upperProbe->clip.left == 290);
    LOKA_VERIFY(upperProbe->clip.bottom - upperProbe->clip.top == 70);
    LOKA_VERIFY(state.y == 90);
  }
  void heightOnlyUnit(bool registered)
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    if (registered)
      LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(controller.gapLayoutRegistry));
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 70));
    BoxNode *upper = new BoxNode(Box().height(40).props);
    stack.addChild(upper);
    for (int i = 0; i < 2; ++i)
    {
      if (i == 1)
        upper->props.setHeight(120);
      controller.unitLedger_.clear();
      LayoutState state = seat();
      LayoutNode(&stack, state, &controller, 0);
      LOKA_VERIFY(controller.unitLedger_.mark() == 1);
      const Rect row = unitRow(controller, &stack, 1)->rect;
      LOKA_VERIFY(row.left == 10);
      LOKA_VERIFY(row.top == 20);
      LOKA_VERIFY(row.right - row.left == 100);
      LOKA_VERIFY(row.bottom - row.top == (i == 0 ? 40 : 120));
      LOKA_VERIFY(state.y == (i == 0 ? 90 : 140));
    }
  }
  /** A ground button retiring beneath a later unit hides without painting:
      the Control Manager's hidden-control erase would otherwise punch through
      the unit. The native update damage still queues, so composition replay
      presents the area in order. */
  void retiredGroundHideSuppressed()
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    ZStackNode stack((ZStackProps()));
    stack.addChild(new Probe("ground", 70));
    PlacedButton *button = new PlacedButton();
    button->setContext(new ToolboxButtonContext(button, &controller));
    stack.addChild(button);
    stack.addChild(new Probe("later-unit", 40));
    controller.rootNode_ = &stack;
    ToolboxInputDoor::render(controller);
    LOKA_VERIFY(controller.buttonControls_.size() == 1);
    ControlRef control = controller.buttonControls_[0].control;
    const short id = controller.buttonControls_[0].resourceId;
    const Rect rect = control->rect;
    LOKA_VERIFY(control->visible);
    control->calls.clear();
    window.port.native.update.clear();
    // Retire from an unrelated current port, as a detach pass may run.
    ToolboxWindow other;
    HostPortScope otherPort(other.window());
    controller.destroyButtonControl(id, NATIVE_HINT_DEFAULT);
    LOKA_VERIFY(controller.buttonControls_.empty() && !control->visible);
    bool hidden = false;
    for (size_t i = 0; i < control->calls.size(); ++i)
      if (control->calls[i].operation == "hide")
      {
        hidden = true;
        LOKA_VERIFY(!control->calls[i].painted);
        LOKA_VERIFY(control->calls[i].currentPort == window.window());
      }
    LOKA_VERIFY(hidden);
    LOKA_VERIFY(window.port.native.update.size() == 1 && EqualRect(&window.port.native.update[0], &rect));
    GrafPtr current;
    GetPort(&current);
    LOKA_VERIFY(current == other.window());
    controller.clearControls();
    std::puts("[pin] retired ground button hides under an empty clip beneath a later unit");
  }
  void run(const char *mode)
  {
    ToolboxWindow window;
    HostPortScope port(window.window());
    ToolboxScenePlatformController controller(&window);
    LOKA_VERIFY(RegisterToolboxPlatformLayoutHandlers(controller.gapLayoutRegistry));
    LOKA_VERIFY(controller.projectionParentScopes_.resetRoot(window.window(), Frame(0, 0, 300, 200)));
    loka::testing::ScrollViewSeat scrollSeat;
    ZStackNode stack((ZStackProps()));
    Probe *ground = new Probe("ground", 70);
    Probe *upper = new Probe("upper", 40);
    stack.addChild(ground);
    const bool nested = std::strcmp(mode, "NestedZStackInUnitLaysOutNothing") == 0;
    const bool scroll = std::strcmp(mode, "ScrollViewRefusedInsideUnit") == 0;
    if (nested)
    {
      ZStackNode *inner = new ZStackNode(ZStackProps());
      inner->addChild(upper);
      StackNode *column = new StackNode(Column().gap(0).props);
      column->addChild(new Probe("unit-content", 10));
      column->addChild(inner);
      stack.addChild(column);
    }
    else if (scroll)
    {
      ScrollViewNode *inner = new ScrollViewNode(ScrollViewProps(scrollSeat.state()));
      inner->addChild(upper);
      stack.addChild(inner);
    }
    else
      stack.addChild(upper);
    LayoutState state = seat();
    const Rect outer = {25, 5, 75, 90};
    ClipRect(&outer);
    if (std::strcmp(mode, "RefusedChildHasNoRowAndNoRender") == 0)
    {
      upper->refuse = true;
      controller.observation_.reset();
      LayoutNode(&stack, state, &controller, 0);
      LOKA_VERIFY(controller.unitLedger_.mark() == 0);
      LOKA_VERIFY(controller.observation_.outsideRefusal().reason == TOOLBOX_PAINT_REFUSAL_OBLIGATION_UNMET);
      controller.observation_.reset();
      RenderNode(&stack, &controller);
      // Isolate render: absent seats do not repeat the layout-owned refusal.
      LOKA_VERIFY(!controller.observation_.outsideRefusal().refused());
      LOKA_VERIFY(upper->renders == 0);
      return;
    }
    LayoutNode(&stack, state, &controller, 0);
    toolbox_host::paintOperations.clear();
    toolbox_host::erasedRects.clear();
    RenderNode(&stack, &controller);
    if (nested || scroll)
    {
      LOKA_VERIFY(upper->layouts == 0 && upper->renders == 0);
      LOKA_VERIFY(controller.unitLedger_.mark() == (nested ? 1u : 0u));
      return;
    }
    LOKA_VERIFY(controller.unitLedger_.mark() == 1);
    const Rect expected = {20, 10, 60, 110};
    equal(unitRow(controller, &stack, 1)->rect, expected);
    LOKA_VERIFY(unitRow(controller, &stack, 1)->stack == &stack && unitRow(controller, &stack, 1)->index == 1);
    LOKA_VERIFY(state.y == 90 && upper->layouts == 1 && ground->layouts == 1);
    LOKA_VERIFY(toolbox_host::paintOperations.size() == 3);
    LOKA_VERIFY(toolbox_host::paintOperations[0] == "ground");
    LOKA_VERIFY(toolbox_host::paintOperations[1] == "erase");
    LOKA_VERIFY(toolbox_host::paintOperations[2] == "upper");
    equal(toolbox_host::erasedRects[0], expected);
    const Rect clipped = {25, 10, 60, 90};
    equal(upper->clip, clipped);
    {
      toolbox_host::refuseRegionAttempt = toolbox_host::regions + 1;
      const unsigned before = upper->renders;
      RenderNode(&stack, &controller);
      toolbox_host::refuseRegionAttempt = 0;
      LOKA_VERIFY(upper->renders == before);
    }
    if (std::strcmp(mode, "DirtyTouchingUnitTakesCompositionReplay") == 0)
    {
      controller.rootNode_ = &stack;
      const int before = controller.debugStats_.totalRenderCalls;
      ToolboxInputDoor::renderDirty(controller, expected);
      LOKA_VERIFY(controller.debugStats_.totalRenderCalls == before + 1);
      LOKA_VERIFY(upper->renders >= 2);
      controller.rootNode_ = 0;
    }
  }
  template <bool Composited> class ImagePaintBoundary : public BoundaryNodeFor<ImagePaintBoundary<Composited> >
  {
  public:
    NodeState<resource::Image> image;
    explicit ImagePaintBoundary(const BoundaryPropsFor<ImagePaintBoundary> &props)
        : BoundaryNodeFor<ImagePaintBoundary>(props)
    {
      this->state(this->image, resource::Image());
    }
    virtual void composeNode(NodeComposition &composition)
    {
      if (Composited)
      {
        this->noteCompositedPaint();
        composition.declare(Box().size(60, 20) << ImageView().image(this->image.state()));
      }
      else
        composition.declare(ImageView().image(this->image.state()));
    }
  };

  class ImagePaintController : public ToolboxScenePlatformController
  {
  public:
    explicit ImagePaintController(ToolboxWindow *window)
        : ToolboxScenePlatformController(window)
    {
    }
    // Match the rail's local-paint gate so the base mask exercises the collector.
    virtual bool canSkipGlobalChangeForBoundaryLocalPaint() const
    {
      return true;
    }
  };

  template <bool Composited> void verifyImageLayoutFlush()
  {
    typedef ImagePaintBoundary<Composited> Root;
    typedef loka::dsl::testing::SceneTestAccess Access;
    ToolboxWindow window;
    HostPortScope port(window.window());
    ImagePaintController controller(&window);
    window.scenePlatformController_ = &controller;
    Scene scene((Boundary<Root>()));
    LOKA_VERIFY(scene.mount(&controller));
    Access::updateAttached(scene, true);
    Root *root = static_cast<Root *>(Access::rootBoundary(scene));
    while (scene.hasPendingInvalidation())
      LOKA_VERIFY(scene.flushInvalidation());
    window.flushInvalidate();
    LOKA_VERIFY(!window.hasPendingInvalidate());

    const ToolboxSceneDebugStats &stats = controller.debugStatsForTesting();
    const int renders = stats.totalRenderCalls;
    const int dirtyRenders = stats.totalRenderDirtyCalls;
    const unsigned long changes = stats.totalChanges;
    {
      StateTrackerGuard transaction(root->tracker());
      root->image.set(resource::Image::FromNative(root, 24, 12, 0, 0));
    }
    while (scene.hasPendingInvalidation())
      LOKA_VERIFY(scene.flushInvalidation());
    const unsigned reasons = controller.observation_.reasons();
    // onChange begins a fresh accounting interval. Sample flush counters after settlement.
    const int full = stats.windowFlushFullCount;
    const int dirty = stats.windowFlushDirtyCount;
    window.flushInvalidate();
    const int fullFlushes = stats.windowFlushFullCount - full;
    const int dirtyFlushes = stats.windowFlushDirtyCount - dirty;
    std::printf("image write: reasons=%u global=%lu full=%d dirty=%d\n",
                reasons,
                stats.totalChanges - changes,
                fullFlushes,
                dirtyFlushes);
    std::fflush(stdout);
    LOKA_VERIFY(fullFlushes == 1 && dirtyFlushes == 0);
    LOKA_VERIFY(reasons == (1U << TOOLBOX_FULL_DRAW_LAYOUT_DIRTY));
    LOKA_VERIFY(stats.totalChanges == changes + 1);
    LOKA_VERIFY(stats.totalRenderCalls == renders + 1 && stats.totalRenderDirtyCalls == dirtyRenders);
    LOKA_VERIFY(!window.hasPendingInvalidate());
    Access::unmount(scene);
    window.scenePlatformController_ = 0;
  }
} // namespace
#include "ToolboxPaintRefusalPins.hpp"
int main(int argc, char **argv)
{
  if (argc == 2 && std::strcmp(argv[1], "ImageLayoutFlush") == 0)
  {
    verifyImageLayoutFlush<false>();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "CompositedImageLayoutFlush") == 0)
  {
    verifyImageLayoutFlush<true>();
    return 0;
  }
  if (argc == 2 && !std::strncmp(argv[1], "Resume", 6))
  {
    runResumePins(argv[1]);
    return 0;
  }
  if (argc == 2 && std::strncmp(argv[1], "Refusal", 7) == 0)
  {
    runRefusalPin(argv[1]);
    return 0;
  }
  const char *names[] = {"PreservedLateEnabled",
                         "CopyPreserved",
                         "PresentViewportReentry",
                         "PresentBatchFence",
                         "PresentUnitDeparted",
                         "PresentHiddenViewport",
                         "PresentBatchSummary",
                         "PresentRectAttempts",
                         "CopyPaintRefusal",
                         "CopyGrowFailure",
                         "RepairBudget",
                         "ButtonRepairRequest",
                         "CopyOversizedCorner",
                         "ViewportBarRepair",
                         "CopySuccess",
                         "CopyAllocation",
                         "CopyVisibility",
                         "CopyExposedRecovery",
                         "CopyClipFailure",
                         "CopyUpdate",
                         "RegionEvidence",
                         "PresentWalkRect",
                         "PresentRenderReentry",
                         "PresentLayoutReentry",
                         "PresentOutsideText",
                         "PresentOutsideEdit",
                         "PresentOutsideBox",
                         "PresentOutsideUnit",
                         "PresentOutsideGround",
                         "PresentUnitComparison",
                         "PaintGroundFrozen",
                         "PaintGroundLive",
                         "PaintForeground",
                         "PaintConstructorRegion",
                         "PaintShellGrow",
                         "PaintShellDirtyDirect",
                         "PaintShellDirtyNested",
                         "PaintEligibility",
                         "PaintNullRoot",
                         "PaintResetRoot",
                         "PaintOversizedPort",
                         "PaintCaptureFrozen",
                         "PaintCaptureLive",
                         "NativePlacement",
                         "PresentReasons",
                         "PresentMove",
                         "PresentForeground",
                         "PresentUpdateDamage",
                         "PresentFlushDamage",
                         "PresentReset",
                         "PresentOrder",
                         "ViewportInputReason",
                         "ViewportInputFollowUp",
                         "PresentRefusedVisit",
                         "PresentSiblingViewport",
                         "PresentLatePublication",

                         "PresentContentInputs",
                         "PresentUnsupportedKind",
                         "PresentContainerInputNotCounted",
                         "PresentCardBandPhase",
                         "PresentClipBoxRefused",

                         "ClipFrameProjection",
                         "BandGeometry",
                         "BandLifetime",
                         "BandDelivery",
                         "BandSelection",
                         "StaticFirstUnit",
                         "StaticNoRequests",
                         "StaticCopyFailure",
                         "StaticRefusedReplay",
                         "PresentBatchRequests",
                         "PresentBatchMaterialization",
                         "FlushFirstCapture",
                         "StaticOpportunities",
                         "ErasedAdmissionMatrix",
                         "StaticAdmission",
                         "StaticExternalDraw",
                         "StaticFailure",
                         "StaticIneligible",
                         "LiveIneligible",
                         "CopySealedOne",
                         "CopySealedFour",
                         "CopySealedFive",
                         "SealedRepairBudget",
                         "BandPolicyFacts",
                         "BandPolicyBorrow",
                         "ForegroundTreatments",
                         "ForegroundArithmetic",
                         "StaticMissingRow",
                         "StaticChangedRect",
                         "StaticChangedGround",
                         "StaticAbortedLayout",
                         "FrostErasedPassAdmission",
                         "HeightOnlyBoxUnit",
                         "WidthOnlyBoxDispatch",
                         "TextDirtyClipStaysBelowUnit",
                         "IdleRepairOnlyToggledOverlaps",
                         "LedgerRebuiltEachPass",
                         "UnitFrameInheritsParentClip",
                         "UnitInsideViewportRowIsProjected",
                         "LaterChildGetsUnitRow",
                         "UnitErasesGroundBeforeChild",
                         "UnitClipsChild",
                         "RefusedChildHasNoRowAndNoRender",
                         "NestedZStackInUnitLaysOutNothing",
                         "ScrollViewRefusedInsideUnit",
                         "DirtyTouchingUnitTakesCompositionReplay",
                         "RetiredGroundHideSuppressed"};
  bool known = false;
  if (argc == 2)
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
      known = known || std::strcmp(argv[1], names[i]) == 0;
  if (!known)
  {
    std::fprintf(stderr, "Unknown Toolbox ZStack unit test: %s\n", argc == 2 ? argv[1] : "<missing name>");
    return 1;
  }
  if (std::strcmp(argv[1], "NativePlacement") == 0)
    nativePlacement();
  else if (std::strcmp(argv[1], "ClipFrameProjection") == 0)
    clipFrameProjection();
  else if (std::strcmp(argv[1], "PresentReasons") == 0)
    presentReasons();
  else if (std::strcmp(argv[1], "PresentMove") == 0)
  {
    presentMove();
    presentSiblingMove();
  }
  else if (std::strcmp(argv[1], "PresentForeground") == 0)
    presentForeground();
  else if (std::strcmp(argv[1], "PresentUpdateDamage") == 0)
    presentDamage(false);
  else if (std::strcmp(argv[1], "PresentFlushDamage") == 0)
    presentDamage(true);
  else if (std::strcmp(argv[1], "PresentReset") == 0)
    presentReset();
  else if (std::strcmp(argv[1], "PresentContentInputs") == 0)
    presentContentInputs();
  else if (std::strcmp(argv[1], "PresentUnsupportedKind") == 0)
    presentUnsupportedKind();
  else if (std::strcmp(argv[1], "PresentContainerInputNotCounted") == 0)
    presentContainerInputNotCounted();
  else if (std::strcmp(argv[1], "PresentCardBandPhase") == 0)
    presentCardBandPhase();
  else if (std::strcmp(argv[1], "PresentClipBoxRefused") == 0)
    presentClipBoxRefused();
  else if (std::strcmp(argv[1], "PresentSiblingViewport") == 0)
    presentSiblingViewport();
  else if (std::strcmp(argv[1], "PresentLatePublication") == 0)
    presentLatePublication();
  else if (std::strcmp(argv[1], "PresentRefusedVisit") == 0)
    presentRefusedVisit();
  else if (std::strncmp(argv[1], "ViewportInput", 13) == 0)
    viewportInput(argv[1]);
  else if (std::strcmp(argv[1], "PaintNullRoot") == 0)
    paintEarlyReturn(false);
  else if (std::strcmp(argv[1], "PaintResetRoot") == 0)
    paintResetRootEarlyReturn();
  else if (std::strcmp(argv[1], "PaintOversizedPort") == 0)
    paintEarlyReturn(true);
  else if (std::strcmp(argv[1], "PaintCaptureFrozen") == 0)
    paintCaptureGate<TOOLBOX_BLUR_FROZEN>();
  else if (std::strcmp(argv[1], "PaintCaptureLive") == 0)
    paintCaptureGate<TOOLBOX_BLUR_LIVE>();
  else if (std::strcmp(argv[1], "PaintGroundFrozen") == 0)
    paintGroundGate(false, false);
  else if (std::strcmp(argv[1], "PaintGroundLive") == 0)
    paintGroundGate(true, false);
  else if (std::strcmp(argv[1], "PaintForeground") == 0)
    paintGroundGate(false, true);
  else if (std::strcmp(argv[1], "PaintConstructorRegion") == 0)
    paintConstructorRegion();
  else if (std::strcmp(argv[1], "PaintShellGrow") == 0)
    paintShellGrow();
  else if (std::strcmp(argv[1], "PaintShellDirtyDirect") == 0)
    paintShellDirty(false);
  else if (std::strcmp(argv[1], "PaintShellDirtyNested") == 0)
    paintShellDirty(true);
  else if (std::strcmp(argv[1], "PaintEligibility") == 0)
    paintEligibilityRules();
  else if (std::strcmp(argv[1], "PresentOrder") == 0)
    presentOrder();
  else if (std::strcmp(argv[1], "StaticNoRequests") == 0)
    staticNoRequests();
  else if (std::strcmp(argv[1], "StaticRefusedReplay") == 0)
    staticRefusedReplay();
  else if (std::strcmp(argv[1], "StaticCopyFailure") == 0)
    staticCopyFailure();
  else if (std::strcmp(argv[1], "StaticFirstUnit") == 0)
    staticFirstUnit();
  else if (std::strcmp(argv[1], "PresentBatchMaterialization") == 0)
    presentBatchMaterialization();
  else if (std::strcmp(argv[1], "PresentBatchSummary") == 0)
    presentBatchSummary();
  else if (std::strcmp(argv[1], "PresentRectAttempts") == 0)
    presentRectAttempts();
  else if (std::strcmp(argv[1], "RepairBudget") == 0)
    repairBudget();
  else if (std::strcmp(argv[1], "ButtonRepairRequest") == 0)
    buttonRepairRequest();
  else if (std::strcmp(argv[1], "CopyOversizedCorner") == 0)
    copyOversizedCorner();
  else if (std::strcmp(argv[1], "ViewportBarRepair") == 0)
    viewportBarRepair();
  else if (std::strcmp(argv[1], "PreservedLateEnabled") == 0)
    preservedLateEnabled();
  else if (std::strcmp(argv[1], "CopyPreserved") == 0)
    preservedPresenter();
  else if (std::strcmp(argv[1], "CopySealedOne") == 0)
    copySealedRects(1);
  else if (std::strcmp(argv[1], "CopySealedFour") == 0)
    copySealedRects(4);
  else if (std::strcmp(argv[1], "CopySealedFive") == 0)
    copySealedRects(5);
  else if (std::strncmp(argv[1], "Copy", 4) == 0)
    presentCopy(argv[1]);
  else if (std::strcmp(argv[1], "RegionEvidence") == 0)
    regionEvidence();
  else if (std::strcmp(argv[1], "PresentWalkRect") == 0)
    presentPublication(0);
  else if (std::strcmp(argv[1], "PresentRenderReentry") == 0)
    presentPublication(1);
  else if (std::strcmp(argv[1], "PresentLayoutReentry") == 0)
    presentPublication(2);
  else if (std::strcmp(argv[1], "PresentOutsideText") == 0)
    presentOutsideText();
  else if (std::strcmp(argv[1], "PresentOutsideEdit") == 0)
    presentOutsideEdit();
  else if (std::strcmp(argv[1], "PresentOutsideBox") == 0)
    presentOutsideBox();
  else if (std::strcmp(argv[1], "PresentOutsideUnit") == 0)
    presentOutsideUnit(false);
  else if (std::strcmp(argv[1], "PresentOutsideGround") == 0)
    presentOutsideUnit(true);
  else if (std::strcmp(argv[1], "PresentUnitComparison") == 0)
    presentUnitComparison();
  else if (std::strcmp(argv[1], "PresentHiddenViewport") == 0)
    presentHiddenViewport();
  else if (std::strcmp(argv[1], "PresentUnitDeparted") == 0)
    presentUnitDeparted();
  else if (std::strcmp(argv[1], "PresentBatchFence") == 0)
    presentBatchFence();
  else if (std::strcmp(argv[1], "PresentViewportReentry") == 0)
    presentViewportReentry();
  else if (std::strcmp(argv[1], "PresentBatchRequests") == 0)
    presentBatchRequests();
  else if (std::strcmp(argv[1], "FlushFirstCapture") == 0)
    flushFirstCapture();
  else if (std::strcmp(argv[1], "StaticOpportunities") == 0)
    staticOpportunities();
  else if (std::strcmp(argv[1], "ErasedAdmissionMatrix") == 0)
    erasedAdmissionMatrix();
  else if (std::strcmp(argv[1], "StaticAdmission") == 0)
    staticAdmission();
  else if (std::strcmp(argv[1], "StaticExternalDraw") == 0)
    staticExternalDraw();
  else if (std::strcmp(argv[1], "StaticFailure") == 0)
    staticFailure();
  else if (std::strcmp(argv[1], "StaticIneligible") == 0)
    staticIneligible(false);
  else if (std::strcmp(argv[1], "LiveIneligible") == 0)
    staticIneligible(true);
  else if (std::strcmp(argv[1], "BandPolicyFacts") == 0)
    bandPolicyFacts();
  else if (std::strcmp(argv[1], "BandPolicyBorrow") == 0)
    bandPolicyBorrow();
  else if (std::strcmp(argv[1], "ForegroundTreatments") == 0)
  {
    foregroundTreatments();
    unselectedBandTreatment();
  }
  else if (std::strcmp(argv[1], "ForegroundArithmetic") == 0)
    foregroundArithmetic();
  else if (std::strcmp(argv[1], "SealedRepairBudget") == 0)
    sealedRepairBudget();
  else if (std::strncmp(argv[1], "Static", 6) == 0)
    staticReconcile(argv[1]);
  else if (std::strcmp(argv[1], "BandGeometry") == 0)
    bandGeometry();
  else if (std::strcmp(argv[1], "BandLifetime") == 0)
    bandLifetime();
  else if (std::strcmp(argv[1], "BandDelivery") == 0)
  {
    bandDelivery();
    bandRepairSettles();
  }
  else if (std::strcmp(argv[1], "BandSelection") == 0)
    bandSelection();
  else if (std::strcmp(argv[1], "FrostErasedPassAdmission") == 0)
  {
    erasedFrostAdmission();
    bandSecondUnit();
  }
  else if (std::strcmp(argv[1], "HeightOnlyBoxUnit") == 0)
  {
    heightOnlyUnit(false);
    heightOnlyUnit(true);
  }
  else if (std::strcmp(argv[1], "WidthOnlyBoxDispatch") == 0)
  {
    widthOnlyDispatch(false);
    widthOnlyDispatch(true);
  }
  else if (std::strcmp(argv[1], "TextDirtyClipStaysBelowUnit") == 0)
    textDirtyClip();
  else if (std::strcmp(argv[1], "IdleRepairOnlyToggledOverlaps") == 0)
  {
    idleRepair();
    editorIdleRepair();
  }
  else if (std::strcmp(argv[1], "LedgerRebuiltEachPass") == 0)
    rebuilt();
  else if (std::strcmp(argv[1], "UnitFrameInheritsParentClip") == 0)
    inheritedButton();
  else if (std::strcmp(argv[1], "UnitInsideViewportRowIsProjected") == 0)
    viewportRow();
  else if (std::strcmp(argv[1], "RetiredGroundHideSuppressed") == 0)
    retiredGroundHideSuppressed();
  else
  {
    run(argv[1]);
    if (std::strcmp(argv[1], "LaterChildGetsUnitRow") == 0)
    {
      clippedUnitExtent();
    }
    if (std::strcmp(argv[1], "RefusedChildHasNoRowAndNoRender") == 0)
    {
      refusedControlCleanup();
      rootOverflowRepro();
    }
  }
  return 0;
}
