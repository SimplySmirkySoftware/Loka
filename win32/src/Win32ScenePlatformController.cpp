#include "text/Win32TextStore.hpp"
#include "context/Win32TextDocumentViewContext.hpp"
#include "app/nodes/nestable/ScrollViewSettlement.hpp"
#include "context/Win32ZStackContext.hpp"
#include "context/Win32ClipBoxContext.hpp"
#include <new>
#include "app/nodes/controls/Card.hpp"
#include "Win32PaintGround.hpp"
#include "Win32Window.hpp"
#include "Win32InputDoor.hpp"
#include "Win32ScenePlatformController.hpp"
#include "Win32BitmapCapture.hpp"
#include "platform/Win32String.hpp"
#include "context/Win32FocusParticipant.hpp"
#include "context/Win32EditTextBridge.hpp"
#include "app/layout/CanvasLayout.hpp"
#include "Win32BuiltInSupport.hpp"
#include "app/nodes/AttributedText.hpp"
#include "app/scene/boundary/Boundary.hpp"
#include "app/scene/projection/CollectPaintAnswers.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/controls/Button.hpp"
#include "app/nodes/controls/EditText.hpp"
#include "app/nodes/controls/TextEditor.hpp"
#include "app/nodes/controls/Cell.hpp"
#include "app/nodes/controls/Ribbon.hpp"
#include "app/nodes/controls/PopupMenu.hpp"
#include "app/nodes/ImageView.hpp"
#include <cassert>
#include <climits>
#include <windows.h>
#include <cstdio>
#include <map>
#include <vector>
#include "app/nodes/nestable/Box.hpp"
#include "app/nodes/nestable/Grid.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/nestable/ScrollView.hpp"
#include "app/nodes/nestable/ZStack.hpp"
#include "app/RectSurface.hpp"
#include "app/layout/FallbackControlMetrics.hpp"
#include "Win32SceneLayout.hpp"
#include "app/layout/StackGaps.hpp"
#include "app/layout/LayoutHeuristics.hpp"
#include "app/layout/PlatformBuiltinLayoutHandlers.hpp"
#include "app/layout/BoxLayout.hpp"
#include "app/layout/FramedLayout.hpp"
#include "app/layout/ColumnLayout.hpp"
#include "app/layout/GridLayout.hpp"
#include "app/layout/RowLayout.hpp"
#include "app/layout/ZStackLayout.hpp"
#include "app/scene/Node.hpp"
#include "core/Profiler.hpp"
#include "context/Win32ButtonContext.hpp"
#include "context/Win32TextContext.hpp"
#include "context/Win32EditTextContext.hpp"
#include "context/Win32TextEditorContext.hpp"
#include "context/Win32CellContext.hpp"
#include "context/Win32PopupMenuContext.hpp"
#include "context/Win32ImageViewContext.hpp"
#include "context/Win32OpenFileDialogContext.hpp"
#include "context/Win32RectSurfaceContext.hpp"
#include "context/Win32ScrollViewContext.hpp"

namespace
{
  // Root windows only. The editor uses timer 853 on its child HWND.
  const UINT_PTR kMeasurementRetryId = 854;
  // Requested interval. Windows may deliver WM_TIMER later.
  const UINT kMeasurementRetryIntervalMs = 500;

  // Deliberate Toolbox twin: eight logical display units per title side.
  const int kPushButtonTitleInsetDips = 8;

  // #1325 owner ruling, Win32 VM probe (96 dpi, Yu Gothic UI, comctl32 v6):
  // tmHeight 15; BCM_GETIDEALSIZE 23 = 15 + 2 * (text margin 1 + theme margin 3).
  // One-line titles use tmHeight alone, without tmExternalLeading.
  const int kPushButtonVerticalTitleInsetDips = 4;

  /** Borrows a window DC with the display font selected for one measurement. */
  class PushButtonMeasurementDC
  {
  public:
    PushButtonMeasurementDC(HWND root, HFONT font)
        : root_(root), dc_(font ? GetDC(root) : NULL),
          previous_(this->dc_ ? SelectObject(this->dc_, font) : NULL)
    {
    }
    ~PushButtonMeasurementDC()
    {
      if (this->get())
        SelectObject(this->dc_, this->previous_);
      if (this->dc_)
        ReleaseDC(this->root_, this->dc_);
    }
    HDC get() const
    {
      return this->previous_ && this->previous_ != HGDI_ERROR ? this->dc_ : NULL;
    }
  private:
    HWND root_;
    HDC dc_;
    HGDIOBJ previous_;
    PushButtonMeasurementDC(const PushButtonMeasurementDC &);
    PushButtonMeasurementDC &operator=(const PushButtonMeasurementDC &);
  };

  // Twin of measurePushButtonNaturalWidth: same font, DC, bound and decline rules.
  loka::app::layout::RowLayoutMetrics MeasureRowLayoutMetrics(
      HWND root, const loka::win32::Win32DisplayScale &scale, HFONT font)
  {
    loka::app::layout::RowLayoutMetrics metrics = loka::app::layout::FallbackControlMetrics::rowLayout();

    PushButtonMeasurementDC dc(root, font);
    TEXTMETRICW text;
    if (!dc.get() || !GetTextMetricsW(dc.get(), &text) || text.tmHeight <= 0)
      return metrics;
    // DIPs follow dpi only: spaceScale is the rail's layout ratio, not the control's margin.
    const int inset = loka::win32::Win32DisplayScale(scale.dpi()).nativeLength(0, kPushButtonVerticalTitleInsetDips).px;
    if (inset < 0 || inset > (INT_MAX - text.tmHeight) / 2)
      return metrics;
    const int height = scale.measurementToLu(static_cast<int>(text.tmHeight) + 2 * inset);
    if (height > 0 && height <= SHRT_MAX)
      metrics.buttonHeight = height;
    return metrics;
  }

  /** One installation contract for registration protection and paint lookup.
      Unknown handler contexts are never cast by the paint walk. */
  struct PaintContextKind
  {
    loka::app::scene::NodeKind kind;
    const void *typeKey;
  };
  const PaintContextKind kPaintContextKinds[] = {
      {loka::app::scene::NODE_KIND_ATTRIBUTED_TEXT, loka::app::scene::NodeTypeToken<loka::app::AttributedTextNode>()},
      {loka::app::scene::NODE_KIND_RECT_SURFACE, loka::app::scene::NodeTypeToken<loka::app::RectSurfaceNode>()},
      {loka::app::scene::NODE_KIND_TEXT, loka::app::scene::NodeTypeToken<loka::app::TextNode>()},
      {loka::app::scene::NODE_KIND_BUTTON, loka::app::scene::NodeTypeToken<loka::app::ButtonNode>()},
      {loka::app::scene::NODE_KIND_EDIT_TEXT, loka::app::scene::NodeTypeToken<loka::app::EditTextNode>()},
      {loka::app::scene::NODE_KIND_UNKNOWN, loka::app::scene::NodeTypeToken<loka::app::TextDocumentEditorNode>()},
      {loka::app::scene::NODE_KIND_TEXT_EDITOR, loka::app::scene::NodeTypeToken<loka::app::TextEditorNode>()},
      {loka::app::scene::NODE_KIND_POPUP_MENU, loka::app::scene::NodeTypeToken<loka::app::PopupMenuNode>()},
      {loka::app::scene::NODE_KIND_CARD_BAND, loka::app::scene::NodeTypeToken<loka::app::CardBandNode>()},
      {loka::app::scene::NODE_KIND_RIBBON_GROUP_EDGE,
       loka::app::scene::NodeTypeToken<loka::app::RibbonGroupEdgeNode>()},
      {loka::app::scene::NODE_KIND_CELL, loka::app::scene::NodeTypeToken<loka::app::CellNode>()},
      {loka::app::scene::NODE_KIND_IMAGE_VIEW, loka::app::scene::NodeTypeToken<loka::app::ImageViewNode>()},
      {loka::app::scene::NODE_KIND_SCROLL_VIEW, loka::app::scene::NodeTypeToken<loka::app::ScrollViewNode>()}};

  /** Read-only adapter: one query per attached native resident. The table is
      fixed rail metadata, not a walk through another owner's live rows. */
  struct Win32PaintAnswerSource
  {
    /** Exact damage may share a conservative, non-erasing destination only when true. */
    enum { kMergesExactDamage = 0 };
    bool queryPaintAnswer(loka::app::scene::Node *node,
                          loka::app::scene::NodeContext *context,
                          const loka::app::scene::PaintQuery &query,
                          loka::app::scene::PaintAnswer &answer)
    {
      using namespace loka::app::scene;
      for (size_t i = 0; i < sizeof(kPaintContextKinds) / sizeof(kPaintContextKinds[0]); ++i)
      {
        if (node->kind() == kPaintContextKinds[i].kind && node->nodeTypeKey() == kPaintContextKinds[i].typeKey)
        {
          answer = context ? static_cast<NativeNodeContext *>(context)->queryPaintDamage(query)
                           : PaintAnswer::refused(PAINT_REFUSED_NO_CONTEXT);
          return true;
        }
      }
      switch (node->kind())
      {
      case NODE_KIND_OPEN_FILE_DIALOG:
      case NODE_KIND_CONFIRM_DIALOG:
      case NODE_KIND_BOX:
      case NODE_KIND_CARD:
      case NODE_KIND_RIBBON_GROUP:
      case NODE_KIND_ZSTACK:
      case NODE_KIND_GRID:
      case NODE_KIND_STACK:
      case NODE_KIND_CANVAS:
        return false;
      case NODE_KIND_ATTRIBUTED_TEXT:
        break;
      case NODE_KIND_UNKNOWN:
        if (!node->asProjectedLayoutNode())
          return false;
        break;
      case NODE_KIND_SCROLL_BAR:
      case NODE_KIND_RECT_SURFACE:
      case NODE_KIND_TEXT:
      case NODE_KIND_BUTTON:
      case NODE_KIND_EDIT_TEXT:
      case NODE_KIND_TEXT_EDITOR:
      case NODE_KIND_POPUP_MENU:
      case NODE_KIND_CARD_BAND:
      case NODE_KIND_RIBBON_GROUP_EDGE:
      case NODE_KIND_CELL:
      case NODE_KIND_IMAGE_VIEW:
      case NODE_KIND_SCROLL_VIEW:
        break;
      }
      answer = PaintAnswer::refused(context ? PAINT_REFUSED_UNSUPPORTED_KIND : PAINT_REFUSED_NO_CONTEXT);
      return true;
    }
  };

  typedef std::map<HWND, Win32ScenePlatformController *> Win32ControllerMap;
  Win32ControllerMap gControllersByRootHwnd;

  struct DisplayFontReplacement
  {
    const loka::win32::Win32DisplayFont &previous;
    const loka::win32::Win32DisplayFont &next;
  };

  BOOL CALLBACK ApplyDisplayFont(HWND hwnd, LPARAM fontValue)
  {
    const DisplayFontReplacement &fonts = *reinterpret_cast<const DisplayFontReplacement *>(fontValue);
    Win32TextContext *text = Win32TextContext::fromWindow(hwnd);
    Win32TextDocumentViewContext *view = Win32TextDocumentViewContext::fromWindow(hwnd);
    loka::app::TextStyle style;
    HFONT applied;
    if (text && text->queryFontStyle(style))
      applied = Win32ScenePlatformController::fallbackFont(fonts.next, style);
    else if (view)
      applied = Win32ScenePlatformController::fallbackFont(
          fonts.next, static_cast<loka::app::TextDocumentEditorNode *>(view->owner())->props.presentation_.style());
    else if (Win32TextEditorContext::fromWindow(hwnd))
      applied = Win32ScenePlatformController::fallbackFont(fonts.next, loka::app::TextStyle() + loka::app::Monospace);
    else
    {
      const HFONT previous = reinterpret_cast<HFONT>(SendMessageW(hwnd, WM_GETFONT, 0, 0));
      applied = fonts.previous.replacementFor(previous, fonts.next);
    }
    // An attached document EDIT re-applies its whole presentation: WM_SETFONT resets its margins,
    // and the margins scale with the display (displayScale_ is already the new one here).
    Win32TextStore *store = view ? view->store() : 0;
    if (store && store->edit() == hwnd)
      store->present(static_cast<loka::app::TextDocumentEditorNode *>(view->owner())->props.presentation_, applied);
    else
      SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(applied), TRUE);
    return TRUE;
  }

} // namespace

/** Stack owner for one native layout presentation. Contexts keep their usual
    relayout doors, while the controller borrows the outermost pass during the
    synchronous traversal. Reentrant layout scopes join that pass. The borrow
    is removed before RedrawWindow can re-enter native message handling. */
class Win32NativeLayoutPass
{
public:
  explicit Win32NativeLayoutPass(Win32ScenePlatformController *controller)
      : controller_(controller)
  {
    assert(this->controller_);
    if (!this->controller_->activeNativeLayoutPass_)
    {
      this->controller_->activeNativeLayoutPass_ = this;
    }
  }

  ~Win32NativeLayoutPass()
  {
    assert(this->controller_);
    if (this->controller_->activeNativeLayoutPass_ != this)
    {
      assert(this->controller_->activeNativeLayoutPass_
             && "a nested Win32 native layout pass must share an outer owner");
      return;
    }
    this->controller_->activeNativeLayoutPass_ = 0;
    this->controller_->rectSurfaceExtentLedger_.flush();
    if (this->controller_->rootHwnd_)
    {
      RedrawWindow(this->controller_->rootHwnd_,
                   NULL,
                   NULL,
                   RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
  }

  void positionNativeWindow(HWND hwnd, const loka::win32::NativeRect &geometry)
  {
    const RECT &nativeRect = geometry.r;
    MoveWindow(hwnd,
               nativeRect.left,
               nativeRect.top,
               nativeRect.right - nativeRect.left,
               nativeRect.bottom - nativeRect.top,
               FALSE);
  }

private:
  Win32ScenePlatformController *controller_;

  Win32NativeLayoutPass(const Win32NativeLayoutPass &);
  Win32NativeLayoutPass &operator=(const Win32NativeLayoutPass &);
};

namespace loka
{
  namespace app
  {
    namespace scene
    {
      class Win32PlatformLayoutTraversal : public IPlatformLayoutTraversal
      {
      public:
        explicit Win32PlatformLayoutTraversal(Win32ScenePlatformController *controller)
            : controller_(controller),
              layoutResultY_(0)
        {
        }

        virtual bool queryNaturalWidth(Node *child, short &width) const
        {
          return this->controller_ && this->controller_->queryNaturalWidth(child, width);
        }

        virtual bool queryNaturalHeight(Node *child, short &height) const
        {
          return this->controller_ && this->controller_->queryNaturalHeight(child, height);
        }

        virtual int layoutChild(Node *child, const LayoutState &state)
        {
          if (!this->controller_)
          {
            return state.y;
          }
          const int result = this->controller_->layoutNodeFromSceneState(child, state);
          if (this->controller_->refuseNarrowingInScrollScope(result))
          {
            return state.y;
          }
          this->layoutResultY_ = static_cast<short>(result);
          return result;
        }

        // Deliberate twin of MacPlatformLayoutTraversal::refuseLayoutResultY
        // in apple/macos/src/MacScenePlatformController.mm. Like Null, refusal must reach
        // the viewport channel even when no projected child is dispatched.
        // Constant work per handler admission; no rows are walked here.
        virtual bool refuseLayoutResultY(int y)
        {
          if (this->controller_ && this->controller_->refuseNarrowingInScrollScope(y))
            return true;
          return IPlatformLayoutTraversal::refuseLayoutResultY(y);
        }

        virtual void setLayoutResultY(short y)
        {
          this->layoutResultY_ = y;
        }

        virtual short layoutResultY() const
        {
          return this->layoutResultY_;
        }

      private:
        Win32ScenePlatformController *controller_;
        short layoutResultY_;
      };
    } // namespace scene
  } // namespace app
} // namespace loka

bool Win32ScenePlatformController::measurePushButtonNaturalWidth(
    const loka::core::String &label, short &width) const
{
  const HFONT font = this->displayFont_.get();
  if (!font)
    return false;
  std::wstring wide;
  if (!loka::win32::MaterializeWideString(label, wide)
      || wide.size() > static_cast<std::size_t>(INT_MAX))
    return false;
  PushButtonMeasurementDC dc(this->rootHwnd_, font);
  if (!dc.get())
    return false;
  SIZE extent = {0, 0};
  const BOOL measured = GetTextExtentPoint32W(dc.get(), wide.c_str(), static_cast<int>(wide.size()), &extent);
  if (!measured || extent.cx < 0)
    return false;
  const int inset = this->displayScale_.nativeLength(0, kPushButtonTitleInsetDips).px;
  if (inset < 0 || inset > (INT_MAX - extent.cx) / 2)
    return false;
  // GDI reports pixels; Row seats are logical, and HWND relayout projects edges.
  const int logicalWidth = this->displayScale_.measurementToLu(static_cast<int>(extent.cx) + 2 * inset);
  if (logicalWidth <= 0 || logicalWidth > SHRT_MAX)
    return false;
  width = static_cast<short>(logicalWidth);
  return true;
}

bool Win32ScenePlatformController::queryNaturalHeight(loka::app::scene::Node *child, short &height) const
{
  return child && child->asTextNode() && Win32TextContext::queryNaturalHeight(child->asTextNode(), this, height);
}

bool Win32ScenePlatformController::queryNaturalWidth(loka::app::scene::Node *child, short &width) const
{
  if (child && child->asTextNode())
    return Win32TextContext::queryNaturalWidth(child->asTextNode(), this, width);
  if (loka::app::ImageViewNode *image = child ? child->asImageViewNode() : 0)
  {
    // No HWND, HDC, or font is needed; a controller with a NULL root answers too.
    int pixels = 0;
    if (!loka::app::queryIntrinsicImageWidth(image->props, pixels))
      return false;
    // Win32ImageViewContext::layout reserves zero for Empty; only positive natural widths answer here.
    const int lu = this->displayScale().intrinsicPixelsToLu(pixels);
    if (lu <= 0 || lu > SHRT_MAX)
      return false;
    width = static_cast<short>(lu);
    return true;
  }
  loka::app::ButtonNode *button = child ? child->asButtonNode() : 0;
  // Win32ButtonContext leaves its initial empty title alone without a text State.
  if (!button || !button->props.text_)
    return false;
  return this->measurePushButtonNaturalWidth(button->props.text_->get(), width);
}

/** Measured 2026-09-19 (#818): the 9 pt message font is 12 px at 96 dpi,
    approximately 12 lu. The 75x23 px standard button and native margins
    motivate the candidate space ratio. Fixed controls keep their native font.
    These are candidate values for visual review, not golden-baked values. */
loka::app::RailMetrics loka::win32::DefaultRailMetrics()
{
  return app::RailMetrics(app::Ratio(1, 1), app::Ratio(5, 4));
}

Win32ScenePlatformController::Win32ScenePlatformController(HWND rootHwnd,
                                                           const loka::win32::Win32DisplayScale &displayScale,
                                                           PlatformContext *platformContext)
    : textStoreBinding_(*this, this->textParking_.ledger()),
      platformContext_(platformContext),
      rootHwnd_(rootHwnd),
      activeNativeLayoutPass_(0),
      rectSurfaceExtentLedger_(),
      projectionParentScopes_(rootHwnd),
      rootNode_(0),
      clientWidth_(0),
      clientHeight_(0),
      railMetrics_(displayScale.railMetrics()),
      textShaping_(loka::app::PER_RUN),
      displayScale_(displayScale.dpi(), this->railMetrics_),
      displayFont_(this->displayScale_),
      rowLayoutMetrics_(MeasureRowLayoutMetrics(rootHwnd, this->displayScale_, this->displayFont_.get()))
{
  RegisterWin32BuiltInSupport(*this);
  if (rootHwnd_)
  {
    gControllersByRootHwnd[rootHwnd_] = this;
  }
}

bool Win32ScenePlatformController::captureWindowClientBitmap(HWND hwnd, loka::core::resource::Image &out) const
{
  return loka::win32::CaptureWindowClientBitmap(this->platformContext_, hwnd, out);
}

Win32ScenePlatformController::~Win32ScenePlatformController()
{
  assert(!this->activeNativeLayoutPass_
         && "a Win32 controller must outlive its stack-owned native layout pass");
  if (rootHwnd_)
  {
    Win32ControllerMap::iterator it = gControllersByRootHwnd.find(rootHwnd_);
    if (it != gControllersByRootHwnd.end() && it->second == this)
    {
      gControllersByRootHwnd.erase(it);
    }
  }
  clearContexts();
  this->textParking_.destroy();
  this->drainNativeRetirements();
}

void Win32ScenePlatformController::requestDirtyRect(HWND targetHwnd, const RECT *rect, BOOL eraseBackground)
{
  if (!targetHwnd)
  {
    return;
  }
  HWND root = GetAncestor(targetHwnd, GA_ROOT);
  if (!root)
  {
    root = targetHwnd;
  }
  Win32ControllerMap::iterator it = gControllersByRootHwnd.find(root);
  if (it == gControllersByRootHwnd.end() || !it->second)
  {
    InvalidateRect(targetHwnd, rect, eraseBackground);
    return;
  }
  if (it->second->activeNativeLayoutPass_)
  {
    return;
  }
  const RECT empty = {0, 0, 0, 0};
  const loka::win32::NativeRect native = loka::win32::Win32DisplayScale::fromDevicePixels(rect ? *rect : empty);
  it->second->queueDirtyRect(targetHwnd, rect ? &native : 0, eraseBackground, false);
}

bool Win32ScenePlatformController::registerNodeHandler(loka::app::scene::IPlatformNodeHandler *handler)
{
  // Box and Card own their clip-box context, as on macOS and Toolbox, so no
  // handler may install a foreign context on them.
  if (!handler || handler->nodeTypeKey() == loka::app::scene::NodeTypeToken<loka::app::BoxNode>()
      || handler->nodeTypeKey() == loka::app::scene::NodeTypeToken<loka::app::CardNode>())
    return false;
  // Built-ins register privately through RegisterWin32BuiltInSupport. Like
  // Null's owned drawers, these contexts cannot be replaced by a foreign type:
  // the paint adapter and EXACT translator rely on this always-on wall.
  for (size_t i = 0; i < sizeof(kPaintContextKinds) / sizeof(kPaintContextKinds[0]); ++i)
    if (handler->nodeTypeKey() == kPaintContextKinds[i].typeKey)
      return false;
  return this->nodeHandlerRegistry_.registerHandler(handler);
}

bool Win32ScenePlatformController::prepareProjectedLayout(loka::app::scene::Node *node,
                                                          loka::app::scene::LayoutState &state)
{
  if (!node)
  {
    return false;
  }
  loka::app::scene::LayoutState handlerState = state;
  if (handlerState.height <= 0)
  {
    handlerState.height = static_cast<short>(loka::app::layout::FallbackControlMetrics::kTextHeight);
  }
  loka::app::scene::IPlatformNodeHandler *handler = this->nodeHandlerRegistry_.find(node);
  if (!handler)
  {
    assert(
        false
        && "no node handler registered for this node type -- register the handler or an explicit RefusedNodeHandler");
    return false;
  }
  loka::app::scene::NodeContext *context = handler->ensureContext(node, this, handlerState);
  if (!context)
  {
    return false;
  }
  return true;
}

int Win32ScenePlatformController::layoutNodeFromSceneState(loka::app::scene::Node *node,
                                                           const loka::app::scene::LayoutState &state)
{
  const LayoutState localState(state.x, state.y, state.width, state.height, state.spacing);
  return this->layoutNode(node, localState);
}

void Win32ScenePlatformController::requestDirtySubtree(HWND targetHwnd, const RECT *rect, BOOL eraseBackground)
{
  if (!targetHwnd)
  {
    return;
  }
  HWND root = GetAncestor(targetHwnd, GA_ROOT);
  if (!root)
  {
    root = targetHwnd;
  }
  Win32ControllerMap::iterator it = gControllersByRootHwnd.find(root);
  if (it == gControllersByRootHwnd.end() || !it->second)
  {
    UINT flags = RDW_INVALIDATE | (eraseBackground ? RDW_ERASE : 0) | RDW_ALLCHILDREN;
    RedrawWindow(targetHwnd, rect, NULL, flags);
    return;
  }
  if (it->second->activeNativeLayoutPass_)
  {
    return;
  }
  const RECT empty = {0, 0, 0, 0};
  const loka::win32::NativeRect native = loka::win32::Win32DisplayScale::fromDevicePixels(rect ? *rect : empty);
  it->second->queueDirtyRect(targetHwnd, rect ? &native : 0, eraseBackground, true);
}

bool Win32ScenePlatformController::requestTransparentChildRepaint(HWND child)
{
  HWND parent = child ? GetParent(child) : 0;
  RECT rect;
  if (!parent || !GetWindowRect(child, &rect))
    return false;
  MapWindowPoints(NULL, parent, reinterpret_cast<POINT *>(&rect), 2);
  requestDirtySubtree(parent, &rect, FALSE);
  return true;
}

void Win32ScenePlatformController::paintWindowGround(HDC dc, const RECT &rect)
{
  loka::win32::Win32PaintGround(dc, loka::app::SURFACE_GROUND_WINDOW, rect);
}

void Win32ScenePlatformController::redrawDirtySubtreeNow(HWND targetHwnd, const RECT *rect, BOOL eraseBackground)
{
  if (!targetHwnd)
  {
    return;
  }
  HWND root = GetAncestor(targetHwnd, GA_ROOT);
  if (!root)
  {
    root = targetHwnd;
  }
  Win32ControllerMap::iterator it = gControllersByRootHwnd.find(root);
  if (it != gControllersByRootHwnd.end() && it->second
      && it->second->activeNativeLayoutPass_)
  {
    return;
  }
  UINT flags = RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW;
  if (eraseBackground)
  {
    flags |= RDW_ERASE;
  }
  RedrawWindow(targetHwnd, rect, NULL, flags);
}

void Win32ScenePlatformController::noteNativePaint(HWND targetHwnd, NativePaintKind kind, bool eraseBackground)
{
  if (!targetHwnd)
  {
    return;
  }
  HWND root = GetAncestor(targetHwnd, GA_ROOT);
  if (!root)
  {
    root = targetHwnd;
  }
  Win32ControllerMap::iterator it = gControllersByRootHwnd.find(root);
  if (it == gControllersByRootHwnd.end() || !it->second)
  {
    return;
  }
  RedrawStats &stats = it->second->redrawStats_;
  switch (kind)
  {
  case NATIVE_PAINT_ROOT:
    if (eraseBackground)
    {
      ++stats.rootEraseCount;
    }
    else
    {
      ++stats.rootPaintCount;
    }
    break;
  case NATIVE_PAINT_CELL:
    if (eraseBackground)
    {
      ++stats.cellEraseCount;
    }
    else
    {
      ++stats.cellPaintCount;
    }
    break;
  case NATIVE_PAINT_IMAGE:
    if (eraseBackground)
    {
      ++stats.imageEraseCount;
    }
    else
    {
      ++stats.imagePaintCount;
    }
    break;
  case NATIVE_PAINT_RECT_SURFACE:
    if (eraseBackground)
    {
      ++stats.rectSurfaceEraseCount;
    }
    else
    {
      ++stats.rectSurfacePaintCount;
    }
    break;
  default:
    break;
  }
}

void Win32ScenePlatformController::onChange(loka::app::scene::Node *rootNode,
                                            loka::app::scene::NodeDirtyFlags flags,
                                            bool fullRebuild)
{
#ifdef LOKA_LIFECYCLE_AUDIT
    assert(!this->borrowPhase().open());
#endif
  (void)fullRebuild;
  ++this->redrawStats_.onChangeCalls;
  this->redrawStats_.lastOnChangeFlags = flags;
  this->redrawStats_.lastOnChangeFullRebuild = fullRebuild;
  rootNode_ = rootNode;
  if (!rootHwnd_ || !rootNode_)
  {
    this->redrawStats_.lastOnChangeRequiredLayout = false;
    return;
  }

  const bool requiresLayout = (flags & loka::app::scene::NODE_DIRTY_INITIAL) != 0
                              || (flags & loka::app::scene::NODE_DIRTY_LAYOUT) != 0
                              || (flags & loka::app::scene::NODE_DIRTY_CHILD) != 0;
  this->redrawStats_.lastOnChangeRequiredLayout = requiresLayout;
  if (!requiresLayout)
  {
    return;
  }

  RECT rc;
  if (GetClientRect(rootHwnd_, &rc))
  {
    clientWidth_ = this->displayScale_.clientCapacityToLu(rc.right - rc.left);
    clientHeight_ = this->displayScale_.clientCapacityToLu(rc.bottom - rc.top);
  }
  performLayout(clientWidth_, clientHeight_);
}

void Win32ScenePlatformController::onBoundaryApply(loka::app::scene::Node *rootNode,
                                                   loka::app::scene::BoundaryNode *boundary,
                                                   const loka::app::scene::BoundaryLocalApplyInfo &info,
                                                   const loka::app::scene::PlatformApplyPlan &plan)
{
  ++this->redrawStats_.onBoundaryApplyCalls;
  if (rootNode)
  {
    rootNode_ = rootNode;
  }
  if (!rootHwnd_ || !rootNode_ || !boundary || !plan.hasBoundaryApplyWork(boundary))
  {
    return;
  }
  if (info.hasStructureWork || info.hasLayoutWork || !info.hasPaintWork())
  {
    return;
  }

  using namespace loka::app::scene;
  const PaintQuery query = {Win32RetirableContext::paintScope(), PLACEMENT_ELIGIBLE};
  PaintAnswerBuffer<> answers;
  Win32PaintAnswerSource source;
  const PaintApplyVerdict verdict = CollectPaintAnswers(*boundary, query, answers, source);
  if (verdict.canSkipBroadPaint(info))
  {
    // Borrowed residents end here. The existing native queue stores HWNDs and
    // device-pixel rectangles only; it coalesces with observer-owned requests.
    for (unsigned i = 0; i < answers.count(); ++i)
    {
      const PaintAnswerRecord &record = answers.entry(i);
      Win32RetirableContext *context = static_cast<Win32RetirableContext *>(record.resident->getContext());
      const PaintDamage &damage = record.damage;
      const RECT pixels = {damage.x, damage.y, damage.x + damage.width, damage.y + damage.height};
      const loka::win32::NativeRect rect = this->displayScale_.fromDevicePixels(pixels);
      this->queueDirtyRect(
          context->paintHwnd(), &rect, damage.coverage == PAINT_COVERAGE_ERASE_AND_PAINT ? TRUE : FALSE, false);
    }
    return;
  }

  const bool eraseBackground = !info.paintIsOpaque;
  // #727: the root WM_PAINT fills its ground even without WM_ERASEBKGND.
  // Every broad fallback must restore child pixels, including under viewports.
  const bool includeChildren = true;
  if (info.hasCompositedPaintWork())
  {
    ++this->redrawStats_.queuedCompositedInvalidates;
  }
  else if (info.hasOpaquePaintWork())
  {
    ++this->redrawStats_.queuedOpaquePaintInvalidates;
  }
  else if (info.hasPaintWork())
  {
    ++this->redrawStats_.queuedGenericPaintInvalidates;
  }
  if (!info.hasBoundsHint())
  {
    ++this->redrawStats_.queuedFullWindowInvalidates;
    ++this->redrawStats_.queuedMissingBoundsInvalidates;
    queueDirtyRect(rootHwnd_, 0, eraseBackground ? TRUE : FALSE, includeChildren);
    return;
  }

  ++this->redrawStats_.queuedRectInvalidates;
  if (info.hasPaintBoundsHint())
  {
    ++this->redrawStats_.queuedPaintBoundsInvalidates;
  }
  else if (info.hasLayoutBoundsHint())
  {
    ++this->redrawStats_.queuedLayoutBoundsInvalidates;
  }
  const loka::win32::NativeRect rect = this->displayScale_.damageToNative(
      loka::core::Frame(info.bounds->x, info.bounds->y, info.bounds->width, info.bounds->height));
  queueDirtyRect(rootHwnd_, &rect, eraseBackground ? TRUE : FALSE, includeChildren);
}

void Win32ScenePlatformController::beginApplyCycle()
{
  this->redrawStats_.reset();
}

UINT Win32ScenePlatformController::pendingInvalidationFlags(const PendingInvalidate &entry)
{
  UINT flags = RDW_INVALIDATE;
  if (entry.eraseBackground)
  {
    flags |= RDW_ERASE;
  }
  if (entry.includeChildren)
  {
    flags |= RDW_ALLCHILDREN;
  }
  return flags;
}

void Win32ScenePlatformController::flushPendingInvalidations(bool updateNow)
{
  for (size_t i = 0; i < this->pendingInvalidations_.size(); ++i)
  {
    const PendingInvalidate &entry = this->pendingInvalidations_[i];
    if (!IsWindow(entry.hwnd))
    {
      continue;
    }
    RedrawWindow(entry.hwnd, entry.fullWindow ? NULL : &entry.rect, NULL,
                 pendingInvalidationFlags(entry));
  }
  this->pendingInvalidations_.clear();
  if (updateNow)
  {
    RedrawWindow(this->rootHwnd_, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);
  }
}

void Win32ScenePlatformController::synchronize()
{
  this->dumpRedrawStatsIfNeeded();
  this->flushPendingInvalidations(true);
  this->redrawStats_.reset();
}

bool Win32ScenePlatformController::hasPendingSync() const
{
  return !pendingInvalidations_.empty() || !retiredWindows_.empty();
}

void Win32ScenePlatformController::queueNativeRetirement(HWND hwnd)
{
  if (hwnd)
  {
    this->retiredWindows_.push_back(hwnd);
  }
}

void Win32ScenePlatformController::drainNativeRetirements()
{
#ifdef LOKA_LIFECYCLE_AUDIT
    assert(!this->borrowPhase().open());
#endif
    this->textParking_.drain();
    for (size_t i = 0; i < this->retiredWindows_.size(); ++i)
    {
      if (this->retiredWindows_[i])
      {
        DestroyWindow(this->retiredWindows_[i]);
      }
  }
  this->retiredWindows_.clear();
}

void Win32ScenePlatformController::destroy()
{
  this->measurementRetry_.cancel();
#ifdef LOKA_LIFECYCLE_AUDIT
    assert(!this->borrowPhase().open());
#endif
  pendingInvalidations_.clear();
  clearContexts();
  this->textParking_.destroy();
  this->drainNativeRetirements();
  rootNode_ = 0;
  clientWidth_ = 0;
  clientHeight_ = 0;
}

void Win32ScenePlatformController::releaseNodeContexts(loka::app::scene::Node *node)
{
#ifdef LOKA_LIFECYCLE_AUDIT
    assert(!this->borrowPhase().open());
#endif
  clearNodeContexts(node);
}

void Win32ScenePlatformController::queueDirtyRect(HWND targetHwnd,
                                                  const loka::win32::NativeRect *geometry,
                                                  BOOL eraseBackground,
                                                  bool includeChildren)
{
  const RECT *rect = geometry ? &geometry->r : 0;
  if (!targetHwnd)
  {
    return;
  }
  for (size_t i = 0; i < pendingInvalidations_.size(); ++i)
  {
    PendingInvalidate &entry = pendingInvalidations_[i];
    if (entry.hwnd != targetHwnd)
    {
      continue;
    }
    entry.eraseBackground = (entry.eraseBackground || eraseBackground) ? TRUE : FALSE;
    entry.includeChildren = entry.includeChildren || includeChildren;
    if (!rect)
    {
      entry.fullWindow = true;
      return;
    }
    if (entry.fullWindow)
    {
      return;
    }
    if (rect->left < entry.rect.left)
    {
      entry.rect.left = rect->left;
    }
    if (rect->top < entry.rect.top)
    {
      entry.rect.top = rect->top;
    }
    if (rect->right > entry.rect.right)
    {
      entry.rect.right = rect->right;
    }
    if (rect->bottom > entry.rect.bottom)
    {
      entry.rect.bottom = rect->bottom;
    }
    return;
  }

  PendingInvalidate entry;
  entry.hwnd = targetHwnd;
  entry.eraseBackground = eraseBackground;
  entry.includeChildren = includeChildren;
  if (!rect)
  {
    entry.fullWindow = true;
  }
  else
  {
    entry.rect = *rect;
  }
  pendingInvalidations_.push_back(entry);
}

void Win32ScenePlatformController::dumpRedrawStatsIfNeeded()
{
#if defined(LOKA_DEBUG_RECOMPOSE) && !defined(LOKA_RETRO68)
  if (redrawStats_.onChangeCalls == 0 && redrawStats_.onBoundaryApplyCalls == 0
      && redrawStats_.queuedFullWindowInvalidates == 0 && redrawStats_.queuedRectInvalidates == 0
      && redrawStats_.rootEraseCount == 0 && redrawStats_.rootPaintCount == 0 && redrawStats_.cellEraseCount == 0
      && redrawStats_.cellPaintCount == 0 && redrawStats_.imageEraseCount == 0 && redrawStats_.imagePaintCount == 0
      && redrawStats_.rectSurfaceEraseCount == 0 && redrawStats_.rectSurfacePaintCount == 0)
  {
    return;
  }

  char buffer[512];
  ::snprintf(buffer,
             sizeof(buffer),
             "[win32-redraw] onChange=%d localApply=%d changeFlags=0x%X changeNeedsLayout=%d changeFullRebuild=%d "
             "full=%d rect=%d layoutBounds=%d paintBounds=%d noBounds=%d comp=%d opaque=%d generic=%d root(e=%d p=%d) "
             "cell(e=%d p=%d) image(e=%d p=%d) rect(e=%d p=%d)\n",
             redrawStats_.onChangeCalls,
             redrawStats_.onBoundaryApplyCalls,
             static_cast<unsigned int>(redrawStats_.lastOnChangeFlags),
             redrawStats_.lastOnChangeRequiredLayout ? 1 : 0,
             redrawStats_.lastOnChangeFullRebuild ? 1 : 0,
             redrawStats_.queuedFullWindowInvalidates,
             redrawStats_.queuedRectInvalidates,
             redrawStats_.queuedLayoutBoundsInvalidates,
             redrawStats_.queuedPaintBoundsInvalidates,
             redrawStats_.queuedMissingBoundsInvalidates,
             redrawStats_.queuedCompositedInvalidates,
             redrawStats_.queuedOpaquePaintInvalidates,
             redrawStats_.queuedGenericPaintInvalidates,
             redrawStats_.rootEraseCount,
             redrawStats_.rootPaintCount,
             redrawStats_.cellEraseCount,
             redrawStats_.cellPaintCount,
             redrawStats_.imageEraseCount,
             redrawStats_.imagePaintCount,
             redrawStats_.rectSurfaceEraseCount,
             redrawStats_.rectSurfacePaintCount);
  OutputDebugStringA(buffer);
#endif
}

bool Win32ScenePlatformController::handleCommand(WPARAM wParam, LPARAM lParam)
{
  HWND target = reinterpret_cast<HWND>(lParam);
  WORD code = HIWORD(wParam);
  if (code == BN_CLICKED)
  {
    Win32ButtonContext *button = reinterpret_cast<Win32ButtonContext *>(GetWindowLongPtr(target, GWLP_USERDATA));
    if (!button)
    {
      return false;
    }
    return Win32InputDoor::buttonCommand(*button, wParam, lParam);
  }
  if (code == EN_CHANGE)
  {
    Win32TextEditorContext *editor = Win32TextEditorContext::fromWindow(target);
    if (editor)
      return Win32InputDoor::textEditorCommand(*editor, wParam, lParam);
    Win32EditTextContext *edit = reinterpret_cast<Win32EditTextContext *>(GetWindowLongPtr(target, GWLP_USERDATA));
    if (!edit)
    {
      return false;
    }
    return Win32InputDoor::editTextCommand(*edit, wParam, lParam);
  }
  if (code == CBN_SELCHANGE)
  {
    Win32PopupMenuContext *popup = reinterpret_cast<Win32PopupMenuContext *>(GetWindowLongPtr(target, GWLP_USERDATA));
    if (!popup)
    {
      return false;
    }
    return Win32InputDoor::popupMenuCommand(*popup, wParam, lParam);
  }
  return false;
}

void Win32ScenePlatformController::relayout(int clientWidth, int clientHeight)
{
  if (!rootNode_)
  {
    return;
  }
  if (clientWidth <= 0 || clientHeight <= 0)
  {
    RECT rc;
    if (rootHwnd_ && GetClientRect(rootHwnd_, &rc))
    {
      clientWidth = this->displayScale_.clientCapacityToLu(rc.right - rc.left);
      clientHeight = this->displayScale_.clientCapacityToLu(rc.bottom - rc.top);
    }
  }
  clientWidth_ = clientWidth;
  clientHeight_ = clientHeight;
  performLayout(clientWidth_, clientHeight_);
}

void Win32ScenePlatformController::relayoutNativeClientPixels(int clientWidth,
                                                              int clientHeight)
{
  this->relayout(this->displayScale_.clientCapacityToLu(clientWidth),
                 this->displayScale_.clientCapacityToLu(clientHeight));
}

void Win32ScenePlatformController::MeasurementRetry::arm(HWND hwnd)
{
  if (hwnd && !this->armed_ && SetTimer(hwnd, kMeasurementRetryId, kMeasurementRetryIntervalMs, NULL))
    this->armed_ = hwnd;
}

bool Win32ScenePlatformController::MeasurementRetry::consume(HWND hwnd, UINT_PTR id)
{
  if (!this->armed_ || hwnd != this->armed_ || id != kMeasurementRetryId)
    return false;
  this->cancel();
  return true;
}

void Win32ScenePlatformController::MeasurementRetry::cancel()
{
  if (this->armed_)
  {
    KillTimer(this->armed_, kMeasurementRetryId);
    this->armed_ = NULL;
  }
}

void Win32ScenePlatformController::refuseMeasurement(loka::app::scene::Node *node,
                                                     const loka::app::scene::LayoutState &state)
{
  if (!node)
    return;
  node->requeueLayoutInputs(state.inputs);
  this->measurementRetry_.arm(this->rootHwnd_);
}

bool Win32ScenePlatformController::consumeMeasurementRetry(HWND hwnd, UINT_PTR id)
{
  return this->measurementRetry_.consume(hwnd, id);
}

void Win32ScenePlatformController::requestRelayout()
{
  this->requestSceneRelayout(this->rootNode_);
  // Wake an idle-none loop without doing layout inside its message drain.
  if (this->rootHwnd_)
    PostMessageW(this->rootHwnd_, WM_NULL, 0, 0);
}

void Win32ScenePlatformController::updateDisplayScale(const loka::win32::Win32DisplayScale &displayScale)
{
  this->displayScale_ = loka::win32::Win32DisplayScale(displayScale.dpi(), this->railMetrics_);
  this->textEnvironment_.changed();
  this->ensureDisplayFont();
}

void Win32ScenePlatformController::ensureDisplayFont()
{
  if (this->displayFont_.matches(this->displayScale_))
  {
    return;
  }
  loka::win32::Win32DisplayFont replacement;
  if (replacement.create(this->displayScale_))
  {
    this->textEnvironment_.changed();
    this->applyDisplayFontToNativeSubtree(replacement);
    this->displayFont_.swap(replacement);
  }
}

void Win32ScenePlatformController::applyDisplayFontToNativeSubtree(const loka::win32::Win32DisplayFont &replacement)
{
  if (!this->rootHwnd_ || !replacement.get())
  {
    return;
  }
  const DisplayFontReplacement fonts = {this->displayFont_, replacement};
  EnumChildWindows(this->rootHwnd_, &ApplyDisplayFont, reinterpret_cast<LPARAM>(&fonts));
}

void Win32ScenePlatformController::positionNativeWindow(HWND hwnd, const loka::win32::NativeRect &geometry)
{
  if (!hwnd)
  {
    return;
  }
  if (this->activeNativeLayoutPass_)
  {
    this->activeNativeLayoutPass_->positionNativeWindow(hwnd, geometry);
    return;
  }
  const RECT &nativeRect = geometry.r;
  MoveWindow(hwnd,
             nativeRect.left,
             nativeRect.top,
             nativeRect.right - nativeRect.left,
             nativeRect.bottom - nativeRect.top,
             TRUE);
}

void Win32ScenePlatformController::resizeNativeWindow(HWND hwnd, const loka::win32::NativeRect &geometry)
{
  SetWindowPos(hwnd,
               0,
               0,
               0,
               geometry.r.right - geometry.r.left,
               geometry.r.bottom - geometry.r.top,
               SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// Ordering changes no geometry and shares the native layout API door.
void Win32ScenePlatformController::raiseNativeWindow(HWND hwnd)
{
  if (hwnd && GetWindow(hwnd, GW_HWNDPREV))
    SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
}

HWND Win32ScenePlatformController::createNativeChildWindow(DWORD exStyle,
                                                           LPCWSTR className,
                                                           LPCWSTR windowName,
                                                           DWORD style,
                                                           const loka::win32::NativeRect &geometry,
                                                           HWND parent,
                                                           HMENU menu,
                                                           HINSTANCE instance,
                                                           void *createParameter)
{
#ifdef TEST_BUILD
  if (loka::win32::testing::refuseNativeChildWindowCreation())
    return 0;
#endif
  const RECT &nativeRect = geometry.r;
  HWND hwnd = CreateWindowExW(exStyle,
                              className,
                              windowName,
                              style | WS_CLIPSIBLINGS,
                              nativeRect.left,
                              nativeRect.top,
                              nativeRect.right - nativeRect.left,
                              nativeRect.bottom - nativeRect.top,
                              parent,
                              menu,
                              instance,
                              createParameter);
  if (hwnd && this->displayFont_.get())
  {
    SendMessageW(hwnd,
                 WM_SETFONT,
                 reinterpret_cast<WPARAM>(this->displayFont_.get()),
                 FALSE);
  }
  return hwnd;
}

void Win32ScenePlatformController::performLayout(int clientWidth, int clientHeight)
{
  // A failed DPI-derived font allocation leaves the owned font and its scale
  // paired, so every later layout remains a safe retry point.
  this->ensureDisplayFont();
  pendingInvalidations_.clear();
  if (!rootNode_ || !rootHwnd_)
  {
    return;
  }
  // Deliberate macOS root twin: shared policy resolves the margin and clamps the offer.
  const Window *window = Win32Window::FromHwnd(this->rootHwnd_);
  const int margin = resolveWindowContentMargin(window, Win32SceneLayout::spacing());
  const int width = loka::app::layout::insetExtent(measureClientWidth(clientWidth), margin, margin);
  const int height = loka::app::layout::insetExtent(clientHeight, margin, margin);
  const LayoutState state(margin, margin, width, height, Win32SceneLayout::spacing().verticalGap());
  assert(this->projectionParentScopes_.activeDepth() == 0 &&
         "a Win32 projection pass must begin at the root scope");
  const loka::core::Frame rootClip(0, 0, clientWidth, clientHeight);
  if (!this->projectionParentScopes_.resetRoot(this->rootHwnd_, rootClip))
  {
    return;
  }
  {
    Win32NativeLayoutPass nativeLayoutPass(this);
    PROFILE_SECTION("layout");
    this->layoutNode(this->rootNode_, state);
    assert(this->projectionParentScopes_.activeDepth() == 0 &&
           "a Win32 projection pass must restore the root scope");
  }
}

namespace
{
}

int Win32ScenePlatformController::applyBoundaryLayoutResult(loka::app::scene::BoundaryNode *boundary,
                                                            int x,
                                                            int y,
                                                            const LayoutNodeResult &result)
{
  if (boundary)
  {
    boundary->setLayoutBounds(x, y, result.boundaryWidth, result.resultY - y);
  }
  return result.resultY;
}

Win32ScenePlatformController::LayoutNodeResult
Win32ScenePlatformController::layoutRectSurfaceNode(loka::app::RectSurfaceNode *surface, const LayoutState &state)
{
  loka::app::scene::LayoutState projectedState;
  if (!this->narrowLayoutState(state, projectedState, true))
  {
    return LayoutNodeResult(state.width, state.y);
  }
  const int width = surface->props.width_ > 0 ? surface->props.width_ : state.width;
  const int height = surface->props.height_ > 0 ? surface->props.height_ : state.height;
  Win32RectSurfaceContext *ctx = static_cast<Win32RectSurfaceContext *>(surface->getContext());
  if (ctx)
  {
    ctx->relayout(projectedState.x,
                  projectedState.y,
                  width,
                  height);
  }
  else
  {
    ctx = new Win32RectSurfaceContext(
        this,
        this->projectionParentHwnd(),
        projectedState.x,
        projectedState.y,
        width,
        height,
        surface);
    if (!ctx)
    {
      return LayoutNodeResult(state.width, state.y);
    }
    if (!ctx->hasNativeSurface())
    {
      // No native surface was placed: nothing is installed and nothing is
      // published; the next layout pass retries creation.
      delete ctx;
      return LayoutNodeResult(state.width, state.y);
    }
    surface->setContext(ctx);
    ctx->readLifecycleFactOnAttach();
  }
  // The seat is a fact only once the surface was actually placed: a refused
  // projection or a failed native context records nothing.
  this->rectSurfaceExtentLedger_.record(
      surface, loka::core::Frame(state.x, state.y, width, height));
  return LayoutNodeResult(state.width, state.y + height);
}

Win32ScenePlatformController::ScrollViewLayoutResult
Win32ScenePlatformController::layoutScrollViewNode(loka::app::ScrollViewNode *scrollView, const LayoutState &state)
{
  if (!scrollView || this->projectionParentScopes_.insideViewport() || this->projectionParentScopes_.insideUnit())
  {
    // Refuse nested viewports and viewports inside units before creating HWNDs;
    // both kinds already own a projection measurement channel.
    return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
  }
  if (state.x < SHRT_MIN || state.x > SHRT_MAX ||
      state.y < SHRT_MIN || state.y > SHRT_MAX ||
      state.width < 0 || state.width > SHRT_MAX ||
      state.height < 0 || state.height > SHRT_MAX ||
      (state.height > 0 && state.y > SHRT_MAX - state.height))
  {
    // The shared traversal above consumes a short result. Refuse the viewport
    // itself before its bottom or any child coordinate would narrow.
    return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
  }

  loka::app::scene::LayoutState content;
  content.x = static_cast<short>(state.x);
  content.y = static_cast<short>(state.y);
  content.width = static_cast<short>(state.width);
  content.height = static_cast<short>(state.height);
  loka::app::scene::LayoutState seat;
  if (!this->projectionParentScopes_.current().project(content, seat))
  {
    return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
  }
  // Native geometry uses seat; traversal and every reported value stay in
  // content coordinates. At the root and today's admitted positions they agree.

  Win32ScrollViewContext *ctx =
      static_cast<Win32ScrollViewContext *>(scrollView->getContext());
  if (ctx)
  {
    ctx->relayout(seat.x, seat.y, seat.width, seat.height);
  }
  else
  {
    ctx = new Win32ScrollViewContext(
        this, this->projectionParentHwnd(), seat.x, seat.y, seat.width, seat.height, scrollView);
    if (!ctx || !ctx->isValid())
    {
      delete ctx;
      return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
    }
    scrollView->setContext(ctx);
    ctx->readLifecycleFactOnAttach();
  }

  const int requestedExtent = scrollView->requestedOrigin().y;
  const int translation = scrollView->contentTranslation().y;
  const loka::core::Frame viewportClip(0, 0, state.width, state.height);
  loka::app::scene::ProjectionParentScope viewportScope;
  const loka::app::scene::ProjectionParentScope &parentScope =
      this->projectionParentScopes_.current();
  if (!parentScope.deriveScrolled(
          static_cast<void *>(ctx->viewportHwnd()), seat.x, seat.y, viewportClip, viewportScope))
  {
    return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
  }
  LayoutState childBase = state;
  {
    RECT viewportClient;
    if (GetClientRect(ctx->viewportHwnd(), &viewportClient))
    {
      // The frame reserves the vertical bar column, so the viewport's
      // client width is smaller than the seat width; children lay out
      // against the client, or they extend underneath the scrollbar.
      childBase.width = this->displayScale_.clientCapacityToLu(viewportClient.right - viewportClient.left);
    }
  }

  short contentWidthLu = 0;
  const bool known =
      loka::app::layout::queryContentOverflowWidth(scrollView, Win32SceneLayout::spacing(), this, contentWidthLu);
  // An unknown range must not scroll: otherwise content cannot be brought back
  const int maximumX = known ? (contentWidthLu > childBase.width ? contentWidthLu - childBase.width : 0) : 0;
  const int clampedX = ctx->clampOffset(scrollView->requestedOrigin().x, maximumX);
  // The horizontal bar is decided before the children are laid out, because
  // its presence shortens the client the children, the clip and the vertical
  // page must share (the Toolbox rule from #1367). The decision is computed
  // from the system bar height; nothing native changes until the whole layout
  // has succeeded, so a refused traversal leaves the previous bars in place.
  const bool horizontalBar = maximumX > 0 && state.height > 0;
  int viewportHeight = state.height;
  if (horizontalBar)
  {
    viewportHeight =
        this->displayScale_.clientHeightBelowHorizontalBar(loka::core::Frame(seat.x, seat.y, seat.width, seat.height));
  }
  childBase.height = static_cast<short>(viewportHeight);
  const loka::core::Frame childClip(0, 0, state.width, viewportHeight);
  loka::app::scene::ProjectionParentScope childScope;
  if (!viewportScope.deriveScrolled(viewportScope.nativeParent, clampedX, translation, childClip, childScope))
  {
    return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
  }

  int currentY = state.y;
  int contentHeight = 0;
  bool shortRangeRefused = false;
  const std::size_t ledgerMark = this->rectSurfaceExtentLedger_.mark();
  {
    loka::app::scene::ProjectionViewportScopeGuard scopeGuard(this->projectionParentScopes_, childScope);
    if (!scopeGuard.isActive())
    {
      return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
    }

    loka::app::scene::INestable *nestable = scrollView->asNestable();
    loka::app::layout::StackGaps gaps(state.spacing());
    loka::dsl::CompositionCursor<loka::app::scene::Node> it(
        nestable ? nestable->childrenHead() : 0,
        nestable ? nestable->childrenCount() : 0);
    for (loka::app::scene::Node *child = it.next(); child; child = it.next())
    {
      const int childY = currentY + gaps.before(child);
      if (childY < SHRT_MIN || childY > SHRT_MAX)
      {
        this->refuseScrollViewShortRange();
        break;
      }
      LayoutState childState = childBase;
      childState.y = childY;
      const int nextY = this->layoutNode(child, childState);
      if (this->projectionParentScopes_.current().hasShortRangeRefusal())
      {
        break;
      }
      if (!this->projectionParentScopes_.current().tryAccumulateContentHeight(
              currentY, nextY))
      {
        this->refuseScrollViewShortRange();
        break;
      }
      currentY = nextY;
    }
    contentHeight = this->projectionParentScopes_.current().contentHeight();
    shortRangeRefused =
        this->projectionParentScopes_.current().hasShortRangeRefusal();
  }

  const int extent = contentHeight + scrollView->props.contentInsets_.extentExtra();
  // On success currentY - state.y is the content height, so the measured
  // bottom is the seat origin plus the extent (the Toolbox spelling).
  const int extentBottom = state.y + extent;
  // The extent and the heightless bottom follow the Toolbox short-range rule;
  // SCROLLINFO is int, the short is the fact's and the twins' range.
  if (extent > SHRT_MAX || (state.height <= 0 && extentBottom > SHRT_MAX))
  {
    shortRangeRefused = true;
  }
  if (shortRangeRefused)
  {
    // Seats recorded under a refused scope are not facts, whichever check refused.
    this->rectSurfaceExtentLedger_.discardSince(ledgerMark);
  }

  if (!shortRangeRefused)
  {
    // Both bars commit together with the successful layout.
    ctx->setScrollMetrics(SB_HORZ, horizontalBar ? contentWidthLu : 0, childBase.width, clampedX);
    ctx->commitVerticalBarInsets(scrollView->props.contentInsets_,
                                 loka::core::Frame(seat.x, seat.y, seat.width, seat.height));
    const int clampedOffset = ctx->setScrollMetrics(SB_VERT, extent, viewportHeight, requestedExtent);
    // Publish only after successful layout and after the scope has popped.
    scrollView->publishViewport(clampedX, clampedOffset, childBase.width, viewportHeight);
  }

  // Validity includes Y: construction retires the frame unless its SCROLLBAR exists.
  const loka::app::ScrollViewVisit visit =
      !shortRangeRefused && ctx->isValid() ? loka::app::ScrollViewVisit::succeededWithNativeAxes(horizontalBar, true)
                                           : loka::app::ScrollViewVisit::refused();

  if (state.height > 0)
  {
    return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y + state.height), visit);
  }
  if (shortRangeRefused || extentBottom > SHRT_MAX)
  {
    return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
  }
  // The measured bottom includes both insets and must fit the short before
  // narrowing (the Toolbox heightless arm refuses the same wrap).
  return ScrollViewLayoutResult(LayoutNodeResult(state.width, extentBottom), visit);
}

int Win32ScenePlatformController::layoutNode(loka::app::scene::Node *node, const LayoutState &state)
{
  if (!node)
  {
    return state.y;
  }
  if (this->projectionParentScopes_.current().channel && this->projectionParentScopes_.current().hasShortRangeRefusal())
  {
    // A container above may already have narrowed its next coordinate. Once
    // this frame refuses, nothing else in the subtree may materialize from
    // that poisoned value.
    return state.y;
  }
  // Deliberate macOS twin: resolve into a local copy before dispatching any layout branch.
  const LayoutState local(state.x,
                          state.y,
                          state.width,
                          state.height,
                          loka::app::layout::resolveLayoutGap(node, state.spacing(), Win32SceneLayout::spacing()));
  return this->applyBoundaryLayoutResult(node->asBoundary(), local.x, local.y, this->computeLayoutResult(node, local));
}

bool Win32ScenePlatformController::applyScrollViewRequest(loka::app::ScrollViewNode &node,
                                                          const ScrollViewLayoutResult &,
                                                          const loka::core::Frame &target)
{
  return static_cast<Win32ScrollViewContext *>(node.getContext())->applyScrollRequest(target);
}

Win32ScenePlatformController::LayoutNodeResult
Win32ScenePlatformController::computeLayoutResult(loka::app::scene::Node *node, const LayoutState &state)
{
  if (loka::app::ScrollViewNode *scrollView = node->asScrollViewNode())
  {
    return loka::app::SettleScrollViewVisit(*this,
                                            &Win32ScenePlatformController::layoutScrollViewNode,
                                            &Win32ScenePlatformController::applyScrollViewRequest,
                                            scrollView,
                                            state)
        .layout;
  }
  // Canvas shares geometry with Null; this rail only adapts its result channel.
  if (node->asCanvasNode())
  {
    loka::app::scene::LayoutState handlerState;
    if (!this->narrowLayoutState(state, handlerState, false))
    {
      node->asCanvasNode()->recordLayoutStatus(loka::app::CANVAS_LAYOUT_SHORT_RANGE_REFUSED);
      return LayoutNodeResult(state.width, state.y);
    }
    loka::app::scene::Win32PlatformLayoutTraversal traversal(this);
    loka::app::layout::CanvasPlatformLayoutHandler handler;
    return LayoutNodeResult(state.width, handler.layoutNode(node, handlerState, &traversal));
  }
  if (loka::app::StackNode *stack = node->asStackNode())
  {
    int resultY = state.y;
    loka::app::scene::IPlatformLayoutHandler *handler = this->layoutHandlerRegistry_.find(stack);
    if (handler)
    {
      loka::app::scene::LayoutState handlerState;
      if (!this->narrowLayoutState(state, handlerState, false))
      {
        return LayoutNodeResult(state.width, state.y);
      }
      loka::app::scene::Win32PlatformLayoutTraversal traversal(this);
      resultY = handler->layoutNode(stack, handlerState, &traversal);
    }
    else if (stack->props.effectiveAxis() == loka::app::STACK_AXIS_COLUMN)
    {
      resultY = loka::app::layout::computeColumnLayoutResultY(
          stack,
          state,
          this,
          &Win32ScenePlatformController::layoutContainerChild,
          loka::app::layout::resolveLayoutGap(stack, state.spacing(), Win32SceneLayout::spacing()),
          0);
    }
    else
    {
      resultY = loka::app::layout::computeRowLayoutResultY(
          stack,
          state,
          this->rowLayoutMetrics_,
          Win32SceneLayout::spacing(),
          this,
          this,
          &Win32ScenePlatformController::layoutContainerChild,
          loka::app::layout::resolveLayoutGap(stack, state.spacing(), Win32SceneLayout::spacing()),
          0);
    }
    return LayoutNodeResult(state.width, resultY);
  }

  if (loka::app::GridNode *grid = node->asGridNode())
  {
    int maxY = state.y;
    loka::app::scene::IPlatformLayoutHandler *handler = this->layoutHandlerRegistry_.find(grid);
    if (handler)
    {
      loka::app::scene::LayoutState handlerState;
      if (!this->narrowLayoutState(state, handlerState, false))
      {
        return LayoutNodeResult(state.width, state.y);
      }
      loka::app::scene::Win32PlatformLayoutTraversal traversal(this);
      maxY = handler->layoutNode(grid, handlerState, &traversal);
    }
    else
    {
      loka::app::layout::GridLayoutMetrics metrics;
      metrics.gapX = 0;
      metrics.gapY = 0;
      maxY = loka::app::layout::computeGridLayoutResultY(
          grid, state, metrics, this, &Win32ScenePlatformController::layoutContainerChild);
    }
    return LayoutNodeResult(state.width, maxY);
  }

  if (loka::app::BoxNode *box = node->asBoxNode())
  {
    if (box->props.childClip_ == loka::app::layout::CHILD_CLIP_OWN_RECT && this->projectionParentScopes_.admitsClip())
      return this->layoutClipBox(box, state, box->props.effectiveWidth());
    int resultY = state.y;
    if (!this->layoutContainerBody(box, state, resultY))
      return LayoutNodeResult(state.width, state.y);
    return LayoutNodeResult(state.width, resultY);
  }

  if (node->asFramedNode())
  {
    if (node->kind() == loka::app::scene::NODE_KIND_CARD
        && static_cast<loka::app::CardNode *>(node)->props.childClip_ == loka::app::layout::CHILD_CLIP_OWN_RECT
        && this->projectionParentScopes_.admitsClip())
      return this->layoutClipBox(node, state, 0);
    int resultY = state.y;
    if (!this->layoutContainerBody(node, state, resultY))
      return LayoutNodeResult(state.width, state.y);
    return LayoutNodeResult(state.width, resultY);
  }

  if (loka::app::ZStackNode *stack = node->asZStackNode())
  {
    // Deliberate twin of MacScenePlatformController and ZStackLayout.hpp: every child
    // receives the full seat and the result is the maximum child bottom.
    // Native units implement docs/ProgrammingGuide.en.md#stacking-zstack.
    // One composition walk; at most two own-unit ordering walks per layout pass.
    // A nested ZStack is refused as a whole before even its ground projects.
    if (this->projectionParentScopes_.insideUnit())
      return LayoutNodeResult(state.width, state.y);
    int maxY = state.y;
    Win32ZStackContext *ctx = static_cast<Win32ZStackContext *>(stack->getContext());
    Win32ZStackContext::Unit **cursor = ctx ? ctx->unitsBegin() : 0;
    loka::dsl::CompositionCursor<loka::app::scene::Node> children(stack->childrenHead(), stack->childrenCount());
    unsigned index = 0;
    for (loka::app::scene::Node *child = children.next(); child; child = children.next(), ++index)
    {
      int childY = state.y;
      if (index == 0)
      {
        childY = layoutContainerChild(this, child, state);
        if (this->refuseNarrowingInScrollScope(childY))
          break;
      }
      else
      {
        if (this->projectionParentScopes_.current().hasShortRangeRefusal())
          break;
        if (!ctx)
        {
          ctx = new (std::nothrow) Win32ZStackContext(this);
          if (!ctx)
            continue;
          stack->setContext(ctx);
          cursor = ctx->unitsBegin();
        }
        Win32ZStackContext::Unit *unit = ctx->unitFor(index, cursor);
        loka::app::scene::LayoutState projected;
        if (!unit || !this->narrowLayoutState(state, projected, true))
          continue;
        // Creation cannot expose a refused or not-yet-measured child.
        const loka::core::Frame seat(projected.x, projected.y, projected.width, 0);
        if (!unit->ensure(this->projectionParentHwnd(), this->displayScale_.projectFrame(seat)))
          continue;
        loka::app::scene::ProjectionParentScope unitFrame;
        const loka::app::scene::ProjectionParentScope &parentScope = this->projectionParentScopes_.current();
        // Win32 native parentage clips; this logical clip is inert on this rail.
        if (!parentScope.deriveScrolled(unit->hwnd(),
                                        projected.x,
                                        projected.y,
                                        loka::core::Frame(0, 0, projected.width, projected.height),
                                        unitFrame))
          continue;
        {
          loka::app::scene::ProjectionUnitScopeGuard unitGuard(this->projectionParentScopes_, unitFrame);
          if (!unitGuard.isActive())
            continue; // Never parent the child's HWNDs flat on refusal.
          childY = layoutContainerChild(this, child, state);
          if (this->refuseNarrowingInScrollScope(childY))
            continue; // Preserve the previous unit rectangle on channel refusal.
        }
        const int bandBottom =
            loka::app::layout::zStackUnitBottom(stack->props.unitGround, index, state.y, childY, maxY);
        unit->place(this->displayScale_.projectFrame(
            loka::core::Frame(projected.x, projected.y, state.width, bandBottom - state.y)));
      }
      if (childY > maxY)
        maxY = childY;
    }
    // Refused passes may stop early; only a completed walk proves the tail.
    if (ctx && index == stack->childrenCount())
      assert(!*cursor && "ZStack composition children must remain fixed");
    if (ctx)
      ctx->orderUnits();
    return LayoutNodeResult(state.width, maxY);
  }

  if (loka::app::scene::INestable *nestable = node->asNestable())
  {
    LayoutState childState = state;
    loka::app::layout::StackGaps gaps(state.spacing());
    loka::dsl::CompositionCursor<loka::app::scene::Node> it(nestable->childrenHead(), nestable->childrenCount());
    for (loka::app::scene::Node *child = it.next(); child; child = it.next())
    {
      const int childY = childState.y + gaps.before(child);
      if (this->refuseNarrowingInScrollScope(childY))
        break;
      childState.y = childY;
      const int nextY = this->layoutNode(child, childState);
      if (this->refuseNarrowingInScrollScope(nextY))
      {
        break;
      }
      childState.y = nextY;
    }
    return LayoutNodeResult(state.width, childState.y);
  }

  if (node->asProjectedLayoutNode())
  {
    return DispatchProjectedLayout(this, node, state);
  }

  if (loka::app::RectSurfaceNode *surface = node->asRectSurfaceNode())
  {
    return this->layoutRectSurfaceNode(surface, state);
  }

  return LayoutNodeResult(state.width, state.y);
}

bool Win32ScenePlatformController::layoutContainerBody(loka::app::scene::Node *node,
                                                       const LayoutState &state,
                                                       int &resultY)
{
  using namespace loka::app::scene;
  IPlatformLayoutHandler *handler = this->layoutHandlerRegistry_.find(node);
  if (handler)
  {
    loka::app::scene::LayoutState handlerState;
    if (!this->narrowLayoutState(state, handlerState, false))
      return false;
    Win32PlatformLayoutTraversal traversal(this);
    resultY = handler->layoutNode(node, handlerState, &traversal);
  }
  else if (loka::app::BoxNode *box = node->asBoxNode())
  {
    resultY = loka::app::layout::computeBoxLayoutResultY(
        box,
        Win32SceneLayout::spacing(),
        state,
        this,
        &Win32ScenePlatformController::layoutContainerChild,
        loka::app::layout::resolveLayoutGap(box, state.spacing(), Win32SceneLayout::spacing()),
        0);
  }
  else
    resultY = loka::app::layout::computeFramedLayoutResultY(
        node, state, this, &Win32ScenePlatformController::layoutContainerChild, 0);
  return true;
}

Win32ScenePlatformController::LayoutNodeResult
Win32ScenePlatformController::layoutClipBox(loka::app::scene::Node *node, const LayoutState &state, int declaredWidth)
{
  // Mirrors macOS layoutClipBox (MacScenePlatformController.mm) and Toolbox LayoutClipBox;
  // Win32 differs in the rebased CLIP, the width-0 rule and the reported height on refusal.
  using namespace loka::app::scene;
  NodeContext *installed = node->getContext();
  IClipBoxContext *clip = installed ? installed->asClipBoxContext() : 0;
  if (installed && !clip)
  {
#ifdef LOKA_LIFECYCLE_AUDIT
    assert(false && "clip box requires its own context; never replace a foreign context");
#endif
    return LayoutNodeResult(state.width, state.y);
  }
  Win32ClipBoxContext *context = clip ? static_cast<Win32ClipBoxContext *>(clip) : 0;
  if (!context)
  {
#ifdef TEST_BUILD
    if (loka::testing::declineWin32ClipBoxContext())
      return LayoutNodeResult(state.width, state.y);
#endif
    context = new (std::nothrow) Win32ClipBoxContext(this);
    if (!context)
      return LayoutNodeResult(state.width, state.y);
    node->setContext(context);
    context->readLifecycleFactOnAttach();
  }
  int previousHeight = 0;
  context->queryPlacedHeight(previousHeight);
  loka::app::scene::LayoutState projected;
  const LayoutState origin(state.x, state.y, 0, 0, state.spacing());
  if (!this->narrowLayoutState(origin, projected, true))
    return LayoutNodeResult(state.width, state.y + previousHeight);
  int width = 0;
  loka::app::layout::ResolveClipBoxWidth(declaredWidth, state.width, width);
  if (!context->ensure(this->projectionParentHwnd(),
                       this->displayScale_.projectFrame(loka::core::Frame(projected.x, projected.y, width, 0))))
    return LayoutNodeResult(state.width, state.y);
  ProjectionParentScope frame;
  if (!this->projectionParentScopes_.current().deriveScrolled(
          context->hwnd(), projected.x, projected.y, loka::core::Frame(0, 0, width, 0), frame))
    return LayoutNodeResult(state.width, state.y + previousHeight);
  int resultY = state.y;
  {
    ProjectionRebasedClipScopeGuard guard(this->projectionParentScopes_, frame);
    if (!guard.isActive())
    {
#ifdef LOKA_LIFECYCLE_AUDIT
      assert(false && "admitted clip push must succeed");
#endif
      return LayoutNodeResult(state.width, state.y + previousHeight);
    }
    if (!this->layoutContainerBody(node, state, resultY))
      return LayoutNodeResult(state.width, state.y);
    // Twin of the ZStack unit path: preserve placement on channel refusal.
    if (this->refuseNarrowingInScrollScope(resultY))
      return LayoutNodeResult(state.width, state.y + previousHeight);
  }
  context->place(
      this->displayScale_.projectFrame(loka::core::Frame(projected.x, projected.y, width, resultY - state.y)),
      resultY - state.y);
  return LayoutNodeResult(state.width, resultY);
}

Win32ScenePlatformController::LayoutNodeResult
Win32ScenePlatformController::DispatchProjectedLayout(
    Win32ScenePlatformController *controller,
    loka::app::scene::Node *node,
    const LayoutState &state)
{
  if (!controller || !node)
  {
    return LayoutNodeResult(state.width, state.y);
  }
  loka::app::scene::IProjectedLayoutNode *projected =
      node->asProjectedLayoutNode();
  if (!projected)
  {
    return LayoutNodeResult(state.width, state.y);
  }
  loka::app::scene::LayoutState projectedState;
  if (!controller->narrowLayoutState(state, projectedState, true))
  {
    return LayoutNodeResult(state.width, state.y);
  }
  const int projectedResult =
      projected->layoutProjected(controller, projectedState);
  if (controller->projectionParentScopes_.activeDepth() == 0)
  {
    return LayoutNodeResult(state.width, projectedResult);
  }
  int contentResult = state.y;
  if (!controller->projectionParentScopes_.current().restoreContentY(
          projectedResult, contentResult))
  {
    controller->refuseScrollViewShortRange();
    return LayoutNodeResult(state.width, state.y);
  }
  return LayoutNodeResult(state.width, contentResult);
}

bool Win32ScenePlatformController::narrowLayoutState(
    const LayoutState &state,
    loka::app::scene::LayoutState &narrowed,
    bool applyProjection)
{
  if (state.x < SHRT_MIN || state.x > SHRT_MAX ||
      state.y < SHRT_MIN || state.y > SHRT_MAX ||
      state.width < SHRT_MIN || state.width > SHRT_MAX ||
      state.height < SHRT_MIN || state.height > SHRT_MAX)
  {
    this->refuseScrollViewShortRange();
    return false;
  }

  loka::app::scene::LayoutState content;
  content.x = static_cast<short>(state.x);
  content.y = static_cast<short>(state.y);
  content.width = static_cast<short>(state.width);
  content.height = static_cast<short>(state.height);
  content.lineHeight = 0;
  content.spacing = static_cast<short>(state.spacing());
  // Root projection is the identity; a root unit translates into its native parent.
  if (applyProjection)
  {
    if (!this->projectionParentScopes_.current().project(content, narrowed))
    {
      this->refuseScrollViewShortRange();
      return false;
    }
    narrowed.lineHeight = content.lineHeight;
    narrowed.spacing = content.spacing;
    return true;
  }
  narrowed = content;
  return true;
}

void Win32ScenePlatformController::refuseScrollViewShortRange()
{
  if (this->projectionParentScopes_.current().channel)
  {
    this->projectionParentScopes_.current().markShortRangeRefused();
  }
}

bool Win32ScenePlatformController::refuseNarrowingInScrollScope(int resultY)
{
  if (!this->projectionParentScopes_.current().channel)
  {
    return false;
  }
  loka::app::scene::ProjectionParentScope &scope =
      this->projectionParentScopes_.current();
  if (scope.hasShortRangeRefusal())
  {
    return true;
  }
  if (resultY >= SHRT_MIN && resultY <= SHRT_MAX)
  {
    return false;
  }
  scope.markShortRangeRefused();
  return true;
}

int Win32ScenePlatformController::layoutContainerChild(void *context,
                                                       loka::app::scene::Node *child,
                                                       const LayoutState &state)
{
  Win32ScenePlatformController *controller = static_cast<Win32ScenePlatformController *>(context);
  if (!controller)
  {
    return state.y;
  }
  return controller->layoutNode(child, state);
}

void Win32ScenePlatformController::clearContexts()
{
  clearNodeContexts(rootNode_);
}

void Win32ScenePlatformController::clearNodeContexts(loka::app::scene::Node *node)
{
  if (!node)
  {
    return;
  }
  // Parked retained branches (Conditional slots) hand their native pairs
  // over here too — the retire door, not the reclaim drain.
  for (unsigned i = 0; loka::app::scene::Node *branch = node->retainedLifecycleBranch(i); ++i)
  {
    clearNodeContexts(branch);
  }
  if (loka::app::scene::INestable *nestable = node->asNestable())
  {
    loka::dsl::CompositionCursor<loka::app::scene::Node> it(nestable->childrenHead(), nestable->childrenCount());
    for (loka::app::scene::Node *child = it.next(); child; child = it.next())
    {
      clearNodeContexts(child);
    }
  }
  node->setContext(0);
}

int Win32ScenePlatformController::measureClientWidth(int requestedWidth) const
{
  if (requestedWidth > 0)
  {
    return requestedWidth;
  }
  RECT rc;
  if (rootHwnd_ && GetClientRect(rootHwnd_, &rc))
  {
    return this->displayScale_.clientCapacityToLu(rc.right - rc.left);
  }
  return 260;
}

HWND loka::win32::CreateEditTextControl(HWND parent, const NativeRect &geometry)
{
  return CreateWindowExW(EditTextControlExStyle(),
                         L"EDIT",
                         L"",
                         EditTextControlStyle(),
                         geometry.r.left,
                         geometry.r.top,
                         geometry.r.right - geometry.r.left,
                         geometry.r.bottom - geometry.r.top,
                         parent,
                         NULL,
                         GetModuleHandleW(NULL),
                         NULL);
}

bool Win32ScenePlatformController::readNativeFocus(loka::app::scene::NodeContext *&out)
{
  out = 0;
  if (!this->rootHwnd_ || GetActiveWindow() != this->rootHwnd_)
    return false;
  const HWND focused = GetFocus();
  if (focused && IsChild(this->rootHwnd_, focused))
    out = Win32FocusParticipant::read(focused);
  return true;
}

bool Win32ScenePlatformController::applyNativeFocus(loka::app::scene::NodeContext &ctx)
{
  if (!this->rootHwnd_ || GetActiveWindow() != this->rootHwnd_)
    return false;
  if (!loka::app::scene::IsAttachedCurrentContext(&ctx))
    return false;
  const HWND hwnd = Win32FocusParticipant::target(&ctx);
  if (Win32FocusParticipant::attachedTarget(this->rootHwnd_, hwnd) != &ctx)
    return false;
  // IME commit on kill-focus can run the Scene and free ctx: after SetFocus only
  // the copied HWND is compared. Its return is the previous handle, not success.
  SetFocus(hwnd);
  return GetFocus() == hwnd;
}

void Win32ScenePlatformController::releaseMenu()
{
  Win32Window *window = Win32Window::FromHwnd(this->rootHwnd_);
  if (window)
    window->menuAttachment().releaseFrom(window->scene());
}

// Store doors parallel the Null rail; each touches only its argument row.
loka::app::scene::TextStoreBirth
Win32ScenePlatformController::createTextStore(loka::app::TextStoreSource &source,
                                              loka::app::scene::TextStoreRow *old,
                                              loka::app::scene::TextStoreRow *&fresh,
                                              loka::app::scene::TextStoreReading &reading)
{
  return Win32TextStore::create(this->textParking_, *this, source, old, fresh, reading);
}
void Win32ScenePlatformController::retireTextStore(loka::app::scene::TextStoreRow &row)
{
  static_cast<Win32TextStore &>(row).stopMarks();
}
bool Win32ScenePlatformController::readTextStore(loka::app::scene::TextStoreRow &row,
                                                 loka::app::scene::TextStoreReading &out)
{
  return static_cast<Win32TextStore &>(row).read(out);
}
bool Win32ScenePlatformController::peekTextStore(loka::app::scene::TextStoreRow &row)
{
  return static_cast<Win32TextStore &>(row).pending();
}
bool Win32ScenePlatformController::applyTextRequest(loka::app::scene::TextStoreRow &row, unsigned long target)
{
  return static_cast<Win32TextStore &>(row).apply(target);
}
loka::app::scene::TextChunkResult Win32ScenePlatformController::readTextChunk(loka::app::scene::TextStoreRow &row,
                                                                              unsigned long &offset,
                                                                              unsigned long end,
                                                                              char *out,
                                                                              unsigned long capacity,
                                                                              unsigned long &written)
{
  return static_cast<Win32TextStore &>(row).chunk(offset, end, out, capacity, written);
}

// Twin of MacScenePlatformController::createTextViewContext: membership belongs to the root Scene.
Win32TextDocumentViewContext *
Win32ScenePlatformController::createTextViewContext(loka::app::TextDocumentEditorNode &node, HWND parent)
{
  loka::app::scene::BoundaryNode *root = this->rootNode_ ? this->rootNode_->asBoundary() : 0;
  if (!root || !root->getScene())
    return 0;
  return new (std::nothrow) Win32TextDocumentViewContext(*this, root->getScene()->textDocuments(), node, parent);
}
bool Win32ScenePlatformController::attachTextView(loka::app::scene::TextStoreRow &row,
                                                  loka::app::scene::NodeContext &context,
                                                  const loka::app::TextViewPresentation &presentation)
{
  return static_cast<Win32TextStore &>(row).attach(
      static_cast<Win32TextDocumentViewContext &>(context).viewWindow(), context, presentation);
}
void Win32ScenePlatformController::detachTextView(loka::app::scene::TextStoreRow &row)
{
  static_cast<Win32TextStore &>(row).detach(this->textParking_.window());
}
void Win32ScenePlatformController::applyTextViewPresentation(loka::app::scene::TextStoreRow &row,
                                                             const loka::app::TextViewPresentation &presentation)
{
  static_cast<Win32TextStore &>(row).present(presentation);
}
void Win32ScenePlatformController::showNativeWindowAt(HWND hwnd, const loka::win32::NativeRect &geometry)
{
  const RECT &frame = geometry.r;
  const UINT flags =
      SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW | (this->activeNativeLayoutPass_ ? SWP_NOREDRAW : 0);
  SetWindowPos(hwnd, 0, frame.left, frame.top, frame.right - frame.left, frame.bottom - frame.top, flags);
}

void Win32ScenePlatformController::swapNativeReplacement(HWND fresh, HWND old)
{
  // Swap visibility without drawing: on the VM both SW_SHOWNA of fresh and SW_HIDE of the covered old
  // erased the view window synchronously (probe and trace, 2026-11-17). Fresh sits exactly over old,
  // so nothing is exposed; fresh alone is invalidated and paints once at the next pump.
  SetWindowPos(
      fresh, 0, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
  SetWindowPos(
      old, 0, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
  InvalidateRect(fresh, 0, TRUE);
}

bool Win32ScenePlatformController::positionNativeReplacement(HWND fresh, HWND old)
{
  RECT frame;
  if (!GetWindowRect(old, &frame))
    return false;
  SetLastError(0);
  if (!MapWindowPoints(0, GetParent(old), reinterpret_cast<POINT *>(&frame), 2) && GetLastError())
    return false;
  const HWND above = GetWindow(old, GW_HWNDPREV);
  return SetWindowPos(fresh,
                      above ? above : HWND_TOP,
                      frame.left,
                      frame.top,
                      frame.right - frame.left,
                      frame.bottom - frame.top,
                      SWP_NOACTIVATE | SWP_NOREDRAW)
         != FALSE;
}
