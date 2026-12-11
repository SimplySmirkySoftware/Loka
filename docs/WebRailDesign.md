# Web Rail

> **Status:** Normative; frozen Web rally pages 1, 2, 3a, 3b, 4 and 4b, with the delegator's applied-root-visibility clarification.
>
> **Owns:** DOM resource ownership, browser entries, completion, shutdown, text wire and typography environment.
>
> **Does not own:** Font loading/raster guarantees, browser scheduling guarantees, or common lifecycle semantics.
>
> **Code truth:** [`web/src`](../web/src), [`web/js`](../web/js).
>
> **Verification:** [`tests/web`](../tests/web), including the host fake boundary, instruction golden, mutations and Chromium CDP driver. A browser build is not browser runtime verification.

## Owners and identities

A module instance owns one `WebSession`. It remains alive for that module's lifetime, including after disposal. The session constructs PlatformContext, Config and App in that order. Bootstrap is Web-local; common `RunApp` remains the blocking-rail bootstrap. The session owns its token allocator, live route index, runtime Regime, execution/lifecycle phases, and idle scheduler. No mutable current-module variable redirects old callbacks.

A WebWindow owns a WebRoot and its scene controller. Each Text/Button context owns one WebElement token. The session's route store reserves a stable resource record before native creation. Its intrusive binary digit index needs at most 33 record probes; extraction needs at most two such paths and allocates nothing. There is no scene/window scan for input. A click additionally checks the owning root's admission and visibility through its token. Whole-input cost includes the existing App-owned pending-close query: O(pending closures), twice per click and once per resize. The rail delegates that query rather than walking App rows or caching a second close flag. The route-probe fixture bounds routing only.

Tokens are unsigned 32-bit, zero means none, and issued identities are never reused. Exhaustion is an always-on refusal and remains exhausted until a new module. This is a preview limitation: 100 new leaves at 60 generations per second exhaust the space in approximately eight days. JS normalizes tokens with `>>> 0`. DOM resources are exclusively owned by the adapter: keeping or reinserting a released element does not restore its route.

## Resource transitions

Creation reserves record/index storage, creates a hidden DOM element, and commits ownership before context adoption. Native construction failure rolls back the same record and temporary element. A missing context can be attempted on a later legitimate ensure visit; materialization failure itself schedules no retry. Post-commit adoption refusal delivers terminal lifecycle and transfers the record to retirement instead of construction rollback. Adoption precedes initial lifecycle visibility, which precedes `afterAttach`.

Park is reversible. Show/Match normally retain context, token, element and listener; activity checks refuse input while detached. Keyed replacement and destroy-on-detach instead retire the old generation.

Terminal revoke extracts the route and clears receiver pointers synchronously, hides the element, removes listeners/observers, and transfers the record into the controller's single intrusive retirement list. Logical nodes own the live-state subscriptions; these contexts add none. The context token becomes none before context deletion. A retired record holds no live C++ receiver pointer.

Release happens at `Window::flushSceneInvalidation`'s controller drain, or controller destruction. It removes the element and Map entry exactly once, with no application callbacks or State writes. Release reports consumed, absent, or zero-token/no-ownership. Only test history distinguishes a double release from another absent token; production keeps no release history.

Root creation precedes mount. The adapter establishes actual content-box dimensions while the root is noninteractive, before hiding it with display:none; requested dimensions do not override the measured result. Resize reports the same content-box source. Root park is driven by App visibility admission and retains the native root. WebRoot owns `AppliedVisibility`; its apply door updates it only after successful native application. Failed application preserves the old fact. WebWindow compares intent with that fact, the counterpart of Win32 HWND presence and Null controller presence. This poll makes no JS call.

Window teardown unmounts the Scene and drains children before extracting the root route, disconnecting its observer, and releasing it. A close-queued root is refused before borrowing its controller.

## Entries and completion

Page 4 replaces page 2's fixture-specific `start(config)` spelling with `start()`; bootstrap lifetime is unchanged.

Execution is IDLE, BOOTSTRAP, DISPATCHING or COMPLETING. Lifecycle is STARTING, RUNNING, QUITTING or DISPOSED. These answer different questions. `Operation::hasActive()` cannot identify export execution: close clears it before reclaim finishes.

Ingress decides before lookup, borrow or Operation construction. IDLE/RUNNING accepts an outer entry; DISPATCHING joins a nested Operation and dispatches without a tail, sample or schedule; BOOTSTRAP, COMPLETING and closed lifecycle refuse in production too. Native input goes through `InputInvocation`, restoring the previous controller borrow without pumping.

`WebEntry::run` is a stack procedure with one lexical Operation around dispatch and completion. Its Web-local tail deliberately mirrors `Win32App::flushIterationTail` and `AppTestAccess::completeTurn`:

1. Settle.
2. Admit/apply windows.
3. Reconcile completion facts.
4. Serve URLs with entry kind captured before the turn.
5. Admit/apply again, unconditionally.
6. Close the turn.
7. Reclaim windows.

Each continuation has a fresh lexical turn. K = 4 counts additional tails after the initial tail. Win32 can continue indefinitely because it drains messages on the next iteration; a browser callback cannot. Remaining work therefore schedules an immediate task. Browser input **may** interleave, but task-source ordering is not promised. Both input-before-continuation and continuation-before-input are host fixtures.

## Timing and shutdown

WebIdle alone owns policy identity, last sample, interval deadline, accumulated frame elapsed, and independent frame, task and measurement retry slots. Every outer entry advances the sample timestamp, even under NONE. INTERVAL uses App's accumulation and advances its deadline after dispatch. EVERY_TICK accumulates intervening event elapsed and dispatches only at frame provenance. Policy changes reset timing and reconcile the frame and task slots. The retry keeps its original deadline. Valid callbacks consume their handles before entering; replaced, cancelled and already-consumed callbacks do nothing.

Scheduling runs once after an outer batch. EVERY_TICK independently arms rAF. Pending admission selects immediate; otherwise INTERVAL selects a timeout; otherwise the task slot is empty. QUITTING cancels normal registrations and selects shutdown. Immediate currently uses `setTimeout(0)`. Its nested-timer clamp can add delay; MessageChannel is a permitted future adapter implementation of the same task door, not a stronger input-order guarantee.

Bootstrap runs App without a Regime. A windowless bootstrap may move STARTING directly to QUITTING; it creates no Regime and schedules shutdown directly. Ordinary runtime declares the Regime after bootstrap and starts with an empty completion entry.

User-facing quit is an ingress-checked request that the roster may decline, leaving the module running; App calls the terminal rail quit door only after acceptance. Dispose is a forced request that bypasses the roster. Only an internal shutdown task, at IDLE, releases the Regime and destroys App, Config and PlatformContext in reverse order. Adapter services remain callable through all teardown and final resource drain. The JS resource ledger must then be empty before `completed` resolves. Repeated disposal is inert. This task boundary keeps bootstrap, input borrows, Operations and producers off the destruction stack.

## PR 1 projection and limits

PR 1 initially projected one-line Text through INaturalSizeSource with fixed metrics (eight CSS pixels per scalar, sixteen-pixel Text height, twenty-four-pixel Button height and sixteen-pixel horizontal inset). The Text projection section below replaces those metrics and adds wrapping. The preview style descriptor carries all six TextStyle axes, preserving absence and signed point values; wire v2 and font resolution are specified below. Style constants come from `tools/ci/gen_style_vocab.py`.

Buttons are native `<button type="button">` elements. Mouse, Space and Enter use the same click export. Browser focus is read at completion; no keyboard or focus-event export is added. Layout containers other than ScrollView have no DOM elements.

EditText, TextEditor and ScrollBar are explicit refused handlers. Each Card projects four clipped strips around its content. Each strip owns one transparent rounded body whose border uses the skin's button border colour and whose shadow follows the Card extent. A reached ScrollView visit settles once after projection, including refusal; a deferred visit leaves its request pending. Menus use the default no-op, dialogs the existing Window refusal seam. Title is unsupported: document.title is not a per-Window projection. IME, general pointer input and hot reload remain outside this increment. Skin spacing and inline paint are specified below.

## Host contract

Load `<EXPORT_NAME>.js` as a classic script, then await its module factory with
`{locateFile}` to map the wasm asset name to the host's URL. This mapping grants
neither fetch permission nor a MIME type. The module's `main()` creates one
heap-resident WebSession for the module lifetime; it is never deleted. Only the
shutdown task destroys its App chain, independently of EXIT_RUNTIME.

Call `module.web.start()` once: 0 means STARTED, 1 WINDOWLESS, 2 FAILED. A second
start returns FAILED without changing the running session. The app supplies
[`CreateAppConfig`](../web/entry/WebAppEntry.hpp), called at most once after
admission succeeds. The session owns the returned config and deletes it at
shutdown; null fails startup, and a missing definition fails linking.

Before discarding or replacing a page, call `web.dispose()` and await
`web.completed` with a host-owned timeout/error channel. Dispose forces shutdown;
`web.quit()` instead asks the roster, which may decline. Completion resolves only
if the document remains alive and teardown finishes. If resources remain,
`web_completed` throws and the Promise stays pending, not rejected. Load failure,
abort and callback exceptions are separate failures, not completion signals.

The eight production exports are `start`, `quit`, `dispose`, `click`, `resize`, `wake`, `scroll` and `select`.
`click`, `resize`, `wake`, `scroll` and `select` are adapter-only exports, not host entry points. The
adapter's listeners and ResizeObserver deliver input; timers use the wasm
function table callback. The host must not run a wake loop.

The current host profile appends roots to `document.body` and constrains requested
size by the measured content box (including the adapter's `maxWidth:100%`).
HelloWorld requests 420×330. Container selection and panel filling belong to
page 5. HelloWorld has one scroller directly under its root; projected leaves belong
to its content element. The smoke test clicks the visible Probe Button at 420×330.

For CSP, put the same nonce on both the external classic script and inline
bootstrap. Allow `'wasm-unsafe-eval'` in `script-src` and the wasm fetch origin in
`connect-src`; `default-src 'none'` alone blocks fetching. The driver tests both
with and without wasm compilation permission. Extension URI handling is page 5.

[`loka_add_web_app`](../cmake/LokaWebApp.cmake) owns the pinned link settings:
classic modularized output, web environment, dynamic execution disabled, runtime
exit disabled, automatic main invocation, asynchronous wasm compilation, 8 MB
stack, growing memory, and the `locateFile` incoming module API. It also owns the
entry TU, C++98 warning floor and JS link dependencies. The `web` configure/build
preset is the Release production profile; `testing-web` remains the Debug fixture
profile. Both HelloWeb and counter use this same function.

## Reproduction

Build `LokaWebTests` with the existing testing, testing-release and testing-asan presets and run `ctest --test-dir <build> -R '^webRail$' --output-on-failure`. The fake boundary implements the same imports as the real adapter. `LOKA_WEB_CAPTURE_GOLDEN=1` prints the initial instruction sequence; ordinary runs compare the committed golden.

The driver requires Node 22.x from 22.18, or Node 24 or newer (not Node 23). With emsdk 7.0.0 sourced, use `emcmake cmake --preset testing-web`, then build `build/wasm/testing`. The node fixture alone links NODERAWFS. The browser fixture links production Web/common libraries without TEST_BUILD and keeps EXIT_RUNTIME disabled. Run `node tests/web/driver/run.mjs build/wasm/testing/web`. Absence of Chromium is an explicit skip, or a failure with `LOKA_REQUIRE_CHROMIUM=1`; `CHROMIUM=<executable>` names a browser outside PATH, and a value that cannot be started fails at launch. No npm installation is needed.

The rail driver owns the module and component behavior cells. Its `index.html` preview mode loads the catalog row’s factory and drives the component directly.

The `linux-web` CI job runs both wasm builds, the node fixture, the JS adapter tests and the browser driver with the emsdk and Chromium pins recorded in `tests/web/driver/ci-pins.json`.

For PR before/after observations, run
`node tests/web/driver/capture.mjs [web build dir]` (default `build/wasm/web`)
after building the catalogued examples. It writes each app × skin as an app-only
420×330 PNG under the fixed `build/web-captures/` directory. After output-path validation
the previous batch is removed; failures and handled cancellations remove the
incomplete batch; usage errors and an unsafe output path are refused before
anything is removed; process-tree cleanup on cancellation or timeout is POSIX-only. Chromium discovery
uses the driver's lookup or `CHROMIUM`; missing inputs or failed starts are errors.
The tool uses a 5,000 ms virtual-time budget and checks the host's successful-start
marker, invalidated by script errors or unhandled rejections; this keeps it independent of the driver's embedded CDP client. Captures
are observations for PRs, not a verdict, and show the module in Chromium, not the
VS Code webview. The capture tests (planning, host page and real-process runner) run with
`node --test tests/web/js/capture.test.mjs`, a direct invocation like the other
JS pins.

Production build: `emcmake cmake --preset web && cmake --build --preset web -j 4`. Run
`CHROMIUM=/path/to/chrome node tests/web/driver/run.mjs build/wasm/testing/web`.
The same driver serves HelloWeb from `build/wasm/web/example/HelloWorld` and checks
its content box, ScrollView content tree and Probe Button, completion and zero resources, plus staged
fixture configuration, second-start refusal and both CSP branches. The Tutorial cell
serves `build/wasm/web/example/Tutorial` and asserts its projected title and first
hint leaves, one resize, disposal completion and zero remaining resources.
`tests/web/mutations/entry-{1,2}.py <worktree>` exercise factory dispatch and staging;
entry placement and fixture leakage are separate expected compile refusals.

Each `tests/web/mutations/NN.sh <worktree>` builds and verifies a baseline, patches one behavior, requires the mutant to compile, runs the fixture, restores exact source bytes, rebuilds, and reports dirty counts. A compilation failure is never a killed mutation. Generated build/log artifacts stay under build/.

## Text vocabulary and environment

Wire v2 is nine signed 32-bit words: version, count, size kind, signed size
payload, weight, italic, family, underline, color. The stack-owned
`WebTextDescriptor` borrows the existing TextStyle queries; the boundary borrows
its words only for the call. NONE requires payload zero, POINTS accepts the full
signed short range, and ROLE accepts only generated roles. Unset toggles and
weight remain -1. The decoder validates count, unsigned aligned heap bounds,
headers and discriminated values before projection; protocol refusal remains
active in release. The C++ caller consumes the boolean result before asserting.

The generator owns every output path and the freshness checker imports that
inventory. The generated schema fingerprint is FNV-1a 32-bit over UTF-8 canonical
JSON (sorted object keys, compact separators, array order preserved), including
ordered fields, headers, signed ranges and enum name-to-number maps. It detects
accidental skew, not adversarial collisions. `web_text_admit` compares unsigned
fingerprint and count inside BOOTSTRAP, before PlatformContext/Config/App
allocation. Failure returns the existing FAILED and schedules the existing
shutdown path. JS emits one `[web-text] refused: wire|canvas|lang` diagnostic.

Admission builds a private detached canvas, context, fixed session language and
Env Map, publishing only after all probes pass. The same ordered property table
powers canvas and element application and capability probes: accessor presence
before assignment, a non-default round trip, restoration, CSS declaration-name
support, and finite font bounding ascent/descent. Language is an attribute on
the element. The language is captured once from document lang, navigator
language, or `en`, rejecting empty and `inherit` candidates. Completion drops
the service after native teardown, including subsequent bootstrap failure.

Font keys resolve to 48 combinations: six generated sizes, bold, italic and
monospace. NONE is 12; SmallLabel is 10; numeric points snap nearest, ties low.
Unset resolves to normal, non-italic and system. Color and underline do not
participate. Envs are immutable, allocated lazily once per key and owned by the
session Map. Their font shorthand has no line-height. Text projection
writes line-height after every font write. Metric-affecting styling enters
through shared Env resolution.

The Env explicitly resets kerning, spacing, caps, stretch, rendering, direction,
bidi, language, synthesis, size adjustment, font features/variations, optical
sizing, text transformation, writing mode/orientation, indent, CJK spacing,
text size adjustment (including the WebKit spelling), palette and white space.
Font is written first so shorthand resets cannot undo later longhands. This
isolation covers inherited typography, not unrelated element properties.

The support target is current evergreen browsers that pass admission; CI
verification covers Chromium only, not Firefox or Safari. Older engines missing
required controls refuse startup. Advance parity assumes the same Env, available
fonts, and no ancestor zoom/transform. Direct host CSS selecting the element,
fonts loaded after admission, changing document language during the session,
fallback ink overflow and DPR raster differences are outside this contract.
The wire/environment slice originally retained PR 1 fixed geometry; the Text
projection section below supersedes that geometry. The one admission metric
probe establishes service capability, not layout.

Reproduce the JS pins with `node tests/web/js/decode.test.mjs` and
`node tests/web/js/boundary.test.mjs`, and
`python3 tests/web/js/schema.test.py`; run the six `text-*.py` mutations under
`tests/web/mutations/` with the worktree path. Browser cells use
`node tests/web/driver/run.mjs build/wasm/testing/web`; no Chromium prints an
explicit skip. The fake boundary's header/fingerprint checks are limited host
evidence, not evidence of browser decoding or typography.

## Text projection

Each Text or Button context owns one immutable `WebTextSnapshot`: prepared UTF-8,
code-point byte ranges, line byte ranges and widths, joined display bytes, font
metrics, extent, and `WebTextConstraint {fontKey, BlockStyle, availableWidth}`.
Only prepared-byte offsets enter measurement or the breaker. The context compares
the constraint first, then scans normalized current text once. Equal values reuse
the snapshot, including equal values arriving through a different State handle.
No revision, last-seen flag, or additional subscription is retained.

| Input | Prepared text |
| --- | --- |
| CRLF or lone CR | LF |
| Tab or form feed | Space |
| NUL | U+FFFD |
| Invalid UTF-8 | U+FFFD using WHATWG decoder error consumption |
| LF in a Button label | Space |

The normalizer wraps the shared strict scalar decoder. A stray continuation byte
produces its own replacement; an incomplete valid prefix consumes only the bytes
accepted before the error. Build and equality use that same normalizer. Borrowed
UTF-8 needs no allocation for equality; a non-borrowable String uses the deliberate
Web-local twin of ToolboxUtf8Bytes. Expansion and table/join allocation sizes are
checked before allocating.

Build owns all temporary storage and commits only a complete projection. Metrics
must succeed before the breaker runs. Every wrap mode, including NONE, uses
TextLineBreaker. Each range is measured standalone, never by subtracting prefix
widths. A per-build open-addressed memo shares probes across the count/fill passes;
it grows with checked allocation and is discarded after the build. WORD lookahead
can still process quadratic bytes. Browser cost cells report calls, bytes and time
for 200 characters of prose and `x ` plus a 198-character word; there is no budget.

The generated C ABI status distinguishes OK, REFUSED, and PROTOCOL. Width is
`ceil(measureText().width)`; finite/nonnegative and INT_MAX checks precede narrowing.
Metrics use A = ceil(raw ascent), D = ceil(raw descent), H = A + D, checked within
1..SHRT_MAX before writing. Outputs are unchanged on failure. JS consumes exact
byte lengths through TextDecoder and retains no heap view. Context loss and
allocation failure return REFUSED. A null descriptor decode returns PROTOCOL.

REFUSED retains the last successful snapshot, restores the attempted layout
inputs and arms the session's WebIdle retry slot with a fixed 500 ms delay.
Further refusals keep the same handle and deadline. Refusal alone queues no
Scene work and arms no immediate continuation. An independent layout can use
the restored inputs before the timer fires. PROTOCOL asserts in debug and ends the
build without requeue or a relayout request in release. Later legitimate input
may try again. A first failure displays empty text at height zero. Neither failure
clears an existing snapshot. Retire drops the slot; park retains it.

Each render with a snapshot unconditionally makes five writes: projected, style,
line-height, block properties, then joined text. Font, line step and block come from the successful snapshot;
current color and underline overlay that descriptor without rebuilding geometry.
The order restores line-height after the Env's font shorthand. An absent snapshot
writes projected=false, then empty text without line-height; projection visibility
hides chrome and prevents native hit testing without changing lifecycle display. ELLIPSIS suppresses wrapping and projects
only the first explicit line. NONE and CLIP retain all explicit lines. Overflow is
hidden; CSS performs no wrapping.

The allocated line step is H CSS pixels. **Conditionally**, if CSS uses the same
raw ascent/descent as canvas, half-leading is `(H - asc - desc) / 2` in [0, 1),
and the baseline is `asc + half-leading`, less than 0.5 px from A. Different
fallback metrics invalidate this conditional equation. Ink position and fitting
inside the line box are not promised. CHAR wraps at code points, not graphemes.

Natural-size queries use temporary normalized text and the same service, without
publishing a snapshot, consuming a token, writing State, or requesting relayout.
Text width declines empty or multiline input; height declines multiline input or
wrap other than NONE. Answers must fit 1..SHRT_MAX; a query that does not answer
leaves the output untouched. `WebTextLayout::natural` tells the two kinds of
non-answer apart. DECLINED owes nothing, because every probe of the same input
ends the same way: the shapes above, text too long to normalize, a measured value
outside 1..SHRT_MAX (a zero-advance run or an overlong label), or a PROTOCOL
status. REFUSED (the service refused, or the text bytes or the temporary buffer
could not be acquired) arms the measurement retry clock below, because the same
text may answer later. The PR 1 fixed metric table is no longer used.

Button chrome is Web-specific generated geometry: insetX 8, insetY 4, border 1.
It is not common style vocabulary or a claim about Win32 theme geometry. Creation
sets appearance none, border-box, padding 4px 8px, border-width 1px,
border-style solid, margin zero,
minimum width/height zero, preformatted whitespace, and hidden overflow. Outline
is untouched. Every render applies the default Env, measured line-height, and
centred label alignment (also used by Cell). Skin paint is written per-element
inline after chrome initialization: Button face, border colour and radius; Cell
has its own face and border colour with zero radius. Width and height measurement
are unchanged by alignment.
Natural width is label advance + 18 and height is H + 10, including empty labels;
the upper bound is checked before addition. Browser cells exercise native Tab,
Space, Enter and focus-visible outline, content/padding/border geometry and narrow
offers. A missing Chromium is a reported skip, not runtime verification.

## ScrollView projection

SCROLL is resource kind 3. One token owns an absolute scroller and its relative
content element; child tokens own their own elements. The shared
`WebResourceContext` retires either leaf or scroll resources. The route record
holds one base receiver; checked conversions live in that record. Release is
order independent among descendants: removing a scroller detaches its subtree,
and later child releases remove their own elements and rows. The root releases
last. `web_completed` counts rows, so SCROLL counts as one.

Children use content coordinates through `ProjectionParentScopeStack`.
`deriveScrolled` receives positive seat coordinates `(x, y - top)`, as on macOS;
the browser applies scrolling. Content uses `overflow:clip` so children from a
failed traversal cannot create a second scroll offset. Scroller, content and
measurement probe use physical LTR, horizontal writing coordinates.

The decide-first vocabulary distinguishes `knownOverflowWidth`, `viewportWidth`,
`documentWidth = max(viewportWidth, knownOverflowWidth)` and
`maximumOffsetX = max(0, knownOverflowWidth - viewportWidth)`. The width question
runs before traversal. The vertical gutter is always reserved; horizontal chrome
is reserved only when the range and seat height are positive. Children receive
viewport width, and the channel accumulates their height plus content insets.
A poisoned channel stops further child dispatch. Nested viewport admission is
refused without poisoning its enclosing channel. Text measurement refusal also
refuses the reached visit; its pending request is taken and dropped, including
on first measurement.

One synchronous import, `web_commit_scroll`, checks resource kind and layout box
before writing rect, horizontal overflow, document size and origin in that order.
APPLIED returns both rounded native offsets; C++ clamps read-back to its completed
range before publishing. BOXLESS writes nothing, publishes nothing and schedules
no retry. PROTOCOL asserts in debug and preserves the fact in release; writes
may already have happened, so this is not a native rollback guarantee. Origin
assignment is skipped when the current rounded offset already equals the target.
`WebScrollMetrics` preserves the last successfully committed rect, document,
viewport and native axes for request replay; failed layout never replaces it.

A detached node is not visited. A parked root produces a deferred visit: no
traversal, writes, publication or settlement. Successful root reveal requests
layout through the Window-owned `requestSceneRelayout()` door, which calls its
Scene's `requestLayoutAfterRun()`. Reached refusals instead settle and consume
requests through `SettleScrollViewVisit`, with the shared bound of two takes.
No Show/Match attach hook is added.

`WebScrollbarGeometry` is a session value, read through the controller's existing
session reference. A hidden fixed probe is measured during bootstrap admission
before constructing the App, and inside accepted resize dispatch before native
size handling. An unmeasurable bootstrap fails through pre-commit rollback;
unmeasurable resize preserves the old value. Changed geometry visits the route
store's live root rows and requests each eligible Window's own Scene layout.
Style-only scrollbar changes without resize remain stale until module replacement.

The passive listener immediately samples `scrollLeft` and `scrollTop`, rounds
them, and calls the seventh export `web_scroll`. Its typed input invocation
checks the SCROLL receiver, attachment, completed metrics and owning root
admission, then publishes origin once without writing native offsets. There is
no cached event origin or mute flag. Requests replay completed geometry through
the same commit import and publish only on APPLIED.

Web scrollbars are not shortened by content insets. Grid uses the common grid
computation through the Web adapter described below. These are Web policies,
not claims of native parity.

### Stack layout

The Web registry owns a Stack handler that borrows its creating controller.
It calls the same `LayoutStack` computation as the common handler; native common
handlers retain their copied metrics. No typography state is added to the
Session or controller, and startup and text admission are unchanged. Generic
registration still receives null Grid metrics; the Web Grid adapter is
registered separately.

Each reached column or row without vertical alignment passes default metrics
without fetching an estimate. Each reached aligned row calls
`WebTextLayout::rowEstimate` once, resolving `WebFontKey(TextStyle())` lazily.
The existing text service owns the cache. Successful estimates populate only:

| Row metric | Value |
| --- | --- |
| textHeight, fallbackHeight | Default font line height H |
| buttonHeight | H plus twice the Button vertical inset and border |
| popupMenuHeight | Button estimate (default font line height plus vertical inset and border) |
| editTextHeight, imageFallbackHeight | Zero |

Both H and H plus chrome must fit 1..32767 before either output is assigned.
`rowEstimate` neither normalizes nor allocates. Natural queries retain their
normalization, allocation, keyed measurements, decline behavior and call order;
Text height is not limited by Button chrome. Leaf chrome arithmetic is unchanged.

An estimate failure **does not refuse the Stack visit**. The handler dispatches
children through the common computation with all-zero metrics. REFUSED (including
out-of-range heights) arms the measurement retry clock and leaves Stack layout
inputs consumed. PROTOCOL asserts in
debug, and release dispatches with zero metrics without a handler-originated
retry. Leaf measurement can independently refuse and request a retry.

Zero metrics are a lower estimate, not a measured value or a switch to top
alignment. Natural Text answers and explicit heights still contribute. With all
answers declined and no positive explicit height, each offer is zero and the
returned bottom is the greatest actual child bottom. With a Text answer of 13
and a Button of actual height 23, CENTER can place the Button at y+6 and return
y+29 instead of y+23. The common maximum also preserves the estimated reservation.

If leaves and coordinates succeed, a ScrollView commits the degraded extent.
Recovery recomputes extent but does not restore an origin clamped by that commit
or replay a request already settled against it. Estimate degradation is distinct
from leaf refusal: a failed first leaf measurement may leave an empty display;
a reusable snapshot can continue to display. A leaf refusal in a ScrollView can
stop later dispatch and prevent commit. There is no such channel on the
projection root.

A matching RETRY timer admitted as an outer entry visits the session's live roots
and requests layout on each. Continued refusal arms another 500 ms timer.
A callback during bootstrap, dispatch or completion re-arms the timer. Quit
cancels it, and public `wake(RETRY)` cannot trigger the root visit. A refused
natural-size probe arms the same timer even when every leaf builds, so a row laid
out with a flexible offer in place of the refused answer recovers at the next
retry.

SHARED rows divide remaining width without natural width consultations. NATURAL
and Toolbar's NATURAL_LABELS_SHARE use the traversal as their natural source;
unknown widths remain flexible. Refused kinds still occupy attached seats and
gaps without DOM. EditText estimates zero; PopupMenu uses the Button estimate; Cell/CardBand use H;
ImageView and RectSurface estimate their explicit height or H. ImageView resolves its final height from the offer and current picture during placement. An aligned all-refused row
reserves its largest estimate, falling back to H if that maximum is nonpositive;
an unaligned all-refused row returns its starting y.

Wrapping Text is measured at its allocated width and retains its actual height.
Vertical alignment still uses an estimate, shared with Win32/macOS, and is not
repeated after measuring wrapped lines. HelloWorld at root widths of at least
400 therefore has two panels; below 400 they stack. The narrower SHARED seats
can clip the growing Add message. This accepted result does not change examples.

Columns now apply remaining-height offers, natural height and horizontal
alignment. Zero remaining height does not become a content-sized ScrollView
viewport. Common range/spans forwarding remains caller-owned and is not passed
to descendants. Axis State changes affect layout, while Lazy window placement
remains Canvas-based. Toolbar and Ribbon retain their existing common policies.

Row coordinate checks precede narrowing on both axes. A failing check returns
the maximum bottom so far and stops remaining children in that row. Within a
ScrollView, the channel also stops later dispatch and metrics/fact commit; at the
projection root, subsequent siblings are still visited. Earlier DOM writes are
not rolled back. A leaf setting the channel during dispatch does not stop the
common loop itself; the Web dispatch entry refuses its later visits.

Cost: one estimate boundary crossing per reached aligned-row visit, no extra tree
walk. Common aligned height consultation occurs at most twice per child; natural
width consultation can recurse through wrappers and rescan when shrinking.
Natural Web text consultations normalize and measure each time. A retry walks the session's route rows once
and requests layout on every live root. No metrics, retry flag or last-height member is retained.

Build-verified: Linux x86_64 C++98 native testing, Release and ASan builds,
Emscripten 7.0.0 testing-web, and production LokaHelloWeb, with the host fake and
wasm Node cells. ASan ran with leak detection disabled, so it gives no leak verdict.

Browser-verified (Chromium 157 on Linux, through the driver): the Stack cells for
alignment, estimate degradation and recovery, scroll extent and origin after a
degraded commit, wrapping at two widths, axis changes, column offers, scroll
reveal, and a same-root HelloWorld 420 → 399 → 420 sequence with the growing
message's clip record. A missing Chromium is a reported skip, not verification.
Other browsers and the VS Code preview are not verified for these cells.

Scroll reproduction adds `LOKA_WEB_CAPTURE_SCROLL=1` for `scroll.golden`,
`node tests/web/js/boundary.test.mjs` for deterministic adapter read-back and
listener checks, and `tests/web/mutations/scroll-{1,2,3,4,5,6,7}.py <worktree>`.
The counter golden includes the intended additional root-reveal projection pass.

### Grid layout

The controller's registry owns one `WebGridLayoutHandler`, a policy adapter for
`computeGridLayoutResultY`. It retains no controller, metrics, typography or
flags. Each reached visit supplies zero gaps and the existing traversal helpers.
The common computation's optional synchronous coordinate callback borrows the
same context as child dispatch; omitted or null preserves existing native
policy. The common Grid handler and native direct calls omit it.

The Web wall admits the **offered cell**, not the eventual descendant drawing.
Before narrowing it checks x, right, y and bottom in int. It stops that child and
all remaining Grid children at the first refusal, returning the greatest bottom
already dispatched (the incoming y if none). Previous writes and old DOM are not
rolled back. At root the Grid stops its own remaining children and later siblings
can still be visited. Inside a ScrollView the refusal also stops subsequent scope
dispatch and its commit, preserving the previous extent and origin.

Arithmetic safety here is limited to Web's short layout state with zero gaps.
Cell extents are nonnegative; negative offers become zero, and nonpositive row
or column counts become one. Arbitrary int gaps or int coordinates in the generic
computation can overflow before the callback; the wall makes no guarantee for
those inputs. The callback costs at most four O(1) calls per examined child.
The handler walks only its Grid's children up to the lesser of capacity and
child count, with no extra traversal or retained visit state.

Grid divides its parent's offer; it has no height prop or natural-height repair.
Root, a column's remaining height, a ScrollView and a fixed Box can supply positive
height. A zero-height offer places every row at the same y, sharing the current
native rule. Buttons retain their measured height plus chrome and do not fill
the offered cell. Grid creates no DOM panel or fixed height. If every visited child is refused without tripping the coordinate wall, the
returned bottom is the last visited row's top (incoming y for an empty Grid).
Sparse and mixed Grids use the greatest returned child bottom.

Children beyond rows times columns are not dispatched. Initially unprojected
children create no DOM on that visit. Shrinking capacity while retaining attached
Buttons can leave excess children's previous DOM, rects, visibility and input
routes active. This accepted limitation does not promise hiding or input removal;
that would need a separate projection-eligibility design. Restoring capacity
lays out the same retained children again. MineSweeper uses the Cell projection
and the `LokaMineWeb` entry described below.

Grid build-verified: Linux x86_64 C++98 testing and ASan builds, Emscripten
7.0.0 testing-web, and production LokaHelloWeb. Host and wasm Node cells passed
for offers, refusal and retained-history behavior, and the full native suite
passed. The selected ASan grid/layout/web tests ran with leak detection
disabled, so they give no leak verdict.

Grid browser-verified (Chromium on Linux, through the driver; separate from the
Stack evidence above): `Grid2x2` (four Button rects in a 100x80 Box at x 0/50,
y 0/40, width 50, measured height below the cell height) and
`GridCapacityHistory` (shrinking to 1x1 keeps all four DOM identities, widens
the first Button to the whole offer and preserves the excess Buttons' previous
rects and visibility, with the fourth Button's click route still working;
restoring as 4x1 lays the same Buttons out again). Without an installed Chromium the driver prints a skip.

### VS Code shell

The extension owns the Chromium cells for the production document’s startup,
disposal, load failures, nonce and CSP, plus one component through the shell.
Run `node tools/vscode-loka/test/browser/run.mjs` with `LOKA_WEB_BUILD` set
to the absolute `web` preset build directory (the Release modules the extension previews by default). Set `LOKA_OUTSIDE_APP_STAGE`
to the stage from `WebOutsideAppTest.sh` to check the outside app and picture.

The shell procedures live in `tools/vscode-loka/src/previewHtml.ts` (documents),
`src/preview.ts` (panel lifetime), `src/build.ts` (task lifetime), and
`src/catalog.ts` (synchronous catalog decoding and current-example resolution).
`src/wire.ts` supplies the native VS Code ports. Externally destroyed documents
(panel close or window reload) terminate abruptly: there is no host disposal
call and no completion acknowledgement.

Each owner uses an event queue: nested calls only enqueue, so the current event
may still install a document, post disposal, or launch a task before a queued
close/dispose takes effect. The task owner retains early end facts and reconciles
them by execution identity at acquisition, preferring process results; rejection
or disposal drops them. Unexpected exceptions stop that owner's queue permanently;
recovery requires reopening the panel or reloading the window. Panel access uses
an `install` / `postDispose` capability seam: the adapter revokes capability
synchronously on native disposal before posting CLOSE. Native disposal and fault
retirement share a capability-taking cleanup path.

The first workspace folder owns the Web build. It can be the app project or the Loka
checkout. For extension development, open the repository in Remote WSL with
Node/npm and the Emscripten tools available to tasks. With extension dependencies
installed, select **Loka: Preview Extension** and press F5. The unchanged
prelaunch task runs a clean `npm run build`; a failed build stops launch (do not
choose Debug Anyway). The Extension Development Host cannot open the folder
that the debugging window already has open: VS Code drops such a folder
argument and opens an empty window, and Open Folder on the same folder only
focuses the first window. Open a second checkout of the repository there (for
example a git worktree on the WSL filesystem) and run the commands in that
window. Opening a source file does not open or select a preview.

**Workspace installation.** The install/trust/restart protocol is
runtime-verified on a local Linux window (the VS Code 1.145.3 probe and smoke
cells W/WR below) and, by the hand run recorded below, in a Remote WSL window
with the repository on a Windows drive. F5 above remains the route for
developing the extension itself.

From `tools/vscode-loka`, run `npm run place` (Node and npm must be on the
shell's `PATH`; in a WSL shell without them, source the emsdk environment
first). In Extensions, find **Loka Preview**
under **Workspace Recommendations** and choose **Install Workspace Extension**,
then run **Loka: Open Preview**. The trust modal belongs to VS Code. Placement
alone does not install the extension. To update, run `npm run place` and reopen
the window; no reinstall is needed. Updating through Reload Window in a running
window has not been runtime-verified. Source maps in the placed copy do not
point back to source; use F5 for extension debugging.

Placement builds under `tools/vscode-loka/.place.lock/`, copies the complete
output into a private stage, validates the rewritten manifest and its reachable
relative requires, then publishes an immutable `gen-*` directory. A single
manifest rename commits the new `main`. Placement never deletes published
generations: even an older manifest already read by an open window remains
usable. After many updates, **close every window for this workspace** and run
`npm run place:clean`; it keeps the current generation and removes other
`gen-*` and leftover `.stage-*` directories. The command cannot check whether
windows are closed. Placement prints this cleanup reminder above 20 generations.

Recovery:

- A leftover lock means another placement is running or was interrupted. Only
  after confirming none is running, remove `tools/vscode-loka/.place.lock/`
  and rerun `npm run place`. An interrupted first placement may leave only
  `.stage-*` / `gen-*`, without a manifest; it is not yet a scannable extension
  and the next placement accepts that layout. Other unowned contents are refused.
- If `git clean -fdx` or another external action deletes `.vscode/extensions/`,
  opening a window while the copy is absent silently drops VS Code's workspace
  installation record. Run `npm run place` and **Install Workspace Extension**
  again. An unreadable/missing manifest at startup has the same recovery.
- After switching branches, run `npm run place`: the installed copy otherwise
  continues to run its old code. Catalog schema checks are the existing version
  handshake; placement adds no extension/module version negotiation.

Repository separation contacts are the two package script arguments (`../..`),
the workspace destination `.vscode/extensions/loka-preview`, its root ignore
rule, this documentation, and the W/WR fixtures under `tools/vscode-loka/test/smoke`.
The installer knows its own package directory and the supplied workspace root;
it does not discover repository layout. The user owns cleanup and reinstallation.

The removed `loka.preview.module` and `loka.preview.buildCommand` settings are
no longer read. Remove those overrides and set `loka.preview.buildDirectory`
and `loka.preview.configureCommand` together. The former is absolute or relative
to the first workspace folder; the latter is responsible for configuring that
directory. The extension neither infers nor rewrites presets. For the repository
presets, the pairs are:

| Preset | buildDirectory | configureCommand |
| --- | --- | --- |
| web | `build/wasm/web` | `emcmake cmake --preset web` |
| testing-web | `build/wasm/testing` | `emcmake cmake --preset testing-web` |

Use **Loka: Configure**, **Loka: Select Example**, **Loka: Build**, then
**Loka: Open Preview**. Configure and Build share one task owner and refuse a
second operation during acquisition or execution. Configure needs trust and a
folder, but no catalog; success reports `Configured` without reloading. Build
reads the catalog and selection at admission and starts a `cmake` process with
`--build`, the absolute build directory, `--target`, and the selected target as
separate arguments, with the workspace folder as cwd. Configure uses a shell
command with the same cwd. Changes to the Configure shell's environment do not
persist into a later Build task. Build keeps its immutable operation through
completion, reports the captured target on success, and calls parameterless
reload on the current panel, if any. It never opens a panel.

Select reads the catalog after trust admission and presents its labels in
producer order. It saves only the chosen identity in `workspaceState`, under a
key containing the opening folder's URI. Cancellation does nothing. Successful
persistence calls the activation's current-slot reload, never a captured panel.
Picker, persistence, reload and error-notification failures are contained by the
asynchronous handler. An activation-owned Selection serializes picker and
file-build saves in request order. Build and preview preparation read its last committed identity
for the folder, loaded from workspace storage on first use. A rejected save
keeps that identity. Shutdown releases queued requests and display continuations.
A storage write already issued can still settle.

**Loka: Select Skin** reads the build catalog only in a trusted workspace. Catalog
versions 1 and 2 can publish `skins`, an ordered array of unique strings with
`web` first. The picker presents that order. In an untrusted workspace, or
when the catalog is missing, unreadable, malformed or omits the field, the
picker uses the historical order `web`, `win32`, `macos`, `classic`. It stores the chosen name in `workspaceState` under
`loka.preview.skin:<folder URI>`, using the folder captured before the picker
opens. The picker marks the requested preference, not the skin actually applied
by the module. Missing, non-string or unknown saved values resolve to the first
name (`web`). Successful persistence reloads the current preview, if any; the
next Open otherwise reads the preference. Cancellation changes nothing. A late
skin save can finish after shutdown. It uses the captured key, borrows the
current panel on success and contains notification failures.

Each successful preparation reads the skin into an immutable document input;
the factory receives it as `lokaSkin` through the existing script escaping.
A file build captures the available names with its destination and reads the
folder's preference when preparing the document.
Preview replacement checks trust before preparation. This does not claim command
availability in Restricted Mode: the manifest disables the extension there.

Extension/module version skew is outside the admission fingerprint: an older
module falls back to `web` for unknown names or ignores the option, while an
extension predating catalog skins offers only its shipped names. If a selection has no effect, align
the extension and workspace module versions. There is no applied-skin response
or capability handshake. Runtime-verified in Linux VS Code 1.145.3 with the
development extension, within one session: selecting `web` ↔ `macos` changes the
replacement document's marker offset (HelloWorld inner Box padding; MineSweeper
Window content margin), and reopening the picker reports the selected skin as
`Requested`. This does not verify persistence across restart, the Reload
command, completion of old-document disposal, other skins or the four VS Code
themes; CI does not run that flow.

Build and every preview replacement read trust afresh. When the extension is
running (for example in the development host), untrusted workspaces run no task
and receive a script-free MESSAGE page; Select Example does not read the catalog.
For a workspace-installed copy in Restricted Mode, VS Code does not load the
extension at all: Loka commands do not exist and its own refusal page is not reached.
Catalog reads and validation are synchronous at Select, Build and replacement
preparation, with no file watcher or configuration listener; the save listener
queues demand without reading the catalog. Missing, malformed,
unsupported-version, empty and unreadable catalogs diagnose **Configure**.
A nonempty saved identity absent from a valid catalog diagnoses **Select Example**;
it never falls back silently. Missing or empty selection uses `apps[0]`, without
sorting or promising HelloWorld as the default. Explicit identity survives
reordering. Validation precedes task creation and resource URI derivation, using
the producer's lexical path rules. The build directory is the lexical containment root for catalog paths;
the selected JavaScript file’s directory is the webview resource root;
JavaScript, companion Wasm and factory name come from the validated row. Missing
artifacts diagnose **Build**. Open reveals an existing panel; Reload replaces it.

The following limitations are intentional and pinned by the shell tests:

- Build completion and displayed artifacts are not paired. Selecting B during a
  build of A can load B immediately and A's completion can reload B again. B may
  be missing, stale or fail startup. Preview status can overwrite the captured
  target's success report in the shared status item.
- Replacement resolves selection, settings and a newly validated catalog when
  preparing installation, including after disposal acknowledgement or the two
  second timeout. Intermediate selections may never be displayed. Reloads
  during DISPOSING retain the original deadline and produce no extra disposal
  post or replacement.
- Manual settings changes and catalog regeneration leave the current document
  untouched until the next operation. A picker may save an identity removed
  after it opened; subsequent resolution diagnoses it. Without explicit
  selection, catalog reordering or membership changes may change the default.
- A running task retains its initial target and directory. Success reloads the
  panel that exists then, resolving the selection and directory at replacement
  time, including after closing and reopening the panel or changing directories.
- Reload during Build uses whatever artifacts exist at replacement and browser
  fetch time. JavaScript and Wasm are not an atomic snapshot: missing, partial
  or differently aged files can fail to load. The displayed document is not
  guaranteed to be the completed task's result.
- These stale/availability outcomes do not bypass trust, schema or lexical path
  containment. Only the first workspace folder participates; no folder picker
  is provided.

Verified on Linux x86_64 with Node 24.19.0 and Emscripten 7.0.0: `npm run check` and `npm run build` exited 0,
`node test/artifact.cjs` passed, `node --test` over the extension tests passed,
and the mutation script with type checking enabled killed every mutant.
The extension artifact is build-verified. Native `ctest --preset testing`
exited 0; with Node available, `scriptVscodeLoka`, `scriptVscodeLokaLauncher`
and `scriptScenarioTools` pass, while without emsdk,
`scriptWebAppCatalogIntegration` prints its skip. The browser driver passed,
including `preview shell mine`. `cmake --build <build/wasm/web> --target
LokaMineWeb` compiled and linked with an environment stripped of every emsdk
variable (`PATH=/usr/bin:/bin`).

Runtime-verified by hand on 2026-11-12 with VS Code 1.145.3 in Remote WSL
(Ubuntu), VS Code started from a shell with the emsdk environment: F5 on
**Loka: Preview Extension** starts the Extension Development Host; with a
second checkout on the WSL filesystem opened there, **Configure**, **Select
Example** (MineSweeper), **Build** and **Open Preview** show the 8x8 board and
cells react to clicks; **Select Example** (HelloWorld) followed by **Build**
replaces the panel with HelloWorld, whose buttons react. The same run showed
that the development host opens empty when the launch passes the debugging
window's own folder, which is why the launch no longer passes one.

Runtime-verified by hand on 2026-11-16 with VS Code 1.145.3 (commit dcd3ad6e,
Windows x64 host) in a Remote WSL (Ubuntu) window on the repository's checkout
under `/mnt/c`, without an Extension Development Host: `npm run place`,
**Install Workspace Extension** from Workspace Recommendations, **Open
Preview**, then **Configure** and **Build** with the emsdk environment
available, showed HelloWorld in the panel. In the same run, **Configure** from
a window without the emsdk environment failed with `emcmake: command not
found`, and `npm` was absent from a WSL shell that had not sourced it.

Runtime-verified on Linux with VS Code 1.145.3 and the development
extension: the smoke checks Configure, Build, Open Preview and Select Example
refusals in Restricted Mode. The local Linux workspace-install probe separately
verified installed-extension manifest enforcement. Workspace installation in a
native Windows or macOS window remains unverified.

Not runtime-verified: Build from a VS Code started without the emsdk environment,
New Game inside the webview, the four themes, and webview resource enforcement.

### Cell projection and MineSweeper preview

Cell uses the existing BUTTON resource and its click listener, through a typed
`Handler<CellNode, WebElementContext, BUTTON>`. Resource kind describes DOM storage;
logical node type decides enabled policy, sizing, and text preparation. Text,
Button and Cell share one context implementation and one click procedure. The
procedure rechecks admission after the test hook and borrows the current logical
node's emitter. An enabled Button or a Cell can be active; a Cell with no emitter
has no action. Text and unknown nodes cannot be active. No receiver caches an
emitter, enabled flag, or Cell policy.

File-local leaf queries retain nothing. Label preparation normalizes Button and
Cell to a single line; Button alone receives measured chrome height and remains
eligible for natural-size queries. Cell refuses both natural queries without
changing the output. Its CENTER block is part of the constraint before snapshot
construction; Button retains its default LEFT. Row estimation still treats Cell
as an unknown child contributing the fallback line height, then gives it the
final row-height offer. Button's checked chrome arithmetic remains unchanged.

Cell retains the offered width and takes the offered height when positive,
otherwise `FallbackControlMetrics::kCellHeight`. This choice is independent of
snapshot availability and goes through the existing leaf height, bottom and
projection checks before narrowing and writing the rectangle. Grid checks the
*offered* rectangle, which does not cover a later fallback enlargement. At root,
a Cell at y=32760 with fallback height 20 writes that rectangle and returns the
clamped bottom 32767; root does not reject its bottom 32780. Inside ScrollView,
the content-bottom check refuses before the rect write and prevents extent and
origin commit. This is an existing root limitation, not a new Grid safety wall.

Measurement REFUSED preserves the last successful snapshot, restores the layout
inputs, and schedules the shared 500 ms retry. An initial failure stays hidden; a retained snapshot
stays visible. Refusal inside ScrollView conservatively prevents its commit even
though Cell's height does not require measurement. PROTOCOL retains its existing
debug assertion and release behavior without retry.

The accepted preview appearance is Web chrome with square Cell corners: padding, border,
`appearance:none`, no wrapping, and hidden overflow. At width 27, the content
width is 9 CSS pixels; a glyph may clip. Narrowing does not truncate snapshot
bytes. Width remains part of snapshot identity. No styling aims for native Cell
pixel or metric parity. Tab focus and Space/Enter clicks come from `<button>`;
action timing is DOM click, rather than the mouse-down timing of some native
rails. NATURAL Columns offer zero height; ordinary Columns give the remaining
height, which a Cell fills. Later siblings can receive zero and use fallback.
Positive ScrollViews offer viewport height. A cramped Grid can have overlapping
logical fallback rectangles; CSS padding and border can also enlarge the rendered
border box beyond a small positive style size. These preview outcomes are
accepted independently of hit testing at normal measured cell centres.

`LokaMineWeb` uses the shared, include-guarded C++98
`MineSweeperProductionAppConfig` constructor, which samples the time only when
constructed. Win32, Classic and macOS entries use the same adapter; the macOS
outer autorelease-pool shutdown handling is unchanged. Fixed-seed test configs
remain separate. The requested 220 by 240 content area flows through Column and
Keyed to an eight-by-eight Grid. Window title remains unsupported.

Successful New Game replaces 64 Cell resources and retains the New Game Button.
Old routes and listeners revoke synchronously, and the existing controller drain
releases DOM resources after the borrow. Tokens are unsigned 32-bit identities,
never reused; each successful New Game consumes 64 more, and failed creation can
also consume tokens. Exhaustion permanently refuses new resources for that module.

Cost: each materialized Cell uses one existing DOM resource, one click listener,
and one slot holding at most one successful snapshot. Each reached leaf visit
selects its file-local typed handler once; no per-controller registration is added.
Leaf policy queries are O(1) and walk no foreign rows. Snapshot matching scans the
normalized text; rebuilding retains the existing allocation and measurement cost.
Click admission is checked at ingress and dispatch, with at most one emission.
Retirement walks only the retiring owner's subtree through the existing path.

Cell build-verified: Linux x86_64 C++98 testing, ASan, and NDEBUG release;
Emscripten testing plus production `LokaHelloWeb` and `LokaMineWeb` targets.
Host and wasm `WebCellTests` pass policy, refusal and lifecycle checks, and the
full native suite passes. ASan ran with leak detection disabled, so it gives no
leak verdict. Of the native MineSweeper targets that share the adapter header,
`LokaMine68K` is build-verified (`retro68-68k-release`); `LokaMineWin32`,
`LokaMineMacOS` and `LokaMinePPC` are built by CI only and were not built
locally. No native runtime verification is claimed.

Cell browser-verified (Chromium on Linux, through the driver): 64 Cells in
eight distinct rows and columns with CENTER beside the Button's LEFT; a CDP
mouse press and release at each measured centre reaches that Cell only, each
from a fresh generation; Tab focus, Space and Enter; New Game replaces all 64
(old DOM clicks and old tokens do nothing, each old listener is removed before
its element is released, once) while the New Game Button is retained; cramped
roots overlap as described above; a fixed-seed board shows a blank, a number
and a mine; and the production `LokaMineWeb` module at 220x240 shows 65
Buttons, runs New Game and disposes. Without an installed Chromium the driver
prints a skip.

## Preview one component

For a Web example, put each preview directly in its `previews/` directory. Use
letters, digits and underscores for the filename stem. For example,
`example/Tutorial/previews/Step3Node.cpp` opens Tutorial's third step:

```cpp
#include "WebPreviewEntry.hpp"
#include "Step3Node.hpp"

WindowProps loka::web::PreviewWindow(PlatformContext *)
{
  return WindowProps().scene(loka::app::scene::Boundary<tutorial::Step3Node>());
}
```

Add this line once inside the example's Emscripten branch, before its `return()`:

```cmake
loka_add_web_previews(LokaTutorialPreview)
```

Choose a prefix matching `[A-Za-z_][A-Za-z0-9_]*`. The target and JavaScript
export are both `<Prefix>_<Stem>`, such as `LokaTutorialPreview_Step3Node`.
If the components need shared implementation files, list them in the same call,
for example `loka_add_web_previews(LokaTutorialPreview SOURCES src/MainNode.cpp)`. Configure once.
The next build picks up new preview files. In VS Code, choose **Loka: Select
Example**, select **Tutorial / Step3Node**, then use **Build** and **Open Preview**.
For a component that borrows a parent's live state, supply a small preview-only
Boundary that owns the state for as long as the component is mounted.

With a preview panel open, saving a local `.cpp`, `.hpp`, `.h`, `.c`, `.cmake`, or
`CMakeLists.txt` in the first trusted workspace folder rebuilds the example selected
at build admission. This includes hidden and diagnostic panels. The resource setting
`loka.preview.buildOnSave` defaults to true. The resolved build directory is excluded,
so choosing the workspace folder or an ancestor excludes every file. JavaScript inputs
and changes made outside the editor do not trigger a build. Idle saves share a 200 ms
window from the first save. Saves during a task can request one follow-up, which waits
for any successful Preview This File selection write to settle. A hung task holds that
follow-up, and repeated editor saves can sustain one build per run. Automatic tasks
keep terminal focus and reveal disabled and request the normal panel reload on success.

## Generated Web example catalog

The root Emscripten configure finalizes `loka-web-apps.json` in each binary
directory after visiting the examples. `loka_add_web_app` registers only callers
beneath the repository root's `example/` directory, including nested projects;
the build graph must visit a directory for it to register. Membership is
lexical (the calling source directory's path), not resolved filesystem
containment: a caller reached through a symlink beneath `example/` can register
even when the symlink points outside that directory. Browser fixtures such
as `LokaWebCounter` are excluded. The VS Code preview extension reads this catalog at Select, Build and document
replacement preparation; it does not maintain a second example list.

An Emscripten project can add a Loka checkout with `add_subdirectory("${LOKA_DIR}" loka)`,
declare its own apps and previews, then call `loka_finalize_web_apps()`. Loka supplies
`LokaWebCore` and `LokaWebCommon`. This build writes catalog version 2. The source directory and preview source paths are
relative to the top-level source tree, whose own rows use `.` and the project name.
Finalization refuses targets declared outside that tree. Each target writes its JS
and Wasm under `<build>/loka-web/<target>/`. The repository build keeps version 1.

The preview examples are HelloWorld, MineSweeper, and
[Tutorial](../example/Tutorial/README.md#web-preview), in that order.
The Emscripten branch in [`CMakeLists.txt`](../CMakeLists.txt) visits those
example directories in sequence; `_loka_web_register` appends indexed rows and
`loka_finalize_web_apps` emits app rows first, then component preview rows by example visit order
and, within each example, by filename in lexicographic order. See
[`cmake/LokaWebApp.cmake`](../cmake/LokaWebApp.cmake). This preserves the smoke
flow's HelloWorld `apps[0]` and MineSweeper `apps[1]` fixtures. Tutorial uses the
same Select Example, Build, and preview reload path.

In a trusted workspace, run **Loka: Preview This File** from a project's
`previews/<Stem>.cpp` or its matching `src/<Stem>.hpp`, `.h`, or `.cpp`.
After the build succeeds and the selection is saved, the command opens or reveals
the preview panel. If saving fails, it restores the prior selection in the Memento
and reports the error only while the activation is live.
A newer admitted file preview supersedes the older destination. A picker posted
after file admission supersedes that destination when its save commits. If the
file save is already in flight, the picker waits for it and reloads on success.

App rows in schema v1 use `{"version":1,"apps":[{"id","name","target","exportName","sourceDir","js"}]}`.
`id` equals the unique `target` (`[A-Za-z0-9_]+`); `name` is the example directory
label, not identity. `exportName` is a JavaScript identifier
(`[A-Za-z_][A-Za-z0-9_]*`). `sourceDir` is repository-relative beneath `example/`;
`js` is a nonempty binary-directory-relative `.js` path. Neither path may contain
a parent traversal component. Component previews also carry a unique repository-relative
`source` of the form `<sourceDir>/previews/<Stem>.cpp` and the display name
`<Example> / <Stem>`. Replace `.js` with `.wasm` to locate its companion.

The extension reads v1 and v2. In v2, `sourceDir` is either `.` or a
workspace-relative directory with no leading tilde, empty component, `.` or
`..` component. A root preview has source `previews/<Stem>.cpp`. Nested
previews include their source directory prefix. File lookup takes the parent of
the editor file's immediate `src` or `previews` directory and looks for that
exact preview source. An absent row yields the expected path even when its
directory has no catalog entries. V1 keeps its existing `example/` lookup.
An older extension that reports v2 as unsupported needs to be placed again.

V1 covers single-configuration Web builds and the helper's configure-known
output specification. The finalizer refuses registrations and output-property
overrides that violate that specification, before writing any catalog. Each
successful configure replaces the complete file, including an empty `apps`
array; stale artifacts cannot restore removed registrations. Fields preserve
spaces, non-ASCII text and semicolons. The serializer escapes backslash, quote,
backspace, tab, newline, form feed and carriage return, and refuses other C0
controls representable in CMake strings (NUL is not representable).


## Root window content margin

WebWindow resolves `resolveWindowContentMargin(this, session.spacing())` once
when constructing its controller. The controller retains one immutable resolved
`rootMargin_`. Construction and resize share `setRootOffer`: origin `(m, m)`,
width `insetExtent(width, m, m)`, height `insetExtent(height, m, m)`.
An undersized dimension clamps to zero without moving the origin. This is the
intentional platform twin of native root-offer assembly, using the existing
Window contract and common inset operation.

The offer is not a containment or clipping guarantee. Leaf fallbacks, fixed
sizes and overflow rules still apply. Root DOM sizing and overflow policy stay
unchanged; descendant geometry can change scrollable overflow. `nativeFrame`
continues to report the measured root content box before margin, at `(0, 0)`.
A root ScrollView receives the inset seat; its content-width query excludes the
window margin and children retain local content coordinates. Gutter admission
and the reduced seat determine its axes, viewport and range.

Scene replacement retains the controller's margin and latest resized offer.
Later windows resolve their own immutable margin against the frozen session
skin. Windowless startup still constructs no controller. Resolution costs O(1)
once per window; offer calculation costs O(1) per construction/resize, with no
new tree walk, allocation, observer, callback, or cleanup path.

Earlier build/browser evidence in this document predates this root-margin
change and describes its then-current fixtures and geometry. In particular,
the earlier Counter/Scroll goldens, Grid browser coordinates, and skin evidence
must not be read as verification of the inset root offer. Current host/Wasm
acceptance lives in `RootMarginTest` and `SkinStartTest`; browser cells require
an independent driver run to establish document overflow and native hit testing.

## Skin spacing and inline paint

The factory option `lokaSkin` selects the Web rail's immutable spacing and paint.
The ordered `webSkins` table in `tools/style-vocab.json` generates the C++ rows
and the JavaScript name resolver and paint maps:

| Name | Vertical gap | Horizontal gap | Standard window margin value |
| --- | ---: | ---: | ---: |
| `web` (default) | 12 | 4 | 9 |
| `win32` | 6 | 6 | 10 |
| `macos` | 6 | 6 | 16 |
| `classic` | 8 | 8 | 12 |

For example, await the module factory with `{lokaSkin: 'macos', locateFile}`,
then call `module.web.start()`. BOOTSTRAP first admits scrollbar geometry and
text/schema compatibility. Only after both succeed does `web_skin()` read that
module's current `Module['lokaSkin']`, exactly once, before PlatformContext,
Config or App construction. Names are case-sensitive. Missing, unknown and
non-string names resolve to `web`, including inherited-property names such as
`constructor` and `__proto__`. A signed import index below zero or at least
COUNT is instead a protocol failure: it constructs none of those owners,
returns the existing FAILED result and schedules the ordinary shutdown task.
Completion releases the already-admitted text service.

Each WebSession starts with a non-null pointer to the static `web` row and
replaces it at most once after the bounds check. Controllers borrow the session's
const reference; the builtin Box handler copies that value at construction.
Later windows use the same selection. Changing the option after startup has no
effect, and concurrently live modules select independently. There is no live
skin switch, observer or new clock. The existing `web_skin` pull also stores the
resolved index in module-local `WebDOM.skin` (initially zero); repeated harness
pulls replace it without touching the document. Production pulls once. Later
elements use that stored index, never reread the Module option.
Cost: one startup import and at most four generated name comparisons; each
layout consumer reads in O(1), with no additional tree walk.

The existing admission fingerprint now also covers
`webSkinSelection = {default: 0, names: [...]}`: array order defines name-to-index
identity and length defines COUNT. A renamed or reordered table changes the
fingerprint and refuses mismatched JavaScript/Wasm before root creation. Text
wire version 2 and its nine words are unchanged. Spacing numbers are consumed
only by C++ and remain outside the fingerprint; changing only those numbers
leaves it unchanged. This detects accidental skew, not adversarial collisions.

The closed ten-field `webSkins[*].look` record supplies scheme, ground, primary
and secondary text, Button face/border/radius, disabled text, and Cell face/border.
The generator validates every skin before writing any output: exact fields,
lowercase six-digit hex or Canvas/CanvasText/GrayText/ButtonFace/ButtonText/
ButtonBorder, radius an exact integer 0..16 (not bool), scheme light or auto.
It emits fixed property maps in `LokaWebStyle.skinLook`; names are never CSS.
Creation writes paint per-element inline through `style.setProperty`, after
common cssText and chrome initialization. No stylesheet or document-level style
resource is installed. Roots own background and the `--loka-text` /
`--loka-secondary` inherited values. OS skins set `color-scheme:light`; web omits
that declaration and follows the host scheme. The browser picks scrollbar,
focus and selection colours inside a light-scheme root. `:active` and hover
are not styled. Fidelity is approximate, not runtime-verified against native themes.

`web_set_text_style` remains the colour writer: UNSET/PRIMARY use
`var(--loka-text)`, SECONDARY uses `var(--loka-secondary)`, named inks stay named.
Each enabled projection removes its own `--loka-text`; disabled projection writes
the selected disabledText, idempotently without an enabled cache. This affects
PRIMARY/UNSET only. Cell currently has no enabled prop and renders enabled;
disabled Cell adapter paint can be tested at the JS boundary but is not an
app-facing Cell state transition. Paint dies with its element; retained hide/show
and relayout do not reset it. CELL is a separate resource kind after SCROLL,
but click admission routes both Button and Cell through the BUTTON input door.
JS and wasm are a paired build from the same Emscripten link; resource kinds and
paint values are not included in the admission fingerprint.

A skin leaves Button and Cell sizing rules, padding and border widths unchanged
(their allocated dimensions can still change with the space the new gaps
leave), and does not change fonts, scrollbar geometry, DPI policy,
or explicit gap overrides. The selected standard window margin is applied at
the root when Window contentMargin is unspecified; explicit zero stays zero.
HelloWorld explicitly uses contentMargin(0), so its inner ScrollView Box
uses the selected standard margin and its default gaps change, while the
measured root width breakpoint remains 400 (399 is one column; 400 and 420 are
two). MineSweeper's New Game-to-board gap changes, moving the board and changing
its remaining height. New Game begins at the resolved root margin; the board's
available width and height are reduced by twice that margin. The root size and
the board's Cell chrome are unchanged.

Skin build-verified (before root-margin application): Linux x86_64 C++98
testing, ASan, and NDEBUG release;
Emscripten 7.0.0 Debug fixture and Release `LokaHelloWeb` / `LokaMineWeb`.
The host and Node/Wasm fake suites pass, including the unchanged instruction
goldens, and the full native suite passes. The ASan web/layout tests ran with
leak detection disabled, so they give no leak verdict. The spacing mutations
compile and reach their discriminating assertions.

`lokaSkin` is a plain property of the module argument, read through
`Module['lokaSkin']` when `web_skin()` runs. It is not listed in
`INCOMING_MODULE_JS_API`: Emscripten accepts only its own API names there and
warns about any other entry.

Skin browser-verified (before root-margin application; Chromium on Linux,
through the driver), for each of
`web`, `win32`, `macos` and `classic`: the fixture's gaps, an explicit gap
override that no skin changes, and a selection that stays frozen after start;
HelloWorld at measured root content-box widths 399 / 400 / 420 with its inner
padding and an unmoved two-column threshold; MineSweeper's Button-to-board gap
with clicks and New Game still working. Two modules with different skins stay
independent while both are alive. Without an installed Chromium the driver
prints a skip.

## VS Code preview smoke

The optional Linux smoke in `tools/vscode-loka/test/smoke/` loads the development
extension with Workspace Trust enabled. Launch order is T3, R, optional T2, then optional F,
with a fresh profile and owned workspace for each launch. F copies tracked source files into its workspace before Configure. W and WR follow
these cells using ordinary installed drivers (no extension development path).

| Launch | Cells, in order | Observation |
| --- | --- | --- |
| T3 | T1, K3, K2, K1, T3 | Grant trust; Build with no catalog starts no task (two-second window); Configure `exit 3` fails; update the folder setting to `exit 0` and Configure succeeds; first Open reports missing catalog. |
| R | R1, R3, R2, R4, R5 | Activation and six commands; Configure refusal; first Open refusal; Build refusal; Select Example refusal toast with no quick-input element, then successful command settlement after `notifications.clearAll`. No task starts throughout this suite. |
| T2 | T1', T2 | Grant trust and first Open with the supplied built Web tree. |
| F | F1–F9 | Configure, Build, first Open, Select Skin, Select Example, Build the selected example, Select Skin back to web, then successful and failing builds on save. |
| W | W3, W4 | Initially absent; place, trust, install from Workspace Recommendations, activate at the exact placed path; place a marked payload and restart without reinstall, observing the changed status. |
| WR | WR1, WR2 | Cancel an untrusted install at the VS Code trust modal; restart W’s installed profile with fresh shared storage and verify no extension, command or status while the install record persists. |

Only W/WR pass `--shared-data-dir`, isolating trust as well as user data. Their
driver is placed in each fresh `--extensions-dir` and declares untrusted-workspace
support. Git is disabled and no `.vscode/extensions.json` is created. The driver
queries `@recommended ` and waits for the Workspace Recommendations row before
installing; after granting trust it closes the modal trust editor. WR sends the
install without awaiting its promise, then clicks Cancel through CDP. W/WR cover
installation, activation, update and refusal; T/F own preview rendering evidence.

K3 is provisional until K2 passes. R runs only after K1 passes; otherwise it is
printed as not run because its control is not established. Positive task
observations subscribe before checking an empty execution list and invoking the
command. Exactly one start must match name, source, definition type, workspace
folder, ShellExecution command line or ProcessExecution `cmake` and the entire args array, and cwd; process events must refer to that
same execution object. The window includes events before command settlement and
500 ms after task completion. `processId` is diagnostic only. This is attribution
within an isolated fixture, not proof of causation. K1 uses the same subscription
code in a separate launch; it does not prove that R's particular subscription
instance could fire. The same-launch folder-setting update awaits
`ConfigurationTarget.WorkspaceFolder` and reads a newly obtained configuration.

Status observations are narrow. `Loka: Running` means the document called
`module.web.start()`, reported status 0 and the extension accepted its `started`
message; it does not prove rendering, continued health or current-source origin.
The missing-catalog status means ENOENT at the effective build directory. Refusal
statuses identify the admission branches. R3, R2 and R4 alternate status text so
R4 cannot pass using R3's old text. R5 uses the toast and absence of quick-input
elements before and during the command, conditional on the fresh profile and pin;
it is not a general proof that no picker opened.

F owns a fresh build tree under its run directory and never uses LOKA_WEB_BUILD.
Each cell starts with no task execution and no visible quick input. A failed cell
leaves later cells reported as not run because an earlier cell failed.

| Cell | What the exit observation establishes |
| --- | --- |
| F1 | Configure task identity and exit 0, `Configured`, and a catalog file. Before F2, fixture ids must be `LokaHelloWeb` and `LokaMineWeb` in that order. |
| F2 | Build task identity for apps[0], exit 0 and `Built <target>` before a panel exists. |
| F3 | First Open, `Running`, and HelloWorld's `Loka Sample` leaf offset for `web`. This offset is inner Box padding, not Window content margin. |
| F4 | Picker selects `macos`; root background and first Button background/radius match the vocabulary; HelloWorld's offset changes to that skin's spacing; reopening reports only `macos` as `Requested`. |
| F5 | Select Example chooses apps[1], whose JavaScript is absent; status is `Loka: Build the module JavaScript and Wasm files first`, body is the unprefixed text, with no script or fixture marker. |
| F6 | Build task identity for apps[1] and exit 0; `Running` and MineSweeper's `New Game` button offset for `macos`. This is Window content margin. It does not require the transient `Built` status. |
| F7 | Select `web` with focus checked independently of `Requested`; MineSweeper's Window content margin changes; reopening reports only `web` as `Requested`. |
| F8 | Saving a comment in the copied MineSweeper WebMain.cpp starts one Build with reveal Never and exit 0. The focused editor and hidden workbench panel are sampled before and after. The running module has a fresh script version and the expected New Game button. Toggling the terminal then makes the panel visible. |
| F9 | Saving `#error smoke` in the same source starts a quiet Build with a nonzero process exit and matching Build failed status. The same editor and panel checks apply. Restoring and saving the original text builds successfully and reloads the preview. |

The shared picker procedure checks closed-before, exactly one visible widget,
active INPUT within it, the complete ordered aria-label list and exactly one
focused row. It acknowledges each single downward move before another command,
never wraps, and accepts only after observing the target row. Closing waits for
command settlement and zero visible widgets, including the F4/F7 reopen checks.
Selectors, row classes/aria-labels, `workbench.action.quickOpenSelectNext`,
`workbench.action.acceptSelectedQuickOpenItem`, `workbench.action.closeQuickOpen`
and webview `iframe#active-frame` are pin-dependent.

Every webview poll reacquires the target list and active document. Zero outer
`iframe` targets with `vscode-webview://` URLs waits; more than one fails. A local
CDP connection is closed on every path. Missing/unreadable bodies wait and cannot
satisfy either expectation. Module observations require `Running` and exactly one
visible, positive-sized fixture marker, at its body-relative offset rounded to
pixels within ±1. Skin names and spacing[2] come from `tools/style-vocab.json`
`webSkins`; equal `web` and `macos` values fail the fixture premise.

F also checks root background and first Button background/radius after F4 and F7
against the vocabulary. Fixed CDP code reads computed colours (including host
system-colour probes); data is compared in Node, never spliced into evaluated
expressions. F does not cover all skin values, pixels, continued module
health, old-document disposal completion, restart persistence or theme coverage.
W/WR cover installed-extension manifest enforcement. Reload, Remote WSL/Windows
hosts and the default relative build path remain outside the smoke. CDP captures no images.

Build the extension immediately before collecting evidence, and keep its
`out/` and any supplied Web tree unchanged during the run:

```sh
(cd tools/vscode-loka && npm run build)
LOKA_VSCODE=/absolute/path/to/VSCode-linux-x64/code \
  LOKA_WEB_BUILD=/absolute/path/to/web-build \
  bash tests/scripts/VscodeLokaSmokeTest.sh
node --test tools/vscode-loka/test/smoke/*.test.mjs
python3 -m unittest discover -s tools/vscode-loka/test/smoke -p '*_test.py'
```

The entry requires a built extension and does not download VS Code; W exercises
placement’s build under lock and F builds its Web examples. Use the archive-root executable, not
`bin/code`. It resolves symlinks and checks `resources/app/product.json` against
[vscode-pin.json](../tools/vscode-loka/test/smoke/vscode-pin.json). The pin fixes
VS Code 1.145.3, its commit and the Linux x64 archive SHA-256. Pin upgrades need
new evidence for `workbench.trust.manage`, `.workspace-trust-editor`'s `Trust`
button, the extension's status item ID, `.notifications-toasts` message elements,
`.quick-input-widget` and `notifications.clearAll`.

Linux, a Node version in `verifiedSignalVersions`, python3, Xvfb, xauth,
LOKA_VSCODE and built `out/extension.js` are prerequisites. Missing prerequisites produce named skips and exit 77;
`LOKA_REQUIRE_VSCODE_SMOKE=1` makes them failures. Without LOKA_WEB_BUILD,
T1'/T2 print a named skip and the remaining successful cells return 0.
`LOKA_REQUIRE_VSCODE_RUNTIME=1` requires the Web tree and implies required smoke.
F checks `emcmake` and `cmake` separately. Missing tools print a named F1–F9 skip;
the other launches can still pass. `LOKA_REQUIRE_VSCODE_FLOW=1` requires both and
implies required smoke at the shell, supervisor and launcher prerequisite doors.
SMOKE does not imply FLOW. A present but broken tool fails F1, rather than skipping.
The CI smoke needs no emsdk and prints the named F skip.
Invalid supplied inputs, pin mismatches, assertion failures and cleanup
residuals always fail (exit 1). This is not registered with CTest or made a
build prerequisite. Vehicle tests need no VS Code. Process tests print named skips
when their Python/Xvfb/xauth prerequisites are absent or
`LOKA_SKIP_SMOKE_PROCESS_TESTS=1`; `LOKA_REQUIRE_SMOKE_PROCESS_TESTS=1` makes either
condition a failure. Python unit tests use fake process operations.

The suite publishes immutable `step-<n>.json` values by rename, and the launcher
acknowledges each successful observation with `go-<n>`. `error.json` wins over a
step. Failure never acknowledges another step; abort means killing the code group.
Only the final successful go allows graceful exit. The launcher owns one deadline
per step: first 40 seconds, task stages 45 seconds, other stages 15 seconds;
UI observation gets 10 seconds and final exit 15 seconds. The suite has task
budgets, a 20-second trust budget from ready publication, a five-second clearAll
settlement budget and a separate 180-second race on its returned promise.
F uses task end budgets of 60 seconds for Configure and 120 seconds for Build,
with the common 10-second task-start budget; its launcher task steps get 75 and
135 seconds. F's independent suite lifetime cap is 420 seconds from suite entry,
so it can expire before the sum of local budgets. Picker settlement has five seconds.
A terminal mark prevents late continuations from issuing operations.

The shell entry starts the production Python supervisor, which enables
PR_SET_CHILD_SUBREAPER and proves adoption using a forked grandchild's pipe report.
It only signals unreaped direct children, and only its main loop calls waitpid.
After the launcher exits, it allows two seconds for voluntary exits, then kills
and reaps successive direct-child batches for at most five seconds. ECHILD is the
only empty-tree verdict. Leftovers after grace fail even an otherwise successful
launcher; failure codes are retained, signal exits normalized, and incomplete
collection fails. SIGINT/SIGTERM is recorded by handlers and relayed once while
the launcher remains unreaped, with SIGKILL after 20 seconds from the first request.
An escaped session cannot evade this ownership. The limit is the supervisor's own
SIGKILL: descendants then move to the host reaper. It detects leftovers surviving
the final grace, not transient leftovers between launches. Tests use this same
supervisor; independent fixture PID/pidfd watches include fault controls for
missing subreaper, bypassed self-check, missing cleanup kill, successful launches
with escaped leftovers and a short-lived crash-handler surrogate.

The supervisor creates the unique directory under `build/vscode-smoke/`, rejecting
symlinked `build/` or `build/vscode-smoke/`, and hands it off via LOKA_SMOKE_RUN_ROOT.
The launcher refuses a missing hand-off, creates only contents and never removes
the parent. The supervisor removes it only after ECHILD, with a 30-second removal
deadline. Failure to reach ECHILD retains the tree; removal failure or timeout
reports its retained path. Cleanup failure converts exit 0/77 to 1 and preserves
existing failure/signal codes. Launcher start failure follows the same cleanup
rule. A launcher SIGKILL no longer prevents directory cleanup after collection;
a supervisor SIGKILL can still leave it. The emsdk cache (and any externally
enabled compiler cache) remains external and is never removed by this smoke.

The Node launcher owns Xvfb, code groups, CDP and timers. Every signal passes through `signalOwnChild`, whose
setImmediate callback synchronously checks the captured ChildProcess exit fields
before sending. An ended child is never signalled. The exact source-audited Node
versions are maintained only in `verifiedSignalVersions` in
[run.mjs](../tools/vscode-loka/test/smoke/run.mjs). Other versions produce a named prerequisite skip of all cells (exit 77), or
a failure when SMOKE, RUNTIME or FLOW is required;
`signalOwnChild` also refuses to signal on an unaudited version. The audit relies on libuv draining
all reaped-child notifications before the check phase on the owning loop, and
Node synchronously updating exit fields. It does not cover downstream patches or
native addons that independently reap children. Fake-child tests check routing,
not libuv internals. Launcher waits are bounded. A launcher SIGKILL can leave an
X lock, but the supervisor still collects descendants before removing its tree. No sandbox or workspace-trust bypass flags are added.

CI downloads the pinned archive into runner temporary storage and checks its
SHA-256 before extraction. Download/checksum failures fail the step. Binaries,
profiles and UI captures are not published, cached or committed; extracted
licence files are preserved. The smoke uses the supplied VS Code distribution
for development/testing and does not redistribute it.

The following evidence predates F and the directory-ownership transfer; it remains
evidence for the earlier cells, not a runtime verification of these changes.
Runtime-verified on 2026-11-13 on Ubuntu 24.04 (WSL2, x86-64) with the pinned
VS Code 1.145.3, Node 24.19.0, Python 3.12 and an extension built immediately
before the runs. The suite read `security.workspace.trust.enabled` as true in
every launch.

- Without LOKA_WEB_BUILD: `T1 K3 K2 K1 T3` and `R1 R3 R2 R4 R5` passed, T1'/T2
  printed their skip, exit 0 (about 10 s). With a Web tree built by the `web`
  preset: T1'/T2 passed as well. K1 changed `configureCommand` inside the
  launch; the next Configure ran the new command.
- Extension mutations on the built `out/`, each failing the named step with the
  expected and last-read text: admission always true (R3), the untrusted Build
  command doing nothing (R4: status still the Open refusal), Select Example's
  trust check removed (R5), the `Configured` report removed (K1), the failure
  report removed (K2), Build's catalog check skipped (K3).
- A Configure command that ignores hangup and starts a child in another session
  (`trap '' HUP; (setsid sleep N &); sleep M`), held in the real VS Code until
  K2's task deadline, and again with SIGTERM sent to the supervisor while it
  ran: the run failed, the supervisor printed both processes as residual and
  collected them; afterwards neither sleep, no `code` or Xvfb process, no X
  lock and no run directory remained (counted by exact command name,
  independently of the supervisor's report).
  SIGTERM before any task had started: the run failed as interrupted, nothing
  remained. SIGKILL of the launcher itself while the task ran: the supervisor
  collected every process (VS Code's and both sleeps) and exited 137; the X
  lock and the run directory stayed behind, as that path cannot run the
  launcher's own cleanup.
- Vehicle tests: step mechanism, task identity, the single signalling door,
  supervisor units, and real-process controls for the supervisor (subreaper
  missing, self-check removed, collection removed, a passing flow that leaves a
  process, a crash-handler-like child that ends within the grace, a stuck
  launcher, a killed launcher).

- Flow launch F (emsdk 7.0.0 in the environment), same day and rig, all at the
  final tree of that change: F1–F7 passed; the whole smoke with every cell
  required took 31 to 35 s with a warm Emscripten cache, and 105 s with an
  empty private one (`EM_CACHE` pointed at a new directory, which grew to
  49 MB; the shared cache was not touched). The run directory peaked near 67 MB (three VS Code profiles and the
  Web build tree) and was gone afterwards; from the last pass line to exit
  (final collection and directory removal) took 0.06 s; no file under the Emscripten SDK
  changed during the run and no Emscripten temporary directory was left.
- Mutations for F, each failing the named cell: the skin not saved, and the
  skin not passed to the module factory (both F4: HelloWorld's marker stayed at
  9); the example not saved (F5: the build-first message never appeared); Build
  always building the first example (F6: task identity, while F2 passed); a
  wrong Build target (F2); a failing Configure command (F1). A source mutation
  making the Web root pass a zero margin failed F6 only (MineSweeper's marker
  at 0,0) while F3 and F4 passed, which is the difference between the two
  fixtures.
- Interruptions during the real F2 build (up to 38 build processes inside the
  run tree at the time), counted by working directory independently of the
  supervisor: SIGTERM to the supervisor, and the build task's deadline
  shortened to 1.5 s — the run failed and no process, X lock or run directory
  remained. SIGKILL of the launcher: the supervisor reported 30 residual
  processes (compilers, ninja, cmake, VS Code), collected them, removed the
  run directory and exited 137; only the X lock stayed, because Xvfb was
  killed rather than stopped.
- Without emcmake on PATH: F skipped by name, the other launches passed,
  exit 0; with `LOKA_REQUIRE_VSCODE_FLOW=1`: failure.

On GitHub's hosted Ubuntu runner an extracted archive exits with SIGTRAP at
launch until its `chrome-sandbox` helper is owned by root with mode 4755, which
the CI step sets; the cause is inferred from that fix. A local archive on a host
that allows unprivileged user namespaces needs no such step.

The earlier mutations were re-run on this shape and each failed: `activate`
throws and one command registration removed (the activation check of the first
launch), admission always false (K3), the `started` message ignored (T2), the
trust click omitted (T1). Remote WSL/Windows hosts and the exclusions above
remain unverified.


## PopupMenu projection

`WebPopupContext` projects one native `<select>` using the existing resource
lifecycle, with no snapshot, subscriptions, or additional context fields. It
borrows items only during each visit. Items are followed through props
application (`NODE_DIRTY_PROPS`); mutating a borrowed Vector alone does not
request projection. There is no natural-width answer. Focus participation is
outside this increment; native focus on a select is currently reported as none.

Render writes default text style, enabled, option count, option labels, then
selection, in that order. One shared count query caps items at 32767 before
narrowing; later items are neither shown nor accepted as input. UTF-8 acquisition
borrows or uses one temporary item copy. A refused item becomes an empty,
disabled option at the same index, never an old label; this schedules no retry.
State or synthetic input may still select that index. JS compares count, label,
disabled and selection before writing, preserving option identities and text on
unchanged renders. Labels use textContent, never HTML.

A valid selection seat makes the popup controlled. Render clamps its value to
[0, count-1], or -1 for no items, without changing state. Without a seat, render
clears the adapter's remembered selection and leaves native selection alone;
input neither writes state nor emits. This policy is decided anew on every
render, including both seat transitions.

On change, JS captures the candidate and restores the last completed controlled
selection before calling `web.select`. Admission checks session ingress, popup
kind and active owner before borrowing the controller. Dispatch rechecks activity,
seat presence and the full integer range, writes the seat with notification,
then reads current props again to emit onChange. Input performs no C++ DOM
writes. Disabled, parked, closed, completing and out-of-range input cannot write
state. Nested input settles with the outer operation.

Displayed selection equals clamped state only after the outer completion reaches
this popup and its render succeeds. Grid capacity omissions, or a preceding
refusal in ScrollView, may leave an unvisited popup's old display. Park hides it;
a reached return visit catches up. Apps that keep producing work beyond the tail
and four continuations have no callback-return convergence guarantee. A nested
select may return before the DOM catches up.

Layout uses the offered width and Button's default-font height (line height plus
vertical insets and border). Measurement refusal restores the attempted inputs and arms the
shared measurement retry clock. Protocol failure asserts in debug and uses zero height
in release. Layout alone publishes visibility: successful measurement, coordinate
checks and projection write rect then projected=true; every refusal exit writes
projected=false. Render never measures or publishes visibility, and still updates
options while hidden. This deliberately differs from Text/Button, whose retained
snapshot can remain visible after coordinate refusal.

The four option imports return void. Missing rows, wrong kinds and invalid
arguments are no-ops. JS helper exceptions propagate as fatal adapter failures;
there is no catch-and-continue recovery from partially written options. A rejected
text-style protocol asserts in debug; release continues option and selection
publication without the font update.

The select retains native appearance, arrow and opened list. Geometry is Button's
padding and border; paint uses the existing skin's button entry, with left-aligned
text. No popup skin vocabulary is added. Browser behavior when items change while
the native dropdown is open is unspecified.

## Packaged application files

A Web app embeds files from its source directory's `assets/`. Each preview
embeds the same files and its own example's `previews/assets/`. Within each
module, both roots map to `/app/`. One file name or one folder and a file name
is openable. An application-relative handle carries its requested kind and
resolved path even when the file is missing. The ordinary byte reader observes
the miss. Located files and writable sidecars remain unavailable. Document
saves refuse packaged destinations before opening a stream.
The [Tutorial Picture preview](../example/Tutorial/previews/Picture.cpp) loads
`previews/assets/Dummy/face.png` with `ImageView().file("Dummy/face.png")` and
shows its natural size, contain fit, and cover fit.

Asset file and folder names may contain ASCII letters, digits, space, period,
underscore, hyphen and `@`. Use regular files and directories. A preview's
two trees may share a directory. Each file needs its own destination and a
file cannot also be a directory. Configure reports the offending path.

Emscripten 7's `tools/file_packager.py` splits a source/destination mapping
at a single `@` and decodes `@@` as a literal on both sides. Its assembler
emitter derives labels from the destination, retaining alphanumerics and
mapping punctuation and separators to underscores. It emits a second label
with the suffix `_name`. Loka requires both labels to be unique across the
module (including `file` alongside `file_name`). This rule is independent of
the SDK's order-dependent numbering of colliding data labels. The ASCII
alphabet also avoids Unicode assembler identifiers, unescaped quotes in
assembler strings and CMake list delimiters.

Each build checks inventory membership, including roots initially absent.
Directory changes also trigger configuration so replacing a file with a same-name
symlink is caught before relinking. At configure time each target records its mappings in a response file and
its input files as link dependencies. Empty inventories add no packaging
option. At startup each module visits its own embedded files and creates the
MEMFS entries. With memory growth enabled, MEMFS copies the embedded bytes.

## ImageView

An ImageView reads its current image State during projected layout and render.
One CSS pixel represents one layout unit. A positive declared dimension wins
on its axis. With undeclared width, INTRINSIC uses the stored pixel width of a
valid picture. Other cases use the offered width. With undeclared height,
FILL_PARENT first takes a positive offered height. Otherwise use the truncated
aspect height at positive resolved width, then source height, then positive
offered height, then the desktop fallback of 160. Empty INTRINSIC with neither
dimension declared collapses to zero on both axes. Only valid INTRINSIC with
undeclared width answers the natural width query. Placement checks the dimensions
and both far edges before narrowing. Failed projection hides the element.

The default fit and STRETCH fill the box. NONE anchors the stored pixels at the
top left. CONTAIN and COVER center the picture. A passive img has empty alt
text, disables dragging and uses stored-pixel orientation. Lifecycle display,
geometry visibility and decoded pixel opacity have independent writers.
The context retains one applied Image across parking. It installs a replacement
source before releasing the previous Image. Clear and terminal retirement
disconnect the current assignment's listeners and remove its source first.

The synchronous blob door admits a complete first PNG IHDR, GIF87a/89a logical
screen descriptor, or 8-bit JPEG SOF0/SOF2 with one or three components.
Both dimensions must be in 1–32767 and their product at most 16,777,216.
Successful admission replaces the picture immediately. A corrupt body can
therefore occupy the new intrinsic or declared box and paint nothing. Animated
GIF or APNG playback is incidental.

Cost per decode is one bounded header walk, one native-resource reservation
and one browser snapshot of the encoded subrange. The source Blob or containing
bag can coexist with the browser copy and decoded pixels. The URL table belongs
to the module. Last-copy loss queues its ticket and an eligible PlatformContext
drain revokes the URL once, including final drain at shutdown. Layout and
render each touch only the visited leaf and its element. Module previews allow
blob URLs in img-src.

## RectSurface placeholder

RectSurface projects one hatched div labelled `RectSurface`, without model or
sprite drawing, input listeners, or example registration. Its plain Node reaches
`WebRectSurfaceContext::place` directly, before the generic nestable fallback;
it does not use projected-layout preparation. The retained handler and
WebResourceContext own creation, park, reattach and deferred retirement.

Each positive explicit size axis wins; an unspecified/nonpositive axis uses the
containing layout's offer. Nonpositive resolved dimensions hide the placeholder.
Default Column offers its remaining height clamped to zero; natural-height Column
offers zero; unaligned Row offers its incoming height; aligned Row offers explicit
height or resolved row height. Grid offers one cell's height (explicit dimensions
may exceed the cell). Direct ScrollView children each receive the full viewport
height after any horizontal scrollbar gutter. Box applies its height and padding;
root offers are margin-inset. These offers are not universally remaining space.
An aligned row can reserve its estimate even for a refused surface.

Placement checks logical x, y, right and bottom in int with the existing
viewport-sensitive coordinate wall, then projects a local LayoutState. Every
reached refusal hides the resource. Success writes rect then projected=true and
returns the unsaturated int bottom. The inherited unvisited-leaf limitation remains:
a container refusing before reaching the leaf does not hide its previous snapshot.

Cost: each already materialized successful visit makes two layout imports (five
style assignments); a reached geometry refusal makes one visibility import;
failed ensure makes no placement imports. Creation/adoption/rollback have their
own lifecycle calls. Model publications can coalesce; count reached visits, not
publications or browser paints. Fixed text and decoration are written only at
creation. There is no model rendering or geometry cache.

Explicit shared-contract exception: the Web rail does not report `laidOutExtent`.
It leaves a supplied State unchanged, including on refusal, park and retirement;
it does not publish zero or transient geometry. An unchanged State is not a
refusal signal. Other rails' extent publication contracts remain unchanged.

## AttributedText projection

The Web rail consumes the completed `WebAttributedSnapshot` from the attributed
builder through one context-owned `WebAttributedSlot`. This is the typed twin of
Text's slot, not a second layout engine. Kind 7 is a positioned, zero-chrome,
clipped div with no listener. No activation result is written. Park hides and
retains the slot; retire clears it before the existing resource retirement path.

PER_RUN shaping makes each completed fragment an independent absolute span.
Style and link boundaries can break kerning, ligatures, combining sequences and
Arabic joining. Wrapping follows the combined scalar stream. Fragment integer
positions, widths and heights come from the snapshot. Each child receives the
full Env, then color/underline, then numeric line-height. Child overflow is
visible (including nonempty zero-advance fragments); the resource clips it.
The conditional baseline tolerance described for Text also applies per fragment:
less than 0.5 CSS px from its allocated baseline, so two runs can differ by
nearly 1 px. Font fallback ink overflow remains outside the contract.

Source segmentation, link, paint, block style and available width participate in
reuse. Paint-only changes rebuild, unlike Text's current-paint overlay. ELLIPSIS
ignores wrapping and displays the prefix strictly before the first CR or LF,
clipped without an ellipsis glyph. Empty and break-only successful snapshots
still publish runs; their height travels through the resource rectangle.
AttributedText has no natural-size query. Fixed Grid cells can overflow and
aligned Rows retain their default single-line H estimate for taller children.

Before writing height or rectangle, layout computes the absolute bottom in int.
A bottom of 32767 is exact. A larger bottom refuses placement inside and outside
viewports: return the incoming y, preserve the offered height and old rectangle,
and request no retry. Inside a viewport, the existing coordinate check also
refuses its measurement channel. A later independent fitting offer reevaluates
placement even on a memo hit. Text, Button and Cell retain their existing
outside-viewport saturating return. A newly built attributed snapshot may render
in the old rectangle after placement refusal, and following siblings consume
zero height for that refused placement; retained pixels can overlap them.

`web_set_runs` borrows Wasm32 addresses synchronously. Its version-1 header is
`[1, fragmentCount, descriptorCount]`, followed by seven words per fragment
(descriptor, left, top, width, height, byteStart, byteEnd) and nine words per
descriptor. Counts and lengths are bounded nonnegative signed integers;
addresses use unsigned i32 bits. Validation precedes all table reads, comparison
and DOM mutation: heap bounds/alignment, exact aggregate length, both local
extent sums, contiguous ranges, strict UTF-8 scalar boundaries, no CR/LF, and
existing descriptor validation. The receiver intentionally accepts unused
descriptors, empty ranges, NUL/tab/form feed and unsnapped sizes. It does not
remeasure geometry or require canonical builder output.

The generated `WebRunsStatus` names APPLIED=0, REFUSED=1 and PROTOCOL=2 separately
from scroll statuses. Payload and service validation precede absent-token
success; a wrong live kind is protocol failure. Equal owned payload arrays retain
all child identities. Otherwise the import copies the payload, decodes each range
with fatal UTF-8 and BOM preservation, and builds every child in a detached
DocumentFragment before one `replaceChildren` call. No allocation follows that
commit; only the prepared payload reference is published. Protocol refusal
preserves children and cache. Recoverable validation/preparation failure preserves
children but clears the applied cache, including failures before comparison.

An invalid source value clears the slot and unprojects at height zero without
building or requesting a retry; it still refuses the measurement channel. A later
valid value builds and projects normally. A transient build refusal for a valid
source retains the prior snapshot's geometry and paint, restores dirty inputs
and arms the shared measurement retry clock. DOM REFUSED arms the same clock
and leaves leaf inputs consumed. Its next root layout reapplies the built
snapshot without requiring an app mutation. PROTOCOL asserts in debug
and requests no retry in release. A first build failure only hides projection,
without a runs import. Atomicity covers child replacement only: the rectangle
and C++ snapshot may already have changed before DOM refusal.

DOM children preserve fragment/source order, but textContent omits hard/soft
breaks, empty lines and truncated suffixes. Copy/selection and accessibility are
visual-DOM behavior, not a source-text contract. The browser driver cells print
the actual selection and accessibility text as observations, not verdicts: in
Chromium 157 on Linux, selecting the two-line fixture (`large small` / `next`)
yields `large smallnext` with no line break. The driver also captures
`build/web-attributed.png`.
