#include "context/Win32ClipBoxContext.hpp"
#include "context/Win32ZStackContext.hpp"
#include "context/Win32CardBandContext.hpp"
#include "app/nodes/controls/Card.hpp"
#include "app/style/CardShadow.hpp"
#include "context/Win32RibbonGroupEdgeContext.hpp"
#include "app/nodes/controls/Ribbon.hpp"
#include "Win32PaintGround.hpp"
#include "app/nodes/controls/Cell.hpp"
#include "context/Win32CellContext.hpp"
#include "support/ContrastRatio.hpp"
#include "Win32InputDoor.hpp"
#include "app/nodes/controls/EditText.hpp"
#include "context/Win32EditTextContext.hpp"
#include "app/nodes/controls/PopupMenu.hpp"
#include "context/Win32PopupMenuContext.hpp"
#include "support/PropsReconciliation.hpp"
#include "app/nodes/nestable/ScrollView.hpp"
#include "app/scene/state/WriteSeat.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/nestable/Box.hpp"
#include "Win32BuiltInSupport.hpp"
#include "support/WindowAdmissionTestApp.hpp"
#include "Win32RectSurfaceRedrawTests.hpp"
#include "support/ScrollViewSeat.hpp"
#include "support/TestVerify.hpp"
#include <cstdio>
#include <vector>
#include <windows.h>
#include "Win32ScenePlatformController.hpp"
#include "Win32Window.hpp"
#include "app/nodes/Text.hpp"
#include "context/Win32TextContext.hpp"
#include "context/Win32AttributedTextContext.hpp"
#include "context/Win32ImageViewContext.hpp"
#include "context/Win32ScrollViewContext.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "app/RectSurface.hpp"
#include "context/Win32RectSurfaceContext.hpp"
#include "core/State.hpp"
#include "core/util/StateTrackerGuard.hpp"
#include "testing/Win32ScenePlatformTestAccess.hpp"

namespace loka
{
  namespace testing
  {
    class Win32TextColorAccess
    {
    public:
      static bool applyStyle(Win32TextContext &context)
      {
        return context.applyStyle();
      }
    };
  } // namespace testing
} // namespace loka
namespace
{
  LRESULT CALLBACK countHostPaint(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
  {
    if (message == WM_PAINT || message == WM_ERASEBKGND)
    {
      Win32ScenePlatformController::noteNativePaint(
          hwnd, Win32ScenePlatformController::NATIVE_PAINT_ROOT, message == WM_ERASEBKGND);
    }
    WNDPROC original = reinterpret_cast<WNDPROC>(GetClassLongPtrW(hwnd, GCLP_WNDPROC));
    return CallWindowProcW(original, hwnd, message, wParam, lParam);
  }

  void pumpMessages()
  {
    MSG message;
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE))
    {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
  }
}

void testWin32RectSurfaceTicksRepaintOnlySurface()
{
  typedef loka::dsl::testing::Win32ScenePlatformTestAccess Access;
  HWND root = CreateWindowExW(0, L"STATIC", L"rect-surface-redraw-host", WS_OVERLAPPED,
                              0, 0, 320, 240, NULL, NULL, GetModuleHandleW(NULL), NULL);
  LOKA_VERIFY(root != NULL);
  const LONG_PTR original = SetWindowLongPtrW(root, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&countHostPaint));
  LOKA_VERIFY(original != 0);
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
    loka::core::PushStateTracker tracker;
    loka::core::MutableState<loka::app::RectSurfaceModel> model((loka::app::RectSurfaceModel()));
    tracker.addState(&model);
    loka::app::RectSurfaceProps props;
    props.model(&model).size(100, 60);
    loka::app::RectSurfaceNode node(props);
    Win32RectSurfaceContext context(&controller, root, 10, 20, 100, 60, &node);
    LOKA_VERIFY(context.hasNativeSurface());
    ShowWindow(root, SW_SHOWNOACTIVATE);
    Access::flushPendingInvalidations(controller);
    pumpMessages();
    for (int tick = 1; tick <= 5; ++tick)
    {
      const Access::RedrawStats before = Access::redrawStats(controller);
      loka::app::RectSurfaceModel next;
      next.rectCount = 1;
      next.rects[0] = loka::app::RectSprite(static_cast<short>(tick * 4), 8, 10, 10);
      {
        loka::core::StateTrackerGuard guard(&tracker);
        model.set(next);
      }
      Access::flushPendingInvalidations(controller);
      pumpMessages();
      const Access::RedrawStats after = Access::redrawStats(controller);
      const int rootErase = after.rootEraseCount - before.rootEraseCount;
      const int rootPaint = after.rootPaintCount - before.rootPaintCount;
      const int surfaceErase = after.rectSurfaceEraseCount - before.rectSurfaceEraseCount;
      const int surfacePaint = after.rectSurfacePaintCount - before.rectSurfacePaintCount;
      std::printf("#597 tick %d: root erase=%d paint=%d; surface erase=%d paint=%d\n",
                  tick, rootErase, rootPaint, surfaceErase, surfacePaint);
      LOKA_VERIFY(rootErase == 0);
      LOKA_VERIFY(rootPaint == 0);
      LOKA_VERIFY(surfaceErase == 0);
      LOKA_VERIFY(surfacePaint == 1);
    }
    context.onFactChanged(loka::app::scene::NODE_FACT_ATTACHED, loka::app::scene::NODE_FACT_RETIRED);
    controller.drainNativeRetirements();
  }
  SetWindowLongPtrW(root, GWLP_WNDPROC, original);
  DestroyWindow(root);
}

static void exercisePaintOnlyChangeUnderScrollView(bool refused,
                                                   bool removeSprites = false,
                                                   bool paintBeforeApply = false,
                                                   bool clipped = false)
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace PropsReconciliationSupport;
  typedef loka::dsl::testing::Win32ScenePlatformTestAccess Access;
  typedef loka::dsl::testing::SceneTestAccess SceneAccess;

  NullPlatformContext platform;
  WindowProps windowProps;
  windowProps.frame(40, 40, 320, 240).visible(false);
  Win32Window window(&platform, windowProps);
  {
    loka::core::StateTrackerGuard guard(window.getTracker());
    window.visibilityState().set(true);
  }
  WindowAdmissionTestApp admission(window);
  admission.flush();
  HWND rootHwnd = window.hwnd();
  LOKA_VERIFY(rootHwnd != NULL);
  Win32ScenePlatformController controller(rootHwnd, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
  RegisterWin32BuiltInSupport(controller);

  // RectSurface pairs DOCUMENT ground and its text-role sprites. Keep B black
  // while adding or removing A's sprite.
  RectSurfaceModel black;
  black.rectCount = 1;
  black.rects[0] = RectSprite(0, 0, 100, 60);
  loka::core::MutableState<RectSurfaceModel> a(removeSprites ? black : RectSurfaceModel());
  loka::core::MutableState<RectSurfaceModel> b(black);
  loka::core::MutableState<loka::core::String> editText(loka::core::String::Literal("input"));
  loka::core::MutableState<int> selection(0);
  loka::core::MutableState<bool> enabled(true);
  const char *items[] = {"one", "two"};
  // Both native controls must be handled in the same Boundary as the surfaces.
  VStack content = VStack() << RectSurface(&a).size(100, 60) << Box().size(100, 20)
                            << RectSurface(&b).size(100, 60)
                            << PopupMenu(items, 2).selectedIndex(loka::app::scene::WriteSeat<int>(&selection)).enabled(&enabled) << EditText(loka::app::scene::WriteSeat<loka::core::String>(&editText));
  BoxDefinition wrapper = Box();
  if (clipped)
    wrapper.clipChildren();
  wrapper << content;
  loka::testing::ScrollViewSeat viewportSeat;
  ScrollView declaration(viewportSeat.state());
  if (clipped)
    declaration << wrapper;
  else
    declaration << content;
  Scene scene((Boundary<Tree<ScrollView> >(Props<ScrollView>(&declaration))));
  scene.mount(&controller);
  SceneAccess::updateAttached(scene, true);
  settle(scene);
  BoundaryNode *boundary = SceneAccess::rootBoundary(scene);
  LOKA_VERIFY(boundary != 0);
  controller.onChange(boundary, NODE_DIRTY_NONE, false);
  controller.relayout(320, 240);
  settle(scene);
  Access::flushPendingInvalidations(controller);
  pumpMessages();
  UpdateWindow(rootHwnd);

  HWND viewport =
      FindWindowExW(FindWindowExW(rootHwnd, NULL, L"LOKA_SCROLL_FRAME", NULL), NULL, L"LOKA_SCROLL_VIEW", NULL);
  LOKA_VERIFY(viewport != NULL);
  HWND contentParent = clipped ? FindWindowExW(viewport, NULL, L"LOKA_CLIP_BOX", NULL) : viewport;
  LOKA_VERIFY(contentParent != NULL);
  // #1199: the viewport paints beneath transparent children; native parentage
  // still clips projected children to the viewport's client area.
  LOKA_VERIFY((GetWindowLongPtrW(viewport, GWL_STYLE) & WS_CLIPCHILDREN) == 0);
  LOKA_VERIFY(FindWindowExW(contentParent, NULL, L"COMBOBOX", NULL) != NULL);
  LOKA_VERIFY(FindWindowExW(contentParent, NULL, L"EDIT", NULL) != NULL);
  HWND first = FindWindowExW(contentParent, NULL, L"LOKA_RECT_SURFACE", NULL);
  LOKA_VERIFY(first != NULL);
  HWND second = FindWindowExW(contentParent, first, L"LOKA_RECT_SURFACE", NULL);
  LOKA_VERIFY(second != NULL);
  RECT firstRect, secondRect;
  LOKA_VERIFY(GetWindowRect(first, &firstRect));
  LOKA_VERIFY(GetWindowRect(second, &secondRect));
  // Native z-order need not match declaration order; A is the upper surface.
  const RECT aRect = firstRect.top < secondRect.top ? firstRect : secondRect;
  const RECT bRect = firstRect.top < secondRect.top ? secondRect : firstRect;
  LOKA_VERIFY(aRect.bottom < bRect.top);
  POINT aPoint = {(aRect.left + aRect.right) / 2, (aRect.top + aRect.bottom) / 2};
  POINT bPoint = {(bRect.left + bRect.right) / 2, (bRect.top + bRect.bottom) / 2};
  LOKA_VERIFY(ScreenToClient(rootHwnd, &aPoint));
  LOKA_VERIFY(ScreenToClient(rootHwnd, &bPoint));

  for (int phase = 0; phase < 2; ++phase)
  {
    if (phase == 1)
    {
      Access::resetRedrawStats(controller);
      // Same RectSurfaceModel write as the no-LAYOUT PaintBaseline pin.
      {
        loka::core::StateTrackerGuard guard(boundary->tracker());
        a.set(removeSprites ? RectSurfaceModel() : black);
      }
      // Submit the observer's HWND request without painting. The later queue
      // row must therefore come from the Boundary's answer translation.
      Access::flushPendingInvalidations(controller);
      if (paintBeforeApply)
      {
        // Native expose before a deferred Boundary apply clears the removed
        // sprite and certifies the model, so the later answer is empty EXACT.
        HWND surface = firstRect.top < secondRect.top ? first : second;
        RedrawWindow(surface, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
      }
      if (refused)
      {
        // Invalidate B's presentation without changing its model or pixels.
        // The missing history must force the Boundary's broad fallback.
        HWND sibling = firstRect.top < secondRect.top ? second : first;
        SendMessageW(sibling, WM_SIZE, 0, MAKELPARAM(100, 60));
      }
      settle(scene);
      const PlatformApplyPlan &plan = SceneAccess::lastApplyPlan(scene);
      LOKA_VERIFY(plan.hasPaintWork());
      LOKA_VERIFY(!plan.hasLayoutWork());
      LOKA_VERIFY(Access::onBoundaryApplyCalls(controller) > 0);
      LOKA_VERIFY(!Access::lastOnChangeRequiredLayout(controller));
      Access::PendingInvalidationSnapshot request;
      const bool hasRequest = Access::queryPendingInvalidation(controller, 0, request);
      Access::flushPendingInvalidations(controller);
      if (refused)
        LOKA_VERIFY(Access::queuedPaintInvalidates(controller) == 1);
      else
        LOKA_VERIFY(Access::queuedPaintInvalidates(controller) == 0);
      LOKA_VERIFY(hasRequest == (refused || !paintBeforeApply));
      if (refused)
      {
        LOKA_VERIFY(request.hwnd == rootHwnd && request.includeChildren);
      }
      else if (!paintBeforeApply)
      {
        LOKA_VERIFY(request.hwnd == (firstRect.top < secondRect.top ? first : second));
        LOKA_VERIFY(!request.fullWindow && !request.eraseBackground && !request.includeChildren);
        RECT client;
        LOKA_VERIFY(GetClientRect(request.hwnd, &client));
        LOKA_VERIFY(EqualRect(&request.rect, &client));
      }
      pumpMessages();
      UpdateWindow(rootHwnd);
      // The refused path must replay both surfaces after the root fills its
      // ground; the exact path must repaint A without requiring that replay.
      // An expose before the apply already painted A's ground and certified
      // the new model; the apply cycle restarts the counters
      // (beginApplyCycle), and its empty EXACT answer asks for no repaint.
      const int surfacePaints = Access::redrawStats(controller).rectSurfacePaintCount;
      if (refused)
        LOKA_VERIFY(surfacePaints >= 2);
      else if (paintBeforeApply)
        LOKA_VERIFY(surfacePaints == 0);
      else
        LOKA_VERIFY(surfacePaints >= 1);
    }
    NullPlatformContext captureOwner;
    loka::core::resource::Image capture;
    LOKA_VERIFY(Access::captureWindowClientBitmap(captureOwner, rootHwnd, capture));
    HDC pixels = CreateCompatibleDC(NULL);
    LOKA_VERIFY(pixels != NULL);
    HGDIOBJ previous = SelectObject(pixels, static_cast<HBITMAP>(capture.nativeHandle()));
    LOKA_VERIFY(previous != NULL && previous != HGDI_ERROR);
    const COLORREF aPixel = GetPixel(pixels, aPoint.x, aPoint.y);
    const COLORREF bPixel = GetPixel(pixels, bPoint.x, bPoint.y);
    SelectObject(pixels, previous);
    DeleteDC(pixels);
    const Access::RedrawStats &stats = Access::redrawStats(controller);
    std::printf("#725 phase %d: A=%08lX B=%08lX window=%08lX; root paint=%d erase=%d surface paint=%d\n",
                phase,
                static_cast<unsigned long>(aPixel),
                static_cast<unsigned long>(bPixel),
                static_cast<unsigned long>(GetSysColor(COLOR_WINDOW)),
                stats.rootPaintCount,
                stats.rootEraseCount,
                stats.rectSurfacePaintCount);
    std::fflush(stdout);
    LOKA_VERIFY(bPixel == GetSysColor(COLOR_WINDOWTEXT) && "paint-only root delivery must preserve the sibling under ScrollView");
    const bool blackA = removeSprites ? phase == 0 : phase == 1;
    const COLORREF expectedA = blackA ? GetSysColor(COLOR_WINDOWTEXT) : GetSysColor(COLOR_WINDOW);
    LOKA_VERIFY(aPixel == expectedA);
  }
  SceneAccess::unmount(scene);
  controller.drainNativeRetirements();
}

void testWin32PaintOnlyChangeUnderScrollViewKeepsSiblingPixels()
{
  exercisePaintOnlyChangeUnderScrollView(false);
  exercisePaintOnlyChangeUnderScrollView(false, false, false, true);
}

void testWin32RefusedAnswerKeepsBroadFallback()
{
  exercisePaintOnlyChangeUnderScrollView(true);
  exercisePaintOnlyChangeUnderScrollView(true, false, false, true);
}

void testWin32RemovedSpritesRestoreGround()
{
  exercisePaintOnlyChangeUnderScrollView(false, true);
  exercisePaintOnlyChangeUnderScrollView(false, true, true);
  exercisePaintOnlyChangeUnderScrollView(false, true, false, true);
  exercisePaintOnlyChangeUnderScrollView(false, true, true, true);
}

void testWin32PaintAnswerContracts()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  typedef loka::dsl::testing::Win32ScenePlatformTestAccess Access;
  HWND root = CreateWindowExW(
      0, L"STATIC", L"paint-answer-contracts", WS_OVERLAPPED, 0, 0, 320, 240, NULL, NULL, GetModuleHandleW(NULL), NULL);
  LOKA_VERIFY(root != NULL);
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
    loka::core::PushStateTracker tracker;
    loka::core::MutableState<RectSurfaceModel> model((RectSurfaceModel()));
    loka::core::MutableState<loka::core::String> label(loka::core::String::Literal("before"));
    tracker.addState(&model);
    tracker.addState(&label);
    RectSurfaceProps props;
    props.model(&model).size(100, 60);
    RectSurfaceNode node(props);
    Win32RectSurfaceContext surface(&controller, root, 0, 0, 100, 60, &node);
    TextNode textNode((TextProps(&label)));
    Win32TextContext text(&controller, root, 0, 80, 100, 24, &textNode);
    PopupMenuNode popupNode((PopupMenuProps()));
    Win32PopupMenuContext popup(&controller, root, 0, 120, 100, 24, &popupNode);
    const PaintQuery query = {Win32RetirableContext::paintScope(), PLACEMENT_ELIGIBLE};
    const PaintQuery pending = {query.scope, PLACEMENT_PENDING};
    LOKA_VERIFY(surface.queryPaintDamage(query).reason == PAINT_REFUSED_HISTORY_UNKNOWN);
    LOKA_VERIFY(popup.queryPaintDamage(query).kind == PAINT_ANSWER_EXACT);
    LOKA_VERIFY(popup.queryPaintDamage(query).damage.width == 0);
    ShowWindow(root, SW_SHOWNOACTIVATE);
    Access::flushPendingInvalidations(controller);
    pumpMessages();
    UpdateWindow(root);
    // Establish a full-client presentation, independent of expose clipping.
    RedrawWindow(surface.paintHwnd(), NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    PaintAnswer answer = surface.queryPaintDamage(query);
    LOKA_VERIFY(answer.kind == PAINT_ANSWER_EXACT);
    LOKA_VERIFY(answer.damage.width == 0 && answer.damage.height == 0);
    RectSurfaceModel black;
    black.rectCount = 1;
    black.rects[0] = RectSprite(0, 0, 100, 60);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      model.set(black);
      label.set(loka::core::String::Literal("after"));
    }
    answer = surface.queryPaintDamage(query);
    LOKA_VERIFY(answer.kind == PAINT_ANSWER_EXACT);
    LOKA_VERIFY(answer.damage.scope == query.scope);
    LOKA_VERIFY(answer.damage.x == 0 && answer.damage.y == 0);
    LOKA_VERIFY(answer.damage.width == 100 && answer.damage.height == 60);
    LOKA_VERIFY(answer.damage.coverage == PAINT_COVERAGE_PAINT_ONLY);
    LOKA_VERIFY(surface.queryPaintDamage(pending).reason == PAINT_REFUSED_PLACEMENT_UNSETTLED);
    LOKA_VERIFY(text.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    // A read-only query must not consume the delivery fact.
    LOKA_VERIFY(text.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      label.set(loka::core::String::Literal("after"), true);
    }
    LOKA_VERIFY(text.queryPaintDamage(query).kind == PAINT_ANSWER_EXACT);
    LOKA_VERIFY(text.queryPaintDamage(query).damage.width == 0);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      label.set(loka::core::String::Literal("later")); // Same length, different text.
    }
    LOKA_VERIFY(text.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    const char *longText = "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                           "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                           "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                           "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx";
    {
      loka::core::StateTrackerGuard guard(&tracker);
      label.set(loka::core::String::Literal(longText));
    }
    LOKA_VERIFY(text.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      label.set(loka::core::String::Literal(longText), true);
    }
    // 256 characters cannot fit with a terminator: no unbounded read/allocation.
    LOKA_VERIFY(text.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    Access::flushPendingInvalidations(controller);
    pumpMessages();
    RedrawWindow(surface.paintHwnd(), NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    LOKA_VERIFY(surface.queryPaintDamage(query).damage.width == 0);
    const RECT partial = {0, 0, 10, 10};
    RedrawWindow(surface.paintHwnd(), &partial, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    LOKA_VERIFY(surface.queryPaintDamage(query).reason == PAINT_REFUSED_HISTORY_UNKNOWN);
    RedrawWindow(surface.paintHwnd(), NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    LOKA_VERIFY(surface.queryPaintDamage(query).kind == PAINT_ANSWER_EXACT);
    // A completed clearing paint certifies the current model; applying props
    // still invalidates that presentation before the next native paint.
    LOKA_VERIFY(surface.queryPaintDamage(query).damage.coverage == PAINT_COVERAGE_PAINT_ONLY);
    surface.onPropsApplied();
    LOKA_VERIFY(surface.queryPaintDamage(query).reason == PAINT_REFUSED_HISTORY_UNKNOWN);
    surface.relayout(0, 0, 90, 60);
    // relayout may synchronously repaint; an explicit resize invalidates history.
    SendMessageW(surface.paintHwnd(), WM_SIZE, 0, MAKELPARAM(90, 60));
    LOKA_VERIFY(surface.queryPaintDamage(query).reason == PAINT_REFUSED_HISTORY_UNKNOWN);
    surface.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
    LOKA_VERIFY(surface.queryPaintDamage(query).reason == PAINT_REFUSED_HISTORY_UNKNOWN);
    text.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    surface.onFactChanged(NODE_FACT_DETACHED_RETAINED, NODE_FACT_RETIRED);
    popup.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    LOKA_VERIFY(surface.queryPaintDamage(query).reason == PAINT_REFUSED_NO_CONTEXT);
    LOKA_VERIFY(text.queryPaintDamage(query).reason == PAINT_REFUSED_NO_CONTEXT);
    controller.drainNativeRetirements();
    // Foreign contexts cannot replace kinds that the paint visitor casts.
    RefusedNodeHandler foreign(NodeTypeToken<TextNode>());
    LOKA_VERIFY(!controller.registerNodeHandler(&foreign));
  }
  DestroyWindow(root);
}

void testWin32EditTextPaintDelivery()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  HWND root = CreateWindowExW(
      0, L"STATIC", L"edit-delivery", WS_OVERLAPPED, 0, 0, 320, 240, NULL, NULL, GetModuleHandleW(NULL), NULL);
  LOKA_VERIFY(root != NULL);
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
    loka::core::PushStateTracker tracker;
    loka::core::MutableState<loka::core::String> value(loka::core::String::Literal("before"));
    loka::core::MutableState<loka::core::String> replacement(loka::core::String::Literal("foreign"));
    tracker.addState(&value);
    EditTextNode node((EditTextProps(loka::app::scene::WriteSeat<loka::core::String>(&value))));
    Win32EditTextContext context(&controller, root, 0, 0, 100, 24, &node);
    const PaintQuery query = {Win32RetirableContext::paintScope(), PLACEMENT_ELIGIBLE};
    {
      loka::core::StateTrackerGuard guard(&tracker);
      value.set(loka::core::String::Literal("before"), true);
    }
    PaintAnswer answer = context.queryPaintDamage(query);
    LOKA_VERIFY(answer.kind == PAINT_ANSWER_EXACT && answer.damage.width == 0 && answer.damage.height == 0);
    LOKA_VERIFY(answer.damage.scope == query.scope);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      value.set(loka::core::String::Literal("after"));
    }
    LOKA_VERIFY(context.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    LOKA_VERIFY(context.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    // A native echo is already represented in the EDIT and owes no new damage.
    LOKA_VERIFY(SetWindowTextW(context.hwnd(), L"native"));
    {
      loka::core::StateTrackerGuard guard(&tracker);
      LOKA_VERIFY(Win32InputDoor::editTextCommand(context, MAKEWPARAM(0, EN_CHANGE), 0));
    }
    LOKA_VERIFY(value.get().equals(loka::core::String::Literal("native")));
    LOKA_VERIFY(context.queryPaintDamage(query).kind == PAINT_ANSWER_EXACT);
    node.props.text(loka::app::scene::WriteSeat<loka::core::String>(&replacement));
    LOKA_VERIFY(context.queryPaintDamage(query).reason == PAINT_REFUSED_PROPS_UNRECONCILED);
    node.props.text(loka::app::scene::WriteSeat<loka::core::String>(&value));
    context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
    LOKA_VERIFY(context.queryPaintDamage(query).reason == PAINT_REFUSED_HISTORY_UNKNOWN);
    context.onFactChanged(NODE_FACT_DETACHED_RETAINED, NODE_FACT_RETIRED);
    LOKA_VERIFY(context.queryPaintDamage(query).reason == PAINT_REFUSED_NO_CONTEXT);
    EditTextNode unboundNode((EditTextProps()));
    Win32EditTextContext unbound(&controller, root, 0, 30, 100, 24, &unboundNode);
    LOKA_VERIFY(unbound.queryPaintDamage(query).reason == PAINT_REFUSED_HISTORY_UNKNOWN);
    unbound.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    controller.drainNativeRetirements();
  }
  DestroyWindow(root);
}

void testWin32PopupMenuPaintDelivery()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  HWND root = CreateWindowExW(
      0, L"STATIC", L"popup-delivery", WS_OVERLAPPED, 0, 0, 320, 240, NULL, NULL, GetModuleHandleW(NULL), NULL);
  LOKA_VERIFY(root != NULL);
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
    loka::core::PushStateTracker tracker;
    loka::core::MutableState<int> selection(0);
    loka::core::MutableState<int> replacement(1);
    loka::core::MutableState<bool> enabled(true);
    loka::core::MutableState<bool> replacementEnabled(false);
    tracker.addState(&selection);
    tracker.addState(&enabled);
    const char *items[] = {"one", "two"};
    PopupMenuProps props;
    props.items(items, 2).selectedIndex(loka::app::scene::WriteSeat<int>(&selection)).enabled(&enabled);
    PopupMenuNode node(props);
    Win32PopupMenuContext context(&controller, root, 0, 0, 100, 24, &node);
    const PaintQuery query = {Win32RetirableContext::paintScope(), PLACEMENT_ELIGIBLE};
    {
      loka::core::StateTrackerGuard guard(&tracker);
      selection.set(0, true);
    }
    PaintAnswer answer = context.queryPaintDamage(query);
    LOKA_VERIFY(answer.kind == PAINT_ANSWER_EXACT && answer.damage.width == 0 && answer.damage.height == 0);
    LOKA_VERIFY(answer.damage.scope == query.scope);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      selection.set(1);
    }
    LOKA_VERIFY(context.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    LOKA_VERIFY(SendMessageW(context.hwnd(), CB_GETCURSEL, 0, 0) == 1);
    LOKA_VERIFY(context.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      enabled.set(false);
    }
    LOKA_VERIFY(context.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    const bool nativeEnabled = IsWindowEnabled(context.hwnd()) != FALSE;
    LOKA_VERIFY(!nativeEnabled);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      enabled.set(false, true);
    }
    LOKA_VERIFY(context.queryPaintDamage(query).kind == PAINT_ANSWER_EXACT);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      selection.set(-1);
    }
    LOKA_VERIFY(context.queryPaintDamage(query).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
    LOKA_VERIFY(SendMessageW(context.hwnd(), CB_GETCURSEL, 0, 0) == CB_ERR);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      selection.set(-1, true);
    }
    LOKA_VERIFY(context.queryPaintDamage(query).kind == PAINT_ANSWER_EXACT);
    node.props.selectedIndex(loka::app::scene::WriteSeat<int>(&replacement));
    LOKA_VERIFY(context.queryPaintDamage(query).reason == PAINT_REFUSED_PROPS_UNRECONCILED);
    node.props.selectedIndex(loka::app::scene::WriteSeat<int>(&selection)).enabled(&replacementEnabled);
    LOKA_VERIFY(context.queryPaintDamage(query).reason == PAINT_REFUSED_PROPS_UNRECONCILED);
    node.props.enabled(&enabled);
    context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
    LOKA_VERIFY(context.queryPaintDamage(query).reason == PAINT_REFUSED_HISTORY_UNKNOWN);
    context.onFactChanged(NODE_FACT_DETACHED_RETAINED, NODE_FACT_RETIRED);
    LOKA_VERIFY(context.queryPaintDamage(query).reason == PAINT_REFUSED_NO_CONTEXT);
    controller.drainNativeRetirements();
  }
  DestroyWindow(root);
}

void testWin32TextUnitClipsLowerSiblingInk()
{
  typedef loka::dsl::testing::Win32ScenePlatformTestAccess Access;
  BOOL fontSmoothing = FALSE;
  UINT fontSmoothingType = 0;
  LOKA_VERIFY(SystemParametersInfoW(SPI_GETFONTSMOOTHING, 0, &fontSmoothing, 0));
  LOKA_VERIFY(SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE, 0, &fontSmoothingType, 0));
  // Use the production root so its STATIC background and ground-fill policies
  // participate in the pin, along with the two native projection contexts.
  NullPlatformContext platform;
  WindowProps windowProps;
  windowProps.frame(40, 40, 320, 240).visible(false);
  Win32Window window(&platform, windowProps);
  {
    loka::core::StateTrackerGuard guard(window.getTracker());
    window.visibilityState().set(true);
  }
  WindowAdmissionTestApp admission(window);
  admission.flush();
  HWND root = window.hwnd();
  LOKA_VERIFY(root != NULL);
  ShowWindow(root, SW_HIDE);
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
    loka::app::RectSurfaceModel initial;
    initial.rectCount = 1;
    initial.rects[0] = loka::app::RectSprite(0, 0, 160, 80);
    loka::core::PushStateTracker tracker;
    loka::core::MutableState<loka::app::RectSurfaceModel> model(initial);
    tracker.addState(&model);
    loka::app::RectSurfaceProps props;
    props.model(&model).size(160, 80);
    loka::app::RectSurfaceNode node(props);
    Win32RectSurfaceContext surface(&controller, root, 0, 0, 160, 80, &node);
    LOKA_VERIFY(surface.hasNativeSurface());
    Win32ZStackContext units(&controller);
    Win32ZStackContext::Unit **cursor = units.unitsBegin();
    Win32ZStackContext::Unit *unit = units.unitFor(1, cursor);
    LOKA_VERIFY(unit && unit->ensure(root, controller.displayScale().projectFrame(loka::core::Frame(0, 0, 160, 24))));
    units.orderUnits();
    RECT unitRect;
    LOKA_VERIFY(GetWindowRect(unit->hwnd(), &unitRect));
    LOKA_VERIFY(unitRect.bottom - unitRect.top == 24 && unitRect.right - unitRect.left == 160);
    loka::app::TextNode textNode((loka::app::TextProps("*")));
    Win32TextContext text(&controller, unit->hwnd(), 0, 0, 160, 24, &textNode);
    HWND textHwnd = FindWindowExW(unit->hwnd(), NULL, L"STATIC", L"*");
    LOKA_VERIFY(textHwnd != NULL);

    ShowWindow(root, SW_SHOWNOACTIVATE);
    Access::flushPendingInvalidations(controller);
    pumpMessages();
    UpdateWindow(root);

    for (int phase = 0; phase < 2; ++phase)
    {
      if (phase == 1)
      {
        loka::app::RectSurfaceModel next;
        next.rectCount = 1;
        next.rects[0] = loka::app::RectSprite(0, 0, 160, 76);
        {
          loka::core::StateTrackerGuard guard(&tracker);
          model.set(next);
        }
        Access::flushPendingInvalidations(controller);
        pumpMessages();
        UpdateWindow(root);
      }
      // Drain both siblings before capture without repainting a clean upper unit.
      UpdateWindow(unit->hwnd());
      UpdateWindow(textHwnd);
      UpdateWindow(surface.hwnd());
      NullPlatformContext captureOwner;
      loka::core::resource::Image capture;
      LOKA_VERIFY(Access::captureWindowClientBitmap(captureOwner, root, capture));
      HDC pixels = CreateCompatibleDC(NULL);
      LOKA_VERIFY(pixels != NULL);
      HGDIOBJ previous = SelectObject(pixels, static_cast<HBITMAP>(capture.nativeHandle()));
      LOKA_VERIFY(previous != NULL && previous != HGDI_ERROR);
      const COLORREF below = GetPixel(pixels, 80, 60);
      const COLORREF changedGround = GetPixel(pixels, 80, 78);
      const COLORREF overlap = GetPixel(pixels, 150, 12);
      const COLORREF ground = GetPixel(pixels, 200, 100);
      // Font smoothing can render the glyph without pure text-role pixels (#829).
      int inkPixels = 0;
      for (int y = 0; y < 24; ++y)
      {
        for (int x = 0; x < 160; ++x)
        {
          if (GetPixel(pixels, x, y) != GetSysColor(COLOR_BTNFACE))
          {
            ++inkPixels;
          }
        }
      }
      SelectObject(pixels, previous);
      DeleteDC(pixels);
      std::printf("#598 ZStack capture %d: below=%08lX overlap=%08lX ground=%08lX; window=%08lX ink=%d; SPI_GETFONTSMOOTHING=%d SPI_GETFONTSMOOTHINGTYPE=%u\n",
                  phase, static_cast<unsigned long>(below), static_cast<unsigned long>(overlap),
                  static_cast<unsigned long>(ground), static_cast<unsigned long>(GetSysColor(COLOR_BTNFACE)), inkPixels,
                  static_cast<int>(fontSmoothing), static_cast<unsigned int>(fontSmoothingType));
      std::fflush(stdout);
      LOKA_VERIFY(below == GetSysColor(COLOR_WINDOWTEXT));
      LOKA_VERIFY(changedGround == GetSysColor(phase == 0 ? COLOR_WINDOWTEXT : COLOR_WINDOW));
      // The opaque unit excludes lower sibling ink even after a surface-only tick.
      LOKA_VERIFY(overlap == GetSysColor(COLOR_BTNFACE));
      LOKA_VERIFY(inkPixels > 0);
      LOKA_VERIFY(ground == GetSysColor(COLOR_BTNFACE));
    }

    text.onFactChanged(loka::app::scene::NODE_FACT_ATTACHED, loka::app::scene::NODE_FACT_RETIRED);
    surface.onFactChanged(loka::app::scene::NODE_FACT_ATTACHED, loka::app::scene::NODE_FACT_RETIRED);
    units.onFactChanged(loka::app::scene::NODE_FACT_ATTACHED, loka::app::scene::NODE_FACT_RETIRED);
    controller.drainNativeRetirements();
  }
}

namespace
{
  typedef loka::dsl::testing::Win32ScenePlatformTestAccess RedrawAccess;

  WindowProps transparentPaintWindowProps()
  {
    WindowProps props;
    props.frame(40, 40, 320, 240).visible(false);
    return props;
  }

  // Same production root and admission as testWin32TextUnitClipsLowerSiblingInk.
  struct TransparentPaintWindow
  {
    NullPlatformContext platform;
    Win32Window window;
    WindowAdmissionTestApp admission;

    TransparentPaintWindow()
        : window(&this->platform, transparentPaintWindowProps()), admission(this->window)
    {
      {
        loka::core::StateTrackerGuard guard(this->window.getTracker());
        this->window.visibilityState().set(true);
      }
      this->admission.flush();
      LOKA_VERIFY(this->window.hwnd() != NULL);
      ShowWindow(this->window.hwnd(), SW_HIDE);
    }
  };

  void flushTransparentPaint(Win32ScenePlatformController &controller, HWND root)
  {
    RedrawAccess::flushPendingInvalidations(controller);
    pumpMessages();
    UpdateWindow(root);
  }

  COLORREF windowPixel(HWND hwnd, int x, int y)
  {
    // A child DC also verifies that this window owns a visible pixel here.
    HDC dc = GetDC(hwnd);
    LOKA_VERIFY(dc != NULL);
    const COLORREF pixel = GetPixel(dc, x, y);
    ReleaseDC(hwnd, dc);
    LOKA_VERIFY(pixel != CLR_INVALID);
    return pixel;
  }

  void releaseTestBitmap(void *handle, void *)
  {
    DeleteObject(static_cast<HBITMAP>(handle));
  }

  loka::core::resource::Image blackTestImage(HWND root)
  {
    HDC windowDC = GetDC(root);
    LOKA_VERIFY(windowDC != NULL);
    HDC dc = CreateCompatibleDC(windowDC);
    HBITMAP bitmap = CreateCompatibleBitmap(windowDC, 32, 16);
    LOKA_VERIFY(dc != NULL && bitmap != NULL);
    HGDIOBJ previous = SelectObject(dc, bitmap);
    LOKA_VERIFY(previous != NULL && previous != HGDI_ERROR);
    const RECT rect = {0, 0, 32, 16};
    LOKA_VERIFY(FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))));
    SelectObject(dc, previous);
    DeleteDC(dc);
    ReleaseDC(root, windowDC);
    const loka::core::resource::Image image =
        loka::core::resource::Image::FromNative(bitmap, 32, 16, &releaseTestBitmap, NULL);
    LOKA_VERIFY(image.isValid());
    return image;
  }
} // namespace

void testWin32AttributedTextUnitClipsLowerSiblingInk()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  RectSurfaceModel initial;
  initial.rectCount = 1;
  initial.rects[0] = RectSprite(0, 0, 160, 80);
  loka::core::PushStateTracker tracker;
  loka::core::MutableState<RectSurfaceModel> model(initial);
  tracker.addState(&model);
  RectSurfaceProps props;
  props.model(&model).size(160, 80);
  RectSurfaceNode node(props);
  Win32RectSurfaceContext surface(&controller, root, 0, 0, 160, 80, &node);
  LOKA_VERIFY(surface.hasNativeSurface());
  Win32ZStackContext units(&controller);
  Win32ZStackContext::Unit **cursor = units.unitsBegin();
  Win32ZStackContext::Unit *unit = units.unitFor(1, cursor);
  LOKA_VERIFY(unit && unit->ensure(root, controller.displayScale().projectFrame(loka::core::Frame(0, 0, 160, 24))));
  units.orderUnits();
  RECT unitRect;
  LOKA_VERIFY(GetWindowRect(unit->hwnd(), &unitRect));
  LOKA_VERIFY(unitRect.bottom - unitRect.top == 24 && unitRect.right - unitRect.left == 160);
  AttributedTextNode textNode((AttributedTextProps(Styled("*", FontSize<12>()))));
  Win32AttributedTextContext text(&controller, unit->hwnd(), 0, 0, 160, 24, &textNode);
  LOKA_VERIFY(text.paintHwnd() != NULL);
  LayoutState state;
  state.width = 160;
  text.layout(&controller, state);
  LOKA_VERIFY(state.height > 4);
  ShowWindow(root, SW_SHOWNOACTIVATE);
  flushTransparentPaint(controller, root);
  UpdateWindow(unit->hwnd());
  UpdateWindow(text.paintHwnd());
  UpdateWindow(surface.hwnd());
  // The upper text belongs to an opaque unit; surface-only ticks cannot show through.
  LOKA_VERIFY(windowPixel(text.paintHwnd(), 150, 2) == GetSysColor(COLOR_BTNFACE));
  LOKA_VERIFY(windowPixel(surface.hwnd(), 80, 60) == GetSysColor(COLOR_WINDOWTEXT));
  {
    loka::core::StateTrackerGuard guard(&tracker);
    model.set(RectSurfaceModel());
  }
  flushTransparentPaint(controller, root);
  UpdateWindow(unit->hwnd());
  UpdateWindow(text.paintHwnd());
  UpdateWindow(surface.hwnd());
  LOKA_VERIFY(windowPixel(text.paintHwnd(), 150, 2) == GetSysColor(COLOR_BTNFACE));
  LOKA_VERIFY(windowPixel(surface.hwnd(), 80, 60) == GetSysColor(COLOR_WINDOW));
  {
    loka::core::StateTrackerGuard guard(&tracker);
    model.set(initial);
  }
  flushTransparentPaint(controller, root);
  UpdateWindow(unit->hwnd());
  UpdateWindow(text.paintHwnd());
  UpdateWindow(surface.hwnd());
  LOKA_VERIFY(windowPixel(text.paintHwnd(), 150, 2) == GetSysColor(COLOR_BTNFACE));
  LOKA_VERIFY(windowPixel(surface.hwnd(), 80, 60) == GetSysColor(COLOR_WINDOWTEXT));
  text.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  surface.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  units.onFactChanged(loka::app::scene::NODE_FACT_ATTACHED, loka::app::scene::NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

namespace
{
  void exerciseAttributedTextShrink(Win32ScenePlatformController &controller, HWND parent)
  {
    using namespace loka::app;
    using namespace loka::app::scene;
    HWND root = controller.rootHwnd();
    loka::core::PushStateTracker tracker;
    loka::core::MutableState<AttributedString> value(Styled("MMMMMMMMMMMMMMMM", FontSize<12>()));
    tracker.addState(&value);
    AttributedTextNode node((AttributedTextProps(&value)));
    Win32AttributedTextContext text(&controller, parent, 0, 0, 240, 24, &node);
    LOKA_VERIFY(text.paintHwnd() != NULL);
    LOKA_VERIFY(GetParent(text.paintHwnd()) == parent);
    LayoutState state;
    state.width = 240;
    text.layout(&controller, state);
    const short height = state.height;
    LOKA_VERIFY(height > 0);
    ShowWindow(root, SW_SHOWNOACTIVATE);
    flushTransparentPaint(controller, root);
    // Locate real glyph ink, so smoothing/font metrics cannot make the probe vacuous.
    POINT oldInk = {-1, -1};
    HDC dc = GetDC(text.paintHwnd());
    LOKA_VERIFY(dc != NULL);
    for (int y = 0; y < height && oldInk.x < 0; ++y)
      for (int x = 80; x < 240 && oldInk.x < 0; ++x)
      {
        const COLORREF pixel = GetPixel(dc, x, y);
        LOKA_VERIFY(pixel != CLR_INVALID);
        if (pixel != GetSysColor(COLOR_BTNFACE))
        {
          oldInk.x = x;
          oldInk.y = y;
        }
      }
    ReleaseDC(text.paintHwnd(), dc);
    LOKA_VERIFY(oldInk.x >= 80);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      value.set(Styled(".", FontSize<12>()));
    }
    // Model the live-content layout input without a scene-wide repaint or a
    // props replacement that collapses the HWND and accidentally erases old ink.
    state.inputs = static_cast<NodeDirtyFlags>(NODE_DIRTY_PROPS | NODE_DIRTY_LAYOUT);
    text.layout(&controller, state);
    LOKA_VERIFY(state.height == height);
    flushTransparentPaint(controller, root);
    LOKA_VERIFY(windowPixel(text.paintHwnd(), oldInk.x, oldInk.y) == GetSysColor(COLOR_BTNFACE));
    text.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    controller.drainNativeRetirements();
  }

  void exerciseImageTransparency(Win32ScenePlatformController &controller, HWND parent, bool removeImage)
  {
    using namespace loka::app;
    using namespace loka::app::scene;
    HWND root = controller.rootHwnd();
    loka::core::PushStateTracker tracker;
    loka::core::MutableState<loka::core::resource::Image> image(blackTestImage(root));
    tracker.addState(&image);
    ImageViewProps props;
    props.image(&image).size(160, 80).attr(ImageViewAttr().fit(IMAGE_FIT_NONE));
    ImageViewNode node(props);
    Win32ImageViewContext context(&controller, parent, 0, 0, 160, 80, &node);
    HWND child = FindWindowExW(parent, NULL, L"LOKA_IMAGE_VIEW", NULL);
    LOKA_VERIFY(child != NULL);
    ShowWindow(root, SW_SHOWNOACTIVATE);
    flushTransparentPaint(controller, root);
    LOKA_VERIFY(windowPixel(child, 16, 8) == RGB(0, 0, 0));
    if (removeImage)
    {
      {
        loka::core::StateTrackerGuard guard(&tracker);
        image.set(loka::core::resource::Image::Empty());
      }
      flushTransparentPaint(controller, root);
      LOKA_VERIFY(windowPixel(child, 16, 8) == GetSysColor(COLOR_BTNFACE));
    }
    else
    {
      LOKA_VERIFY(windowPixel(child, 120, 60) == GetSysColor(COLOR_BTNFACE));
      // A fit change uses relayout, independently of the image observer.
      node.props.attr_.fit(IMAGE_FIT_STRETCH);
      context.relayout(0, 0, 160, 80);
      flushTransparentPaint(controller, root);
      LOKA_VERIFY(windowPixel(child, 120, 60) == RGB(0, 0, 0));
      node.props.attr_.fit(IMAGE_FIT_NONE);
      context.relayout(0, 0, 160, 80);
      flushTransparentPaint(controller, root);
      LOKA_VERIFY(windowPixel(child, 120, 60) == GetSysColor(COLOR_BTNFACE));
    }
    context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    controller.drainNativeRetirements();
  }
} // namespace

void testWin32ImageViewTransparentLetterbox()
{
  TransparentPaintWindow host;
  Win32ScenePlatformController controller(
      host.window.hwnd(), loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
  exerciseImageTransparency(controller, host.window.hwnd(), false);
}

void testWin32ImageViewRemovalRestoresGround()
{
  TransparentPaintWindow host;
  Win32ScenePlatformController controller(
      host.window.hwnd(), loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
  exerciseImageTransparency(controller, host.window.hwnd(), true);
}

void testWin32ImageViewIntrinsicCollapseRestoresGround()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace PropsReconciliationSupport;
  typedef loka::dsl::testing::SceneTestAccess SceneAccess;
  typedef loka::core::resource::Image Image;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  RegisterWin32BuiltInSupport(controller);
  loka::core::MutableState<Image> image(blackTestImage(root));
  loka::core::PushStateTracker tracker;
  tracker.addState(&image);
  Column column;
  column << ImageView().image(&image).attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC));
  Scene scene((Boundary<Tree<Column> >(Props<Column>(&column))));
  LOKA_VERIFY(scene.mount(&controller));
  SceneAccess::updateAttached(scene, true);
  settle(scene);
  LOKA_VERIFY(RedrawAccess::lastOnChangeRequiredLayout(controller));
  ShowWindow(root, SW_SHOWNOACTIVATE);
  flushTransparentPaint(controller, root);

  HWND child = FindWindowExW(root, NULL, L"LOKA_IMAGE_VIEW", NULL);
  LOKA_VERIFY(child != NULL);
  RECT frame;
  LOKA_VERIFY(GetWindowRect(child, &frame));
  LOKA_VERIFY(frame.right - frame.left == 32 && frame.bottom - frame.top == 16);
  POINT sample = {frame.left + 16, frame.top + 8};
  LOKA_VERIFY(ScreenToClient(root, &sample));
  LOKA_VERIFY(windowPixel(child, 16, 8) == RGB(0, 0, 0));
  RedrawAccess::resetRedrawStats(controller);
  {
    loka::core::StateTrackerGuard guard(&tracker);
    image.set(Image::Empty());
  }
  settle(scene);
  flushTransparentPaint(controller, root);
  LOKA_VERIFY(GetWindowRect(child, &frame));
  LOKA_VERIFY(frame.right == frame.left && frame.bottom == frame.top);
  LOKA_VERIFY(windowPixel(root, sample.x, sample.y) == GetSysColor(COLOR_BTNFACE));
  SceneAccess::unmount(scene);
  controller.drainNativeRetirements();
}

void testWin32AttributedTextShrinkRestoresGround()
{
  TransparentPaintWindow host;
  Win32ScenePlatformController controller(
      host.window.hwnd(), loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
  exerciseAttributedTextShrink(controller, host.window.hwnd());
  Win32ClipBoxContext clip(&controller);
  LOKA_VERIFY(
      clip.ensure(host.window.hwnd(), controller.displayScale().projectFrame(loka::core::Frame(10, 10, 280, 100))));
  exerciseAttributedTextShrink(controller, clip.hwnd());
  clip.onFactChanged(loka::app::scene::NODE_FACT_ATTACHED, loka::app::scene::NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

void testWin32ScrollViewAttributedTextShrinkRestoresGround()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  Win32ScenePlatformController controller(host.window.hwnd(), loka::win32::Win32DisplayScale(96, RailMetrics()));
  loka::testing::ScrollViewSeat viewportSeat;
  ScrollViewNode node(ScrollViewProps(viewportSeat.state()));
  Win32ScrollViewContext viewport(&controller, host.window.hwnd(), 10, 10, 280, 120, &node);
  LOKA_VERIFY(viewport.isValid());
  exerciseAttributedTextShrink(controller, FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL));
  viewport.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

void testWin32ScrollViewImageRemovalRestoresGround()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  Win32ScenePlatformController controller(host.window.hwnd(), loka::win32::Win32DisplayScale(96, RailMetrics()));
  loka::testing::ScrollViewSeat viewportSeat;
  ScrollViewNode node(ScrollViewProps(viewportSeat.state()));
  Win32ScrollViewContext viewport(&controller, host.window.hwnd(), 10, 10, 280, 120, &node);
  LOKA_VERIFY(viewport.isValid());
  exerciseImageTransparency(controller, FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL), true);
  viewport.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

namespace loka
{
  namespace testing
  {
    /** Test-only access to the existing Cell drawer; no production getter. */
    class Win32CellPaintAccess
    {
    public:
      static void draw(Win32CellContext &cell, HDC dc, const RECT &rect)
      {
        cell.drawCell(dc, rect);
      }
    };
  }
}

namespace
{
  void verifyStaticColors(HWND parent, HWND child)
  {
    HDC dc = CreateCompatibleDC(NULL);
    LOKA_VERIFY(dc != NULL);
    const COLORREF sentinel = RGB(1, 2, 3);
    if (sentinel == GetSysColor(COLOR_BTNTEXT))
      std::printf("[skip] STATIC sentinel equals live BTNTEXT; text mutation not discriminated\n");
    SetTextColor(dc, sentinel);
    SetBkMode(dc, OPAQUE);
    const HBRUSH direct = loka::win32::Win32StaticTextColors(dc, child);
    LOKA_VERIFY(direct == GetStockObject(NULL_BRUSH));
    LOKA_VERIFY(GetTextColor(dc) == GetSysColor(COLOR_BTNTEXT));
    LOKA_VERIFY(GetBkMode(dc) == TRANSPARENT);
    // Reset before dispatch: the direct helper call cannot mask missing wiring.
    SetTextColor(dc, sentinel);
    SetBkMode(dc, OPAQUE);
    const LRESULT brush = SendMessageW(parent, WM_CTLCOLORSTATIC,
        reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(child));
    LOKA_VERIFY(reinterpret_cast<HBRUSH>(brush) == GetStockObject(NULL_BRUSH));
    LOKA_VERIFY(GetTextColor(dc) == GetSysColor(COLOR_BTNTEXT));
    LOKA_VERIFY(GetBkMode(dc) == TRANSPARENT);
    DeleteDC(dc);
  }

  void noteEqualSystemColors(int first, int second, const char *pin)
  {
    if (GetSysColor(first) == GetSysColor(second))
      std::printf("[skip] %s: system indices %d/%d equal; substitution not discriminated\n", pin, first, second);
  }
}

void testWin32WindowAndViewportGroundRoles()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  loka::testing::ScrollViewSeat viewportSeat;
  ScrollViewNode scrollNode(ScrollViewProps(viewportSeat.state()));
  Win32ScrollViewContext viewport(&controller, root, 10, 10, 180, 120, &scrollNode);
  LOKA_VERIFY(viewport.isValid());
  TextNode rootText((TextProps("root")));
  TextNode viewportText((TextProps("viewport")));
  Win32TextContext first(&controller, root, 0, 150, 80, 24, &rootText);
  Win32TextContext second(
      &controller, FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL), 0, 0, 80, 24, &viewportText);
  HWND firstHwnd = FindWindowExW(root, NULL, L"STATIC", L"root");
  HWND secondHwnd =
      FindWindowExW(FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL), NULL, L"STATIC", L"viewport");
  LOKA_VERIFY(firstHwnd != NULL && secondHwnd != NULL);
  ShowWindow(root, SW_SHOWNOACTIVATE);
  flushTransparentPaint(controller, root);
  noteEqualSystemColors(COLOR_BTNFACE, COLOR_WINDOW, "root/viewport ground");
  LOKA_VERIFY(windowPixel(root, 220, 100) == GetSysColor(COLOR_BTNFACE));
  LOKA_VERIFY(windowPixel(FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL), 120, 60)
              == GetSysColor(COLOR_BTNFACE));
  // The root has no WS_CLIPCHILDREN and paints the same ground beneath children;
  // only a container-only repaint over a sentinel proves its WM_PAINT answer.
  {
    HWND container = FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL);
    const COLORREF sentinel = RGB(0x12, 0x34, 0x56);
    HDC dc = GetDC(container);
    LOKA_VERIFY(dc != NULL);
    RECT client;
    LOKA_VERIFY(GetClientRect(container, &client));
    HBRUSH brush = CreateSolidBrush(sentinel);
    LOKA_VERIFY(brush != NULL);
    LOKA_VERIFY(FillRect(dc, &client, brush));
    DeleteObject(brush);
    ReleaseDC(container, dc);
    LOKA_VERIFY(windowPixel(container, 120, 60) == sentinel);
    LOKA_VERIFY(InvalidateRect(container, NULL, FALSE));
    UpdateWindow(container);
    if (sentinel == GetSysColor(COLOR_BTNFACE))
      std::printf("[skip] viewport sentinel equals live BTNFACE; WM_PAINT not discriminated\n");
    else
      LOKA_VERIFY(windowPixel(container, 120, 60) == GetSysColor(COLOR_BTNFACE));
  }
  verifyStaticColors(root, firstHwnd);
  verifyStaticColors(FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL), secondHwnd);
  HDC dc = CreateCompatibleDC(NULL);
  LOKA_VERIFY(dc != NULL);
  // DefWindowProcW answers 0 because the viewport class brush is NULL.
  LOKA_VERIFY(SendMessageW(FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL),
                           WM_ERASEBKGND,
                           reinterpret_cast<WPARAM>(dc),
                           0)
              == 1);
  DeleteDC(dc);
  first.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  second.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  viewport.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

void testWin32CellGroundAndTextRoles()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  CellNode node(CellProps().text("MMMM"));
  Win32CellContext cell(&controller, root, 0, 0, 160, 48, &node);
  HWND child = FindWindowExW(root, NULL, L"LOKA_CELL", NULL);
  LOKA_VERIFY(child != NULL);
  ShowWindow(root, SW_SHOWNOACTIVATE);
  flushTransparentPaint(controller, root);
  LOKA_VERIFY(windowPixel(child, 4, 4) == GetSysColor(COLOR_BTNFACE));

  HDC source = GetDC(root);
  LOKA_VERIFY(source != NULL);
  HDC actual = CreateCompatibleDC(source), expected = CreateCompatibleDC(source);
  HBITMAP actualBitmap = CreateCompatibleBitmap(source, 160, 48);
  HBITMAP expectedBitmap = CreateCompatibleBitmap(source, 160, 48);
  LOKA_VERIFY(actual && expected && actualBitmap && expectedBitmap);
  HGDIOBJ oldActual = SelectObject(actual, actualBitmap);
  HGDIOBJ oldExpected = SelectObject(expected, expectedBitmap);
  LOKA_VERIFY(oldActual && oldActual != HGDI_ERROR && oldExpected && oldExpected != HGDI_ERROR);
  const RECT rect = {0, 0, 160, 48};
  const COLORREF sentinel = RGB(1, 2, 3);
  if (sentinel == GetSysColor(COLOR_BTNTEXT))
    std::printf("[skip] Cell sentinel equals live BTNTEXT; text mutation not discriminated\n");
  SetTextColor(actual, sentinel);
  SetBkMode(actual, OPAQUE);
  loka::testing::Win32CellPaintAccess::draw(cell, actual, rect);
  LOKA_VERIFY(GetTextColor(actual) == sentinel);
  LOKA_VERIFY(GetBkMode(actual) == OPAQUE);
  LOKA_VERIFY(FillRect(expected, &rect, GetSysColorBrush(COLOR_BTNFACE)));
  HGDIOBJ oldFont = NULL;
  if (controller.displayFont())
    oldFont = SelectObject(expected, controller.displayFont());
  SetTextColor(expected, GetSysColor(COLOR_BTNTEXT));
  SetBkMode(expected, TRANSPARENT);
  RECT label = rect;
  LOKA_VERIFY(DrawTextW(expected, L"MMMM", 4, &label,
      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX));
  int ink = 0;
  // Compare GDI's same-font reference, including antialiasing. Exclude the
  // Cell's black frame: it is explicitly a non-role color (#1208).
  for (int y = 1; y < 47; ++y)
    for (int x = 1; x < 159; ++x)
    {
      const COLORREF reference = GetPixel(expected, x, y);
      LOKA_VERIFY(reference != CLR_INVALID);
      LOKA_VERIFY(GetPixel(actual, x, y) == reference);
      if (reference != GetSysColor(COLOR_BTNFACE))
        ++ink;
    }
  noteEqualSystemColors(COLOR_BTNTEXT, COLOR_BTNFACE, "Cell glyph visibility");
  if (GetSysColor(COLOR_BTNTEXT) != GetSysColor(COLOR_BTNFACE))
    LOKA_VERIFY(ink > 0);
  if (oldFont) SelectObject(expected, oldFont);
  SelectObject(actual, oldActual);
  SelectObject(expected, oldExpected);
  DeleteObject(actualBitmap);
  DeleteObject(expectedBitmap);
  DeleteDC(actual);
  DeleteDC(expected);
  ReleaseDC(root, source);
  cell.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

void testWin32RectSurfaceGroundAndSpriteRoles()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  RectSurfaceModel value;
  value.rectCount = 1;
  value.rects[0] = RectSprite(8, 8, 16, 16);
  loka::core::MutableState<RectSurfaceModel> model(value);
  RectSurfaceProps props;
  props.model(&model).size(100, 60);
  RectSurfaceNode node(props);
  Win32RectSurfaceContext context(&controller, root, 0, 0, 100, 60, &node);
  HWND child = FindWindowExW(root, NULL, L"LOKA_RECT_SURFACE", NULL);
  LOKA_VERIFY(child != NULL);
  ShowWindow(root, SW_SHOWNOACTIVATE);
  flushTransparentPaint(controller, root);
  noteEqualSystemColors(COLOR_WINDOW, COLOR_BTNFACE, "RectSurface ground");
  noteEqualSystemColors(COLOR_WINDOWTEXT, COLOR_BTNTEXT, "RectSurface sprite text role");
  // A shipped light theme cannot distinguish the old stock brushes. Report
  // this VM coverage limit explicitly; the host brush-identity pin kills
  // both stock-brush reversions independently of the live theme.
  LOGBRUSH oldGround, oldSprite;
  LOKA_VERIFY(GetObjectW(GetStockObject(WHITE_BRUSH), sizeof(oldGround), &oldGround) != 0);
  LOKA_VERIFY(GetObjectW(GetStockObject(BLACK_BRUSH), sizeof(oldSprite), &oldSprite) != 0);
  if (GetSysColor(COLOR_WINDOW) == oldGround.lbColor)
    std::printf("[skip] RectSurface stock WHITE_BRUSH reversion equals live WINDOW\n");
  if (GetSysColor(COLOR_WINDOWTEXT) == oldSprite.lbColor)
    std::printf("[skip] RectSurface stock BLACK_BRUSH reversion equals live WINDOWTEXT\n");
  LOKA_VERIFY(windowPixel(child, 60, 40) == GetSysColor(COLOR_WINDOW));
  LOKA_VERIFY(windowPixel(child, 12, 12) == GetSysColor(COLOR_WINDOWTEXT));
  context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

void testWin32LiveGroundLegibility()
{
  using namespace loka::app;
  using namespace loka::win32;
  // Only the live theme's fact. High contrast/user-composed colors (page 3)
  // are outside the shipped-light-theme acceptance run.
  const SurfaceGround roles[] = {SURFACE_GROUND_WINDOW, SURFACE_GROUND_DOCUMENT, SURFACE_GROUND_CONTROL};
  for (unsigned g = 0; g < sizeof(roles) / sizeof(roles[0]); ++g)
    for (unsigned t = 0; t < sizeof(roles) / sizeof(roles[0]); ++t)
    {
      int index = -1;
      LOKA_VERIFY(QueryWin32GroundColor(roles[g], index));
      const int text = Win32TextRoleColor(roles[t]);
      const COLORREF bg = GetSysColor(index), fg = GetSysColor(text);
      const double ratio = loka_test::ContrastRatio(
          loka_test::RelativeLuminance(GetRValue(bg) / 255.0, GetGValue(bg) / 255.0, GetBValue(bg) / 255.0),
          loka_test::RelativeLuminance(GetRValue(fg) / 255.0, GetGValue(fg) / 255.0, GetBValue(fg) / 255.0));
      std::printf("live Win32 text=%d ground=%d contrast=%.3f\n", text, index, ratio);
      LOKA_VERIFY(ratio >= 4.5);
    }
}

namespace
{
  void verifyInkPixels(HWND child, COLORREF expected, COLORREF forbidden)
  {
    RECT rect;
    LOKA_VERIFY(GetClientRect(child, &rect));
    HDC dc = GetDC(child);
    LOKA_VERIFY(dc != NULL);
    int ink = 0, wrong = 0;
    for (int y = 0; y < rect.bottom; ++y)
      for (int x = 0; x < rect.right; ++x)
      {
        const COLORREF pixel = GetPixel(dc, x, y);
        if (pixel == expected)
          ++ink;
        if (pixel == forbidden && forbidden != expected && forbidden != GetSysColor(COLOR_BTNFACE))
          ++wrong;
      }
    ReleaseDC(child, dc);
    std::printf("STATIC expected=%08lX exact ink=%d forbidden=%d\n", static_cast<unsigned long>(expected), ink, wrong);
    LOKA_VERIFY(ink > 0);
    LOKA_VERIFY(wrong == 0);
  }

  void exerciseStaticInk(Win32ScenePlatformController &controller, HWND root, HWND parent)
  {
    using namespace loka::app;
    using namespace loka::app::scene;
    TextProps props("MMMM");
    props.textStyle_ = FontSize<24>() + Red;
    TextNode node(props);
    Win32TextContext text(&controller, parent, 0, 0, 150, 48, &node);
    HWND child = FindWindowExW(parent, NULL, L"STATIC", L"MMMM");
    LOKA_VERIFY(child != NULL);
    HDC dc = CreateCompatibleDC(NULL);
    LOKA_VERIFY(dc != NULL);
    SetTextColor(dc, RGB(1, 2, 3));
    loka::win32::Win32StaticTextColors(dc, child);
    LOKA_VERIFY(GetTextColor(dc) == RGB(0xC4, 0x2B, 0x1C));
    SetTextColor(dc, RGB(1, 2, 3));
    SendMessageW(parent, WM_CTLCOLORSTATIC, reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(child));
    LOKA_VERIFY(GetTextColor(dc) == RGB(0xC4, 0x2B, 0x1C));
    flushTransparentPaint(controller, root);
    UpdateWindow(child);
    verifyInkPixels(child, RGB(0xC4, 0x2B, 0x1C), GetSysColor(COLOR_BTNTEXT));

    // Apply style alone without layout or WM_SETTEXT invalidating independently.
    // Settle first so only the color change can queue the parent rectangle.
    RECT before, after;
    LOKA_VERIFY(GetWindowRect(child, &before));
    ValidateRect(child, NULL);
    node.props.textStyle_ = FontSize<24>() + Secondary;
    LayoutState state;
    state.width = 150;
    LOKA_VERIFY(!loka::testing::Win32TextColorAccess::applyStyle(text));
    RECT expected = before;
    MapWindowPoints(NULL, parent, reinterpret_cast<POINT *>(&expected), 2);
    RedrawAccess::PendingInvalidationSnapshot pending;
    LOKA_VERIFY(RedrawAccess::queryPendingInvalidation(controller, 0, pending));
    LOKA_VERIFY(pending.hwnd == parent && EqualRect(&pending.rect, &expected));
    LOKA_VERIFY(pending.includeChildren && !pending.fullWindow && !pending.eraseBackground);
    LOKA_VERIFY(!GetUpdateRect(child, NULL, FALSE));
    flushTransparentPaint(controller, root);
    UpdateWindow(child);
    if (GetSysColor(COLOR_GRAYTEXT) == GetSysColor(COLOR_BTNTEXT))
      std::printf("[skip] Secondary glyph distinction: GRAYTEXT equals BTNTEXT\n");
    else
      verifyInkPixels(child, GetSysColor(COLOR_GRAYTEXT), RGB(0xC4, 0x2B, 0x1C));
    node.props.textStyle_ = FontSize<24>();
    text.onPropsApplied();
    LOKA_VERIFY(GetPropW(child, L"Loka.Text.Color") == NULL);
    loka::win32::Win32StaticTextColors(dc, child);
    LOKA_VERIFY(GetTextColor(dc) == GetSysColor(COLOR_BTNTEXT));
    // The same settled layout must keep the same frame on a color-only change.
    text.layout(&controller, state);
    LOKA_VERIFY(GetWindowRect(child, &before));
    node.props.textStyle_ = FontSize<24>() + Red;
    text.layout(&controller, state);
    LOKA_VERIFY(GetWindowRect(child, &after));
    LOKA_VERIFY(EqualRect(&before, &after));
    text.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
    LOKA_VERIFY(GetPropW(child, L"Loka.Text.Color") == NULL);
    text.onFactChanged(NODE_FACT_DETACHED_RETAINED, NODE_FACT_ATTACHED);
    LOKA_VERIFY(Win32TextColorProperty::read(child) == TEXT_COLOR_RED);
    text.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    // Retirement queues destruction: inspect the live HWND before the drain.
    LOKA_VERIFY(IsWindow(child));
    LOKA_VERIFY(GetPropW(child, L"Loka.Text.Color") == NULL);
    DeleteDC(dc);
    controller.drainNativeRetirements();
  }
} // namespace

void testWin32StaticTextInks()
{
  using namespace loka::app;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  ShowWindow(root, SW_SHOWNOACTIVATE);
  exerciseStaticInk(controller, root, root);
  loka::testing::ScrollViewSeat viewportSeat;
  ScrollViewNode scrollNode(ScrollViewProps(viewportSeat.state()));
  Win32ScrollViewContext viewport(&controller, root, 10, 70, 180, 120, &scrollNode);
  LOKA_VERIFY(viewport.isValid());
  exerciseStaticInk(controller, root, FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL));
  viewport.onFactChanged(loka::app::scene::NODE_FACT_ATTACHED, loka::app::scene::NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

void testWin32StaticTextColorChangeResidue()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  ShowWindow(root, SW_SHOWNOACTIVATE);
  std::vector<COLORREF> changed;
  int partial = 0;
  // Both presentations use the same position, font and ground. Read existing
  // pixels with windowPixel; capture must not trigger a compensating repaint.
  for (int fresh = 0; fresh < 2; ++fresh)
  {
    TextProps props("MMMM color residue");
    props.textStyle_ = FontSize<24>() + (fresh ? Blue : Red);
    TextNode node(props);
    Win32TextContext text(&controller, root, 10, 10, 280, 48, &node);
    HWND child = FindWindowExW(root, NULL, L"STATIC", L"MMMM color residue");
    LOKA_VERIFY(child != NULL);
    flushTransparentPaint(controller, root);
    if (!fresh)
    {
      verifyInkPixels(child, RGB(0xC4, 0x2B, 0x1C), RGB(0x0F, 0x6C, 0xBD));
      node.props.textStyle_ = FontSize<24>() + Blue;
      // Isolate color: WM_SETTEXT independently queues the correct parent route.
      LOKA_VERIFY(!loka::testing::Win32TextColorAccess::applyStyle(text));
      flushTransparentPaint(controller, root);
    }
    RECT rect;
    LOKA_VERIFY(GetClientRect(child, &rect));
    std::vector<COLORREF> pixels;
    for (int y = 0; y < rect.bottom; ++y)
      for (int x = 0; x < rect.right; ++x)
      {
        const COLORREF pixel = windowPixel(child, x, y);
        pixels.push_back(pixel);
        if (fresh && pixel != GetSysColor(COLOR_BTNFACE) && pixel != RGB(0x0F, 0x6C, 0xBD))
          ++partial;
      }
    if (!fresh)
      changed.swap(pixels);
    else if (!partial)
      std::printf("[skip] color-change residue: no antialiased pixels in this session\n");
    else
    {
      std::printf("color-change residue: partial coverage pixels=%d\n", partial);
      LOKA_VERIFY(changed == pixels);
    }
    text.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    controller.drainNativeRetirements();
  }
}

void testWin32RibbonGroupEdgePixels()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  const RibbonGroupEdge roles[] = {RIBBON_GROUP_EDGE_LEFT, RIBBON_GROUP_EDGE_RIGHT, RIBBON_GROUP_EDGE_BOTTOM};
  int groundIndex;
  LOKA_VERIFY(loka::win32::QueryWin32GroundColor(SURFACE_GROUND_WINDOW, groundIndex));
  const COLORREF ground = GetSysColor(groundIndex);
  const COLORREF shadow = GetSysColor(COLOR_3DSHADOW);
  if (ground == shadow)
    std::printf("[skip] ground equals shadow; gradient direction is not discriminated on this theme\n");
  ShowWindow(root, SW_SHOWNOACTIVATE);
  for (int i = 0; i < 3; ++i)
  {
    RibbonGroupEdgeNode node((RibbonGroupEdgeProps(roles[i])));
    Win32RibbonGroupEdgeContext edge(&controller, root, 10, 10, 3, 17, &node);
    HWND child = FindWindowExW(root, NULL, L"LOKA_RIBBON_GROUP_EDGE", NULL);
    LOKA_VERIFY(child != NULL);
    flushTransparentPaint(controller, root);
    // Exercise WM_PAINT and its real client coordinates, including every row.
    LOKA_VERIFY(RedrawWindow(child, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW));
    for (int y = 0; y < 17; ++y)
    {
      const COLORREF expected = i == 2 ? shadow
                                       : RGB((GetRValue(ground) * (16 - y) + GetRValue(shadow) * y) / 16,
                                             (GetGValue(ground) * (16 - y) + GetGValue(shadow) * y) / 16,
                                             (GetBValue(ground) * (16 - y) + GetBValue(shadow) * y) / 16);
      for (int x = 0; x < 3; ++x)
        LOKA_VERIFY(windowPixel(child, x, y) == expected);
    }
    edge.relayout(10, 10, 3, 1);
    flushTransparentPaint(controller, root);
    LOKA_VERIFY(RedrawWindow(child, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW));
    LOKA_VERIFY(windowPixel(child, 0, 0) == shadow);
    LayoutState empty;
    empty.x = 10;
    empty.y = 10;
    empty.width = 0;
    empty.height = 0;
    LOKA_VERIFY(edge.layout(&controller, empty) == 10);
    RECT client;
    LOKA_VERIFY(GetClientRect(child, &client));
    LOKA_VERIFY(client.right == 0 && client.bottom == 0 && empty.height == 0);
    edge.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    const PaintQuery query = {Win32RetirableContext::paintScope(), PLACEMENT_ELIGIBLE};
    LOKA_VERIFY(edge.queryPaintDamage(query).reason == PAINT_REFUSED_NO_CONTEXT);
    controller.drainNativeRetirements();
    LOKA_VERIFY(!IsWindow(child));
  }
}

static void checkCardChildOnlyAndViewportPhase();
static void checkCardOverPatternedImage();
static void checkCardScrollInput();

void testWin32CardBandTransparentRepaintAndEmpty()
{
  checkCardChildOnlyAndViewportPhase();
  checkCardOverPatternedImage();
  checkCardScrollInput();
}

static void checkCardOriginalTransparentRepaintAndEmpty()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  CardBandNode band(CardBandProps(CARD_BAND_TOP, CardStyle(CARD_SHADOW_DROP)));
  Win32CardBandContext context(&controller, root, 11, 17, 74, 3, &band);
  ShowWindow(root, SW_SHOWNOACTIVATE);
  context.onPropsApplied();
  flushTransparentPaint(controller, root);
  LOKA_VERIFY(windowPixel(context.hwnd(), 25, 0) == RGB(0, 0, 0));
  // Make an obsolete ink pixel inside the transparent strip. Props delivery
  // must ask the parent to replace ground before the child draws only ink.
  HDC dc = GetDC(context.hwnd());
  LOKA_VERIFY(dc != NULL);
  LOKA_VERIFY(SetPixelV(dc, 25, 2, RGB(255, 0, 255)));
  ReleaseDC(context.hwnd(), dc);
  context.onPropsApplied();
  flushTransparentPaint(controller, root);
  LOKA_VERIFY(windowPixel(context.hwnd(), 25, 2) == GetSysColor(COLOR_BTNFACE));
  context.relayout(11, 47, 74, 3);
  flushTransparentPaint(controller, root);
  LOKA_VERIFY(windowPixel(root, 36, 17) == GetSysColor(COLOR_BTNFACE));
  LOKA_VERIFY(windowPixel(context.hwnd(), 25, 0) == RGB(0, 0, 0));
  const HWND retained = context.hwnd();
  context.relayout(11, 47, 0, 0);
  flushTransparentPaint(controller, root);
  LOKA_VERIFY(context.hwnd() == retained);
  LOKA_VERIFY(windowPixel(root, 36, 47) == GetSysColor(COLOR_BTNFACE));
  context.relayout(11, 47, 74, 3);
  flushTransparentPaint(controller, root);
  LOKA_VERIFY(context.hwnd() == retained);
  LOKA_VERIFY(windowPixel(context.hwnd(), 25, 0) == RGB(0, 0, 0));
  context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

/** The native path is intentionally tested separately from offscreen transfer.
    Child-only paint must remain idempotent until fresh-ground routing exists. */
static void checkCardChildOnlyAndViewportPhase()
{
  checkCardOriginalTransparentRepaintAndEmpty();
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  loka::testing::ScrollViewSeat viewportSeat;
  ScrollViewNode scrollNode(ScrollViewProps(viewportSeat.state()));
  Win32ScrollViewContext viewport(&controller, root, 13, 11, 180, 100, &scrollNode);
  LOKA_VERIFY(viewport.isValid());
  CardBandNode band(CardBandProps(CARD_BAND_BOTTOM, CardStyle(CARD_SHADOW_WIDE, CARD_SHADOW_ALPHA)));
  Win32CardBandContext context(
      &controller, FindWindowExW(viewport.hwnd(), NULL, L"LOKA_SCROLL_VIEW", NULL), 20, 30, 100, 19, &band);
  ShowWindow(root, SW_SHOWNOACTIVATE);
  context.onPropsApplied();
  flushTransparentPaint(controller, root);
  std::vector<COLORREF> first;
  for (int y = 0; y < 19; ++y)
    for (int x = 0; x < 100; ++x)
      first.push_back(windowPixel(context.hwnd(), x, y));
  const RECT partial = {1, 2, 99, 18};
  LOKA_VERIFY(InvalidateRect(context.hwnd(), NULL, FALSE));
  LOKA_VERIFY(UpdateWindow(context.hwnd()));
  LOKA_VERIFY(RedrawWindow(context.hwnd(), &partial, NULL, RDW_INVALIDATE | RDW_UPDATENOW));
  for (int y = 0; y < 19; ++y)
    for (int x = 0; x < 100; ++x)
      LOKA_VERIFY(windowPixel(context.hwnd(), x, y) == first[y * 100 + x]);

  // Instrument the missing ground refresh with a non-ink sentinel, then prove
  // the normal props door does restore it. VM execution supplies the verdict.
  int sentinel = -1;
  for (int i = 0; i < 1900; ++i)
    if (first[i] == GetSysColor(COLOR_BTNFACE))
    {
      sentinel = i;
      break;
    }
  LOKA_VERIFY(sentinel >= 0);
  HDC dc = GetDC(context.hwnd());
  LOKA_VERIFY(dc != NULL);
  LOKA_VERIFY(SetPixelV(dc, sentinel % 100, sentinel / 100, RGB(255, 0, 255)));
  LOKA_VERIFY(ReleaseDC(context.hwnd(), dc));
  LOKA_VERIFY(InvalidateRect(context.hwnd(), NULL, FALSE));
  LOKA_VERIFY(UpdateWindow(context.hwnd()));
  LOKA_VERIFY(windowPixel(context.hwnd(), sentinel % 100, sentinel / 100) == RGB(255, 0, 255));
  context.onPropsApplied();
  flushTransparentPaint(controller, root);
  LOKA_VERIFY(windowPixel(context.hwnd(), sentinel % 100, sentinel / 100) == GetSysColor(COLOR_BTNFACE));

  // The projection rail relayouts children at content minus scroll offset;
  // exercise both signs at a non-eight viewport client origin.
  for (int offset = 1; offset <= 5; offset += 4)
  {
    const loka::core::Frame frame(20 - offset, 30 - offset, 100, 19);
    context.relayout(frame.x, frame.y, frame.width, frame.height);
    flushTransparentPaint(controller, root);
    const loka::core::Frame body = CardBodyInBand(frame, band.props);
    POINT origin = {0, 0};
    MapWindowPoints(context.hwnd(), root, &origin, 1);
    LOKA_VERIFY(origin.x == 13 + frame.x && origin.y == 11 + frame.y);
    std::vector<COLORREF> incremental;
    for (int y = 0; y < 19; ++y)
      for (int x = 0; x < 100; ++x)
      {
        const COLORREF pixel = windowPixel(context.hwnd(), x, y);
        incremental.push_back(pixel);
        // Below the unchanged border only common-table ink may be present.
        if (y >= 3)
        {
          const bool dot = CardShadowStencilInk(CardShadowDensity(band.props.style, body, frame.x + x, frame.y + y),
                                                static_cast<int>(origin.x) + x,
                                                static_cast<int>(origin.y) + y);
          LOKA_VERIFY(pixel == (dot ? RGB(0, 0, 0) : GetSysColor(COLOR_BTNFACE)));
        }
      }
    LOKA_VERIFY(RedrawWindow(root, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW));
    for (int y = 0; y < 19; ++y)
      for (int x = 0; x < 100; ++x)
        LOKA_VERIFY(windowPixel(context.hwnd(), x, y) == incremental[y * 100 + x]);
  }
  ShowWindow(context.hwnd(), SW_HIDE);
  ShowWindow(context.hwnd(), SW_SHOW);
  context.onPropsApplied();
  flushTransparentPaint(controller, root);
  LOKA_VERIFY(band.props.style.ink() == CARD_SHADOW_ALPHA);
  context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  viewport.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

static void checkCardOverPatternedImage()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  TransparentPaintWindow host;
  HWND root = host.window.hwnd();
  Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
  HDC screen = GetDC(root);
  LOKA_VERIFY(screen != NULL);
  HDC memory = CreateCompatibleDC(screen);
  HBITMAP bitmap = CreateCompatibleBitmap(screen, 100, 19);
  LOKA_VERIFY(memory != NULL && bitmap != NULL);
  HGDIOBJ old = SelectObject(memory, bitmap);
  LOKA_VERIFY(old && old != HGDI_ERROR);
  std::vector<COLORREF> ground;
  for (int y = 0; y < 19; ++y)
    for (int x = 0; x < 100; ++x)
    {
      const COLORREF color = ((x / 5 + y / 7) & 1) ? RGB(81, 137, 193) : RGB(209, 111, 57);
      ground.push_back(color);
      LOKA_VERIFY(SetPixelV(memory, x, y, color));
    }
  LOKA_VERIFY(SelectObject(memory, old) == bitmap);
  LOKA_VERIFY(DeleteDC(memory));
  LOKA_VERIFY(ReleaseDC(root, screen));
  const loka::core::resource::Image payload =
      loka::core::resource::Image::FromNative(bitmap, 100, 19, &releaseTestBitmap, NULL);
  LOKA_VERIFY(payload.isValid());
  loka::core::MutableState<loka::core::resource::Image> image(payload);
  ImageViewProps props;
  props.image(&image).size(100, 19).attr(ImageViewAttr().fit(IMAGE_FIT_NONE));
  ImageViewNode imageNode(props);
  Win32ImageViewContext imageContext(&controller, root, 21, 31, 100, 19, &imageNode);
  CardBandNode band(CardBandProps(CARD_BAND_BOTTOM, CardStyle(CARD_SHADOW_WIDE, CARD_SHADOW_ALPHA)));
  // Patterned ground belongs to the parent, never to an overlapping sibling.
  Win32CardBandContext context(&controller, imageContext.hwnd(), 0, 0, 100, 19, &band);
  ShowWindow(root, SW_SHOWNOACTIVATE);
  context.onPropsApplied();
  flushTransparentPaint(controller, root);
  const loka::core::Frame frame(0, 0, 100, 19);
  const loka::core::Frame body = CardBodyInBand(frame, band.props);
  POINT phaseOrigin = {0, 0};
  MapWindowPoints(context.hwnd(), root, &phaseOrigin, 1);
  std::vector<COLORREF> first;
  for (int y = 0; y < 19; ++y)
    for (int x = 0; x < 100; ++x)
    {
      const COLORREF pixel = windowPixel(context.hwnd(), x, y);
      first.push_back(pixel);
      if (y >= 3)
      {
        const bool dot = CardShadowStencilInk(
            CardShadowDensity(band.props.style, body, frame.x + x, frame.y + y), phaseOrigin.x + x, phaseOrigin.y + y);
        LOKA_VERIFY(pixel == (dot ? RGB(0, 0, 0) : ground[y * 100 + x]));
      }
    }
  const RECT partial = {2, 4, 98, 18};
  for (int pass = 0; pass < 3; ++pass)
  {
    if (pass == 0)
    {
      LOKA_VERIFY(InvalidateRect(context.hwnd(), NULL, FALSE));
      LOKA_VERIFY(UpdateWindow(context.hwnd()));
    }
    else if (pass == 1)
      LOKA_VERIFY(RedrawWindow(context.hwnd(), &partial, NULL, RDW_INVALIDATE | RDW_UPDATENOW));
    else
    {
      // Cover and uncover the band to exercise ordinary exposure scheduling.
      HWND cover = CreateWindowExW(
          0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 21, 31, 100, 19, root, NULL, GetModuleHandleW(NULL), NULL);
      LOKA_VERIFY(cover != NULL);
      LOKA_VERIFY(SetWindowPos(cover, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE));
      LOKA_VERIFY(UpdateWindow(cover));
      LOKA_VERIFY(DestroyWindow(cover));
      pumpMessages();
      LOKA_VERIFY(UpdateWindow(context.hwnd()));
    }
    for (int y = 0; y < 19; ++y)
      for (int x = 0; x < 100; ++x)
        LOKA_VERIFY(windowPixel(context.hwnd(), x, y) == first[y * 100 + x]);
  }
  context.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  imageContext.onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
  controller.drainNativeRetirements();
}

/** Native scroll input, fact publication and production child projection are
    all exercised before comparing incremental and fresh viewport pixels. */
static void checkCardScrollInput()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace PropsReconciliationSupport;
  typedef loka::dsl::testing::SceneTestAccess SceneAccess;
  TransparentPaintWindow host;
  HWND rootHwnd = host.window.hwnd();
  Win32ScenePlatformController controller(rootHwnd, loka::win32::Win32DisplayScale(96, RailMetrics()));
  RegisterWin32BuiltInSupport(controller);
  loka::core::MutableState<loka::core::Frame> storage(loka::core::Frame(0, 0, 0, 0));
  loka::core::PushStateTracker tracker;
  tracker.addState(&storage);
  NodeState<loka::core::Frame> viewportState(&storage, &tracker);
  Card card = Card(CardStyle(CARD_SHADOW_WIDE)) << Box().size(120, 60);
  VStack content = VStack() << card << Box().size(120, 300);
  ScrollView declaration = ScrollView(viewportState) << content;
  Scene scene((Boundary<Tree<ScrollView> >(Props<ScrollView>(&declaration))));
  scene.mount(&controller);
  SceneAccess::updateAttached(scene, true);
  settle(scene);
  BoundaryNode *boundary = SceneAccess::rootBoundary(scene);
  LOKA_VERIFY(boundary != NULL);
  controller.onChange(boundary, NODE_DIRTY_NONE, false);
  controller.relayout(200, 140);
  settle(scene);
  ShowWindow(rootHwnd, SW_SHOWNOACTIVATE);
  flushTransparentPaint(controller, rootHwnd);
  HWND viewport =
      FindWindowExW(FindWindowExW(rootHwnd, NULL, L"LOKA_SCROLL_FRAME", NULL), NULL, L"LOKA_SCROLL_VIEW", NULL);
  LOKA_VERIFY(viewport != NULL);
  HWND band = FindWindowExW(viewport, NULL, L"LOKA_CARD_BAND", NULL);
  LOKA_VERIFY(band != NULL);
  RECT before;
  LOKA_VERIFY(GetWindowRect(band, &before));
  SendMessageW(GetParent(viewport),
               WM_VSCROLL,
               MAKEWPARAM(SB_THUMBPOSITION, 5),
               reinterpret_cast<LPARAM>(FindWindowExW(GetParent(viewport), NULL, L"SCROLLBAR", NULL)));
  LOKA_VERIFY(viewportState.get().y == 5);
  controller.relayout(200, 140);
  settle(scene);
  flushTransparentPaint(controller, rootHwnd);
  RECT after, client;
  LOKA_VERIFY(GetWindowRect(band, &after));
  LOKA_VERIFY(after.top == before.top - 5 && after.left == before.left);
  LOKA_VERIFY(GetClientRect(viewport, &client));
  LOKA_VERIFY(client.right > 0 && client.bottom > 0);
  std::vector<COLORREF> incremental;
  for (int y = 0; y < static_cast<int>(client.bottom); ++y)
    for (int x = 0; x < static_cast<int>(client.right); ++x)
      incremental.push_back(windowPixel(viewport, x, y));
  LOKA_VERIFY(RedrawWindow(rootHwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW));
  for (int y = 0; y < static_cast<int>(client.bottom); ++y)
    for (int x = 0; x < static_cast<int>(client.right); ++x)
      LOKA_VERIFY(windowPixel(viewport, x, y) == incremental[y * static_cast<int>(client.right) + x]);
}
