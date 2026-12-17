# ScrollView design

> **Status:** Normative
>
> **Owns:** The ScrollView viewport fact, how each rail derives a scroll range,
> when a scroll bar exists, when native scroll state commits, and scroll requests
>
> **Does not own:** Exact API signatures, the lazy-list window selection
> ([KeyedSeatDesign.md](KeyedSeatDesign.md))
>
> **Code truth:** [ScrollView.hpp](../common/app/nodes/nestable/ScrollView.hpp),
> [LayoutHeuristics.hpp](../common/app/layout/LayoutHeuristics.hpp)
> (`queryContentOverflowWidth`),
> [ToolboxScrollViewLayout.cpp](../apple/toolbox/src/ToolboxScrollViewLayout.cpp),
> [ToolboxScrollViewDecisions.hpp](../apple/toolbox/src/ToolboxScrollViewDecisions.hpp),
> [Win32ScrollViewContext.cpp](../win32/src/context/Win32ScrollViewContext.cpp),
> [MacScrollViewContext.mm](../apple/macos/src/context/MacScrollViewContext.mm),
> [NullScenePlatformController.cpp](../tests/platform/null/NullScenePlatformController.cpp)
>
> **Verification:** [ScrollViewScopeTests.cpp](../tests/ScrollViewScopeTests.cpp) (Null),
> [ToolboxScrollViewPins.hpp](../tests/toolbox/host/ToolboxScrollViewPins.hpp),
> [ToolboxScrollViewContractTests.cpp](../tests/ToolboxScrollViewContractTests.cpp),
> [Win32ScrollViewTests.cpp](../tests/Win32ScrollViewTests.cpp),
> [MacScrollViewTests.mm](../tests/MacScrollViewTests.mm), and the MAME cell
> `simpleviewer open-wide-scroll`

## From AGENTS.md

The required `viewport` argument to `ScrollViewProps(viewport)` is a rail result channel: the app lends its
`NodeState<Frame>`, the rail writes the scroll origin and reported visible
size into it through `NodeState::set`, and the node reads the handle only for
props identity. A
fact the rail reports and a request the app posts are two separate boxes with
one kind of writer each.

## The fact

The viewport is one `Frame` in **content coordinates**, not the seat rect.
`x` and `y` are the scroll origin: the content point shown at the seat's
top-left corner. `width` and `height` report the visible content area (the seat
minus scroll bars), in the same content units as the origin. Insets do not
shrink this size. Zero width and height mean "not reported yet", before the
first layout. The Null, Toolbox, Win32, macOS and Web rails report it. Apps initialise
the state with
`Frame(0, 0, 0, 0)`, or with `ScrollViewProps::topOrigin()` to start with the
top inset visible (see [Content insets](#content-insets)).

Four helpers on `ScrollViewNode` are the coordinate doors (origin publication
introduced in #1357; content insets use the conversions below):

- `requestedOrigin()` reads the app's value as an extent-offset request.
  X is clamped to `[0, SHRT_MAX]`;
  content Y below `-top` reads as `-top`, then converts to extent coordinates.
  With no insets, negative coordinates read as 0 as before.
- `contentTranslation()` gives the content-coordinate translation for placement.
- `publishViewport(x, extentY, width, height)` is the layout writer's door. It
  converts extent Y to content Y and publishes only when origin or size changes.
- `publishOrigin(x, extentY)` is the report door for input completion and request
  delivery: it keeps the stored size because input contexts own no seat. Both doors share one conversion,
  comparison and write path. Before writing, they compare the normalized extent
  origin with the incoming extent origin. After publication, an origin change
  requests layout through the node's own-input door using its current registered
  owner. Size-only reports still notify app observers but request no layout.
  A same-value publication clears neither an earlier mark nor a pending request.
  macOS retains the same conservative extra pass for an origin change.

Option D (one `Frame`, frozen 2026-10-15) was chosen over a second
`NodeState<int>` for X because every other two-axis carrier in Loka is one
`Frame` (`laidOutExtent`, the Canvas and LazyView viewports), a diagonal scroll
is one write, and `State<Frame>` costs no new template family on 68k.

## Content insets

Declare vertical content insets with `ScrollView(viewport).contentInsets(top, bottom)`.
Each inset is a logical-unit value checked on construction; the completed value
lives in the props. For laid-out content height H, the scrollable extent is
`H + top + bottom`, and content is placed `top` below the extent's start.
Children are offered the full seat height: insets do not shrink their offer or
change their content coordinates. A Column passes remaining height by default;
`VStack().naturalHeight()` instead offers its children height 0 so they stack at their own heights.

The viewport fact keeps its content-coordinate meaning. While the top gap is
visible, its Y origin may be negative down to `-top`. The rail remains its only
writer, through `publishViewport` for layout and `publishOrigin` for input
completion and request delivery.
The node doors contain the conversion:

- `requestedOrigin()` returns extent offsets: X is unchanged from its existing
  normalization; Y is `clamp(fact.y, -top, SHRT_MAX - top) + top`. **Clamp before
  adding top** to avoid overflow even near `INT_MAX`.
- `contentTranslation()` returns
  `Frame(requestedOrigin().x, requestedOrigin().y - top, w, h)`, carrying the
  fact's stored size. Null passes this to `deriveScrolled` and records it in
  placement spans; Toolbox and Win32 will do the same. macOS will instead place
  its document at a constant `+top` without using this translation door.
- `publishViewport(x, extentY, width, height)` writes
  `Frame(x, extentY - top, width, height)` only when any component changes.
- `publishOrigin(x, extentY)` uses the same write path with the stored size.

`ScrollViewProps::topOrigin()` names the request for the top with the gap
visible, independently of the inset. Its Y sentinel is below every allowed
`-top`, so it requests extent 0. `Frame(0, 0, 0, 0)` continues to mean content
origin zero; with insets it requests extent `top`, hiding the top gap.

Rails keep their nonnegative extent-offset math, maximum
`max(0, extent - viewport)`, and existing clamps. Null has no bar or maximum
clamp; its heightless result includes both insets, with short-range refusal
checked after their addition.

On Toolbox, Win32 and macOS, insets also keep the vertical bar out of the seat's top
and bottom inset rows; the rails use their own native mechanisms. Toolbox
resolves the existing track first (including frame contacts, the horizontal bar
and the size box), then cuts it without extending it past native chrome. A zero
side preserves that track edge, including frame-line sharing. macOS shortens
the vertical scroller frame AppKit has just tiled by the projected top and
bottom insets, clamping the height at zero; zero insets preserve AppKit's
frame. The committed clearance changes only after successful layout, and every
commit projects it again. Win32 owns a frame with a clipping viewport and a
sibling vertical scrollbar control. It intersects the full column above the
horizontal bar with the projected inset clearance, hiding an empty track.
Only successful layout commits logical insets; relayout projects the last
committed insets at the current display scale, including on refusal.
On Toolbox the clearance leaves the horizontal bar, content rect, clip and
page/line steps unchanged; on macOS it leaves the horizontal scroller, clip
frame and document placement unchanged.

Toolbox, Win32 and macOS adopt the doors the same way, each in its own PR:
Null, Toolbox and Win32 subtract `contentTranslation()` from content
coordinates, while macOS places the document at a constant top inset because
the clip view applies the request. All four grow their extent by both insets
and refuse an extent above the short range on every path.

The LazyList example's `publishViewport` 0-floor is application work to resolve
before a lazy-list demo uses insets.

## The horizontal range

A rail never measures content width during layout. The range comes from
`queryContentOverflowWidth(parent, spacing, source, width)`
([LayoutHeuristics.hpp](../common/app/layout/LayoutHeuristics.hpp), the R0
ruling): only content that **overflows the width it is offered** counts: a
declared width (`ImageView`/`RectSurface` with `size`, a positive-width `Box`), an
INTRINSIC image whose natural width the rail's leaf answers, or a NATURAL row
(whose fully shrunk width counts eligible single-line ELLIPSIS Text seats as 1,
after refusing saturation of the original natural sum:
`testContentOverflowNestedMaximumAndOverflow`). Text, buttons and offer-bound
boxes placed directly in the content column are laid out at the offered width
and contribute 0 (`testContentOverflowIgnoresOfferBoundText`). Framed nodes recursively
estimate their content, add left and right insets, and take at least their minimum
width. This preserves the known right-inset and minimum-width overestimate; it
is not the union of laid-out rectangles.

Cost: the question runs once per ScrollView layout pass and walks the
ScrollView's content subtree, not only its direct children: it descends into
Columns and pass-through nodes (`Fragment`, `Show`), and a NATURAL row's
answer visits that row's subtree through `queryNaturalWidth`. Every row it
walks belongs to the ScrollView's own content; measurement happens only at the
leaves named above.

On Toolbox and Win32, which lay out in integer pixels,
`maximumX = known ? max(0, contentWidth − visibleWidth) : 0`. macOS measures
the same range in projected points: the projected content width minus the
native clip width, converted to logical units once
(`MacScrollViewContext::horizontalRange`), so two logical widths that project
to the same native width leave no range
(`testMacScrollViewCongruentWidthsLeaveNoHorizontalRange`). **An unknown width
must not scroll**: otherwise content moved out of view could not be brought
back. That fallback is one expression per rail, kept in the same spelling.

The vertical range uses the accumulated content height plus the content insets
on rails that honour them (see Content insets above).

## Bars

The vertical bar is always present (inactive when there is no range), except
when clearance leaves no track: Toolbox then hides it, and macOS keeps the
scroller at zero height. The reserved column keeps the width offered to the
children stable between passes. The horizontal
bar exists only while the horizontal range exists, so every ScrollView whose
content fits keeps the pixels it had before #580.

| Rail | Vertical bar | Horizontal bar | What the bar's presence changes |
|---|---|---|---|
| Toolbox | Present unless clearance leaves no track (inactive when there is no range), 16 px column | Only while `maximumX > 0` and the seat has a height; bottom 16 px row ending 16 px before the right edge; the 16×16 corner is window ground | Content rect, hit rect and the vertical range lose the bottom 16 px ([ToolboxScrollViewDecisions.hpp](../apple/toolbox/src/ToolboxScrollViewDecisions.hpp)) |
| Win32 | Always present (`SIF_DISABLENOSCROLL`), so the client width never moves between passes | `SetScrollInfo(SB_HORZ)` without `SIF_DISABLENOSCROLL`: Windows shows it only while the range exists | The children, the clip and the vertical page get `clientHeightBelowHorizontalBar(seat)`: the bar at the viewport's DPI leaves the seat's projected native height and the remainder converts once |
| macOS | Present, shortened by the projected content insets (possibly zero height) | `setHasHorizontalScroller:` from the same decision | Legacy scrollers take `clientHeightBelowHorizontalScroller(seat)`; overlay scrollers take nothing |

On Toolbox, a ScrollView touching an answered window port shares its bars' borders
with the frame: the right edge adds one pixel to child/content width, and the
bottom adds one pixel to content height only with a horizontal bar; top/left
extensions belong only to the bars (#950 page 4, ruling 5 amended).
A bar touching or intersecting the window's 15 × 15 size box (answered by
`ToolboxWindowSizeBoxRect` in [ToolboxWindowGeometry.hpp](../apple/toolbox/src/ToolboxWindowGeometry.hpp))
ends one pixel past its top/left edge, sharing that line, floored at the bar's start.
The enlarged content rect governs clipping, hit registration, ranges and pages;
without an answered port, frame contacts are absent.

## Decide first, commit once

The shape every rail follows (converged on #1370 after review):

1. Decide the horizontal range and whether the horizontal bar exists **before
   the children are laid out**, from pure questions (the R0 width, the system
   bar thickness). Nothing native changes here.
2. Lay out the children against the height that the bar will leave, and clip
   and hit-test with the same rect.
3. Only when the whole traversal succeeded: apply both bars' native state,
   then `publishOrigin(clampedX, clampedY)` once.
4. A refused traversal (short-range refusal, requeue) leaves the committed
   scroll state untouched: the bars, their native ranges and positions, the
   document (macOS) and the fact. Children the refused pass already placed
   are the rail's own business: Toolbox requeues the whole seat, while Win32
   leaves them at the refused pass's translation (#1372).

Toolbox applies the bars through its control ledger (`ViewportScrollBarBinding`
holds one id per axis, allocated together and released together; the content
rect of the successful pass is stored for render). Win32 commits through one
`setScrollMetrics(bar, …)` body per axis. macOS commits through one
`commitScrollMetrics` body that sets the scroller, the document frame
(`max(content width, clip width)` × content height) and `scrollPoint(x, y)`,
with the clip view's bounds notifications held off during the commit.

## Input doors

Native input moves one axis at a time on Toolbox and Win32, and the other axis
keeps the value the preceding layout clamped:

- Toolbox: the clicked `scrollBarProc` is matched against the binding's two
  ids; the commit publishes `(settled, y)` or `(x, settled)`.
- Win32: `WM_VSCROLL` and `WM_HSCROLL` enter one `handleScroll(bar, …)` through
  `Win32InputDoor::scroll`; the wheel (`WM_MOUSEWHEEL`, `WM_MOUSEHWHEEL` as a
  local constant because the XP headers lack it) steps through the same body,
  positive horizontal delta scrolling right.
- macOS: AppKit scrolls both axes itself; the clip view's bounds notification
  clamps `origin.x` and `origin.y` and publishes one `Frame`.
  Layout mutes bounds notifications through viewport publication and restores
  them on every exit, so AppKit's post-at-restore echo sees the completed fact
  after success and still reports the native origin after refusal.

### Wheel targeting and the unit shield (#1500)

Loka leaves the wheel's target to the OS and binds only what its own structure
decides.

- **The OS picks the first target.** On Win32, a wheel that reaches the root is
  forwarded to the nearest ScrollView ancestor of the window under the pointer
  (`forwardMouseWheel`). AppKit sends a non-momentum wheel to the view under the
  pointer, from which it climbs the responder chain. Scroll keys follow focus
  instead (on Toolbox, only the focused TextEditor: #1416, #1492).
- **A unit shields what lies beneath it.** A ZStack unit's window or view is a
  sibling of the ground under the same parent. A wheel that the OS delivers by
  the pointer and that starts over a unit therefore never reaches a ScrollView
  beneath it, while a ZStack inside a ScrollView passes the wheel up to that
  ScrollView.
  `testWin32ZStackUnitWheelLeavesGroundScrollView` and
  `testMacZStackUnitWheelLeavesGroundScrollView` pin both axes.
- **Everything else stays the OS's and is not pinned:**
  - a control that takes the wheel itself: a Win32 PopupMenu's combobox changes
    its item, while macOS `NSPopUpButton` passes the wheel on;
  - a Win32 wheel delivered to a focused native control. A focused Button or
    EditText inside the ground ScrollView passes the wheel to the viewport by
    default propagation, so the ground scrolls even with the pointer over a
    unit;
  - macOS momentum;
  - an inner ScrollView reaching its end. A Win32 Loka viewport consumes the
    wheel there without passing it outward, and nested scrolling is a later
    design topic.
- **Toolbox has no wheel source today.** When one arrives, its first target
  follows the same rule.

## Scroll requests (#1591)

On Null, Toolbox, Win32, macOS and Web, `scrollTo(Request<ScrollTarget>&)`
borrows an app-owned request. The latest post wins until the view takes it
after layout on a reached visit. `Top()` exposes the top gap. `Origin(x, y)`
uses content coordinates. `End()` requests the vertical end on that visit
and keeps X from the viewport fact at application. It is unavailable without
a vertical axis. Validation resolves the destination once and application uses
that value. The viewport fact is the sole report of the applied position.
Later content growth does not trigger another End.
Known gap: a variable-height LazyList measures its rows only once a usable
width is known. When the viewport starts without one (the chat example seeds
`Frame(0, y, 0, 0)`), the first visit reports content height 0, an opening End
is taken against that zero range, and the view stays at the top after the rows
are measured (observed on macOS). Keeping requests pending until the content is
measured is the next design page. See [targets](../common/app/nodes/nestable/ScrollViewRequests.hpp)
and [validation and application](../common/app/nodes/nestable/ScrollViewSettlement.hpp).

| Rail | How the visit applies End |
| --- | --- |
| Null | Uses measured content height plus both insets minus nonnegative viewport height, floored at zero. An extent origin above SHRT_MAX is unavailable. Ordinary Origin still permits values beyond the viewport range. [Null layout](../tests/platform/null/NullScenePlatformController.cpp) |
| Toolbox | Reads the maximum of the reached vertical control, including zero, and commits its selected value. [Toolbox layout](../apple/toolbox/src/ToolboxScrollViewLayout.cpp) |
| Win32 | Reads the vertical scrollbar range and page size, sets its last reachable position, then reads back the applied position. [Win32 scroll context](../win32/src/context/Win32ScrollViewContext.cpp) |
| macOS | Moves to the native document edge relative to the clip in points. Reports the resulting bounds in logical coordinates. [macOS scroll context](../apple/macos/src/context/MacScrollViewContext.mm) |
| Web | Sets the outer scroller one CSS pixel past the integer dimension difference so the browser reaches its physical edge. Reports the rounded native readback, including at fractional zoom. [Web scroll context](../web/src/WebScrollContext.cpp) and [DOM setter](../web/js/library.js) |

Toolbox shares `commitViewportScrollBarValue` between input and request: it
reads selected native values, updates `appliedValue` before one origin
publication, and publishes nothing for an unchanged selection. Input retains
its batch and requests a whole-window `viewport_input` draw before publication;
requests add neither the batch nor that door request. Only rows ensured
and shown in this visit make an axis movable. A hidden, clipped, uncreated or
unensured row is absent; a present row with maximum zero still accepts and
clamps. The visit stores presence and indices, not a second native maximum.

Win32 input and requests share `commitSettledPosition`: pre-read every selected
axis, set moving axes, read them back, then publish the pair once. Read-back is
the reported value; a failed pre-read or read-back reports nothing. Explicit-origin requests
set only axes whose normalized target differs from the current fact; unchosen
axes keep that fact. A read-back failure may leave native positions moved;
the next layout restores them from the fact. `SB_ENDSCROLL` only reads, thumb
tracking remains visual-only, and the wheel retains per-step publications.
The visit records axis presence, not maxima: X follows this visit's horizontal
bar decision, and a valid context includes its vertical scrollbar control.

A reached refused visit or an invalid viewport seat (for example one left empty by an allocation refusal) takes and drops the request.
An unreached child keeps it pending. A retained re-entry's first visit may jump;
intervening input does not cancel a pending post. Replacing the request binding
or leaving ATTACHED cancels pending work synchronously; replacing only viewport
or insets does not. Reclaim publishes nothing. See
[request delivery sites and bounds](RequestDeliveryDesign.md#where-each-rail-consumes).

macOS `applyScrollRequest` applies the native origin and shares
`publishClipViewBoundsOrigin` with bounds-notification input, reporting inside
its notification mute. X availability follows the committed horizontal
scroller for reply parity with the other rails, even where AppKit could move
the clip without that scroller. A valid context supplies Y. SimpleViewer now
posts `scrollTo` on image load; its viewport remains a rail-written fact,
closing the former second-writer debt.

## Known debts

- #1372: a short-range-refused Win32 traversal leaves the children it already
  placed at the refused pass's translation (both axes; pre-#580 for Y).
- macOS layout measures width from the actual NSScrollView (`visibleWidth`),
  but horizontal chrome height comes from the system preferred scroller style
  (`MacProjection::clientHeightBelowHorizontalScroller`), not the view's style.
  If those styles differ, the reported height can differ from the actual clip.
  Viewport publication preserves these existing layout sources; aligning them
  is deferred.
