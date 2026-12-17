#ifndef LOKA_WIN32_SCENE_PLATFORM_CONTROLLER_HPP
#define LOKA_WIN32_SCENE_PLATFORM_CONTROLLER_HPP

#include "app/nodes/nestable/ScrollViewRequests.hpp"

#include <windows.h>
#include "Win32TextEnvironment.hpp"
#include "text/Win32TextParking.hpp"
#include "app/layout/TextShaping.hpp"
#include "app/layout/NaturalSizeSource.hpp"
#include "Win32NaturalAnswer.hpp"
#include <vector>
#include "app/layout/RowLayout.hpp"
#include "app/RectSurface.hpp"
#include "app/scene/projection/ProjectionParentScope.hpp"
#include "app/scene/projection/PlatformController.hpp"
#include "app/scene/projection/PlatformLayoutHandler.hpp"
#include "app/scene/projection/PlatformNodeHandler.hpp"
#include "platform/Win32DisplayFont.hpp"
#include "platform/Win32DisplayScale.hpp"

namespace loka
{
  namespace app
  {
    class TextDocumentEditorNode;
  }
} // namespace loka

class PlatformContext;

class Win32TextStore;
class Win32ButtonContext;
class Win32EditTextContext;
class Win32NativeLayoutPass;
class Win32PopupMenuContext;
class Win32OwnedChildWindow;
class Win32TextContext;
class Win32AttributedTextContext;
class Win32ScrollViewContext;

namespace loka
{
  namespace win32
  {
    /** Candidate rail values; shared by scene and pre-scene window projection. */
    app::RailMetrics DefaultRailMetrics();
  }

  namespace core
  {
    namespace scene
    {
      class Node;
    }
  } // namespace core

  namespace app
  {
    class BoxNode;
    class RectSurfaceNode;
    class ScrollViewNode;
  } // namespace app

  namespace dsl
  {
    namespace testing
    {
      class Win32ScenePlatformTestAccess;
    }
  } // namespace dsl

  namespace app
  {
    namespace scene
    {
      class Win32PlatformLayoutTraversal;
    }
  } // namespace app
} // namespace loka

#ifdef TEST_BUILD
namespace loka
{
  namespace win32
  {
    namespace testing
    {
      void failNativeChildWindowCreations(unsigned count, unsigned skip = 0);
      void recordScrollPositionArgument(int position);
      int lastScrollPositionArgument();
      void failScrollInfoReads(unsigned count, unsigned skip = 0);
      bool refuseScrollInfoRead();
      bool refuseNativeChildWindowCreation();
    } // namespace testing
  } // namespace win32
} // namespace loka
#endif

class Win32TextDocumentViewContext;

class Win32ScenePlatformController : public loka::app::scene::IPlatformController,
                                     public loka::app::layout::INaturalSizeSource
{
public:
  virtual loka::app::scene::TextStoreBirth createTextStore(loka::app::TextStoreSource &,
                                                           loka::app::scene::TextStoreRow *,
                                                           loka::app::scene::TextStoreRow *&,
                                                           loka::app::scene::TextStoreReading &);
  Win32TextDocumentViewContext *createTextViewContext(loka::app::TextDocumentEditorNode &, HWND);
  virtual bool attachTextView(loka::app::scene::TextStoreRow &,
                              loka::app::scene::NodeContext &,
                              const loka::app::TextViewPresentation &);
  virtual void detachTextView(loka::app::scene::TextStoreRow &);
  virtual void applyTextViewPresentation(loka::app::scene::TextStoreRow &, const loka::app::TextViewPresentation &);
  virtual void retireTextStore(loka::app::scene::TextStoreRow &);
  virtual bool readTextStore(loka::app::scene::TextStoreRow &, loka::app::scene::TextStoreReading &);
  virtual bool peekTextStore(loka::app::scene::TextStoreRow &);
  virtual bool applyTextRequest(loka::app::scene::TextStoreRow &, unsigned long);
  virtual loka::app::scene::TextChunkResult readTextChunk(
      loka::app::scene::TextStoreRow &, unsigned long &, unsigned long, char *, unsigned long, unsigned long &);
  /** Per lazy row query: a metrics DC for a declared font,
      and for generated lines one extent table and one CALCRECT DC. No list rows walked. */
  virtual bool queryTextHeight(const loka::core::String &text,
                               const loka::app::TextStyle &style,
                               const loka::app::BlockStyle &block,
                               int width,
                               int &out) const;
  /** Direct probes measure one child per call and leave the layout clock alone. */
  virtual bool queryNaturalHeight(loka::app::scene::Node *child, short &height) const;
  virtual bool queryNaturalWidth(loka::app::scene::Node *child, short &width) const;
  /** Retire door for a RectSurface context: takes back that surface's pending
      seat rows so a surface reclaimed during delivery publishes nothing. */
  void cancelRectSurfaceExtent(loka::app::RectSurfaceNode *surface)
  {
    this->rectSurfaceExtentLedger_.cancel(surface);
  }
  enum NativePaintKind
  {
    NATIVE_PAINT_ROOT = 0,
    NATIVE_PAINT_CELL = 1,
    NATIVE_PAINT_IMAGE = 2,
    NATIVE_PAINT_RECT_SURFACE = 3
  };

  /** A layout offer in lu. Geometry moves along a pass; the carried gap is fixed
      when the offer is made (root seed, common-to-native bridge, or the dispatch
      entry's resolution), so the constructor is its only writer. Deliberate twin of
      MacScenePlatformController::LayoutState. */
  struct LayoutState
  {
    typedef int Coordinate;

    LayoutState(int xValue, int yValue, int widthValue, int heightValue, int spacingValue)
        : x(xValue),
          y(yValue),
          width(widthValue),
          height(heightValue),
          spacing_(spacingValue)
    {
    }
    int spacing() const
    {
      return this->spacing_;
    }

    int x;
    int y;
    int width;
    int height;

  private:
    int spacing_;
  };

  struct LayoutNodeResult
  {
    LayoutNodeResult()
        : boundaryWidth(0),
          resultY(0)
    {
    }
    LayoutNodeResult(int width, int y)
        : boundaryWidth(width),
          resultY(y)
    {
    }

    int boundaryWidth;
    int resultY;
  };

  Win32ScenePlatformController(HWND rootHwnd,
                               const loka::win32::Win32DisplayScale &displayScale,
                               PlatformContext *platformContext = 0);
  virtual ~Win32ScenePlatformController();
  /** Capture borrows the Window's ancestor context; standalone controllers
      without that owner refuse. No Image retains this controller. */
  bool captureWindowClientBitmap(HWND hwnd, loka::core::resource::Image &out) const;

  static void requestDirtyRect(HWND targetHwnd, const RECT *rect, BOOL eraseBackground);
  static void requestDirtySubtree(HWND targetHwnd, const RECT *rect, BOOL eraseBackground);
  /** The repaint path of a transparent child (#1199): its parent repaints the
      child's rectangle, ground and overlapping siblings included, before the
      child draws its foreground. Answers false when the child has no parent
      or no rectangle, and requests nothing then. */
  static bool requestTransparentChildRepaint(HWND child);
  /** Shared root/viewport ground for WM_PAINT, including paint-only damage. */
  static void paintWindowGround(HDC dc, const RECT &rect);
  static void redrawDirtySubtreeNow(HWND targetHwnd, const RECT *rect, BOOL eraseBackground);
  static void noteNativePaint(HWND targetHwnd, NativePaintKind kind, bool eraseBackground);

  virtual void onChange(loka::app::scene::Node *rootNode, loka::app::scene::NodeDirtyFlags flags, bool fullRebuild);
  virtual void onBoundaryApply(loka::app::scene::Node *rootNode,
                               loka::app::scene::BoundaryNode *boundary,
                               const loka::app::scene::BoundaryLocalApplyInfo &info,
                               const loka::app::scene::PlatformApplyPlan &plan);
  virtual bool canSkipGlobalChangeForBoundaryLocalPaint() const
  {
    return true;
  }
  virtual bool readNativeFocus(loka::app::scene::NodeContext *&out);
  virtual bool applyNativeFocus(loka::app::scene::NodeContext &ctx);
  virtual void beginApplyCycle();
  virtual void synchronize();
  virtual bool hasPendingSync() const;
  virtual void drainNativeRetirements();
  virtual void destroy();
  virtual void releaseMenu();
  virtual void releaseNodeContexts(loka::app::scene::Node *node);
  virtual bool prepareProjectedLayout(loka::app::scene::Node *node, loka::app::scene::LayoutState &state);
  virtual bool registerNodeHandler(loka::app::scene::IPlatformNodeHandler *handler);

  bool handleCommand(WPARAM wParam, LPARAM lParam);
  /** Relayout entry for WM_SIZE and other device-pixel client readings. */
  void relayoutNativeClientPixels(int clientWidth, int clientHeight);
  void relayout(int clientWidth, int clientHeight);
  virtual bool readTextEnvironment(loka::app::scene::TextEnvironmentStamp &out) const
  {
    // Rail metrics are fixed for this controller. Font installation may lag DPI.
    out = loka::app::scene::TextEnvironmentStamp(this->displayScale_.dpi(), this->displayFont_.get());
    return true;
  }
  /** Replaces the projection fact and makes the native subtree's DPI-derived
      font retryably converge without exposing an unowned font handle. */
  void updateDisplayScale(const loka::win32::Win32DisplayScale &displayScale);
  const loka::win32::Win32DisplayScale &displayScale() const
  {
    return this->displayScale_;
  }
  const loka::win32::Win32FontResolution &textFont(const loka::app::TextStyle &style) const
  {
    return this->displayFont_.find(style);
  }
  /** Once per refused leaf visit, restore its inputs and arm the root timer. O(1), no rows walked. */
  void refuseMeasurement(loka::app::scene::Node *node, const loka::app::scene::LayoutState &state);
  /** Check each root WM_TIMER in O(1). Once per accepted timer the window synchronously
      enqueues the root projection via SceneProjectionTransaction::enqueue, which searches
      the Scene's pending targets. The later layout visits the root subtree. */
  bool consumeMeasurementRetry(HWND hwnd, UINT_PTR id);
  /** Queue root layout and wake the message loop. */
  void requestRelayout();
  loka::app::TextShaping textShaping() const { return this->textShaping_; }
  /** One construction-time height for Row alignment and Button layout;
      a declined native measurement keeps the fallback. */
  const loka::app::layout::RowLayoutMetrics &rowLayoutMetrics() const
  {
    return this->rowLayoutMetrics_;
  }

  /** Explicit message-face fallback. Installation and replacement share this policy. */
  static HFONT fallbackFont(const loka::win32::Win32DisplayFont &fonts, const loka::app::TextStyle &style)
  {
    const loka::win32::Win32FontResolution &resolved = fonts.find(style);
    bool on = false;
    return resolved.font() ? resolved.font() : fonts.get(style.queryUnderline(on) && on);
  }
  HFONT fallbackFont(const loka::app::TextStyle &style) const
  {
    return fallbackFont(this->displayFont_, style);
  }

  HFONT displayFont() const
  {
    return this->displayFont_.get();
  }
  HWND rootHwnd() const
  {
    return rootHwnd_;
  }
  /** Native parent for a projected child. The root remains the default;
      an active ScrollView scope supplies its viewport HWND. */
  HWND projectionParentHwnd() const
  {
    return static_cast<HWND>(this->projectionParentScopes_.current().nativeParent);
  }
  void queueNativeRetirement(HWND hwnd);

private:
  /** Owns the first outstanding measurement retry for this root. */
  class MeasurementRetry
  {
  public:
    MeasurementRetry()
        : armed_(NULL)
    {
    }
    ~MeasurementRetry()
    {
      this->cancel();
    }
    void arm(HWND hwnd);
    bool consume(HWND hwnd, UINT_PTR id);
    void cancel();

  private:
    HWND armed_;
    MeasurementRetry(const MeasurementRetry &);
    MeasurementRetry &operator=(const MeasurementRetry &);
  };
  MeasurementRetry measurementRetry_;
  Win32TextParking textParking_;
  // A rail declares one binding after its ledger.
  TextStoreAdmissionBinding textStoreBinding_;
  /** One Button width probe measures one label plus title insets, with no row walk. */
  Win32NaturalAnswer measurePushButtonNaturalWidth(const loka::core::String &label, short &width) const;

  Win32NaturalAnswer measureNaturalWidth(loka::app::scene::Node *child, short &width) const;
  Win32NaturalAnswer measureNaturalHeight(loka::app::scene::Node *child, short &height) const;

  /** Traversal completes each leaf query here. O(1) timer admission, no row walk. */
  bool answerLayoutNatural(Win32NaturalAnswer answer);

  friend class ::loka::dsl::testing::Win32ScenePlatformTestAccess;
  friend class ::loka::app::scene::Win32PlatformLayoutTraversal;
  friend class ::Win32NativeLayoutPass;
  friend class ::Win32OwnedChildWindow;
  friend class ::Win32TextDocumentViewContext;
  friend class ::Win32TextStore;
  friend class ::Win32TextContext;
  friend class ::Win32AttributedTextContext;
  friend void RegisterWin32BuiltInSupport(Win32ScenePlatformController &controller);

  struct RedrawStats
  {
    RedrawStats()
        : onChangeCalls(0),
          onBoundaryApplyCalls(0),
          lastOnChangeFlags(loka::app::scene::NODE_DIRTY_NONE),
          lastOnChangeRequiredLayout(false),
          lastOnChangeFullRebuild(false),
          queuedFullWindowInvalidates(0),
          queuedRectInvalidates(0),
          queuedLayoutBoundsInvalidates(0),
          queuedPaintBoundsInvalidates(0),
          queuedMissingBoundsInvalidates(0),
          queuedCompositedInvalidates(0),
          queuedOpaquePaintInvalidates(0),
          queuedGenericPaintInvalidates(0),
          rootEraseCount(0),
          rootPaintCount(0),
          cellEraseCount(0),
          cellPaintCount(0),
          imageEraseCount(0),
          imagePaintCount(0),
          rectSurfaceEraseCount(0),
          rectSurfacePaintCount(0)
    {
    }

    void reset()
    {
      onChangeCalls = 0;
      onBoundaryApplyCalls = 0;
      lastOnChangeFlags = loka::app::scene::NODE_DIRTY_NONE;
      lastOnChangeRequiredLayout = false;
      lastOnChangeFullRebuild = false;
      queuedFullWindowInvalidates = 0;
      queuedRectInvalidates = 0;
      queuedLayoutBoundsInvalidates = 0;
      queuedPaintBoundsInvalidates = 0;
      queuedMissingBoundsInvalidates = 0;
      queuedCompositedInvalidates = 0;
      queuedOpaquePaintInvalidates = 0;
      queuedGenericPaintInvalidates = 0;
      rootEraseCount = 0;
      rootPaintCount = 0;
      cellEraseCount = 0;
      cellPaintCount = 0;
      imageEraseCount = 0;
      imagePaintCount = 0;
      rectSurfaceEraseCount = 0;
      rectSurfacePaintCount = 0;
    }

    int onChangeCalls;
    int onBoundaryApplyCalls;
    loka::app::scene::NodeDirtyFlags lastOnChangeFlags;
    bool lastOnChangeRequiredLayout;
    bool lastOnChangeFullRebuild;
    int queuedFullWindowInvalidates;
    int queuedRectInvalidates;
    int queuedLayoutBoundsInvalidates;
    int queuedPaintBoundsInvalidates;
    int queuedMissingBoundsInvalidates;
    int queuedCompositedInvalidates;
    int queuedOpaquePaintInvalidates;
    int queuedGenericPaintInvalidates;
    int rootEraseCount;
    int rootPaintCount;
    int cellEraseCount;
    int cellPaintCount;
    int imageEraseCount;
    int imagePaintCount;
    int rectSurfaceEraseCount;
    int rectSurfacePaintCount;
  };

  struct PendingInvalidate
  {
    PendingInvalidate()
        : hwnd(0),
          eraseBackground(TRUE),
          fullWindow(false),
          includeChildren(false)
    {
      rect.left = rect.top = rect.right = rect.bottom = 0;
    }
    HWND hwnd;
    RECT rect;
    BOOL eraseBackground;
    bool fullWindow;
    bool includeChildren;
  };

  static LayoutNodeResult DispatchProjectedLayout(
      Win32ScenePlatformController *controller,
      loka::app::scene::Node *node,
      const LayoutState &state);

  static int layoutContainerChild(void *context, loka::app::scene::Node *child, const LayoutState &state);
  int layoutNodeFromSceneState(loka::app::scene::Node *node, const loka::app::scene::LayoutState &state);
  int layoutNode(loka::app::scene::Node *node, const LayoutState &state);
  bool layoutContainerBody(loka::app::scene::Node *node, const LayoutState &state, int &resultY);
  LayoutNodeResult layoutClipBox(loka::app::scene::Node *node, const LayoutState &state, int declaredWidth);
  LayoutNodeResult computeLayoutResult(loka::app::scene::Node *node, const LayoutState &state);
  /** Completed layout and request capability of this projection visit. */
  struct ScrollViewLayoutResult
  {
    ScrollViewLayoutResult(const LayoutNodeResult &value, const loka::app::ScrollViewVisit &outcome)
        : layout(value),
          visit(outcome)
    {
    }
    const LayoutNodeResult layout;
    const loka::app::ScrollViewVisit visit;
  };
  ScrollViewLayoutResult layoutScrollViewNode(loka::app::ScrollViewNode *scrollView, const LayoutState &state);
  bool applyScrollViewRequest(loka::app::ScrollViewNode &node,
                              const ScrollViewLayoutResult &result,
                              const loka::app::ScrollDestination &destination);
  int applyBoundaryLayoutResult(loka::app::scene::BoundaryNode *boundary, int x, int y, const LayoutNodeResult &result);
  LayoutNodeResult layoutRectSurfaceNode(loka::app::RectSurfaceNode *surface, const LayoutState &state);
  bool narrowLayoutState(const LayoutState &state,
                         loka::app::scene::LayoutState &narrowed,
                         bool applyProjection);
  bool refuseNarrowingInScrollScope(int resultY);
  void refuseScrollViewShortRange();
  void performLayout(int clientWidth, int clientHeight);
  /** Hidden replacement copies already-native geometry and inserts immediately above old. */
  static bool positionNativeReplacement(HWND fresh, HWND old);
  /** Commit-time visibility swap of a covering replacement; draws nothing, leaves fresh invalid. */
  static void swapNativeReplacement(HWND fresh, HWND old);
  /** Position and first-show one projected HWND; suppress redraw only in a layout pass. */
  void showNativeWindowAt(HWND hwnd, const loka::win32::NativeRect &geometry);
  /** Position one projected HWND. A root layout pass suppresses per-child
      repaint and presents the completed native layout once at the pass end. */
  void positionNativeWindow(HWND hwnd, const loka::win32::NativeRect &geometry);
  void resizeNativeWindow(HWND hwnd, const loka::win32::NativeRect &geometry);
  void raiseNativeWindow(HWND hwnd);
  HWND createNativeChildWindow(DWORD exStyle,
                               LPCWSTR className,
                               LPCWSTR windowName,
                               DWORD style,
                               const loka::win32::NativeRect &geometry,
                               HWND parent,
                               HMENU menu,
                               HINSTANCE instance,
                               void *createParameter);
  void applyDisplayFontToNativeSubtree(const loka::win32::Win32DisplayFont &replacement);
  Win32TextEnvironment textEnvironment_;
  void ensureDisplayFont();
  void clearContexts();
  void clearNodeContexts(loka::app::scene::Node *node);
  int measureClientWidth(int requestedWidth) const;
  void queueDirtyRect(HWND targetHwnd, const loka::win32::NativeRect *rect, BOOL eraseBackground, bool includeChildren);
  static UINT pendingInvalidationFlags(const PendingInvalidate &entry);
  /** Flush queued native damage; opaque sibling units are excluded by clipping. */
  void flushPendingInvalidations(bool updateNow);
  void dumpRedrawStatsIfNeeded();

  PlatformContext *const platformContext_; // Ancestor outlives this controller and its contexts.
  HWND rootHwnd_;
  Win32NativeLayoutPass *activeNativeLayoutPass_;
  loka::app::RectSurfaceExtentLedger rectSurfaceExtentLedger_;
  loka::app::scene::ProjectionParentScopeStack projectionParentScopes_;
  loka::app::scene::PlatformLayoutHandlerRegistry layoutHandlerRegistry_;
  loka::app::scene::PlatformNodeHandlerRegistry nodeHandlerRegistry_;
  loka::app::scene::Node *rootNode_;
  int clientWidth_;
  int clientHeight_;
  const loka::app::RailMetrics railMetrics_;
  const loka::app::TextShaping textShaping_;
  loka::win32::Win32DisplayScale displayScale_;
  loka::win32::Win32DisplayFont displayFont_;
  // Keep the construction measurement across DPI changes: Stack owns a copy.
  // Font and inset scale together; remeasurement could split Row/Button heights.
  const loka::app::layout::RowLayoutMetrics rowLayoutMetrics_;
  std::vector<PendingInvalidate> pendingInvalidations_;
  std::vector<HWND> retiredWindows_;
  RedrawStats redrawStats_;
};

#endif // LOKA_WIN32_SCENE_PLATFORM_CONTROLLER_HPP
