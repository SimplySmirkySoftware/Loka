#include "app/nodes/nestable/ScrollViewSettlement.hpp"
#include "MacScenePlatformController.hpp"
#include "context/MacAttributedTextContext.hpp"
#include "text/MacTextStore.hpp"
#include "context/MacTextDocumentViewContext.hpp"
#include "platform/MacPushButton.hpp"
#include "MacBitmapCapture.hpp"
#include "MacInputDoor.hpp"
#include "MacApp.hpp"
#include "app/layout/CanvasLayout.hpp"
#include "MacBuiltInSupport.hpp"
#include "MacObjCCompat.hpp"
#include "Utf8String.hpp"
#include "platform/StringUTF8.hpp"
#include "app/nodes/controls/Button.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/style/Style.hpp"
#include "app/scene/boundary/Boundary.hpp"
#include <cassert>
#include <climits>
#include <AppKit/AppKit.h>
#include <vector>
#include "app/nodes/nestable/Box.hpp"
#include "app/nodes/nestable/Grid.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/nestable/ScrollView.hpp"
#include "app/nodes/nestable/ZStack.hpp"
#include "app/RectSurface.hpp"
#include "app/layout/FallbackControlMetrics.hpp"
#include "MacSceneLayout.hpp"
#include "app/layout/StackGaps.hpp"
#include "app/layout/BoxLayout.hpp"
#include "app/layout/FramedLayout.hpp"
#include "app/layout/ColumnLayout.hpp"
#include "app/layout/GridLayout.hpp"
#include "app/layout/RowLayout.hpp"
#include "app/layout/ZStackLayout.hpp"
#include "app/layout/LayoutHeuristics.hpp"
#include "app/layout/PlatformBuiltinLayoutHandlers.hpp"
#include "app/nodes/controls/EditText.hpp"
#include "app/scene/Node.hpp"
#include "app/scene/Scene.hpp"
#include "context/MacEditTextContext.hpp"
#include "context/MacTextContext.hpp"
#include "context/MacTextEditorContext.hpp"
#include "context/MacOpenFileDialogContext.hpp"
#include "context/MacRectSurfaceContext.hpp"
#include "context/MacScrollViewContext.hpp"
#include "context/MacZStackContext.hpp"
#include "context/MacClipBoxContext.hpp"
#include "context/LokaClipHostView.hpp"
#include "app/nodes/controls/Card.hpp"
#include "core/Profiler.hpp"
#include <map>
#include <new>

namespace
{
  static std::map<void *, MacScenePlatformController *> gControllerByRootView;

} // namespace

namespace loka
{
  namespace app
  {
    namespace scene
    {
      class MacPlatformLayoutTraversal : public IPlatformLayoutTraversal
      {
      public:
        explicit MacPlatformLayoutTraversal(MacScenePlatformController *controller)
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

        // Deliberate twin of Win32PlatformLayoutTraversal::refuseLayoutResultY
        // in win32/src/Win32ScenePlatformController.cpp. Like Null, refusal must reach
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
        MacScenePlatformController *controller_;
        short layoutResultY_;
      };
    } // namespace scene
  } // namespace app
} // namespace loka


short MacScenePlatformController::measurePushButtonNaturalWidth(const loka::core::String &label) const
{
  std::string utf8;
  if (!loka::platform::CollectUtf8(label, utf8))
    return 0;
  // Measure the control MacButtonContext builds, not a standalone cell: on
  // macOS 10.14 through 13 an NSButtonCell made by initTextCell: reports its
  // title without the push bezel's padding, in 12 pt instead of the button's
  // 13 pt, so SimpleText's command band drew every button too narrow.
  NSButton *button = [[NSButton alloc] initWithFrame:NSZeroRect];
  if (!button)
    return 0;
  loka::macos::ConfigureMacPushButton(button);
  [button setTitle:loka::macos::CreateNSStringFromUtf8(utf8)];
  const CGFloat points = [[button cell] cellSize].width;
  [button release];
  // Bound before the floating-to-integer conversion; NaN also declines.
  const loka::app::Ratio &scale = this->projection_.railMetrics().spaceScale;
  if (!(points > 0 && points <= static_cast<double>(SHRT_MAX) * scale.num / scale.den))
    return 0;
  return static_cast<short>(this->projection_.measurementToLu(points));
}

namespace
{
  // Twin of measurePushButtonNaturalWidth's cell and bound. A NaN or
  // non-positive cell declines and keeps kButtonHeight.
  loka::app::layout::RowLayoutMetrics MeasureRowLayoutMetrics(const loka::macos::MacProjection &projection)
  {
    loka::app::layout::RowLayoutMetrics metrics = loka::app::layout::FallbackControlMetrics::rowLayout();

    NSButton *button = [[NSButton alloc] initWithFrame:NSZeroRect];
    if (!button)
      return metrics;
    loka::macos::ConfigureMacPushButton(button);
    const CGFloat points = [[button cell] cellSize].height;
    [button release];
    const loka::app::Ratio &scale = projection.railMetrics().spaceScale;
    if (points > 0 && points <= static_cast<double>(SHRT_MAX) * scale.num / scale.den)
      metrics.buttonHeight = projection.measurementToLu(points);
    return metrics;
  }
} // namespace

bool MacScenePlatformController::queryNaturalHeight(loka::app::scene::Node *child, short &height) const
{
  // An aligned Row asks twice per Text per pass. Only this leaf's UTF-8 is
  // scanned; the shared geometry reads its current style and font metrics.
  return child && MacTextContext::queryNaturalHeight(child->asTextNode(), this, height);
}

bool MacScenePlatformController::queryNaturalWidth(loka::app::scene::Node *child, short &width) const
{
  // A consulting NATURAL Row asks at most twice per allocation; each ask
  // measures only this leaf's current string or converts its image width in O(1),
  // with no foreign rows or cache.
  if (child && child->asTextNode())
    return MacTextContext::queryNaturalWidth(child->asTextNode(), this, width);
  if (loka::app::ImageViewNode *image = child ? child->asImageViewNode() : 0)
  {
    // No NSView, cell, or font is needed.
    int pixels = 0;
    if (!loka::app::queryIntrinsicImageWidth(image->props, pixels))
      return false;
    // Keep conversion aligned with ResolveImageLayoutWidth in MacImageViewContext.mm.
    const int lu = this->projection().intrinsicPixelsToLu(pixels);
    if (lu <= 0 || lu > SHRT_MAX)
      return false;
    width = static_cast<short>(lu);
    return true;
  }
  loka::app::ButtonNode *button = child ? child->asButtonNode() : 0;
  if (!button)
    return false;
  // With no text prop MacButtonContext leaves NSButton's default title alone.
  const loka::core::String label = button->props.text_
      ? button->props.text_->get() : loka::core::String::Literal("Button");
  const short measured = this->measurePushButtonNaturalWidth(label);
  if (measured <= 0)
    return false;
  width = measured;
  return true;
}

/** Measured 2026-09-19 (#818): Chicago 12 and the 13 pt system font share
    a 16-unit line height; fontScale follows their nominal sizes. A standard
    button is 72x20 lu versus 90x24 pt; "MMMMMMMM" is 72 lu versus 90.3 pt.
    These are candidate values for visual review, not golden-baked values. */
loka::app::RailMetrics loka::macos::DefaultRailMetrics()
{
  return app::RailMetrics(app::Ratio(13, 12), app::Ratio(5, 4));
}

namespace
{
  // This rail's answer for each size role, in points. Like the default row it
  // is a system size and exempt from fontScale: SmallLabel is AppKit's small
  // system font (11 pt). The Toolbox answers Geneva 9
  // (ToolboxTextFontDescriptor::resolve), Win32 the message face at 10 lu
  // (Win32DisplayFont.cpp), and headless 9 (SyntheticTextSize).
  CGFloat RolePoints(loka::app::TextSizeRole role)
  {
    switch (role)
    {
    case loka::app::TEXT_SIZE_ROLE_SMALL_LABEL:
      return [NSFont smallSystemFontSize];
    case loka::app::TEXT_SIZE_ROLE_COUNT:
      break;
    }
    assert(!"TEXT_SIZE_ROLE_COUNT names no row");
    return [NSFont systemFontSize];
  }
} // namespace

MacScenePlatformController::TextFontTable::TextFontTable(const loka::app::Ratio &fontScale)
{
  NSFontManager *manager = [NSFontManager sharedFontManager];
  const CGFloat defaultSize = [NSFont systemFontSize];
  for (int size = 0; size < kFontRowCount; ++size)
  {
    // Unset size means the rail's system default (13 pt) and a size role its
    // system size, both exempt from fontScale. Explicit lu sizes keep
    // fractional points: 9 lu -> 9.75 pt, no pixel rounding.
    CGFloat points = defaultSize;
    if (size < kRoleRowBase)
      points = static_cast<CGFloat>(loka::app::detail::StyleVocabularySizes[size]) * fontScale.num / fontScale.den;
    else if (size < kDefaultSizeRow)
      points = RolePoints(static_cast<loka::app::TextSizeRole>(size - kRoleRowBase));
    for (int fixed = 0; fixed < 2; ++fixed)
      for (int bold = 0; bold < 2; ++bold)
      {
        NSFont *base = fixed ? [NSFont userFixedPitchFontOfSize:points]
                            : (bold ? [NSFont boldSystemFontOfSize:points] : [NSFont systemFontOfSize:points]);
        if (fixed && bold && base)
        {
          NSFont *converted = [manager convertFont:base toHaveTrait:NSBoldFontMask];
          if (converted)
            base = converted;
        }
        NSFont *italic = base ? [manager convertFont:base toHaveTrait:NSItalicFontMask] : nil;
        this->fonts_[size][bold][0][fixed] = (void *)[base retain];
        this->fonts_[size][bold][1][fixed] = (void *)[(italic ? italic : base) retain];
      }
  }
}

MacScenePlatformController::TextFontTable::~TextFontTable()
{
  // Every admission retain has a release, even when conversion reused base.
  for (int size = 0; size < kFontRowCount; ++size)
    for (int bold = 0; bold < 2; ++bold)
      for (int italic = 0; italic < 2; ++italic)
        for (int fixed = 0; fixed < 2; ++fixed)
          [(NSFont *)this->fonts_[size][bold][italic][fixed] release];
}

void *MacScenePlatformController::TextFontTable::find(const loka::app::TextStyle &style) const
{
  const int fixed = style.family() == loka::app::TEXT_FAMILY_MONOSPACE ? 1 : 0;
  loka::app::TextWeight weight = loka::app::TEXT_WEIGHT_NORMAL;
  const int bold = style.queryWeight(weight) && weight == loka::app::TEXT_WEIGHT_BOLD ? 1 : 0;
  bool on = false;
  const int italic = style.queryItalic(on) && on ? 1 : 0;
  loka::app::TextSizeRole role;
  if (style.size_.queryRole(role))
    return this->fonts_[kRoleRowBase + role][bold][italic][fixed];
  int points = 0;
  if (!style.size_.queryPoints(points))
    return this->fonts_[kDefaultSizeRow][bold][italic][fixed];
  loka::app::SizeOf(points).size_.queryPoints(points);
  for (int size = 0; size < kSizeCount; ++size)
    if (loka::app::detail::StyleVocabularySizes[size] == points)
      return this->fonts_[size][bold][italic][fixed];
  return 0;
}

void *MacScenePlatformController::textFont(const loka::app::TextStyle &style) const
{
  return this->textFonts_.find(style);
}

MacScenePlatformController::MacScenePlatformController(void *rootView,
                                                       const loka::app::RailMetrics &metrics,
                                                       PlatformContext *platformContext)
    : projection_(rootView, metrics),
      rowLayoutMetrics_(MeasureRowLayoutMetrics(this->projection_)),
      textShaping_(loka::app::WHOLE_LINE),
      textFonts_(this->projection_.railMetrics().fontScale),
      platformContext_(platformContext),
      rootView_(rootView),
#ifdef LOKA_LIFECYCLE_AUDIT
      passRepainting_(false),
#endif
      projectionParentScopes_(rootView),
      rootNode_(0),
      rectSurfaceExtentLedger_(),
      lastChangeFlags_(loka::app::scene::NODE_DIRTY_NONE),
      clientWidth_(0),
      clientHeight_(0),
      focusedEditTextState_(0),
      focusedEditTextControlTag_(0),
      relayoutPending_(false),
      textStoreBinding_(*this, this->textStores_)
{
  RegisterMacBuiltInSupport(*this);
  if (rootView_)
  {
    gControllerByRootView[rootView_] = this;
  }
}

bool MacScenePlatformController::captureViewBitmap(void *view, loka::core::resource::Image &out) const
{
  return loka::macos::CaptureViewBitmap(this->platformContext_, view, out);
}

MacScenePlatformController::~MacScenePlatformController()
{
  if (rootView_)
  {
    std::map<void *, MacScenePlatformController *>::iterator it = gControllerByRootView.find(rootView_);
    if (it != gControllerByRootView.end() && it->second == this)
    {
      gControllerByRootView.erase(it);
    }
  }
  clearContexts();
  this->textStores_.retireAll();
  this->drainNativeRetirements();
}

bool MacScenePlatformController::registerNodeHandler(loka::app::scene::IPlatformNodeHandler *handler)
{
  if (!handler || IsMacClipBoxType(handler->nodeTypeKey())
      || handler->nodeTypeKey() == loka::app::scene::NodeTypeToken<loka::app::TextDocumentEditorNode>())
    return false;
  return this->nodeHandlerRegistry_.registerHandler(handler);
}

bool MacScenePlatformController::prepareProjectedLayout(loka::app::scene::Node *node,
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
    assert(false && "no node handler registered for this node type -- register the handler or an explicit RefusedNodeHandler");
    return false;
  }
  // Preparation creates missing contexts, but retained view handlers leave
  // geometry to context::layout after measurement. Their inherited refresh
  // is a no-op; dialog handlers retain their presentation-only refresh hooks.
  // Win32/Toolbox deliberately retain their own refresh policies.
  loka::app::scene::NodeContext *context = handler->ensureContext(node, this, handlerState);
  if (!context)
  {
    return false;
  }
  return true;
}

int MacScenePlatformController::layoutNodeFromSceneState(loka::app::scene::Node *node,
                                                         const loka::app::scene::LayoutState &state)
{
  const LayoutState localState(state.x, state.y, state.width, state.height, state.spacing);
  return this->layoutNode(node, localState);
}

MacScenePlatformController *MacScenePlatformController::findForRootView(void *rootView)
{
  if (!rootView)
  {
    return 0;
  }
  std::map<void *, MacScenePlatformController *>::iterator it = gControllerByRootView.find(rootView);
  if (it == gControllerByRootView.end())
  {
    return 0;
  }
  return it->second;
}

void MacScenePlatformController::onChange(loka::app::scene::Node *rootNode,
                                          loka::app::scene::NodeDirtyFlags flags,
                                          bool fullRebuild)
{
#ifdef LOKA_LIFECYCLE_AUDIT
    assert(!this->borrowPhase().open());
#endif
  rootNode_ = rootNode;
  lastChangeFlags_ = flags;
  relayoutPending_ = false;
  if (!rootView_ || !rootNode_)
  {
    return;
  }

  const bool requiresLayout = (flags & loka::app::scene::NODE_DIRTY_INITIAL) != 0
                              || (flags & loka::app::scene::NODE_DIRTY_LAYOUT) != 0
                              || (flags & loka::app::scene::NODE_DIRTY_CHILD) != 0;
  if (!requiresLayout)
  {
    return;
  }

  NSView *view = (NSView *)rootView_;
  NSRect bounds = [view bounds];
  clientWidth_ = this->projection().clientCapacityToLu(bounds.size.width);
  clientHeight_ = this->projection().clientCapacityToLu(bounds.size.height);
  performLayout(clientWidth_, clientHeight_, fullRebuild);
}

void MacScenePlatformController::onBoundaryApply(loka::app::scene::Node *rootNode,
                                                 loka::app::scene::BoundaryNode *boundary,
                                                 const loka::app::scene::BoundaryLocalApplyInfo &info,
                                                 const loka::app::scene::PlatformApplyPlan &plan)
{
  if (rootNode)
  {
    rootNode_ = rootNode;
  }
  if (!rootView_ || !rootNode_ || !boundary || !plan.hasBoundaryApplyWork(boundary))
  {
    return;
  }
  if (info.hasStructureWork || info.hasLayoutWork || !info.hasPaintWork())
  {
    return;
  }

  NSView *view = (NSView *)rootView_;
  if (!info.hasBoundsHint() || info.hasCompositedPaintWork())
  {
    [view setNeedsDisplay:YES];
    return;
  }

  const NSRect dirtyRect = this->projection().damageToNative(
      loka::core::Frame(info.bounds->x, info.bounds->y, info.bounds->width, info.bounds->height)).r;
  [view setNeedsDisplayInRect:dirtyRect];
}

void MacScenePlatformController::synchronize()
{
  // Solid-mode（固定ツリー）では即時反映済みのため、現状何もしない。
}

bool MacScenePlatformController::hasPendingSync() const
{
  return !this->nativeRetirements_.empty();
}

void MacScenePlatformController::queueNativeRetirement(void *primary, void *auxiliary)
{
  if (primary || auxiliary)
  {
    this->nativeRetirements_.push_back(NativeRetirement(primary, auxiliary));
  }
}

void MacScenePlatformController::drainNativeRetirements()
{
#ifdef LOKA_LIFECYCLE_AUDIT
  assert(!this->borrowPhase().open());
#endif
  this->textStores_.drain();
  for (size_t i = 0; i < this->nativeRetirements_.size(); ++i)
  {
    NativeRetirement &entry = this->nativeRetirements_[i];
    if (entry.auxiliary)
    {
      [(id)entry.auxiliary release];
    }
    if (entry.primary)
    {
      [(id)entry.primary release];
    }
  }
  this->nativeRetirements_.clear();
}

void MacScenePlatformController::destroy()
{
#ifdef LOKA_LIFECYCLE_AUDIT
    assert(!this->borrowPhase().open());
#endif
  clearContexts();
  this->textStores_.retireAll();
  this->drainNativeRetirements();
  rootNode_ = 0;
  lastChangeFlags_ = loka::app::scene::NODE_DIRTY_NONE;
  clientWidth_ = 0;
  clientHeight_ = 0;
  relayoutPending_ = false;
  focusedEditTextState_ = 0;
  focusedEditTextControlTag_ = 0;
}

void MacScenePlatformController::relayout(int clientWidth, int clientHeight)
{
  relayoutPending_ = false;
  if (!rootNode_)
  {
    return;
  }
  if (clientWidth <= 0 || clientHeight <= 0)
  {
    if (rootView_)
    {
      NSView *view = (NSView *)rootView_;
      NSRect bounds = [view bounds];
      clientWidth = this->projection().clientCapacityToLu(bounds.size.width);
      clientHeight = this->projection().clientCapacityToLu(bounds.size.height);
    }
  }
  clientWidth_ = clientWidth;
  clientHeight_ = clientHeight;
  performLayout(clientWidth_, clientHeight_, false);
}

void MacScenePlatformController::requestRelayout()
{
  if (!rootNode_ || !rootView_)
  {
    return;
  }
  relayoutPending_ = true;
}

void MacScenePlatformController::flushPendingRelayouts()
{
  std::map<void *, MacScenePlatformController *>::iterator it = gControllerByRootView.begin();
  for (; it != gControllerByRootView.end(); ++it)
  {
    MacScenePlatformController *controller = it->second;
    if (!controller || !controller->hasPendingRelayout())
    {
      continue;
    }
    MacInputDoor::pendingRelayout(*controller);
  }
}

void MacScenePlatformController::handlePendingRelayout()
{
#ifdef LOKA_LIFECYCLE_AUDIT
  assert(this->borrowPhase().open());
#endif
  this->relayout(0, 0);
}

void MacScenePlatformController::performLayout(int clientWidth, int clientHeight, bool rebuildContexts)
{
#ifdef LOKA_LIFECYCLE_AUDIT
  assert(!this->passRepainting_ && "MacPassRepaint");
#endif
  if (rebuildContexts)
  {
    captureFocusedEditField();
    // Do NOT clearContexts() here: retained nodes (from local diff) keep
    // their existing context and layoutNode() already creates new contexts
    // for nodes that have none.  Replaced/retired nodes have their contexts
    // released by the composition system via releaseNodeContexts().
  }
  if (!rootNode_ || !rootView_)
  {
    return;
  }
  // Deliberate Win32 root twin: shared policy resolves the margin and clamps the offer.
  const Window *window = MacWindow::fromRootView(this->rootView());
  const int margin = resolveWindowContentMargin(window, MacSceneLayout::spacing());
  const int width = loka::app::layout::insetExtent(measureClientWidth(clientWidth), margin, margin);
  const int height = loka::app::layout::insetExtent(clientHeight, margin, margin);
  const LayoutState state(margin, margin, width, height, MacSceneLayout::spacing().verticalGap());
  assert(this->projectionParentScopes_.activeDepth() == 0 &&
         "a macOS projection pass must begin at the root scope");
  const loka::core::Frame rootClip(0, 0, clientWidth, clientHeight);
  if (!this->projectionParentScopes_.resetRoot(this->rootView_, rootClip))
  {
    return;
  }
  {
    PROFILE_SECTION("layout");
    this->layoutNode(this->rootNode_, state);
    assert(this->projectionParentScopes_.activeDepth() == 0 && "a macOS projection pass must restore the root scope");
    this->rectSurfaceExtentLedger_.flush();
    if (rebuildContexts)
    {
      restoreFocusedEditField();
    }
  }
  this->repaintAfterPlacement();
}

#ifdef LOKA_LIFECYCLE_AUDIT
namespace
{
  /** One lexical mark per synchronous pass-end display, no view traversal. */
  class MacPassRepaint
  {
  public:
    explicit MacPassRepaint(bool &active)
        : active_(active)
    {
      active_ = true;
    }
    ~MacPassRepaint()
    {
      active_ = false;
    }

  private:
    bool &active_;
    MacPassRepaint(const MacPassRepaint &);
    MacPassRepaint &operator=(const MacPassRepaint &);
  };
} // namespace
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace testing
  {
    void enterMacPlacementRepaint();
    void leaveMacPlacementRepaint();
  } // namespace testing
} // namespace loka
namespace
{
  /** Bracket each placement door once for the test receiver hooks, no row walk. */
  struct MacTestRepaintInterval
  {
    MacTestRepaintInterval()
    {
      loka::testing::enterMacPlacementRepaint();
    }
    ~MacTestRepaintInterval()
    {
      loka::testing::leaveMacPlacementRepaint();
    }
  };
} // namespace
#endif

void MacScenePlatformController::repaintAfterPlacement()
{
#ifdef TEST_BUILD
  MacTestRepaintInterval observed;
#endif
  // Deliberate twin of Win32NativeLayoutPass's destructor. The root owns this hierarchy.
  if (MacTextLayerCapable())
    return;
  NSView *root = (NSView *)this->rootView_;
  NSWindow *window = [root window];
  if (!window)
    return;
  PROFILE_SECTION("placement repaint");
#ifdef LOKA_LIFECYCLE_AUDIT
  MacPassRepaint repaint(this->passRepainting_);
#endif
  [root setNeedsDisplay:YES];
  [window displayIfNeeded];
}

namespace
{
}

int MacScenePlatformController::applyBoundaryLayoutResult(loka::app::scene::BoundaryNode *boundary,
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

MacScenePlatformController::LayoutNodeResult
MacScenePlatformController::layoutRectSurfaceNode(loka::app::RectSurfaceNode *surface, const LayoutState &state)
{
  loka::app::scene::LayoutState projectedState;
  if (!this->narrowLayoutState(state, projectedState, true))
  {
    return LayoutNodeResult(state.width, state.y);
  }
  const int width = surface->props.width_ > 0 ? surface->props.width_ : state.width;
  const int height = surface->props.height_ > 0 ? surface->props.height_ : state.height;
  MacRectSurfaceContext *ctx = static_cast<MacRectSurfaceContext *>(surface->getContext());
  if (ctx)
  {
    ctx->relayout(projectedState.x,
                  projectedState.y,
                  width,
                  height);
  }
  else
  {
    ctx = new MacRectSurfaceContext(
        this,
        this->projectionParentView(),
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

MacScenePlatformController::ScrollViewLayoutResult
MacScenePlatformController::layoutScrollViewNode(loka::app::ScrollViewNode *scrollView, const LayoutState &state)
{
  if (!scrollView || this->projectionParentScopes_.insideViewport() || this->projectionParentScopes_.insideUnit())
  {
    // V1 admits one active viewport, never inside a unit. Refuse before
    // creating the inner native view.
    return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
  }
  const int top = scrollView->props.contentInsets_.top();
  if (state.x < SHRT_MIN || state.x > SHRT_MAX || state.y < SHRT_MIN || state.y > SHRT_MAX || state.width < 0
      || state.width > SHRT_MAX || state.height < 0 || state.height > SHRT_MAX
      || (state.height > 0 && state.y > SHRT_MAX - state.height) || state.y - top < SHRT_MIN)
  {
    // The shared traversal above consumes a short result. Refuse the viewport
    // itself before its bottom, its document origin (the seat less the top
    // inset) or any child coordinate would narrow, and before the native
    // view is created or moved.
    return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
  }

  MacScrollViewContext *ctx =
      static_cast<MacScrollViewContext *>(scrollView->getContext());
  if (!ctx)
  {
    ctx = new MacScrollViewContext(this,
                                   this->projectionParentView(),
                                   state.x,
                                   state.y,
                                   state.width,
                                   state.height,
                                   scrollView);
    if (!ctx || !ctx->isValid())
    {
      delete ctx;
      return ScrollViewLayoutResult(LayoutNodeResult(state.width, state.y), loka::app::ScrollViewVisit::refused());
    }
    scrollView->setContext(ctx);
    ctx->readLifecycleFactOnAttach();
  }

  // AppKit can post deferred bounds changes when notifications are restored.
  // Keep the mute across frame changes, traversal, metrics and publishViewport:
  // layout alone publishes the seat, then the restored origin echo is a no-op.
  MacScrollViewContext::BoundsNotificationMute boundsMute(*ctx);
  ctx->relayout(state.x, state.y, state.width, state.height);

  const int requestedExtent = scrollView->requestedOrigin().y;
  LayoutState childBase = state;
  childBase.width = ctx->visibleWidth();
  short contentWidthLu = 0;
  const bool known =
      loka::app::layout::queryContentOverflowWidth(scrollView, MacSceneLayout::spacing(), this, contentWidthLu);
  // An unknown range must not scroll: otherwise content cannot be brought back
  // The range is measured in projected points, as the clip is: two logical
  // widths that project to the same native width leave no range.
  const int maximumX = known ? ctx->horizontalRange(contentWidthLu) : 0;
  const int clampedX = ctx->clampOffset(scrollView->requestedOrigin().x, maximumX);
  // Like Win32, decide chrome before traversal without changing native metrics.
  const bool horizontalBar = maximumX > 0 && state.height > 0;
  const int viewportHeight = horizontalBar ? this->projection().clientHeightBelowHorizontalScroller(
                                                 loka::core::Frame(state.x, state.y, state.width, state.height))
                                           : state.height;
  childBase.height = viewportHeight;
  const loka::core::Frame viewportClip(0, 0, state.width, viewportHeight);
  loka::app::scene::ProjectionParentScope childScope;
  const loka::app::scene::ProjectionParentScope &parentScope =
      this->projectionParentScopes_.current();
  // The clip view scrolls, so the placement is a constant top inset, not the
  // request: AppKit applies the request through the clip bounds, so applying
  // it here would move children twice. Unlike Win32 and Toolbox, this rail
  // does not use contentTranslation().
  if (!parentScope.deriveScrolled(ctx->documentView(), state.x, state.y - top, viewportClip, childScope))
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
    loka::dsl::CompositionCursor<loka::app::scene::Node> it(
        nestable ? nestable->childrenHead() : 0,
        nestable ? nestable->childrenCount() : 0);
    loka::app::layout::StackGaps gaps(state.spacing());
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
  const int extentBottom = state.y + extent;
  // The extent and heightless bottom follow the Win32 and Toolbox short range;
  // requestedOrigin() clamps the content fact to SHRT_MAX - top before conversion.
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
    const int clampedOffset = ctx->commitScrollMetrics(known ? contentWidthLu : 0,
                                                       extent,
                                                       viewportHeight,
                                                       clampedX,
                                                       requestedExtent,
                                                       horizontalBar,
                                                       scrollView->props.contentInsets_);
    // Publish only after successful layout and after the scope has popped.
    scrollView->publishViewport(clampedX, clampedOffset, childBase.width, viewportHeight);
  }

  // A valid context always installs its vertical scroller in the constructor.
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
  // The Win32 and Toolbox heightless arms refuse the same wrap.
  return ScrollViewLayoutResult(LayoutNodeResult(state.width, extentBottom), visit);
}

int MacScenePlatformController::layoutNode(loka::app::scene::Node *node, const LayoutState &state)
{
  if (!node)
  {
    return state.y;
  }
  if (this->projectionParentScopes_.current().hasShortRangeRefusal())
  {
    return state.y;
  }
  // Deliberate Win32 twin: resolve into a local copy before dispatching any layout branch.
  const LayoutState local(state.x,
                          state.y,
                          state.width,
                          state.height,
                          loka::app::layout::resolveLayoutGap(node, state.spacing(), MacSceneLayout::spacing()));
  return this->applyBoundaryLayoutResult(node->asBoundary(), local.x, local.y, this->computeLayoutResult(node, local));
}

bool MacScenePlatformController::layoutContainerBody(loka::app::scene::Node *node,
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
    MacPlatformLayoutTraversal traversal(this);
    resultY = handler->layoutNode(node, handlerState, &traversal);
  }
  else if (loka::app::BoxNode *box = node->asBoxNode())
  {
    resultY = loka::app::layout::computeBoxLayoutResultY(
        box,
        MacSceneLayout::spacing(),
        state,
        this,
        &MacScenePlatformController::layoutContainerChild,
        loka::app::layout::resolveLayoutGap(box, state.spacing(), MacSceneLayout::spacing()),
        0);
  }
  else
    resultY = loka::app::layout::computeFramedLayoutResultY(
        node, state, this, &MacScenePlatformController::layoutContainerChild, 0);
  return true;
}

MacScenePlatformController::LayoutNodeResult
MacScenePlatformController::layoutClipBox(loka::app::scene::Node *node, const LayoutState &state, int declaredWidth)
{
  using namespace loka::app::scene;
  // Mirrors Toolbox LayoutClipBox and Win32ScenePlatformController::layoutClipBox.
  NodeContext *installed = node->getContext();
  IClipBoxContext *clip = installed ? installed->asClipBoxContext() : 0;
  if (installed && !clip)
  {
#ifdef LOKA_LIFECYCLE_AUDIT
    assert(false && "clip box requires its own context; never replace a foreign context");
#endif
    return LayoutNodeResult(state.width, state.y);
  }
  MacClipBoxContext *context = clip ? static_cast<MacClipBoxContext *>(clip) : 0;
  if (!context)
  {
#ifdef TEST_BUILD
    if (loka::testing::declineMacClipBoxContext())
      return LayoutNodeResult(state.width, state.y);
#endif
    context = new (std::nothrow) MacClipBoxContext(this);
    if (!context)
      return LayoutNodeResult(state.width, state.y);
    node->setContext(context);
    context->readLifecycleFactOnAttach();
  }
  loka::app::scene::LayoutState projected;
  const LayoutState origin(state.x, state.y, 0, 0, state.spacing());
  if (!this->narrowLayoutState(origin, projected, true))
    return LayoutNodeResult(state.width, state.y);
  int width = 0;
  const ProjectionParentScope &parent = this->projectionParentScopes_.current();
  if (!loka::app::layout::ResolveClipBoxWidth(declaredWidth, state.width, width))
    width = loka::app::layout::kClipFarRightLu + parent.translationX - projected.x;
  const loka::core::Frame seat(projected.x, projected.y, width, 0);
  if (!context->ensureHost(this->projectionParentView(), this->projection().projectFrame(seat)))
    return LayoutNodeResult(state.width, state.y);
  LokaClipHostView *host = (LokaClipHostView *)context->view();
  const ProjectionParentScope clipScope(host, 0, 0, parent.clipRect);
  int resultY = state.y;
  {
    ProjectionClipScopeGuard guard(this->projectionParentScopes_, clipScope);
    if (!guard.isActive())
    {
#ifdef LOKA_LIFECYCLE_AUDIT
      assert(false && "admitted clip push must succeed");
#endif
      return LayoutNodeResult(state.width, state.y + this->projection().measurementToLu([host frame].size.height));
    }
    if (!this->layoutContainerBody(node, state, resultY))
      return LayoutNodeResult(state.width, state.y);
    // Twin of the ZStack unit path: preserve the previous host rectangle on channel refusal.
    if (this->refuseNarrowingInScrollScope(resultY))
      return LayoutNodeResult(state.width, resultY);
  }
  context->place(
      this->projection().projectFrame(loka::core::Frame(projected.x, projected.y, width, resultY - state.y)));
  return LayoutNodeResult(state.width, resultY);
}

bool MacScenePlatformController::applyScrollViewRequest(loka::app::ScrollViewNode &node,
                                                        const ScrollViewLayoutResult &,
                                                        const loka::app::ScrollDestination &destination)
{
  // 3a-4 macOS implements vertical End.
  if (destination.isEnd())
    return false;
  return static_cast<MacScrollViewContext *>(node.getContext())->applyScrollRequest(destination.extentOrigin());
}

MacScenePlatformController::LayoutNodeResult
MacScenePlatformController::computeLayoutResult(loka::app::scene::Node *node, const LayoutState &state)
{
  if (loka::app::ScrollViewNode *scrollView = node->asScrollViewNode())
  {
    return loka::app::SettleScrollViewVisit(*this,
                                            &MacScenePlatformController::layoutScrollViewNode,
                                            &MacScenePlatformController::applyScrollViewRequest,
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
    loka::app::scene::MacPlatformLayoutTraversal traversal(this);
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
      loka::app::scene::MacPlatformLayoutTraversal traversal(this);
      resultY = handler->layoutNode(stack, handlerState, &traversal);
    }
    else if (stack->props.effectiveAxis() == loka::app::STACK_AXIS_COLUMN)
    {
      resultY = loka::app::layout::computeColumnLayoutResultY(
          stack,
          state,
          this,
          &MacScenePlatformController::layoutContainerChild,
          loka::app::layout::resolveLayoutGap(stack, state.spacing(), MacSceneLayout::spacing()),
          0);
    }
    else
    {
      resultY = loka::app::layout::computeRowLayoutResultY(
          stack,
          state,
          this->rowLayoutMetrics_,
          MacSceneLayout::spacing(),
          this,
          this,
          &MacScenePlatformController::layoutContainerChild,
          loka::app::layout::resolveLayoutGap(stack, state.spacing(), MacSceneLayout::spacing()),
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
      loka::app::scene::MacPlatformLayoutTraversal traversal(this);
      maxY = handler->layoutNode(grid, handlerState, &traversal);
    }
    else
    {
      loka::app::layout::GridLayoutMetrics metrics;
      metrics.gapX = 0;
      metrics.gapY = 0;
      maxY = loka::app::layout::computeGridLayoutResultY(
          grid, state, metrics, this, &MacScenePlatformController::layoutContainerChild);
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
    // Deliberate twin of Win32ScenePlatformController and ZStackLayout.hpp: every child
    // receives the full seat and the result is the maximum child bottom.
    // Native units implement docs/ProgrammingGuide.en.md#stacking-zstack.
    // One composition walk; ground repair visits only views born in that pass.
    // A nested ZStack is refused as a whole before even its ground projects.
    if (this->projectionParentScopes_.insideUnit())
      return LayoutNodeResult(state.width, state.y);
    int maxY = state.y;
    MacZStackContext *ctx = static_cast<MacZStackContext *>(stack->getContext());
    if (!ctx)
    {
      // Capture the ground at first projection, even before an upper child exists.
      ctx = new (std::nothrow) MacZStackContext(this, stack->props.unitGround);
      if (!ctx)
        return LayoutNodeResult(state.width, state.y);
      stack->setContext(ctx);
    }
    MacZStackContext::Unit **cursor = ctx->unitsBegin();
    loka::dsl::CompositionCursor<loka::app::scene::Node> children(stack->childrenHead(), stack->childrenCount());
    unsigned index = 0;
    void *previousUnit = 0;
    for (loka::app::scene::Node *child = children.next(); child; child = children.next(), ++index)
    {
      int childY = state.y;
      if (index == 0)
      {
        NSView *parent = (NSView *)this->projectionParentView();
        NSView *previousLast = [[[parent subviews] lastObject] retain];
        childY = layoutContainerChild(this, child, state);
        if (ctx)
        {
          loka::app::ScrollViewNode *ground = child->asScrollViewNode();
          ctx->followGround(ground ? static_cast<MacScrollViewContext *>(ground->getContext()) : 0);
          ctx->lowerNewGroundViews(parent, previousLast);
        }
        [previousLast release];
        if (this->refuseNarrowingInScrollScope(childY))
          break;
      }
      else
      {
        if (this->projectionParentScopes_.current().hasShortRangeRefusal())
          break;
        MacZStackContext::Unit *unit = ctx->unitFor(index, cursor);
        loka::app::scene::LayoutState projected;
        if (!unit || !this->narrowLayoutState(state, projected, true))
          continue;
        // Creation cannot expose a refused or not-yet-measured child.
        const loka::core::Frame seat(projected.x, projected.y, projected.width, 0);
        void *laterUnit = 0;
        if (!unit->view())
          for (const MacZStackContext::Unit *later = *cursor; later; later = later->following())
            if (later->view())
            {
              laterUnit = later->view();
              break;
            }
        // Anchors: below the nearest later own view, above the nearest earlier own view.
        if (!ctx->ensureUnit(
                *unit, this->projectionParentView(), this->projection().projectFrame(seat), laterUnit, previousUnit))
          continue;
        // An earlier live row skips ensure only on narrowing refusal, which stops the next row.
        previousUnit = unit->view();
        loka::app::scene::ProjectionParentScope unitFrame;
        const loka::app::scene::ProjectionParentScope &parentScope = this->projectionParentScopes_.current();
        // AppKit native parentage clips; the stack supplies the unit channel.
        if (!parentScope.deriveScrolled(unit->view(),
                                        projected.x,
                                        projected.y,
                                        loka::core::Frame(0, 0, projected.width, projected.height),
                                        unitFrame))
          continue;
        {
          loka::app::scene::ProjectionUnitScopeGuard unitGuard(this->projectionParentScopes_, unitFrame);
          if (!unitGuard.isActive())
            continue; // Never parent the child's views flat on refusal.
          childY = layoutContainerChild(this, child, state);
          if (this->refuseNarrowingInScrollScope(childY))
            continue; // Preserve the previous unit rectangle on channel refusal.
        }
        const int bandBottom =
            loka::app::layout::zStackUnitBottom(stack->props.unitGround, index, state.y, childY, maxY);
        unit->place(this->projection().projectFrame(
            loka::core::Frame(projected.x, projected.y, state.width, bandBottom - state.y)));
      }
      if (childY > maxY)
        maxY = childY;
    }
    // Refused passes may stop early; only a completed walk proves the tail.
    if (ctx && index == stack->childrenCount())
      assert(!*cursor && "ZStack composition children must remain fixed");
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

MacScenePlatformController::LayoutNodeResult
MacScenePlatformController::DispatchProjectedLayout(
    MacScenePlatformController *controller,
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

bool MacScenePlatformController::narrowLayoutState(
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
  if (applyProjection && this->projectionParentScopes_.activeDepth() != 0)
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

void MacScenePlatformController::refuseScrollViewShortRange()
{
  this->projectionParentScopes_.current().markShortRangeRefused();
}

bool MacScenePlatformController::refuseNarrowingInScrollScope(int resultY)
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

int MacScenePlatformController::layoutContainerChild(void *context,
                                                     loka::app::scene::Node *child,
                                                     const LayoutState &state)
{
  MacScenePlatformController *controller = static_cast<MacScenePlatformController *>(context);
  if (!controller)
  {
    return state.y;
  }
  return controller->layoutNode(child, state);
}

bool MacScenePlatformController::readNativeFocus(loka::app::scene::NodeContext *&out)
{
  out = 0;
  NSWindow *window = [(NSView *)this->rootView_ window];
  if (![window isKeyWindow])
    return false;
  NSResponder *responder = [window firstResponder];
  out = MacEditTextContext::fromNativeFocus(responder);
  if (!out)
    out = MacTextEditorContext::fromNativeFocus(responder);
  if (!out)
    out = MacTextStore::fromNativeFocus(responder);
  return true;
}

bool MacScenePlatformController::applyNativeFocus(loka::app::scene::NodeContext &ctx)
{
  NSWindow *const window = [(NSView *)this->rootView_ window];
  if (!window || ![window isKeyWindow])
    return false;
  if (!loka::app::scene::IsAttachedCurrentContext(&ctx))
    return false;
  loka::app::scene::Node *owner = ctx.owner();
  NSView *view = nil;
  loka::app::scene::NodeContext *marked = 0;
  // Deliberate rail parallel: the same node-kind resolution as Win32 focus.
  if (owner->asEditTextNode())
  {
    view = (NSView *)static_cast<MacEditTextContext &>(ctx).nativeField();
    marked = MacEditTextContext::fromNativeFocus(view);
  }
  else if (owner->nodeTypeKey() == loka::app::scene::NodeTypeToken<loka::app::TextEditorNode>())
  {
    view = (NSView *)static_cast<MacTextEditorContext &>(ctx).nativeFocusView();
    marked = MacTextEditorContext::fromNativeFocus(view);
  }
  else if (owner->nodeTypeKey() == loka::app::scene::NodeTypeToken<loka::app::TextDocumentEditorNode>())
  {
    MacTextStore *store = static_cast<MacTextDocumentViewContext &>(ctx).store();
    view = store ? store->view() : nil;
    marked = MacTextStore::fromNativeFocus(view);
  }
  if (!view || [view window] != window || marked != &ctx)
    return false;
  // Becoming first responder again reselects a field's whole text, so a target
  // that already has focus is left alone.
  loka::app::scene::NodeContext *current = 0;
  if (this->readNativeFocus(current) && current == &ctx)
    return true;
  // Resigning/becoming first responder can commit text or notify selection and
  // run the Scene. Use only the copied native window/view; never touch ctx after.
  return [window makeFirstResponder:view] ? true : false;
}

void MacScenePlatformController::captureFocusedEditField()
{
  focusedEditTextState_ = 0;
  focusedEditTextControlTag_ = 0;
  if (!rootNode_ || !rootView_)
  {
    return;
  }
  void *state = findFocusedEditTextState(rootNode_);
  if (!state)
  {
    return;
  }
  focusedEditTextState_ = state;
}

void *MacScenePlatformController::findFocusedEditTextState(loka::app::scene::Node *node) const
{
  if (!node)
  {
    return 0;
  }
  if (loka::app::EditTextNode *edit = node->asEditTextNode())
  {
    MacEditTextContext *ctx = static_cast<MacEditTextContext *>(edit->getContext());
    NSTextField *field = ctx ? (NSTextField *)ctx->nativeField() : 0;
    if (field && [field currentEditor] != nil)
    {
      if (edit->props.controlTag_ != 0)
      {
        const_cast<MacScenePlatformController *>(this)->focusedEditTextControlTag_ = edit->props.controlTag_;
      }
      return edit->props.text_.state();
    }
  }
  if (loka::app::scene::INestable *nestable = node->asNestable())
  {
    loka::dsl::CompositionCursor<loka::app::scene::Node> it(nestable->childrenHead(), nestable->childrenCount());
    for (loka::app::scene::Node *child = it.next(); child; child = it.next())
    {
      void *state = findFocusedEditTextState(child);
      if (state)
      {
        return state;
      }
    }
  }
  return 0;
}

void *MacScenePlatformController::findFieldForFocusedEdit(loka::app::scene::Node *node) const
{
  if (!node)
  {
    return 0;
  }
  if (loka::app::EditTextNode *edit = node->asEditTextNode())
  {
    const bool controlTagMatches =
        focusedEditTextControlTag_ != 0 && edit->props.controlTag_ == focusedEditTextControlTag_;
    const bool stateMatches = focusedEditTextState_ != 0 && edit->props.text_.state() == focusedEditTextState_;
    if (controlTagMatches || (focusedEditTextControlTag_ == 0 && stateMatches))
    {
      MacEditTextContext *ctx = static_cast<MacEditTextContext *>(edit->getContext());
      return ctx ? ctx->nativeField() : 0;
    }
  }
  if (loka::app::scene::INestable *nestable = node->asNestable())
  {
    loka::dsl::CompositionCursor<loka::app::scene::Node> it(nestable->childrenHead(), nestable->childrenCount());
    for (loka::app::scene::Node *child = it.next(); child; child = it.next())
    {
      void *field = findFieldForFocusedEdit(child);
      if (field)
      {
        return field;
      }
    }
  }
  return 0;
}

void MacScenePlatformController::restoreFocusedEditField()
{
  if (!focusedEditTextState_ || !rootView_ || !rootNode_)
  {
    focusedEditTextState_ = 0;
    focusedEditTextControlTag_ = 0;
    return;
  }
  NSView *view = (NSView *)rootView_;
  NSWindow *window = [view window];
  if (!window)
  {
    focusedEditTextState_ = 0;
    focusedEditTextControlTag_ = 0;
    return;
  }
  NSTextField *field = (NSTextField *)findFieldForFocusedEdit(rootNode_);
  if (field)
  {
    [window makeFirstResponder:field];
  }
  focusedEditTextState_ = 0;
  focusedEditTextControlTag_ = 0;
}

void MacScenePlatformController::releaseNodeContexts(loka::app::scene::Node *node)
{
#ifdef LOKA_LIFECYCLE_AUDIT
    assert(!this->borrowPhase().open());
#endif
  clearNodeContexts(node);
}

void MacScenePlatformController::clearContexts()
{
  clearNodeContexts(rootNode_);
}

void MacScenePlatformController::clearNodeContexts(loka::app::scene::Node *node)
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

int MacScenePlatformController::measureClientWidth(int requestedWidth) const
{
  if (requestedWidth > 0)
  {
    return requestedWidth;
  }
  if (rootView_)
  {
    NSView *view = (NSView *)rootView_;
    NSRect bounds = [view bounds];
    return this->projection().clientCapacityToLu(bounds.size.width);
  }
  return 260;
}

void MacScenePlatformController::releaseMenu()
{
  MacWindow *window = MacWindow::fromRootView(this->rootView());
  MacApp *app = window ? window->macApp() : 0;
  if (app)
    app->menuAttachment().releaseFrom(window->scene());
}

// Store doors parallel the Null rail; each touches only its argument row.
loka::app::scene::TextStoreBirth
MacScenePlatformController::createTextStore(loka::app::TextStoreSource &source,
                                            loka::app::scene::TextStoreRow *old,
                                            loka::app::scene::TextStoreRow *&fresh,
                                            loka::app::scene::TextStoreReading &reading)
{
  return MacTextStore::create(this->textStores_, *this, source, static_cast<MacTextStore *>(old), fresh, reading);
}
// Twin of Win32ScenePlatformController::createTextViewContext: membership belongs to the root Scene.
MacTextDocumentViewContext *MacScenePlatformController::createTextViewContext(loka::app::TextDocumentEditorNode &node,
                                                                              void *parent)
{
  loka::app::scene::BoundaryNode *root = this->rootNode_ ? this->rootNode_->asBoundary() : 0;
  if (!root || !root->getScene())
    return 0;
  MacTextDocumentViewContext *context =
      new (std::nothrow) MacTextDocumentViewContext(*this, (NSView *)parent, root->getScene()->textDocuments(), node);
  if (context && !context->scroll())
  {
    delete context;
    return 0;
  }
  return context;
}
bool MacScenePlatformController::attachTextView(loka::app::scene::TextStoreRow &row,
                                                loka::app::scene::NodeContext &context,
                                                const loka::app::TextViewPresentation &presentation)
{
  return static_cast<MacTextStore &>(row).attach(static_cast<MacTextDocumentViewContext &>(context), presentation);
}
void MacScenePlatformController::detachTextView(loka::app::scene::TextStoreRow &row)
{
  static_cast<MacTextStore &>(row).detach();
}
void MacScenePlatformController::applyTextViewPresentation(loka::app::scene::TextStoreRow &row,
                                                           const loka::app::TextViewPresentation &presentation)
{
  static_cast<MacTextStore &>(row).present(presentation);
}
void MacScenePlatformController::settleTextComposition(loka::app::scene::TextStoreRow &row)
{
  static_cast<MacTextStore &>(row).settleComposition();
}
void MacScenePlatformController::retireTextStore(loka::app::scene::TextStoreRow &row)
{
  static_cast<MacTextStore &>(row).stopMarks();
}
bool MacScenePlatformController::readTextStore(loka::app::scene::TextStoreRow &row,
                                               loka::app::scene::TextStoreReading &out)
{
  return static_cast<MacTextStore &>(row).read(out);
}
bool MacScenePlatformController::peekTextStore(loka::app::scene::TextStoreRow &row)
{
  return static_cast<MacTextStore &>(row).pending();
}
bool MacScenePlatformController::applyTextRequest(loka::app::scene::TextStoreRow &row, unsigned long target)
{
  return static_cast<MacTextStore &>(row).apply(target);
}
loka::app::scene::TextChunkResult MacScenePlatformController::readTextChunk(loka::app::scene::TextStoreRow &row,
                                                                            unsigned long &offset,
                                                                            unsigned long end,
                                                                            char *out,
                                                                            unsigned long capacity,
                                                                            unsigned long &written)
{
  return static_cast<MacTextStore &>(row).chunk(offset, end, out, capacity, written);
}

void MacScenePlatformController::commitMarkedText(loka::app::scene::TextStoreRow &row)
{
  static_cast<MacTextStore &>(row).commitMarkedText();
}
