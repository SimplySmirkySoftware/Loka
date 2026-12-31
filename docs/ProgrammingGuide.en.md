# Loka Programming Guide

This guide tracks the current development source. For the guide as it stood
for a published release, read this file at that release's tag.

This guide explains how to write Loka applications and how to think about
Loka's state, ownership, composition, and platform projection model.

This is the canonical guide; the former Japanese edition has been carried into
it and removed.

## Introduction

Loka is a system for building a logical UI structure and state transition model,
then projecting the result into each operating system's native environment.

It is related to declarative UI and reactive state systems, but its assumptions
are different. Loka is designed to work under constraints where garbage
collection, exceptions, modern language features, and large opaque runtimes may
not be available.

Loka therefore emphasizes:

- explicit state ownership
- traceable update flow
- small reusable concepts
- compile-time misuse detection where practical
- no reliance on exceptions or garbage collection
- code that can scale down to old systems without losing the application model
- meaningful application-facing APIs

The goal is not to build the smallest possible C-style UI wrapper. The goal is
to make modern, professional, declarative applications possible while keeping
ownership, lifecycle, and native projection inspectable.

The central concepts are:

- `State`
- `Node`
- `Boundary`
- `Props`
- `Flow`
- platform projection

These concepts are reused across UI, events, async-style workflows, native
projection, and future resource management. The same vocabulary should explain
where a value lives, who updates it, who observes it, and who cleans it up.

## Who This Guide Is For

This guide is useful if you:

- have used declarative UI frameworks
- know C++ and want a lightweight UI/application model
- can read Loka DSL but want to understand the design intent
- care about old platforms, explicit ownership, or predictable lifecycle

## Reading Order

Start with this flow:

1. `State` holds application facts.
2. UI reads those facts.
3. Events update `State`.
4. Only affected areas are updated, projected, laid out, or redrawn.

This is the core of Loka.

For a first walkthrough, read [First Example: Counter](#11-first-example-counter)
and [Toggle UI Driven By State](#12-toggle-ui-driven-by-state), then follow the
same logical UI into [Platform Projection](#16-platform-projection).
For larger applications, continue with [Flow](#9-flow),
[Boundary-First Ownership](#5-boundary-first-ownership), and
[Scope Of Responsibility](#24-scope-of-responsibility).

## 1. Basic Philosophy

### UI Is A Result Of Values

In Loka, UI is not primarily something you mutate procedurally. It is the result
of current state.

Examples:

- whether a button is enabled
- what a label displays
- whether a details panel is visible
- which document tab is active

These should usually be represented as state or as values derived from state.

The native platform API is not the center of the framework. Native controls,
menus, windows, and drawing are projection targets. The logical UI and state
model are the source of truth.

### Traceability Before Magic

Loka avoids hiding too much behavior inside a large runtime. Convenience is
important, but ownership and update flow must remain traceable.

When something redraws or updates, it should be possible to answer:

- which state changed?
- who owns that state?
- which boundary observed it?
- which platform projection path ran?

This matters on every platform, and it matters even more on old systems where
debugging tools, memory, and CPU time are limited.

### Reactive Does Not Mean Unlimited Automation

Loka is reactive, but it does not try to make every update automatic through an
unbounded dependency graph.

Instead, application code should choose:

- the right state type
- the right owner
- the right boundary
- the right projection/update scope

This makes small examples a little more explicit, but it keeps larger
applications easier to reason about.

## 2. Start From State

Loka code usually becomes clearer when you first ask: what facts can change?

For a counter, the important facts are:

- the current count
- the increment event
- the display text derived from the count

The UI reads these facts. Events update them.

```cpp
loka::core::MutableState<int> count(0);
```

`count` is the current value. A button event can update it, and a label can read
or derive text from it.

Not every visual value needs its own mutable state. If a value can be derived
from another state, prefer deriving it over introducing another mutable owner.

## 3. Node And Boundary Overview

`Node` is the logical unit of UI.

`Boundary` is also a kind of `Node`, but it adds ownership and update scope. A
Boundary owns state storage, state tracking, composition/update boundaries, and
resource lifetime decisions associated with its subtree.

A Boundary need not correspond to a native view or control. It can be a
headless logical scope, so counting Boundaries does not tell you how many native
objects the platform will create. Its role is to make ownership and update
responsibility local and inspectable.

Conceptually:

```text
Scene
|
+-- Boundary: WindowRoot
|   state:
|     - selectedTab
|     - windowTitle
|
|   nodes:
|     - ToolbarNode
|     - TabGroupNode
|     - StatusBarNode
|
|   +-- Boundary: EditorTab
|   |   state:
|   |     - documentText
|   |     - cursorPosition
|   |
|   |   nodes:
|   |     - TextEditorNode
|   |     - FindPanelNode
|   |
|   +-- Boundary: PreviewTab
|       state:
|         - zoom
|         - renderStatus
|
|       nodes:
|         - PreviewCanvasNode
|         - PreviewToolbarNode
```

Important distinctions:

- `Node` expresses UI meaning.
- `Boundary` is a `Node` plus state ownership and update scope.
- Node-local state is declared on the Node but stored/tracked through the
  attached Boundary owner.
- A child should not casually become the owner of parent-facing state.
- Cross-boundary sharing must be explicit.

This is why `this->state(...)` does not mean "the Node heap-allocates arbitrary
state by itself." It means the Node declares a meaningful local state handle and
the attached Boundary provides the storage/tracker/lifecycle.

## 4. Main State Types

### `State<T>`

`State<T>` is readable state. UI code can read it, and platform projection can
observe it when the logical layer marks it as live state.

Use it for values such as:

- label text
- enabled flags
- selected indexes
- read-only values exposed to children

### `MutableState<T>`

`MutableState<T>` is writable state.

```cpp
loka::core::MutableState<loka::core::String> title(
    loka::core::String::Literal("Hello"));
```

In ordinary UI/DSL code, mutable updates should be done through the correct
owner and inside a `StateTracker` transaction. Do not pass raw mutable state
around just because a value needs to change.

### `EmitterState`

`EmitterState` represents an event rather than a stored value.

Use it for one-shot notifications:

- a button was clicked
- a menu item was selected
- a reload was requested

Keeping events separate from stored values avoids mixing "what is true now" with
"what just happened."

### `NodeState<T>`

`NodeState<T>` is a Node-owned state handle backed by the attached Boundary
owner.

It exists to keep these facts together:

- the state has meaning on this Node or Boundary
- the storage belongs to the active owner
- the tracker/lifecycle are not arbitrary

Use `this->state(...)` for ordinary Node-local state:

```cpp
MyNode(const PropsType &p)
    : Base(p),
      count_(),
      label_()
{
  this->state(this->count_, 0);
  this->state(this->label_, loka::core::String::Literal("Count: 0"));
}
```

Use `declareStates(...)` when a Node has many Node-local states and batching the
declaration makes registration cheaper or clearer. For a small number of local
states, prefer `this->state(...)`.

### Reported facts and requests

The **reported fact + request** pattern separates what a control has committed
from what the application wants it to do. A `Reported<T>` is an app-owned fact
box declared through `state()` or `declareStates()`. Read or observe it through
`.state()`; only the node's reporting seam writes the fact. It has no `set()`
method or mutable-handle conversion. Copies borrow the owner's storage without
extending its lifetime; allocation refusal leaves an invalid handle.

The request box is a `Request<T>` that the app sets and the platform rail
takes. For the caret, `LineCursor::None()` means no request, not a request to
remove the caret. Taking clears the slot before applying the value, clamping it
if needed, and reporting the committed outcome in the fact. A refused request
is consumed but leaves the fact unchanged. One request slot has one consumer;
it is a slot, not a queue.

When the application needs to know what became of a request, declare a
`RequestWithReply<T>` instead. It is a `Request<T>` with a read-only reply box:
`reply()` is a `State<Reply<T>>` whose value is `NO_REPLY` until the rail takes
the request, then `GRANTED` (applied as asked), `CLAMPED` (applied at the
nearest valid position, with the requested and applied values) or `REFUSED`
(with the reason; the fact is unchanged). A reply describes one take: a request
overwritten before it was taken gets no reply, and a request discarded because
the editor's list or slot was rebound gets none either. The reply box costs a
second State; a plain `Request<T>` costs none.

`TextBuffer` owns the document rows, admitted `TextCapacity`, and per-edit
workspace. Query `PlatformContext::queryTextEditorCapacity`, handle decline,
and explicitly clamp the app's desired capacity before `buffer.attach(tracker,
rail, want)`. Successful attachment fixes capacity until owner reclaim; a
second attachment preserves the first. `buffer.lines()` exposes editing and
observation through `TextLines`, with no attach/detach or raw-list conversion.
The editor and file doors borrow the buffer. Byte capacities and columns are
UTF-8 byte counts; columns must lie on code point boundaries. Rows contain
well-formed UTF-8 without CR, LF, or NUL. `EDITOR_NON_ASCII` means the editor
alphabet refused the bytes: malformed sequences and forbidden NUL (which is
itself valid UTF-8). The Classic TextEdit rail still refuses non-ASCII with
the same result.
On read, only a leading UTF-8 byte order mark is removed; a U+FEFF anywhere
else is kept. Saving does not add one.

For `TextEditor`, declare `Reported<LineCursor> cursor` and
`Request<LineCursor> request` (or `RequestWithReply<LineCursor>`) as members of
the app's owning Node or Boundary, initialize both to `LineCursor::None()`
through `this->state(...)`, and keep them and the `TextBuffer` on the same owner tracker,
alive for the editor's lifetime:

```cpp
// In compose, using the app-owned buffer, cursor, and request members:
c << TextEditor(this->buffer, this->cursor).moveCaretTo(this->request);
// In an app action, request a caret on a line in the current list:
this->request.set(LineCursor(this->buffer.lines().at(0).id, 0)); // Requires a nonempty list.
// Read the committed logical caret (not a promise of native selection):
const LineCursor actual = this->cursor.state()->get();
// With a RequestWithReply, observe the outcome of the last take:
if (this->request.reply()->get().kind() == scene::Reply<LineCursor>::REFUSED) { /* ... */ }
```

A request is delivered at the rail's next completed operation: a props update,
attachment, an outer input action, or a retry/deferred operation. Each request
seat in a delivery has two ordinary take opportunities (each may refuse), plus at most one
refusal-only take if follow-up arming fails. Anything still pending stays
in the slot for the next update that applies props; delivery does not drain
requests indefinitely.

Delivery is implemented per rail; the Null, Toolbox, Win32 and macOS rails all
deliver caret requests. A rail that has no consumer for a request kind (a
future request type before its rail lands) leaves the request pending and the
fact unchanged, so an application that must run on such a rail should not
depend on that request for correctness.

Changing the editor's list or request binding, or detaching the editor,
discards the old pending request; it is not replayed on attachment. New
requests must name a line in the current list binding.

Escape hatch: core `State` assignment and `StateBase::asMutableState()` can
still mutate a reported fact. Treat that as dangerous access that bypasses
this app-facing contract.

#### Queued requests

Use `Request<T>` for positional requests whose value determines the end state:
several caret positions posted before delivery can coalesce to the last one.
Use `RequestQueue<T, N>` when every accepted request matters, especially when
its effect accumulates. A command-like type cannot be declared as `Request<T>`;
its declaration requires a queue. Positional values such as `LineCursor` can
also use a queue when each intermediate request matters.

A queue is an app-owned endpoint. Declare it through `state(...)` on the same
owner tracker as the editor's lines and cursor, and keep it alive for the
editor's lifetime. `N` is the number of waiting values, in addition to the
published request; `pending()` counts only those waiting values.

```cpp
// Member of the owning Node or Boundary:
RequestQueue<LineCursor, 4> queue;
// In its state declarations:
this->state(this->queue, LineCursor::None());
// In compose, using the app-owned lines and cursor:
c << TextEditor(this->buffer, this->cursor).moveCaretTo(this->queue);
// In an app action (requires a nonempty list):
if (this->queue.post(LineCursor(this->buffer.lines().at(0).id, 0)) == scene::POST_QUEUE_FULL) {
  // Keep the work with the app and decide when to post it again.
}
```

`post()` returns `POST_ACCEPTED`, `POST_QUEUE_FULL` when no waiting space
remains, or `POST_INVALID` for `None`. A refused post changes nothing.
Each taken post receives one reply, observed through `queue.reply()`, unless
the editor's binding changes while the post is being taken; such a post is
dropped without a reply, like cancelled work. Caret priority can delay
commands indefinitely. Binding changes or detach cancel
pending work without replies or an exact dropped count, so the reply-per-post
promise ends there.

Delivery has two ordinary takes per request seat per settle, each of which may
refuse, plus at most one failed-arm refusal-only take. The rest reaches the next
props apply within the same flush, subject to caret priority; no queue timer
is needed. Requests are consumed on
refusal too, rather than retried until they succeed. The rail-side contract
is in [Request delivery](RequestDeliveryDesign.md#endpoint-and-queue-892).

#### TextEditor page commands

Use an app-owned `RequestQueue<EditorCommand, 4>` for page up/down commands,
declared through the same state door and on the same tracker as `lines`,
`cursor`, and the caret request:

```cpp
// Members of the owning Node or Boundary, alongside lines and cursor:
Request<LineCursor> caret;
RequestQueue<EditorCommand, 4> pages;
// In its state declarations:
this->state(this->caret, LineCursor::None());
this->state(this->pages, EditorCommand::None());
// In compose:
c << TextEditor(this->buffer, this->cursor).moveCaretTo(this->caret).command(this->pages);
// In an app action, with room for both posts:
this->pages.post(EditorCommand(EditorCommand::PAGE_DOWN));
this->pages.post(EditorCommand(EditorCommand::PAGE_DOWN));
```

The two posts request two page moves, rather than coalescing to one. When both
execute, the caret moves two pages, stopping at the document end if necessary.
Use `PAGE_UP` to move the other way. `pages.reply()` tells whether the verb
executed (`GRANTED`) or was refused (`REFUSED`); `cursor` tells where the caret
went. Commands wait for the caret slot to drain; a continuous caret feed delays
them.

Replacing the editor's document list or detaching it cancels pending caret and
page requests; changing only one request binding cancels that binding's work.
Cancellation on document replacement publishes `None` or the next queued value
posted by a cancellation subscriber. Cancelled work receives no reply.

#### Which input has focus

Declare one app-owned `loka::app::Focus<K>` per screen (one per key type if
a screen mixes key types) and give each input a data key. For a BMI form like
[HelloWorld](../example/HelloWorld/), height and weight share a fact keyed by
an enum. Opt the enum into the key mapping in `loka::app`, before using it:

```cpp
enum BmiField { HEIGHT, WEIGHT };
namespace loka { namespace app {
template <> struct FocusKeyTraits<BmiField> : UnsignedFocusKeyTraits<BmiField> {};
} }
```

Keep the fact in the form's owning Node or Boundary, alive for both inputs,
in that same Scene. Using the owner's editable `NodeState<String>`
members (HelloWorld's `MainNode` names them `heightInput_` and
`weightInput_`):

```cpp
// Member declaration:
loka::app::Focus<BmiField> focusedField;
// In the owner's state declarations:
this->state(this->focusedField, HEIGHT); // Initial request; the fact starts at none.
// In compose, with using namespace loka::app:
c.declare(Column()
          << EditText(this->heightInput_).focusedAs(this->focusedField, HEIGHT)
          << EditText(this->weightInput_).focusedAs(this->focusedField, WEIGHT));
// In the application's Enter handler for height, move to weight:
this->focusedField.post(WEIGHT);
// Read the fact, or observe focusedField.state():
const Focused<BmiField> focused = this->focusedField.state()->get();
if (focused.is(HEIGHT)) { /* The height input was reported focused. */ }
if (!focused.is(HEIGHT) && !focused.is(WEIGHT)) { /* Neither input. */ }
```

These are declaration and usage excerpts, not a complete form. The same
`.focusedAs(...)` modifier works on `TextEditor`. Keys must have a lossless
one-word mapping; strings are not focus keys. The unsigned helper above suits
nonnegative enums; integer ids and `ItemId` already have built-in mappings.

Native focus changes are reported after the platform's next completed loop
iteration (on macOS, the next periodic update tick), not synchronously with a
click. Reporting waits while a screen update or an earlier focus report is
still in progress. A move between two inputs sharing a fact is one change,
with no intermediate none. Moving to an input of another fact can show none
between clearing the old fact and setting the new one.

None means no participating input of that fact has focus: another control may
have it, or no control may have it. An inactive window keeps its last value.
Hiding or detaching the focused input reports none, and replacing the screen
passes through none. On Win32, reactivating the window returns keyboard focus
to the previously reported field if it remains attached; macOS likewise
remembers the window's focused field.

Avoid declaring the same fact and key on two inputs, or sharing one fact
between Scenes. Debug builds audit placement at completion and duplicate keys
on publication.
Give initial focus in the declaration; post from handlers. `state(focusedField)`
starts without a request, and `declareStates(...).state(focusedField, HEIGHT)`
uses two rows. A constructor `post()` is refused before both handles materialize.
Repeated posts overwrite the pending key. Delivery happens at completion and
only Null implements the write door in this common + Null stage; production
Toolbox/Win32/macOS writes follow in separate PRs.

An off-screen LazyView row or hidden Show field waits until it appears;
requests do not scroll or activate windows. An observed move to another field
of the same fact cancels that fact's pending request. Native refusal after a
take consumes it. There is no reply, fairness across facts, or automatic wake-up;
on Win32, a post from inside completion can wait for the next message. See
[Focus design](FocusDesign.md#app-posted-focus-960-common--null) for the contract,
including the intended clipped-field rail difference.

### `ObservableList` And `MirroredList`

[`ObservableList<T>`](../common/core/ObservableList.hpp) is a data-only model:
its single `revision()` State publishes a `ListRevision` containing `structure`,
`content`, and `change`. Changes are facts supplied by the data owner; the view
does not compare snapshots to infer a diff, and `change` summarizes the last
successful edit or apply, not a history. Each model item has a list-issued
`ItemId` (16-bit generation and 16-bit sequence), independent of its address or
current index.

`attach(tracker, capacity)` reserves the model's entry and scratch capacity;
the tracker must outlive attachment, and the attachment must outlive its lazy
view. Single edits or `apply(cursor)` publish under the model's tracker guard;
apply validates the complete replayable operation sequence before committing.
Check `ListAttachResult` and `ListEditResult`: allocation, capacity, identity,
index, exhaustion, attachment, and reentrant-edit refusals are explicit results,
and refused edits leave live entries and the revision unchanged.

[`MirroredList<T>`](../common/core/MirroredList.hpp) is a non-copyable working
copy for view-side editing that borrows the model, which must outlive it.
It reserves its working rows at construction and records pending insert/remove/
update/move operations; operation-log pages can still allocate and refuse.
`commit()` applies pending operations to the model, `cancel()` discards them,
and `undo()` removes the last pending operation only while the base revision
still matches; neither cancel nor undo reverses a completed commit.
Check `status()` and each `MirrorResult`, including its underlying model refusal;
a failed commit preserves pending work. Provisional IDs (generation 65535)
returned by the mirror's `insert()` belong to the mirror alone and expire at
commit or cancel: commit remaps only the pending operations internally, so a
provisional ID a caller kept is not turned into a model ID and a later model
edit with it returns `EDIT_ID_NOT_FOUND`. Read the model (or the next revision)
for the list-issued ID after a successful commit.

## 5. Boundary-First Ownership

Mutable state is not "something anyone can touch." In Loka, the normal owner is
a Boundary or a long-lived repository/global owner.

The common routes are:

1. Node-local state backed by the attached Boundary owner.
2. Explicit repository/shared state for long-lived application facts.

Avoid passing raw `MutableState<T>*` across unrelated components as a mutation
channel. It makes the dependency graph flat and hard to debug.

### Choose The Owner Before Passing The State

Choose a parent owner when a value must survive replacement of a child or
keep the whole screen consistent. A window-wide search string or selected item
are examples. Application-wide settings need an owner with application-wide
lifetime. For the shared/local distinction, see the
[ownership patterns](#20-patterns).

A parent can group the inputs its child borrows:

```cpp
struct ChildRefs
{
  loka::core::State<loka::core::String> *title_;
  loka::core::State<bool> *enabled_;
  loka::core::EmitterState *clicked_;
};
```

The child reads the values and emits the event. These references do not transfer
ownership; their owner must outlive their use. If a reference points at a
temporary State while the child remains alive, a working update path does not
make the lifetime safe. Decide whose fact it is and how long it must survive
before deciding where to allocate it.

### `currentBoundary()`

`currentBoundary()` is an owner-side path. It is for code operating on the
Boundary currently being composed.

It is not a general search API.

Use it when the owner needs to access its own Boundary-owned state or services.

### `findBoundary()`

`findBoundary()` is a borrowed direct-parent path.

It should not be treated as sibling traversal, multi-hop lookup, or a hidden
service locator.

Good use:

- a child reads a narrow facade exposed by its direct parent Boundary
- a child observes a parent-owned read-only state

Bad use:

- walking through multiple ancestors to find something convenient
- mutating a parent through an undocumented channel
- making sibling components implicitly depend on each other

## 6. Boundary Props And Shared Access

Parent-to-child data should normally flow through `BoundaryProps` or regular
Props.

If a child needs data owned by a parent, the parent should pass a meaningful
surface:

- a read-only state
- a facade
- a command/event emitter
- immutable props
- a `Held<T>` view when the receiving scope explicitly holds a passive payload

`Held<T>` is not an anonymous smart pointer. Copying its handle does not retain
the payload. A `Boundary` or `Section` acquires an owner slot through
`NodeComposition::hold()`, and that slot is the lifetime edge. A scope outside
the creator's ownership subtree cannot acquire a slot, and a copied view must
not be used after its holding scope or creator landlord is gone. Values shared
across unrelated branches belong in a meaningful common owner, repository, or
immutable global cache instead.

`Held<T>` governs lifetime, not payload mutation authority. It does not make
`T` immutable; mutable operations still need an explicit owner, facade, or
State update path.

`Managed<T>` remains useful inside value plumbing such as String, Blob, and
Image payloads. It is not the normal app-facing answer for state or resource
ownership.

## 7. Dangerous APIs Are Escape Hatches

APIs named `dangerously*` are not normal application APIs.

They exist for framework internals, tests, or exceptional design cases where the
caller is explicitly taking responsibility for ownership and lifecycle.

A new `dangerously*` callsite should be treated as a design event:

- Why is the normal owner path insufficient?
- Who owns the value?
- Who cleans it up?
- What prevents dangling references?
- Can this be expressed as `state()`, `declareStates()`, Props, or a facade?

## 8. `StateTracker`

`StateTracker` records which state changes affect which composition/update paths.

It is the reason Loka can avoid treating the whole UI as one undifferentiated
tree. State updates should be made inside a tracker transaction so the framework
can see what changed and decide what to update.

`NodeState::set()` uses the owner's `WriteSeat`. Inside a rail turn, an eligible idle
owner ledger joins `Operation`: source values and direct observers remain
synchronous, but derived values, the dirty summary, and Scene projection wait
for the turn's settle/apply. Reading an owner-derived value immediately after
`set()` can therefore read the previous value. Multiple collect-time writes
share the tail projection; intermediate Show/Keyed structures are not projected.
Writes during apply or focus completion settle at close and leave their
commit-driven projection pending for the next eligible admission.

Outside a turn, an idle owner's Seat still begins, writes, and ends a transaction
before returning. `StateTrackerGuard` joins the active clock too, regardless of
whether a Seat or guard writes first. It retains begin/end when enrollment is
refused or no clock is active. Its optional callback is not invoked when joined;
observe the State for post-commit work.

`StandaloneTransactionGuard` is the bootstrap bracket for launch-time document
facts and initial visibility. It opens only on an idle ledger that no turn has
enrolled, commits before its owner reads, and never joins a turn that happens to
be active. Window retains a joining ledger; bootstrap uses the bracket on it.
Flow's run bracket and its `onSuccess` state assignment join the active
clock too. Step writes keep source values and direct observers synchronous, but
a following step or `finally` can still read the previous derived value until
the tail. Outside a turn, or when enrollment is refused, the run bracket ends at
PENDING or terminal cleanup before `finally`.
Public resume starts a fresh bracket; an internal flow-success continuation
shares the original bracket without opening another level. Dialog transport
remains unchanged; the App default menu bar is composed once at bootstrap and
has no clock of its own, and a Scene's menu bar follows the Scene's clock.
Cleanup writes do not reopen a closing clock.

**Menus: About and Quit**

Place `EditMenu()` explicitly in a Scene menu bar for Undo, Cut, Copy, Paste,
and Select All. It is an ordinary Edit menu and is not part of
`StandardMenuPresets()`. Standard Edit actions offer to the focused native
editor first; without a target, an optional app binding runs once. Native
refusal or no-op does not run that binding. On macOS, the five verbs go through
the responder chain to the focused native editor, and Edit items are enabled by
validation from the target that would receive the verb, subject to the declared
enabled value. Changes a validator makes to its validation input are not shown
on the installed item. Win32 offers all five verbs to the focused native
TextEditor or EditText, and Select All selects the whole text. On both, Undo
uses the native editor's own undo history; replacing a TextEditor's native text
from the app clears that history today. On Classic, an app built with the
Unicode flavor (`loka_toolbox_unicode(target)`, Mac OS 9.0+ on PowerPC) offers
all five verbs to the focused TextEditor; Undo there stops at the text the app
last set and never goes behind it. The TextEdit builds (68K and the ordinary
PowerPC build) still take the no-target path.

Declare `StandardMenuPresets()` in the App's default menu bar to request About
and Quit, or use `AboutMenu()` / `QuitMenu()` for just one. Classic places About
at the top of the Apple menu and Quit at the end of File, creating File when
absent. Windows shows File > Exit and does not show About yet. macOS places
both in the application menu, About first and Quit last. A declared non-empty
title, including one supplied through title State, wins over the platform's
default word. Ordinary-menu Quit items are not needed and are hidden when the
application Quit is shown.

In ordinary code, prefer RAII guard helpers instead of manually opening and
closing transactions.

The tracker groups writes, remembers dirty state, and settles dependent
recomputation before running deferred side effects for that transaction. Use a
guard around related writes in an owner method. For example, with `count_` and
`label_` declared as local `NodeState` members:

```cpp
loka::core::StateTrackerGuard guard(this->tracker());
this->count_.set(this->count_.get() + 1);
this->label_.set(loka::core::String::Literal("Updated"));
```

Deferred work is useful when an effect should see the settled values rather
than an intermediate write. See
[`StateTrackerGuard.hpp`](../common/core/util/StateTrackerGuard.hpp) and
[`StateTracker.cpp`](../common/core/StateTracker.cpp) for transaction handling.

Future versions should expose better error/result handling for failed or
looping updates so Flow can react to state update failures without relying on
ad-hoc checks.

## 9. Flow

Loka cannot assume `async`/`await`, modern closures, or a garbage-collected task
runtime. `Flow` is the framework-level way to describe multi-step logic while
remaining compatible with old C++ and old platforms.

Use Flow when logic has steps:

- input
- validation
- conversion
- state update
- result emission
- failure handling

For long-lived chains owned by a Node or Boundary, store them in `FlowSlot<T>` or
an equivalent lifecycle-aware slot. Construct a node's slot with `*this` (or pass
that node into an encapsulated holder such as ImageLoadSession). The holder must
be destroyed before its node owner. If the node dies first, Debug asserts;
in release the slot becomes unowned, following holder lifetime with no node
participation. The slot enrolls once and unlinks when it dies. RETIRED disconnects
its current Flow/stream and any replaced Flow still running; reversible DETACH
leaves participation intact. Withdrawal preserves buffers and ownership records until destruction, and never detaches a shared
Flow implementation. A step already on the stack may finish. Attempts to set,
bind, run, or resume through a retired slot are quietly refused in every
configuration: fluent doors do nothing and run doors return false/CANCELED.

There is no default constructor. The testing access header provides an explicit
unowned key for test locals and scenario drivers. The key header itself does
not require TEST_BUILD. Those slots follow holder lifetime and have no retirement
fact or re-arm refusal. Production constructors take a node owner.
One-shot stack Flow usage should stay limited to tests or bounded local operations.

Do not share mutable state between unrelated Flow instances just because several
paths need to update a value. Prefer:

- Flow-owned input state
- dedicated result state
- read-only input state
- `DerivedState`
- emitter adapters
- an explicit owner facade

This keeps update loops and lifecycle relationships visible.

### Make The Procedure Visible

A chain of callbacks can scatter the order of work, error handling, and UI
updates across several places. Flow brings those decisions into one pipeline
so that a reader can follow the procedure as well as the state dependencies.
It is useful for synchronous stages too; its role is to make steps,
conversions, branches, and side effects visible.

Read `Step` as one meaningful operation and `Flow` as the pipeline connecting
operations. `onSuccess` and `onFailure` describe completion handling and, when
configured with a destination step, the next transition. Retry and skip paths
should be explicit in that procedure.

For example, opening a file, decoding its contents, and applying the result to
UI state are distinct stages. Split at those meaningful boundaries. A handler
is often clearer for a single state write; there is no need to wrap every
small operation in a one-step Flow.

### Procedures Without `async` / `await`

A procedure can start work, wait for completion, convert the result, and pass
it to the next stage without a coroutine. A step that cannot finish yet can
return `FLOW_STEP_PENDING`; later completion resumes the flow at the appropriate
step. See [`Flow.hpp`](../common/dsl/flow/Flow.hpp) and the pending/resume cases
in [`FlowDslTests.cpp`](../tests/FlowDslTests.cpp) for the current API.

The application path is:

1. A button or menu emits an event.
2. The event starts the Flow.
3. The Flow performs its stages.
4. The owning application code applies the result to state on the Main Thread.
5. The UI projects that state.

This keeps the UI event handler small while giving multi-stage work an explicit
home. Flow and UI/DSL logic run on the Main Thread. If a platform service does
work elsewhere, its completion must return there before updating application
state; declaring a Flow does not itself move work to a worker thread.

### Keep The Pipeline With Its Owner

Separate building the pipeline from keeping it alive. A builder describes the
steps; a Node member [`FlowSlot<T>`](../common/app/scene/state/FlowSlot.hpp) keeps
the resulting chain with its owner. Its `set()`, `bindTrigger()`, and
`withTracker()` methods configure the held chain. The slot also exposes
`run()`, `runResult()`, `resumeResult()`, and `cancel()`, so ordinary callers do
not need to manage a raw Flow pointer.

This is especially useful when a dialog, callback, or file operation completes
later. The Flow's lifetime must remain part of the Node or Boundary's lifetime.
See the FlowSlot owner-destruction cases in
[`FlowDslTests.cpp`](../tests/FlowDslTests.cpp) for cleanup behavior.

A useful division of responsibility is:

```text
read-only input state
  -> Flow-local parse / validate / convert
  -> Flow result
  -> owner method applies the result to owner state
```

This makes it clear which stage reads a fact and which owner finally changes it.
It also keeps a second Flow from becoming an implicit continuation merely
because it observes the same writable state.

### Reuse Procedures In Scenarios

The same staged approach is useful for repeatable UI scenarios. Drive events,
wait for the relevant update, and check the resulting state or presentation.
The [`Tutorial scenarios`](../tests/scenarios/TutorialScenarios.cpp) provide a
maintained example: Step 4 adds two rows with `Keyed` + `For`, hides and
restores the summary and list, then captures `Items: 2`. This gives tests an
ordered procedure as well as a final assertion.

### `Match()`

The `onFailure` list is already a first-match-wins router: matchers are tried
in declaration order and the first hit handles the error. `Match()` gives that
structure a name for *values*, and lets an arm be either a value handler or a
whole child Flow that the parent awaits.

```cpp
using loka::dsl::Flow;
using loka::dsl::Match;
using loka::dsl::Step;

Flow()
  | Step(STEP_OPEN, OpenAdapter(...))                       // Out = OpenResult
  | Match<OpenResult, Image>(MATCH_OPEN)                    // In = previous Out
      .arm(&IsDecoded,      this, &TakeDecodedImage)        // value arm
      .arm(&NeedsRelease,   this, releaseAndRetryFlow)      // child Flow arm
      .otherwise(&ReportNoImage, this)                      // optional
  | Step(STEP_SHOW, ShowAdapter(...));                      // In = Image
```

- A matcher is `bool (*)(const In &, void *)`; arms are tried in declaration
  order and only the first hit runs. Matching is on the *value*: real failures
  still travel through `onFailure`, so a mismatch and a failure are never the
  same thing.
- A value arm is `StepRunStatus (*)(const In &, Out &, FlowError &, void *)`;
  it may return `FLOW_STEP_PENDING` like any adapter.
- A child Flow arm receives a `FlowChain<ChildIn, ChildOut>`. `ChildOut` must
  be exactly the Match's `Out` (a compile-time check). When `ChildIn` equals
  the Match's `In`, the matched value is fed to the child's first step;
  otherwise the child must supply its first step's `.input(...)` itself.
- `otherwise()` is optional. When no arm matches and there is no
  `otherwise()`, the run fails exactly like an unhandled step failure, so the
  flow-level `onFailure` list still applies.
- `Match` is an ordinary step: it shares the step id space, `resume(id)`, and
  the scenario audit column. While a child arm is pending the parent is
  pending, so the trigger drop rule already protects the child from re-entry;
  `cancel()` on the parent reaches the child and stops it at its next step
  boundary. Match adds no failure atomicity: an arm that ran halfway is not
  rolled back.
- The parent drives the child. External completion resumes the *parent* at
  the Match step id; the child is never resumed on its own.

## 10. Bidirectional Input And Update Loops

Bidirectional UI can accidentally create loops:

1. A control updates state.
2. State projection updates the control.
3. The control emits another change.
4. The same state changes again.

The platform layer guards against this echo when it projects state into a
control, so application code does not add its own re-entrancy flags. Keep
state writes inside tracked transactions and decide which side has authority,
as described below.

For numeric controls, sliders, conversions, or formatted text, prefer explicit
input/result state or a Flow adapter instead of letting two mutable states
blindly write to each other.

When two inputs convert each other's values, decide which input currently has
authority. Keep the text being edited separate from the committed numeric value.
Formatting and floating-point conversion can otherwise send slightly different
values back and forth even when they represent the same quantity.

For continuous inputs, choose an explicit integer-step, fixed-point, or
quantization policy. If floating-point values return to UI state, make the
comparison tolerance explicit. Avoid another `set()` when the displayed result
would not change.

Future work should include better loop detection and state update result APIs.

## 11. First Example: Counter

A counter brings the basic flow together: local state holds the count, an
`EmitterState` receives the button event, a handler updates state, and the UI
reads the result. Follow the current implementation in
[`Step2Node.hpp`](../example/Tutorial/src/Step2Node.hpp).

Read it in this order:

1. The constructor registers `count_` and `countText_` with `this->state(...)`.
2. `declareBindings(BindingToken&)` connects the increment event to its handler.
3. `composeNode()` declares a column containing the text and increment button.
4. The handler increments the count and builds the displayed text from it.

`Text` receives `countText_.state()`, a read-only live input. The button receives
an event emitter. These inputs make the direction of the update visible:
`state -> event -> state update -> UI projection`.

[`Step4Node.hpp`](../example/Tutorial/src/Step4Node.hpp) extends this counter
into a list. One immediate `BindingToken` watch in `declareBindings` projects
the count into its summary and Add-enabled state. At the declared capacity of
100, Add is disabled and
the summary reads `Items: 100 (full)`; the handler also refuses further adds.

For a group of state writes, `StateTrackerGuard` provides a RAII transaction;
see [StateTracker](#8-statetracker). C++98 callback APIs often use a function
pointer plus `void *userData`: a static thunk recovers the object and calls its
method. The tutorial's binding token connects the member method directly.

The base class names describe the ownership shape. `BoundaryNodeFor<MyNode>`
gives the class a Boundary, and `BoundaryPropsFor<MyNode>` supplies its basic
input type. Use custom props when the Boundary needs additional inputs, keeping
parent-provided inputs distinct from the state it owns.

### SmirkyCard: cards in JavaScript (experimental)

SmirkyCard loads cards from `MAIN.JS` — beside the application on Windows and
Classic Mac OS, inside the app bundle at `Contents/Resources/MAIN.JS` on macOS.
Its first card is:

```js
card('first', class {
  constructor() {
    this.script = state('1+1');
    this.result = state('Ready');
  }
  compose() {
    return VStack(
      Markup('<size=18><b>Card One</b></size>', undefined, {align: 'center'}),
      Markup('This Scene is defined in JavaScript. Edit the expression below and run it to explore.',
             undefined, {wrap: 'word'}),
      Markup('<i>A little code, a new idea.</i>', undefined, {align: 'right'}),
      EditText(this.script),
      Button('Run', () => {
        try { this.result.set(String(eval(this.script.get()))); }
        catch (e) { this.result.set('Error: ' + e); }
      }),
      Text(this.result),
      Button('Run JavaScript', () => go('second')),
      Button('Reload MAIN.JS', () => reload()),
      Text(this.error)
    );
  }
});
```

To try it, edit `MAIN.JS`, choose **Run** to evaluate the text in the card, and
choose **Reload MAIN.JS** to load your saved card definitions again.

#### Text styles and markup from JavaScript

Pass a style dictionary to set a whole line's appearance, or use markup to
style individual spans:

```js
Text('A heading', {size: 24, weight: 'bold'})
Markup('<b>Hi</b> <i>there</i>', {size: 18})
```

Markup accepts `<b>…</b>`, `<i>…</i>`, `<size=N>…</size>`, and `\<` for a literal
`<` (write `\\<` inside a JavaScript string). Styles also accept `italic: true`
or `false` and `weight: 'normal'`. Unknown style keys or markup tags reject the
card and show an error through the Reload path. Sizes snap to the nearest of
9, 10, 12, 14, 18, and 24, with ties down: 21 becomes 18.

Both `Text(value, style?, block?)` and `Markup(markup, style?, block?)` accept a
third dictionary for the paragraph: `align` is `'left'`, `'center'`, or `'right'`;
`wrap` is `'none'`, `'word'`, or `'char'`; and `truncation` is `'none'`, `'clip'`, or
`'ellipsis'`. Use `undefined` to skip the style argument. Unknown block keys or
invalid values reject the card. Give paragraphs separate nodes when their
alignment differs:

```js
Markup('<b>A centred title</b>', undefined, {align: 'center'})
```

## 12. Toggle UI Driven By State

Start with the fact that changes: whether details are visible. Keep the event
that changes it separate from the condition that the UI reads. The current
[`Step3Node.hpp`](../example/Tutorial/src/Step3Node.hpp) shows the complete example.

Its constructor registers a boolean state initialized to false. A button emits
the toggle event, and the bound handler negates that state. `Show()` reads the
boolean to control the details branch. The state is the fact, the event is the
trigger, and `Show()` is the structural switch.

Before introducing a larger structural replacement, look for a state-driven
switch that expresses the intent. For the attach/detach policies and their
lifetime effects, see [Show](#show).

### Grow A List With `Keyed` And `For`

Step 4 keeps `Show()` around both the summary and the list. Inside that branch,
`Keyed` watches the item count and declares a `Fragment` containing
`For(...).window(0, count)`. `For` expands only during declaration; it does not
watch the count itself. Each Add retires the old Keyed generation first and
builds all n rows in a new generation. The enclosing Boundary composes once.

The typed `SeatNodes<Nodes<...> >` reservation declares room for the authored
Fragment, 100 Sections, and 100 Text nodes. One named capacity constant also
controls the Add guard and enabled state. This is a bounded resident list,
not a lazy viewport: rows can extend below the window until a later step adds
scrolling. See [`Step4Node.hpp`](../example/Tutorial/src/Step4Node.hpp).

### Reach Every Row With `ScrollView`

[Step 5](../example/Tutorial/src/Step5Node.hpp) wraps Step 4's list in a
`ScrollView`. The outer `VStack` gives the scroll view the remaining height,
so all 100 rows can be reached inside the window. The buttons stay above it,
and `Show` hides and restores both the summary and the scrollable list.

The Boundary declares a viewport fact and lends it to `ScrollView`. The
platform writes the visible area and scroll position; the lesson needs no
extra watch. Step 5 repeats the list code to remain a standalone lesson,
with the same capacity and immediate count projection as Step 4.

[Step 6](../example/Tutorial/src/Step6Node.hpp) moves Add, the count and
Show/Hide into a [Toolbar](#toolbar) band above the list. The label takes the
remaining width and centres its text. `Show` now hides only the `ScrollView`,
so the count stays visible when the map is hidden. The standalone lesson keeps
Step 5's capacity, reservation and viewport fact.

## 13. StdComposition And Boundary

StdComposition is Loka's current standard composition model. It deliberately
keeps the core algorithm small and predictable.

It should not be understood as "the only possible composition algorithm." Loka's
state and boundary model should allow other composition strategies, including
game, media, test, or platform-specific strategies, without making all
composition equal to StdComposition.

The important rule is:

```text
Composition is owned by Boundary.
State tracking is owned by Boundary.
Projection carries the logical result into native controls.
```

### Nested Boundaries

The parent places a child Boundary as a Node; the child owns its internal state
and tracking. Application code in the parent should use the child's declared
inputs and outward results rather than inspect the child's internal nodes to
decide how to update it.

The child reports dirty/layout/paint results for projection. This lets the
surrounding layout respond to a child's changed size without making the parent
application code depend on the reason for that change. See
[`Boundary.hpp`](../common/app/scene/boundary/Boundary.hpp) for the update result
and layout-bounds surface.

For choosing the smallest composition scope, see
[DSL And Composition](#14-dsl-and-composition).

### `Show()`

`Show()` should be understood as an attach/detach mechanism rather than merely
an `if` statement.

Retained attach/detach is the default: a hidden branch is parked, its nodes,
native contexts, and subtree-local state survive, and re-showing brings the
same identity back.

When the condition is a `State<bool>` itself, the `Show()` call can be
omitted: `isVisible << child` expands to exactly `Show(isVisible) << child`,
so both lines below build the same `ShowDefinition` — same retained
semantics, same `PolicyScope` composition, and further children keep
chaining with `<<` as usual. The shorthand applies only when the left
operand is a `State<bool>` reference.

```cpp
<< (Show(*this->detailsVisible_.state()) << this->detailsDefinition_)
<< (*this->detailsVisible_.state() << this->detailsDefinition_)
```

The other policy is explicit: `Show(condition).destroyOnDetach()` declares
that hiding the true arm destroys it. Re-showing constructs fresh descendants
whose local state starts from its initial values.

```cpp
<< (Show(*this->isDialogShown_.state()).destroyOnDetach()
    << OpenFileDialog().result(this->chooserResult_))
```

The policy belongs to that Show's true arm. Nested seats keep their own policy.
The deprecated `PolicyScope` annotation remains supported as the sole branch
root, including its existing `deliverWhileDetached()` behavior. The new Show
modifier adds no runtime node.

Modal nodes such as `OpenFileDialog` want the destroy side: the native dialog
dismisses itself on completion, so there is nothing worth keeping in the
logical subtree. Completion is delivered only through `result` / `onResult`,
and flipping the owning `Show()` condition back to false is the app's job — a
debug assert enforces that at least one completion binding exists.

`SaveFileDialog(defaultName).filterPolicy(FILE_DIALOG_FILTER_ALL_FILES_TEXT)`
returns the same definition type as `OpenFileDialog()` and uses the same
`NodeState<FileChooserResult>` result door. The owned default name is used only
for SAVE; the default filter policy preserves each rail's OPEN behavior.
A `RESULT_FILE` is a selected address: it certifies neither existence nor
writability. Toolbox implements SAVE with StandardPutFile and refuses names
outside its 1–31 byte HFS limit. Default-name suggestions may be empty, must
encode losslessly, and must fit within 31 native bytes.
macOS implements SAVE with NSSavePanel: the text policy suggests `.txt` while
allowing other file types, and the default policy imposes no type restriction.
The panel handles overwrite confirmation; selection does not create or truncate
the destination. Win32 implements SAVE with `GetSaveFileNameW`: it asks before
replacing an existing file, and `FILE_DIALOG_FILTER_ALL_FILES_TEXT` adds a Text
(`*.txt`) filter and appends `.txt` to a name typed without an extension. A
default name Windows cannot use as a file name (a path separator, a reserved
character, a trailing dot or space) completes with an `Error` result without
showing the dialog. Null refuses both purposes. Changing purpose, default name or filter on a
retained dialog abandons an active operation until reattach. Options changed
while detached configure the next presentation.

Use `OpenFileDialog().documentType("Markdown", "md")` or
`SaveFileDialog(name).documentType("Markdown", "md")` to name a document type.
Either setter replaces the previous filter. The dialog copies the label (1–31
bytes of UTF-8, excluding ASCII controls and DEL) and extension (1–8 ASCII
letters or digits, without a dot). A malformed type completes with an error
and shows no chooser on Win32, macOS, and Toolbox. Win32 Open and Save list
Markdown (`*.md`) first and All Files (`*.*`) second for the example above.
Both select Markdown initially. Save uses `md` as the default extension, and
Windows decides which filename to return when the user types an extension.
On macOS, Save suggests the named
extension and allows other extensions. Open lists all files. Loka returns the
path AppKit provides. On Toolbox, a named type leaves Standard File
unchanged: Open lists all files, Save uses the supplied name as its seed, and
the text writer still creates files with Finder type `TEXT` and creator `ttxt`.

Where a chooser lists a named type, it also offers all files. The operating
system determines the filename for a typed extension. Loka returns the path it
receives. The document type is a dialog input only. It does not travel with
the result or select encoding, line endings, or Finder metadata.

The design goal is that memory and lifecycle are visible from the DSL structure.

### `ScrollView(viewport)`

`ScrollView(viewport) << content` scrolls one subtree. The app owns one
`NodeState<Frame>` and lends it to the view; the rail writes the clamped scroll
origin into it. `x` and `y` are the **content** point shown at the seat's
top-left corner, not the seat rect. After the first layout, `width` and
`height` report the visible content size (seat minus scroll bars), in the same
content units; insets do not shrink it. The Null, Toolbox, Win32, macOS and Web rails report it.
`contentInsets(top, bottom)` also keeps the vertical bar clear of those rows at
the viewport edges on Toolbox, Win32 and macOS; it does not move the horizontal bar or
shrink the clip.
Zero width and height mean "not reported yet". The viewport is required. `ScrollView()` does not compile.
With a top inset, initialise the viewport with `ScrollViewProps::topOrigin()` to show the gap
or `Frame(0, 0, 0, 0)` to start with the gap scrolled away.

```cpp
this->state(this->viewport_, loka::core::Frame(0, 0, 0, 0));
c.declare(ScrollView(this->viewport_) << this->imageView(IMAGE_VIEW_SIZE_INTRINSIC));
```

The state is the rail's result channel: layout publishes origin and visible size
on reporting rails; input publishes origin while preserving size. Null has no
maximum clamp. An unchanged fact publishes nothing, so layout settles after a
size change.
The app supplies the initial viewport and requests later moves through `scrollTo`.

The vertical range is the content height. The horizontal range exists only when
content overflows the width it is offered: a declared width (including a
positive-width `Box`), an intrinsic image or a natural row (text inside a natural
row counts through the row). Text, buttons and offer-bound boxes placed
directly in the column are laid out at the offered width and never scroll
sideways.
When the width cannot be known, the view does not scroll sideways at all.

A vertical ScrollView offers its content the viewport height. By default, a
Column passes each child the remaining height when it was offered one. Opt in
with `VStack().naturalHeight()` to offer children height 0 and stack their own
heights plus gaps. Children without a height of their own are 0 or their rail
default: Grid rows overlap, an undeclared RectSurface is 0, and TextEditor is
80 on Toolbox/macOS and 0 on Win32. Declare a height for those children.

The vertical bar is normally present. When inset clearance leaves no track,
Toolbox and Win32 hide their bars and macOS keeps its scroller at zero height. The horizontal bar appears only while there
is a horizontal range. The user's bar and wheel input publishes into the same
`Frame`.

To jump to the last row, declare a `scene::Request<ScrollTarget> scrollTo_`
member, initialise it with `this->state(this->scrollTo_, ScrollTarget::None())`,
compose `ScrollView(this->viewport_).scrollTo(this->scrollTo_)`, and post
`this->scrollTo_.set(ScrollTarget::End())`. End scrolls to the vertical end
available when the request is applied and keeps the current horizontal
position. Later content growth does not trigger another End; post End again
to move to the new bottom.
A view without a vertical axis cannot apply End.

A list of [rows of different heights](#vertical-rows-of-different-heights)
measures its rows only once it knows its width. If the view opens before that
width is known, an End posted while it opens is used up while the list is still
empty, and the view stays at the top. Opening such a list at its last row is not
supported yet.

Use `ScrollTarget::Top()` to expose the top gap or `ScrollTarget::Origin(x, y)`
for a position in content coordinates. If several requests are pending for the
same view, the latest wins. Read the viewport to see where the view landed.
[Scroll targets](../common/app/nodes/nestable/ScrollViewRequests.hpp)

### Vertical rows of different heights

Include `app/nodes/nestable/LazyList.hpp`. Give the component Props an exact
`int lazyHeight(const loka::app::LazyItemOffer &offer) const` member. Compute a
height in 1..SHRT_MAX from the offered width and the fields copied and compared
by the Props. The measurement runs synchronously and must be deterministic and
side-effect free. It can run for an item that has never had a component.

```cpp
c.declare(ScrollView(this->viewport_)
          << LazyList(cards, reservation::SeatNodes<CardNodes>(), maximum)
                 .margin(1).viewport(*this->viewport_.state()));
```

For plain Text, call `offer.queryTextHeight(text, style, block, leafWidth, out)`
inside `lazyHeight`. Share the functions that produce the text and style values
with the component's composition. Subtract horizontal padding from
`offer.width` to get the leaf width. A negative leaf width clamps to zero.
On success, `out` holds the logical vertical advance of that Text leaf at that
width, including any rail-specific minimum or inset. Add the row's own
vertical padding, siblings and gaps to obtain the row height. Keep both widths
within SHRT_MAX and the final height in 1..SHRT_MAX.

The offer and its address are borrowed only for the callback. A refused query
leaves `out` untouched. Later successful queries still write their own answers. Even if the
row returns a fallback or another query has invalid dimensions, a source refusal empties the selection until the next distinct input
change, including a scroll. A resident-only refusal skips child placement until
another Canvas traversal. An eligible immediate delta from a READY predecessor
reads one source row for UPDATE or INSERT and zero for REMOVE. A rebuild reads
up to N rows and reuses any delta sample.

Null, Web, Toolbox, Win32 and macOS support this query. Null's multiline line frames use
`std::vector::reserve`, whose allocation failure cannot be reported as a
refusal. Web measures with the same build its Text leaves use; a refused
canvas service or snapshot allocation declines, but text that cannot lend its
UTF-8 bytes is copied through a `std::string`, whose allocation failure cannot
be reported either. Toolbox borrows the window port and counts wrapped native
lines using the same geometry as Text. A refused native byte table declines the
query. UTF-8 collection uses a temporary `std::string` whose internal allocation
failure cannot be reported. On Windows the query measures at x = 0. At a
fractional window scale (including the default window at 100%), a label's pixel
width depends on where it is placed, so the answer is an estimate near a line
break. Win32 declines when the line table's checked storage refuses allocation.
Win32 cannot report internal allocation failures in the UTF-8 collection string
(`std::string`), the UTF-32 decode buffer, or the joined lines (`std::wstring`).
On macOS the answer is exact. The query uses the label's own off-screen
measurement at the offered width. Each query creates and discards a temporary
text field, so measuring many rows costs time. In a Debug build with half short
labels and half wrapped sentences, one query took about 80 to 100 µs on macOS 26
(2019 Intel MacBook Pro) and about 20 µs on macOS 10.9, so a cold list of 1,000
measured rows spends roughly 20 to 100 ms measuring. The UTF-8 collection string (`std::string`) and the Cocoa string
conversion buffer (`std::vector<char>`) cannot report internal allocation failure.

The seat recipe covers one complete component. Size its positive maximum for the
largest window you intend to display. For viewport height H ≥ 1, minimum row
height h, margin m and N items, the window contains at most
`min(N, 1 + ceil((H - 1) / h) + 2*m)` items. A five-pixel viewport can intersect
three three-pixel rows. Margin defaults to one row per side and applies only to
a nonempty intersection. A demand beyond the maximum asserts in
assertion-enabled builds. In Release the seat refuses that demand and preserves
any installed generation. Reserved list capacity has a separate admission
limit.

Scroll position stays in content coordinates. There is no scroll anchoring:
growing an earlier row shifts the rows below it. The native range follows the
current source extent. During refused replacement the installed generation can
still show its old components and base. Refused retained Props assert in
assertion-enabled builds. In Release the component keeps its old Props and
height. If it cannot supply a valid height at the new width, layout skips that
generation's children and preserves the full bottom.

### A chat list with several component types

Include `app/nodes/nestable/LazyMatch.hpp`. Give each message a
`Kind lazyKind() const` member. It returns a copyable, assignable value whose
`<` result works as a condition (an enum is the usual choice), and it must be a
pure function of the row value. Include the kind, text and other rendering and
height inputs in the row's equality. Each arm supplies component Props with
an allocation-free, callback-free `explicit UserBubble(const Message &)`
constructor (substitute the arm's Props type) and the same `lazyHeight`
contract as LazyList.

```cpp
c.declare(ScrollView(this->viewport_)
          << LazyMatch(messages, ChatSeats(), 35)
                 .arm<UserBubble>(Message::USER)
                 .arm<BotBubble>(Message::BOT)
                 .otherwise<DayHeader>()
                 .margin(2).viewport(*this->viewport_.state()));
```

The first matching arm wins. Use the discriminator's exact type for case
values. You can declare up to eight arms including the optional, terminal
`otherwise`. Without a fallback, an unmatched row anywhere in the source
makes the list extent invalid. Edit a message through the ordinary list
update. A switch between two visible arms replaces the entire window, even
when both arms use the same Props type and height. Every row in that window
loses its local state and focus. Keep anything that must survive in the model.

Declare each arm's component and all its outer-bank descendants in
`ChatSeats`, including multiplicities. The reservation scales their **sum**
by M. There is room for 29 authored leaf descriptors before grouping equal
slot classes. M must be in 1..64 and cover the largest supported viewport
including both margins. At 480 pixels with margin two, rows at least 16 pixels
tall need at most 35 slots. Eight-pixel rows can demand 65 at an unaligned
origin. Increase the minimum height or reduce the supported viewport or margin
to fit. Release preserves the installed window when demand exceeds M.

### `LazyView()` / `LazyColumn()` / `LazyRow()`

A typed per-item node recipe and positive maximum window are required, including
for direct `LazyViewProps` construction. Declare the item node and all of its
Component children; the library adds the generation, Fragment and Canvas.
Recipe and maximum are fixed for a view Boundary lifetime. An incompatible props
value requires a new Boundary; geometry, list and viewport can still change.
The maximum includes margin rows. Selection always publishes its key. Declaring
an oversized window asserts in Debug and refuses in Release before constructing
a generation; it never grows the reservation.


See [LazyList](../example/LazyList/README.md) for a paged card view with content edits, structural edits, and compile-time capacity builds.

Use a lazy list for fixed-size component items backed by an `ObservableList`.
Each item Props type `T` names its `NodeType`, derived from `ComponentNodeWithProps<T>`.
The list and the viewport State belong to the app and must outlive the view.

```cpp
typedef reservation::Nodes<CardNode, 1, reservation::Nodes<StackNode, 1,
    reservation::Nodes<TextNode, 1, reservation::Nodes<ButtonNode, 1> > > > CardNodes;
c.declare(LazyColumn(cards, reservation::SeatNodes<CardNodes>(), 12)
    .cells(200, 20).viewport(*this->viewport_.state()));
```

`LazyRow(cards, reservation::SeatNodes<CardNodes>(), 12)` selects horizontal progression.
Horizontal viewport movement selects the window and leaves residents in absolute
content coordinates; a ScrollView above it translates both axes (#580), so a
horizontal window follows the viewport's `x`.
`.wrap(count)` groups cells
across the other axis. The explicit form is
`LazyView<CardProps>(cards, layout::FixedGrid(200, 20), reservation::SeatNodes<CardNodes>(), 12)`. The helpers also
accept `.margin(rows)`, defaulting to one extra main-axis row on each side. The app writes the viewport rectangle in content coordinates.
An empty initial viewport creates no item controls until the first sized value.

Only the selected window has components and native controls. The window includes
margin rows, so mounted controls need not be exactly the visible intersection.
There are no hidden-item Show seats. An empty viewport selects no items.
Selection is in content coordinates; put the view under ScrollView for scrolling.
ScrollView owns translation, while the view reports the full list extent even
though only a bounded window is resident.

On Toolbox, a resident Column containing only Text and AttributedText leaves can
reuse measured advances when its ScrollView moves. Placement visits the range
covering the previous and new viewport. Changes to unvisited off-screen leaves
may leave the scrollbar total and downstream positions stale until those leaves
enter that range. A changed visited advance triggers a complete repair in the
same layout call, before presentation. Width, ScrollView props, structure and
reattachment invalidate the measured table. Font/style changes must mark the
leaves; visible marked leaves detect changed advances through the same repair
path. Other child kinds keep full placement. Native Win32 and macOS scrolling
continues to use full layout.


A content edit in the window reapplies item Props and refreshes bindings without
re-declaration. Off-window edits are read when a future generation materializes.
A change to `(first, count, structureRevision)` replaces the whole LazyScope
generation, including overlapping items. Item-local state and focus are lost on
window crossings, resizing that changes the window, and structural edits.
An unchanged key retains the generation. Put facts that must survive replacement
in the model. Layout-only props changes also recompute selection and placement.

A refused candidate keeps the old generation at the current scroll offset; a
stale or vacant window is allowed until retry. The next flush retries without a
new scroll. See [declaration seats](KeyedSeatDesign.md#from-agentsmd) for ownership,
retry and cost details.

Give each item's EditText the screen's one focus fact and a key from the
item's model value: an app id, or `ItemId` (which has a built-in key mapping).
Replacing the window retires every item, including the focused item; returning
does not restore focus.
Keep the item's fact and key fixed for its lifetime: content edits do not
change its nested `.focusedAs`; change them through a structural edit. Native
focus behavior on scroll-out and return still awaits runtime verification.

This uncompiled excerpt follows [LazyList's
CardNode](../example/LazyList/src/CardNode.hpp): the item Props names
`NodeType`, and the component declares its children in `composeChildren`.
Constructors, comparison and ordinary text-state setup are omitted; `text_` is
the item's own declared editable state, and `id` comes from the model. The
screen's fact outlives the items; this excerpt uses `using namespace
loka::app`.

```cpp
class EditableCardNode;
struct EditableCardProps : scene::NodePropsBase<EditableCardProps> {
  typedef EditableCardProps TypeTag;
  typedef EditableCardNode NodeType;
  loka::app::Focus<int> *focusedRow;
  int id;
  // Other model fields, constructors and comparison omitted.
};
// In EditableCardNode : scene::ComponentNodeWithProps<EditableCardProps>:
void composeChildren(scene::NodeComposition &c) {
  c.declare(EditText(this->text_)
            .focusedAs(*this->props.focusedRow, this->props.id));
}
```

See [Focus design](FocusDesign.md#lazyview-and-other-seats) for the contract.

A view whose list's reserved capacity exceeds `LOKA_LAZYFLEX_MAX_ITEMS` declares
no items, even if its current size fits. This is a capacity admission contract,
not a performance bound. The old LazyFlex Props/Node/status family is removed.
Viewport and list changes settle through the scene's queued update flush.

Selection is O(1); an unchanged key causes no generation replacement. A changed
key declares and retires O(window count) items; content refresh applies only the
intersection of the changed range with that window. Generic observation and
seat-ledger costs still apply. Canceling pending demand by returning to the
installed key refreshes that retained window in O(window count), recovering
content edits skipped while replacement was pending. Null pins compare N=50 and N=200 with a fixed
viewport; native timing acceptance is separate.

Historical #639 evidence: the old all-N LazyFlex/Show path took about 0.43 s at
25 items, 0.97 s at 100, and 2.5 s at 200 for a steady page flip on the LazyList
example (headless MAME, Macintosh IIx, 8 MB). Those measurements describe that
former implementation and do not establish LazyView timing. #990 PR 3 renews
Toolbox measurements and reviews goldens under the new residency policy.

## 14. DSL And Composition

The normative app-facing conventions live in
[`API_STYLE.md`](API_STYLE.md). This section is their tutorial form.

Loka's DSL declares structure.

It should express application intent:

```cpp
VStack()
    << Text(title.state())
    << Button("Save").onClick(saveEmitter.state());
```

`RibbonControl` (from `app/nodes/controls/Ribbon.hpp`) declares a left-to-right
band of native push buttons. Where the platform can measure a label, each
`RibbonItem` takes the width that label needs; where it cannot, the items
without a width share the remaining width equally. `.width(n)` gives an item a
fixed width on every platform. Items fire borrowed emitters like menu items.

```cpp
RibbonControl()
    << RibbonItem("New").onClick(newEmitter.state())
    << RibbonItem("Open...").onClick(openEmitter.state())
    << RibbonItem("Save As...").onClick(saveAsEmitter.state()).width(120);
```

`RibbonGroup` accepts only `RibbonItem`s and places them above a centered
caption styled `SmallLabel + Secondary`. Items and groups may be mixed in a
`RibbonControl`. A group's natural width is the wider of its item row and its
caption, plus the frame band on both sides. If a rail cannot measure any part, the group takes a shared seat.

```cpp
RibbonControl()
    << (RibbonGroup("File")
        << RibbonItem("New").onClick(newEmitter.state())
        << RibbonItem("Save").onClick(saveEmitter.state()));
```

Prefer chained DSL composition when it keeps the structure visible. Avoid local
temporaries whose only purpose is to assemble a tree in a less readable way.

Use helper functions returning definitions or fragments when you want to inline
structure without creating a new lifecycle boundary.

Use a Boundary when you need:

- independent state ownership
- independent update tracking
- a lifetime boundary
- a meaningful composition scope

### Text Styles

Add character styling to `Text` with `+`. Named styles and sizes merge by
field, so their order does not matter when they set different fields. When two
styles set the same field, the right-hand value wins.

```cpp
Text("Title") + Bold + FontSize<24>()
Text("Note") + Italic + Caption
Text("let x = 1;") + Monospace
```

`Monospace` asks for a fixed-pitch family and is independent of the size, so
`Monospace + FontSize<12>()` keeps both. On Classic Mac OS the family is Monaco,
drawn at 9 when the style declares no size. A rail without a fixed-pitch face
draws the text in its default family.

The supported compile-time sizes are 9, 10, 12, 14, 18, and 24 logical units
(one unit is one pixel on a classic Mac screen; other platforms scale up).
An unsupported size such as `FontSize<11>()` is rejected by the compiler. Use
`SizeOf(value)` for a computed size; it selects the nearest supported size and
chooses the smaller size on a tie.

Wrapping and truncation describe the whole text block and use `BlockStyle`:

```cpp
Text("A long paragraph")
    + Body
    + BlockStyle().wrap(TEXT_WRAP_WORD).truncation(TEXT_TRUNCATION_ELLIPSIS)
```

Horizontal alignment is a block property too. Left is the default; the two
other alignments have names in the `block` namespace, so the call site says
what is aligned (Row and Column align child boxes, which is a different thing):

```cpp
Text("Card One") + Title + block::Centered
Text("a caption") + Italic + block::RightAligned
Text("x") + BlockStyle().align(TEXT_ALIGN_CENTER)   // the same, spelled out
```

For live character styling, pass a borrowed `State<TextStyle>*`. The current
state value is merged over the constant character style, and a change requests
layout without rebuilding the node:

```cpp
Text("Status") + Bold + styleState.state()
```

Character and block styles are separate families. They can both be applied to
`Text`, but they cannot be merged with each other or applied to unrelated nodes.

### Styled String Values

Include `app/style/AttributedString.hpp` to build immutable `AttributedString`
values with `Styled("word", Bold)`. Concatenate values with `+`:

```cpp
Styled("Name: ", Bold) + Styled("Loka", Italic)
```

For building a line from tokenizer output, use `AttributedString::Builder builder(10)`
then call `builder.append(text, style)` for each contribution and `builder.build()`
to obtain the immutable value. The hint reserves room; the builder grows if needed.
A sufficient hint uses one segment allocation and one shared ownership allocation.
Check every append result: allocation refusal preserves the successful prefix,
which can still be built or extended after a growth failure. Check the built value's
`valid()` too, since initial allocation can fail. Building an empty ready builder
returns a valid empty value. Building consumes the builder; use a new one for the
next line. Keep `Styled(...) + Styled(...)` for short compositions and style folding.

Styles always win on the right: `FontSize<24>() + Styled("a", FontSize<12>())`
keeps size 12, while `Styled("a", FontSize<12>()) + FontSize<24>()` produces
size 24. The left style supplies defaults; the right style overrides every
segment. `BlockStyle` and plain `String` cannot be added to an attributed value.

Equality compares styled content, so `Styled("ab", Bold)` equals
`Styled("a", Bold) + Styled("b", Bold)`. `compare()` orders that content for
value comparisons. Check `valid()` before publishing a newly built value to
State: failure to allocate its segment storage or shared ownership returns an
invalid value. String construction keeps its own allocation contract. A default
value is valid and empty; an invalid value is also empty, so `empty()` alone
does not detect failure. Equal rebuilt values do not trigger State changes.

Include `app/nodes/AttributedText.hpp` to display a styled value with
`AttributedText(value)`, which owns its constant content, or
`AttributedText(state)`, which borrows a `State<AttributedString>*` and follows
its changes. Add wrapping or truncation with `+ BlockStyle`, for example
`AttributedText(value) + BlockStyle().wrap(TEXT_WRAP_WORD)`. Wrapping follows
the combined text; splitting the same styled content into more segments does
not change its layout.

Fold character styles into the value before passing it to `AttributedText`;
the node has no separate character-style input. An invalid value displays as empty on every rail.
Every rail draws it: Toolbox, Win32 and Web run by run, macOS as one attributed
line, and the Null rail deterministically for the
headless suite. Every rail wraps the combined text, never one segment at a
time, but the wrap positions are the rail's: Toolbox, Win32 and Null break at
ASCII spaces and tabs through the shared breaker (also used by Web), while macOS lets AppKit
choose its word breaks, so hyphens and non-Latin scripts can wrap differently
across rails.

Web shapes each run separately: style or link boundaries can break kerning, ligatures,
combining sequences and Arabic joining. Wrapping still follows the combined
text. ELLIPSIS displays only the first logical line, clipped at the edge of
the text, without drawing an ellipsis glyph. Links do not activate. Fixed Grid cells
can be overrun by tall content; aligned Rows use a default single-line height
estimate and cannot reliably center taller attributed content. The DOM is a
visual projection: hard/soft breaks, empty lines and truncated suffixes are not
represented as source text. Source-faithful copy, selection and accessibility
reading order are not promised.

On Win32, pressing and releasing over the same link run activates it: the
app's `activatedLink` box receives the target. Links have no hover or pressed
look. A modal or another window taking the mouse cancels a pending press.

On macOS, press and release over the same link run to activate it. Links have
no hover or pressed appearance. A double click activates twice. Control-click
does not activate. If a release is lost and AppKit later sends a release
to the text without its press, it can still activate the same link under the pointer in the window
where the button was released. It never activates a different link.

Toolbox delivers on release on the same link run. The release point is the
cursor when the app processes the click (queued clicks may land elsewhere).
A linked text owns clicks on its whole visible area; plain labels above it
pass through, while native controls and shields refuse. There is no pressed
look. Web link activation follows in separate work.

On Win32, plain `Text` with wrap=NONE, CLIP truncation, and CENTER/RIGHT alignment
can wrap overflowing words inside its one-line-high native control; ellipsis uses
the native single-line mode and takes precedence over wrapping. Wrapped plain
Text uses the shared breaker for WORD and CHAR and publishes its generated LF
separators in the native control text. Left-aligned generated lines cannot
re-break. CENTER/RIGHT have no native no-wrap variant: tabs (measured as a glyph
by the breaker, expanded by STATIC) and retained trailing spaces may shift a
line, and the native control may re-break a generated CENTER/RIGHT line that
lands within a pixel of the width. Prefer LEFT alignment for wrapped text
whose exact line breaks matter.

### `Section()` And Tagged Siblings

[`Section(k)`](../common/app/nodes/nestable/BoundarySection.hpp) groups children
in a named state-owning scope inside the enclosing Boundary. Its required,
non-zero key identifies the Section among its immediate siblings.

**A sibling list containing a Section must be fully tagged**, with unique,
non-zero tags. This also applies to the Sections emitted by `For()`. An
anonymous `Text` or `Button` beside them prevents keyed reconciliation of the
whole sibling list and loses its retained state; debug builds assert when the
composition is completed.

Give the other sibling a tag, for example
`Column() << Text("Items").tag(1) << For(100, items, factory)`.
Or group the generated items with `Section(k) << For(...)`, for example
`Column() << Text("Items").tag(1) << (Section(2) << For(100, items, factory))`.
The wrapper gives the list one identity at the outer level; its outer siblings
still need tags. Tags inside the Section are local to its own child list.

### `For()` Or A Lazy List

Use [`For()`](../common/app/nodes/nestable/For.hpp) for a fixed set of items
whose declared children should all materialize: it expands once into owned
Section definitions when appended to its parent. Its `.window(first, count)`
selects a range at declaration time; it does not observe a moving viewport.
Use `LazyColumn()` / `LazyRow()` for an `ObservableList` whose native controls
should exist only within the viewport.

There are three forms:

- `For(base, items)` takes a `Vector<Item>` of Component Props whose `NodeType`
  names the component class; the default factory returns `scene::Component(item)`.
- `For(base, items, factory)` takes a `Vector<Item>` and a C++98 functor returning
  a child Definition. It is called as `factory(item, index)`, with the item as
  `const Item &` and its zero-based index as `std::size_t`.
- `For(base, arrayItems, factory)` accepts a fixed C++ array and deduces its
  length. The item model needs no heap allocation; the generated definitions
  still allocate. This form requires the factory argument.

`base` is required and must be in `1..65535`. Each Section tag is `base` plus
the key expression's integer result, defaulting to `loka::dsl::Index()`.
Final tags must also be in `1..65535`, unique among siblings. Keep the items
alive until the builder is appended to its parent; use the builder as a
compose-time temporary, not a stored view of a changing list.

The [MineSweeper board](../example/MineSweeper/src/MainNode.hpp) uses a fixed
array and `MineCellFactory`. Here is a smaller label list using the Vector +
functor form, following [the For tests](../tests/ForTests.cpp):

```cpp
struct Item
{
    int id;
    const char *label;
};

struct LabelFactory
{
    loka::app::TextDefinition operator()(const Item &item, std::size_t) const
    {
        return loka::app::Text(item.label);
    }
};
```

Inside `composeNode`, with `c` as its `NodeComposition` argument:

```cpp
using namespace loka::app;
loka::Vector<Item> items;
const Item a = {1, "a"};
const Item b = {2, "b"};
const Item cItem = {3, "c"};
items.push_back(a);
items.push_back(b);
items.push_back(cItem);
c.declare(Column() << For(100, items, LabelFactory()));
```

To derive identity from `Item::id`, replace the last line with the Stream Lite
member expression below. The builder's `slot` represents the current item:

```cpp
typedef ForBuilder<Item, LabelFactory,
    loka::dsl::Expr<int, loka::dsl::IndexExpr> > ItemBuilder;
ItemBuilder list = For(100, items, LabelFactory());
c.declare(Column() << list.key(list.slot.member<int, &Item::id>()));
```

When Section children are reconciled from `[a, b, c]` to `[a, c]`, these derived
tags are `[101, 102, 103]` then `[101, 103]`: `c` keeps its seat and Section
state, while `b` retires. Default positional keys instead produce
`[100, 101, 102]` then `[100, 101]`: `c`'s old seat retires and `c` takes the seat
formerly used by `b`, so state follows the position rather than the item.
This describes matching Sections within a surviving scope. `For()` does not
observe edits to `items`, and changing a [`Keyed` key](../common/app/nodes/nestable/Keyed.hpp)
replaces the entire generation, including its Sections and their state,
regardless of these item keys.

Think of a Ferris wheel: M gondolas are the logical item seats, the visible arc
holds native controls, and the queue is the model supplying item values.
Moving the window writes viewport State and flips visibility seats; it does
not recompose the Boundary. Replacing the whole structure uses a Keyed /
LazyScope generation replacement; the kernel has no recompose door.

### Props And Definitions

`Props` is the full API surface. `Definition` setters are shorthand for common
DSL callsites.

Read Props as the Node's public inputs: the live state it reads, events it uses,
constant settings, and references needed to construct it. That surface shows
what the child needs and how much it depends on its parent.

Do not duplicate every field as a shorthand setter. For uncommon or advanced
fields, construct `Props` explicitly.

Constant props and live state must stay distinct:

- constant text should be owned by props/definition storage
- live text should be passed as `State<T>*`
- platform code should bind only values that the logical layer classified as
  live state

This avoids turning every literal into a global or shared `State<T>`. Fixed
menu items and unchanging configuration also belong in Props or Definitions;
only inputs that actually change need live State.

### Box Width And Height

`Box().width(300)` sets the content offer to 300 minus the Box's padding under
any parent. It does not change the width of an enclosing Grid cell, ZStack unit,
or viewport; a Box wider than its parent overflows.
`Box().height(40)` independently fixes the content height offer to 40 minus
padding and the result Y to its origin plus 40, without clipping content.
Inside `Row().alignVertical(...)`, a Box's fixed height joins the row's
alignment measurement, and the row ends at the larger of that measurement and
its lowest child on every rail.
`height(int)` preserves both the constant width and any borrowed live width.
A positive stored height stays fixed even when a live width becomes zero or
negative. Without a positive height, height stays content-driven.
`width(State<int>*)` borrows a live width; `width(int)` clears that borrow. Nonpositive widths mean no fixed width; positive values above
`SHRT_MAX` saturate before narrowing. `size(short, short)` is unchanged.

Reset the live width with a typed null (`width(static_cast<State<int>*>(0))`);
`width(0)` clears the fixed width; `height(0)` clears the fixed height and leaves
width alone. Heights also normalize nonpositive values to zero and saturate
above `SHRT_MAX`. For `width`, zero-valued `short` and `false` also select
the integer overload; `0L`, `0U`, and typical `NULL` definitions are ambiguous.

`ClipBox()` is the usual spelling for a box whose job is clipping. It is shorthand
for `Box().clipChildren()`: the same Box, with the same modifiers and the same
fixed-at-creation rule. For example:

```cpp
ClipBox().height(240) << ImageView().image(this->photo_.state());
```

To show a picture shipped with the app, write `ImageView().file("Pictures/map.png").size(240, 160)`.
Use one file name or one folder and a file name, separated by `/`. Empty names, `.`, `..`,
backslashes and colons are refused. You can also pass a `File` directly. Supported image
formats depend on the target. Web accepts PNG, GIF and baseline or progressive JPEG
headers. A failed load keeps the previous picture, or leaves the view
empty on its first load. Hiding the picture with `Show` drops it. Showing it again reads the file anew.

On Web, put read-only files in the app's `assets/` folder. For example,
`ImageView().file("Pictures/map.png")` opens `assets/Pictures/map.png`.
Previews also include files from `previews/assets/` under the same names.
Give preview-only files names distinct from the app's files.
Web file names use ASCII letters, digits, spaces, `.`, `_`, `-` and `@`; the build stops
and names the file otherwise. These files cannot be saved over.

SmirkyCard's JavaScript has `ClipBox(child, options?)` with the same options as its `Box`.

`Box().clipChildren()` and `Card().clipChildren()` request clipping of children
at the container's own rect. A clip box reports no width larger than a positive
width offer; a nonpositive offer is unconstrained and keeps its natural width.
Toolbox, macOS and Win32 clip. On Win32, a clip box whose width is neither
declared nor offered gets width 0, so its content is hidden; Toolbox and macOS
leave the right edge unclipped instead.
On macOS the system draws focus rings, so a focused control's ring can extend
past a clip box's edge; a ScrollView's edge cuts it.
On Win32 a control inside a clip box is cut at the box's edge, including a
focused Button's focus cue. At 125% and 150% display scaling, a control inside
a Win32 clip box lands on the same device pixel as inside a ZStack unit.

The clip flag is fixed when the box or card is created, on every platform.
Applying new properties to the same box updates the other properties and keeps
its original clip flag. To switch clipping on or off, declare separate `Match`
or `Show` arms, or re-declare under `Keyed`, so each new box has its own flag:

```cpp
MatchDefinition<Fold> photo = Match(*this->fold_.state());
photo.arm(FOLD_COLLAPSED, Card().clipChildren() << ImageView().image(this->photo_.state()))
    .otherwise(Card() << ImageView().image(this->photo_.state()));
```

### Toolbar

`Toolbar` is a closed Row with three item kinds: constant-title buttons
(`ToolbarItem("Add", emitter)`), empty seats (`ToolbarItem::flexibleSpace()`
or `ToolbarItem::fixedSpace(width)`), and labels (`ToolbarItem::label(title)`).
The title of a label may be a constant or a borrowed `State<String>*`.
Buttons use natural widths; labels take the remaining width and centre their
text, truncating with an ellipsis when necessary. No flexible spaces are needed
around a label: adding them shares the remaining width with the label instead.

```cpp
Toolbar()
    << ToolbarItem("Add item", &this->addItemEvent_).enabled(this->canAdd_.state())
    << ToolbarItem::label(this->itemSummary_.state())
    << ToolbarItem("Show/Hide map", &this->toggleSummaryEvent_)
```

The label's width does not depend on its text, so changing the summary from
"Items: 3" to "Items: 100 (full)" keeps every seat where it was.

Use `.enabled(state)` on buttons and `.shown(*condition)` to switch between
constant-title buttons. Hidden buttons take no seat or gap. Switching replaces
the native control, so keyboard focus is not carried. Labels accept text styles
such as `+ Title`, but not block styles; their one-line alignment and truncation
are fixed. Items and labels support `TEST_ID`.

Toolbar draws nothing. Put ground, lines and padding in the application's Box
and window. Label input must contain no CR/LF; this is not checked.
Toolbox examines only the first 255 native bytes, so text beyond that
limit may be omitted without an ellipsis. An empty space is as tall as an empty
Box, so a band holding only a small label and spaces can be taller than the label.

### Row And Column Natural Size

- `Row().naturalWidth()` seats undeclared-width children at their natural width
  instead of sharing the offered width.
- `VStack().naturalHeight()` offers children height 0 instead of the remaining
  height, so the Column reports their summed heights plus gaps.

These opt-ins belong to the fixed-axis definitions, not the live-axis `Stack`.

`Spacer()` is for Rows and holds no children (adding one is a compile error).
In a natural-width Row, it shares the space left by sized children with other
children that have no natural width, taking zero when nothing is left. In a
shared Row, it takes an equal share with the other children without declared
widths. It is as tall as an empty Box.

### macOS Window Placement

A declared window frame opens inside the work area of the primary display,
native chrome included. On macOS the primary display is the one with the menu
bar, whichever display currently has focus. Window coordinates always use that
display: x from its left edge and y downward from the top of its visible area,
so a window on another display reports coordinates in the same space.

When the app writes a new frame later, the window is kept inside the display
the new frame overlaps most, so an app can move a window to another display. A
frame that overlaps no display is placed on the menu-bar display. (Windows
picks the nearest monitor in that case.)

Writing a window's reported frame back leaves the window where it is, as long
as the window lies fully inside one display's visible area and its size has not
been changed by the user to a value between layout units. A window on a display
to the left of or above the menu-bar display reports a negative coordinate,
which a frame treats as unspecified (`Frame::hasPosition()` is false).

### Spacing: Gaps, Padding, And The Window Margin

Use `gap(...)` on `VStack`, `HStack`, `Stack`, or `Box` for the space between
adjacent children. A hidden `Show` occupies no space and adds no gap.
Use `Box().padding(...)` for space inside the box around its content.
Use `WindowProps::contentMargin(...)` to lay the window's root inside a margin
on every side. The window margin is a construction-time value.

These properties accept [`layout::LayoutGap`](../common/app/layout/LayoutGap.hpp):
`LayoutGap::unspecified()` (also the default-constructed value) selects the
property's rail default; `LayoutGap::of(0)` makes the boxes touch;
`LayoutGap::of(n)` gives `n` units, for `n` from zero through `SHRT_MAX`.
The units are the rail's layout units.
The integer overloads `gap(n)`, `padding(n)`, and `contentMargin(n)` mean
`LayoutGap::of(n)`.

`StandardWindowMargin()` selects the rail's standard outer margin, even if the
window has a different explicit margin. An unspecified window `contentMargin`
uses that standard margin; `contentMargin(0)` lets the root reach the window
edges. The current rail defaults live in
[ToolboxLayoutMetrics.hpp](../apple/toolbox/src/ToolboxLayoutMetrics.hpp),
[Win32SceneLayout.hpp](../win32/src/Win32SceneLayout.hpp), and
[MacSceneLayout.hpp](../apple/macos/src/MacSceneLayout.hpp);
Null defines its own in [NullScenePlatformController.cpp](../tests/platform/null/NullScenePlatformController.cpp).

HelloWorld lets its `ScrollView` reach the window edges, then pads the scroll
content with the standard margin. This keeps content the standard distance
from the window edge and from the scroll bar. These excerpts come from
[`productionWindowProps`](../example/HelloWorld/src/MyAppConfig.hpp) and
[`MainNode.cpp`](../example/HelloWorld/src/MainNode.cpp):

```cpp
WindowProps productionWindowProps(const loka::app::scene::NodeDefinitionBase &scene) const
{
    return WindowProps()
        .frame(50, 50, 420, 330)
        .contentMargin(0)
        .scene(scene)
        .title("LokaSample")
        .visible(true);
}

// ... inside MainNode::composeNode:
ScrollView mainPanels = ScrollView(this->viewport_)
    << (Box().padding(StandardWindowMargin())
        << (Stack(this->axis_.state())
            << this->mainLeftPanel()
            // ... MainRightPanel and test IDs omitted
        ));
```

[SimpleText](../example/SimpleText/src/MainNode.hpp) also removes the window
margin in [its window props](../example/SimpleText/src/MyAppConfig.hpp), so
the editor reaches the window edges. The ribbon band and the optional error
row share one box that keeps the standard margin around them and between
them:

```cpp
// ... inside documentWindow:
return WindowProps()
    .frame(16 + offset, 16 + offset, 480, 320)
    .contentMargin(0)
    // ... scene omitted
    .visible(true);

// ... inside MainNode::composeNode:
VStack().gap(0)
    << (Box().padding(StandardWindowMargin()).gap(StandardWindowMargin())
        << (RibbonControl()
            // ... ribbon groups and items omitted
        )
        << (Show(errorVisible) << Text(this->error_.state())))
    << TextEditor(this->buffer_, this->cursor_);
    // ... caret request and test IDs omitted
```

See [ScrollView design](ScrollViewDesign.md) for how
scroll bars meet the window edge on each rail.

### Stacking: ZStack

A ZStack's first child is the ground (live content). Each later child forms a unit, a
full-width opaque band with the seat's width and that child's laid-out height. Units
sit above the ground and earlier units in composition order, with one native
window/view per unit on Win32/macOS and a painted band on Toolbox. `ZStack(scrollView, Row(toolbar))` keeps the toolbar subtree
together. Place units only over non-reactive regions, such as a ScrollView's
inset gap or modal dimming; the framework does not check placement. A transparent
later child is unsupported. On Win32, stacking order makes Tab visit a unit before
every earlier sibling under the same native parent, including siblings outside
the ZStack. A ScrollView or a nested ZStack inside a unit lays out nothing today.

Win32, macOS, and Toolbox use opaque units by default. Toolbox has the 2b hit shield:
a press on a unit's empty area stops there and leaves focus unchanged; controls
inside it and later units take precedence in render order. On Win32 and macOS, a
mouse wheel that starts over a unit does not scroll a ScrollView beneath it; a
ScrollView around the whole ZStack still scrolls. On Win32, a wheel that Windows
delivers to a focused control inside the ScrollView beneath still scrolls it (see
[ScrollView design](ScrollViewDesign.md#wheel-targeting-and-the-unit-shield-1500)). A unit's own live control must lie
entirely inside it (a partly contained own editor is unspecified), partial overlaps
are repaired on the overlap, and fully covered ground or earlier-unit controls
are outside the contract and get no repair, leaving selection highlight,
TEActivate/TEDeactivate paint, and TrackControl hilite on screen until an unrelated
repaint presents the unit area. On macOS, units are ordered relative to their own
ZStack only; later siblings or another ZStack's units in the same parent may sit above them, with
geometry keeping their seats apart. On Toolbox, Tab and Shift-Tab move between the visible EditText fields from
top to bottom and left to right, wrap at the ends, and select the text of the field they land on; a TextEditor
is not part of that loop (see [Toolbox Tab traversal](FocusDesign.md#toolbox-tab-traversal-1461)).
On macOS, Tab order is AppKit's default key-view loop and does not follow
stacking order.

`ZStack().expStaticBlurUnit()` is experimental. Its first unit (second
child) shows a blur of the wrapped ground as it was when the unit appeared.
On every rail its band fills the ground child's laid-out height, or its own
height when taller; its child keeps its natural size at the band's top-left.
A zero-height unit stays collapsed, so a hidden `Show` leaves no backdrop.
On Toolbox that picture stays frozen while the unit is shown; macOS 10.10 and
newer uses the live blur effect, and Win32 uses window ground. Earlier macOS
versions keep a photo as described below. Later units use window ground.
Toolbox keeps at most one snapshot per window, for its first static-blur unit;
other static-blur units use window ground. On 68K Macs the picture is a mosaic
of 8-pixel squares; native PowerPC applications show a smooth blur.

On Toolbox, StaticBlur may be placed over content that changes. It captures
when it appears: the first time a full redraw of its area is possible at that
position and size. An OS update that redraws the unit's whole area, for example
after the window is resized, is also a capture opportunity, not a promise.
Before that first capture it shows window ground. The picture does not follow
later changes beneath it. To refresh it, hide and show it again; capture is
still not guaranteed, for example when another window covers part of it.
Capture requires 32-bit QuickDraw, an FPU, and a unit contained within one
screen of at least 8-bit depth. A unit off one screen paints window ground.
Pixels not visible at capture are captured white, including those hidden by
other windows or by window parts such as the size box. Position or size changes
allow a new capture at the next full redraw of that area. A ZStack rebuilt at
the same address with the same rectangle in one pass keeps the old picture.
Allocation or capture failure leaves window ground for that lifetime.

On Toolbox, a press on the unit stops there (the 2b shield), but a field or
control the unit covers still takes keys and Tab, its caret still blinks, and
its direct repaints can draw over the unit (#1498), so avoid placing a
static-blur unit over editable text. Static blur does not provide modal input
behavior.

`ZStack().expBlurUnit()` is experimental: the first unit (second child) shows
a blur of the content beneath it where the rail supports it. Later units keep
the window ground. Eligibility follows composition
index for the ZStack identity: hiding the first unit or giving it zero height
does not promote a later one. macOS uses a bottom `NSVisualEffectView` on
10.10 and newer (within-window blending, following window activity): titlebar
material on 10.10–10.13 and HUD material from 10.14. Before 10.10, both
experimental blur units show a blurred photo of the content beneath, as
described below. Toolbox shows a blur of the content beneath for the window's
first blurred unit: the first blurred ZStack's first unit in layout order. On
68K Macs it is a mosaic of 4-pixel squares; native PowerPC applications show a
smooth blur. Other blurred ZStacks' first units show milk frost; later units in
any ZStack keep window ground. Both the picture and milk frost have a grey
bottom hairline when the unit's bottom edge is visible. It needs 32-bit
QuickDraw, an FPU, and a unit entirely on one screen of 256 colours or more;
otherwise it keeps window ground. On 16/32-bit screens it still computes in 256
colours, so it bands. Non-main screens are unverified. The other rails keep the
window ground.

On Toolbox, for that unit, a redraw covering its whole visible area is an
opportunity to capture the content beneath it again: Loka's full redraws,
redraws of damage that touches the unit (Loka widens such damage to the whole
unit), and OS updates that redraw the whole unit. Capture can be unavailable or
fail. After a failed capture, that position and size shows milk frost on
redraws that erase it first, or window ground otherwise, until its position or
size changes.

On Toolbox, an older picture can remain when an update does not redraw the
whole unit, when a clip allocation fails, or when layout moves the unit during
a redraw. Pixels hidden by other windows at capture are white until the next
capture. A covered control can still draw directly over the unit, including its
caret and selection (#1498). The visible result may be an older picture, no
picture yet because capture has not been possible, or capture off for this
position and size after a failed capture. Without a picture, an erasing redraw
shows milk frost and other redraws show window ground. No future capture is
promised. If the screen palette changes, existing frost keeps its old screen
indices until the unit repaints. Popup direct repaints erase white; Card
shadows and Control Manager hide/move erases remain limitations. EditText
paints its own white field interior.

On macOS 10.4–10.9, a photo is taken only during an on-screen redraw in
which one drawing rectangle covers the unit's whole visible area. The band
retakes its photo at each such redraw; the static unit keeps its first photo
until it is hidden and shown again, or a changed visible rectangle or position
is observed during placement or drawing. Ancestor clipping and scrolling can
change which part of the unit is visible. Before a photo exists, the unit shows
a frosted ground: a light sheen and a hairline. Neither unit requests a redraw
to obtain a photo. macOS 10.7 and 10.8 are unverified and use this same path.

When the ZStack's first child is a ScrollView, the band's photo follows each
scroll step of the content beneath it, as long as the ScrollView covers the
whole visible band; a ground that covers only part of the band leaves the
photo at its last whole-band capture. Other changes beneath the band—an image
loading, text changing, a control redrawing, or a partial exposure—still wait
for the next redraw that covers the whole visible band. The static unit keeps
its first photo under the lifetime rules above.

| Change or drawing condition | What appears on macOS 10.4–10.9 |
|---|---|
| Caret blink or content change that does not redraw the unit | The old photo stays. |
| Partial exposure or several drawing rectangles, none covering the whole visible area | The old photo is replayed; no new photo is taken. |
| Resize or movement observed during placement or drawing | The old photo is dropped. Frost appears until a qualifying full redraw. |
| Ancestor clipping or scrolling changes the observed visible rectangle | The old photo is dropped; a full redraw of the new visible area can take a new photo, including for the static unit. An empty visible area does not change the saved photo. |
| Capture failure | Frost remains until an observed geometry change or a new appearance permits another attempt. |
| Transparency is disabled or the unit has its own layer | No new photo is taken; an existing photo is still replayed. |
| Offscreen drawing, such as caching or printing | An existing photo is replayed at its saved position, otherwise frost; the saved photo's lifetime is unchanged. |

An ancestor hiding and restoring the unit without an intervening placement or
draw is not an observed geometry change. A qualifying redraw is not guaranteed,
even after a resize ends. If replay itself fails, that draw shows frost and
keeps the photo for a later attempt.

The macOS unit ground is chosen when the ZStack is first projected, including
when no upper unit exists yet. Retained props changes keep that choice for
existing and future units; lifecycle-audit builds assert on a changed ground.
To switch grounds, declare the ZStack in a Show/Match arm or Keyed so it gets
a new identity.

### Fixed-Cell Layout

`Canvas` places ordinary composition children in fixed cells, in declaration
order. Its constant props select an axis, cell extents, and wrapping count;
its borrowed `State<Frame>*` viewport is the only live input. The viewport's
owner controls its content-space origin and size. Canvas owns no State and
performs no scrolling.

```cpp
Canvas(80, 20, this->viewport_.state()).wrap(3)
    << firstItem << secondItem << thirdItem;
```

`STACK_AXIS_COLUMN` (the default) fills columns before advancing down;
`STACK_AXIS_ROW` mirrors this by filling rows before advancing right.
Placement subtracts the viewport origin in int coordinates before narrowing
and adds the parent layout origin. The far-edge row is included even when it
just touches the viewport. Children outside the candidate rows are not laid
out; within those rows, the cross-axis intersection is also checked. This is
a placement container, not a native visibility or clipping owner. Previously
placed native children are not hidden or detached by changing the viewport.

The reported extent is the full content height, not the viewport height.
`CanvasNode::layoutStatus()` reports invalid inputs or coordinate range
refusals for the latest attempted layout; checks remain active in release
builds. The linked composition cursor costs O(first index) to reach the visible
range, then O(candidate children), with no full child measurement pass.

## 15. Events And Updates

Prefer `deferBind` for UI projection and lazy updates. Use `bind` only when
immediate recompute is required.

State updates should be treated as transactions. A mutation should not be a
random write to a widely shared object. It should have:

- a clear owner
- a clear transaction/update context
- a clear projection path

## 16. Platform Projection

The rail completion lifetime contract is documented in
[Controller borrow interval](RequestDeliveryDesign.md#platform-operation-interval-968):
completion owners borrow their nodes under the Window-owned controller's scope.

The logical UI is the truth. Platform code projects it into native objects.

The same logical structure should be able to target different platforms:

- Toolbox
- Win32
- Cocoa
- future Linux or embedded targets

Platform code should avoid re-deciding application semantics. It should consume
the logical model, bind live states that were already classified as live, and
project changes into native controls.

This separation is what lets Loka keep one application model across many eras
and platforms.

### One Logical UI On Toolbox And macOS

The logical node can stay the same when the projection target changes:

```cpp
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/controls/Button.hpp"

class HelloNode : public loka::app::scene::BoundaryNodeFor<HelloNode>
{
public:
  typedef loka::app::scene::BoundaryPropsFor<HelloNode> PropsType;

  HelloNode(const PropsType &p)
      : loka::app::scene::BoundaryNodeFor<HelloNode>(p)
  {
  }

  virtual void composeNode(loka::app::scene::NodeComposition &c)
  {
    c.declare(loka::app::VStack()
              << loka::app::Text("Hello from Loka")
              << loka::app::Button("OK"));
  }
};
```

The application's `compose` method places the Boundary in a window. See
[`TutorialAppConfig`](../example/Tutorial/src/MyAppConfig.hpp) for the current
scene definition and window declaration.

The platform/app layer supplies the Toolbox or macOS projection. The logical
node needs no native control identifiers. Prefer the scene definition overload
for ordinary DSL code; the low-level pointer overload's ownership transfer is
described under [Keep Allocation Failure Narrow](#keep-allocation-failure-narrow).

Projection need not be immediate. State changes are collected by the tracker,
and the Scene and platform controller organize the resulting update work.
Timers, dialogs, and deferred native callbacks can return later; their results
must still belong to the current logical lifetime. Keep ownership decisions in
the State and Boundary model rather than asking a native context to decide
which application facts are current.

### Previewing your own app in VS Code

Clone [SimplySmirkySoftware/loka-vscode](https://github.com/SimplySmirkySoftware/loka-vscode). From the extension checkout,
with Node and npm on your path, build the extension and place it in your existing
app folder using its absolute path.

```sh
npm ci
npm run build
npm run place -- /absolute/MyApp
```

Open your app as the first folder in the VS Code workspace. The preview uses
the Web target. Write the app and preview sources in C++98 with exceptions and
RTTI disabled.

```text
MyApp/
  CMakeLists.txt
  CMakePresets.json
  src/WebMain.cpp
  src/Counter.hpp
  previews/Counter.cpp
  assets/                 shared files (optional)
  previews/assets/        preview-only files (optional)
```

If `Counter.hpp` declares a Boundary named `Counter` that accepts default props,
write `previews/Counter.cpp` in three lines.

```cpp
#include "WebPreviewEntry.hpp"
#include "Counter.hpp"
LOKA_WEB_PREVIEW(Counter)
```

To pass sample props or choose a window size, define `PreviewWindow` yourself.
For example, MineSweeper previews a numbered cell with these props.

```cpp
#include "WebPreviewEntry.hpp"
#include "MainNode.hpp"

WindowProps loka::web::PreviewWindow(PlatformContext *)
{
  return WindowProps().size(96, 64).scene(loka::app::scene::Component(minesweeper::MineCellProps(false, 2, 0)));
}
```

In `CMakeLists.txt`, add the Loka checkout and declare the app and its previews.

```cmake
cmake_minimum_required(VERSION 3.15)
project(MyApp LANGUAGES CXX)
add_subdirectory("${LOKA_DIR}" loka)
loka_add_web_app(MyAppWeb MyAppWeb src/WebMain.cpp)
loka_add_web_previews(MyAppPreview)
loka_finalize_web_apps()
```

For working app and preview entry points, see the [standalone example](../tests/web/OutsideApp).
Save this `CMakePresets.json`, replacing `/absolute/Loka` with your checkout.

```json
{
  "version": 3,
  "configurePresets": [{
    "name": "web",
    "generator": "Ninja",
    "binaryDir": "${sourceDir}/build/wasm/web",
    "cacheVariables": { "LOKA_DIR": "/absolute/Loka", "CMAKE_BUILD_TYPE": "Release" }
  }]
}
```

Open the trusted app folder with the Emscripten environment available to VS Code
tasks. Under **Extensions → Workspace Recommendations → Loka Preview**, choose
**Install Workspace Extension**. Run **Loka: Configure**, **Loka: Build**, then
**Loka: Open Preview** to see the app. With `src/Counter.hpp` open, run
**Loka: Preview This File** to build and show `previews/Counter.cpp`.

For installation and updates, see the [extension README](https://github.com/SimplySmirkySoftware/loka-vscode#install-into-a-workspace). The [preview guide](https://github.com/SimplySmirkySoftware/loka-vscode/blob/main/docs/preview.md) describes how placement and the preview shell work.

## 17. Dialogs, Windows, And App Scope

Dialogs and windows are not just controls. They interact with application-level
policy, native modality, focus, menus, and platform conventions.

Future APIs should make it clear whether a dialog is:

- an app-level default service
- a window-scoped native dialog
- a custom declarative UI subtree
- a linked optional feature

The DSL should make it hard to accidentally declare multiple competing native
dialogs when the platform expects one active dialog.

### Receiving URLs

An app that accepts URLs for its own scheme declares a config-owned
`URLInbox<N>` with that scheme and registers it in `compose` with
`ReceiveURLs(inbox, match)`, where `match` is a `Match` over `IncomingURL`.
The registration copies the `Match`.
On macOS, declare the scheme in the app’s `Info.plist` under `CFBundleURLTypes`.
On Windows, the app registers its scheme itself, for example under
`HKEY_CURRENT_USER\Software\Classes\<scheme>` with a `URL Protocol` value and a
`shell\open\command` of `"<exe>" "%1"`; Loka writes no registry key. With that
command, Windows starts a new process for each URL and passes it on the command
line, so Loka receives it at launch only; command-line arguments that are not
URLs for the app's scheme, file paths included, are ignored.

- Treat every received URL as untrusted input: the scheme is checked, but not
  who sent it, what `%2F` or `..` in it mean, or whether its target exists.
- Keep the `Match` and all app data its arms point at valid for the app
  config's lifetime. Destroying the copy must do nothing observable: no
  callbacks and no State writes.
- Received URLs reach the first matching arm in FIFO order, at most one per
  outer completion, before outgoing URLs open. Arms must finish synchronously;
  they may update config-owned state under its guard, open documents, or post
  outgoing URLs. Delivery pauses during a quit attempt and resumes if it is
  refused. URLs collected at launch run before document windows are admitted.
  macOS receives GURL Apple Events and delivers at the outermost timer completion;
  Windows receives command-line URLs at launch; the Classic Mac OS entry
  remains separate work.

On Classic Mac OS, opening a URL requires Internet Config; without it the outcome is `URL_UNAVAILABLE`.

## 18. Ownership And Resource Management

Loka should make ordinary application code feel like it has modern lifecycle
management while remaining compatible with C++98 and old platforms.

The intended direction is:

- resources have explicit owners
- temporary resources can be released on the next tick
- UI-owned resources can be retained by the owning Boundary
- passive subtree resources can be held by named `Boundary` or `Section` scopes
- shared immutable resources can live in caches or repositories
- mutable resources expose a clear mutable phase and cleanup path

Avoid designs where anonymous reference counting becomes the only answer.
`Held<T>` records which owner scopes keep a passive payload alive, while handle
copies remain inert views. The last slot drop queues its releaser on the owning
clock instead of running observable cleanup from an arbitrary handle destructor.
Testing can render those facts as `held-by [section(...)]` rather than only an
unexplained count.

## 19. Mutability

Prefer immutable completed values for:

- props
- snapshots
- facts
- plans
- result objects

Use builders, local temporaries, or explicit owner state while constructing a
value, then expose a read-only surface.

Mutation is allowed when it is necessary for performance or platform
constraints, but the mutable phase, owner, and cleanup path should be explicit.

If a broad object needs many setters, consider splitting it:

- immutable snapshot/result
- mutable builder
- platform-local cache
- owner-managed live state

This avoids turning every object into a mutable bag of lifecycle hazards.

## 20. Patterns

### Put Shared Facts In The Parent

If two child nodes need the same value, the parent or an explicit shared owner
should usually hold it.

### Keep Local UI State Local

Disclosure state, temporary edit text, hover/focus state, and small local
choices should usually belong to the nearest meaningful Boundary or Node-local
state.

### Prefer Explicit Structure Over Hidden Traversal

If a child needs something, pass it through Props, a facade, or a direct borrowed
Boundary surface. Do not rely on hidden global lookup.

### Write Simply First

Start with clear ownership and readable state flow. Optimize after measurement
or after the lifecycle need becomes visible.

### Keep Allocation Failure Narrow

Loka does not use exceptions, so allocation-style failure needs a small,
predictable surface.

- Pointer-returning `clone()` / `create()` seams may return `0`, but only for
  allocation-style failure such as OOM.
- Contract misuse should be prevented structurally when possible, or stopped by
  debug `assert` rather than normalized as routine control flow.
- Owner-side assignment/setter code should stage replacement clones first and
  preserve the previous value when that staging fails.
- Reference-returning builder seams and constructor-only clone paths that cannot
  report failure explicitly should be treated as migration targets, not as the
  preferred pattern.

This contract defines the meaning of a nullable result; it does not claim that
every concrete allocator path can already produce one. Clone/create
implementations that still use plain `new`, or whose constructors allocate
internally, remain migration targets for an end-to-end no-exception OOM policy.

When using the low-level `WindowProps::scene(Scene *)` overload, the call adopts
the pointer: ownership transfers into the props handoff and then exactly once
into the Window. The caller must not delete or reuse the Scene afterward. The
Window owns its current Scene, keeps a detached Scene alive until that Window's
flush cycle closes, and reclaims all remaining current, queued, or retired Scenes
when the Window is destroyed. Prefer the definition overload in ordinary DSL
composition because it keeps this ownership transfer structural.

## 21. Framework Comparisons

Loka shares ideas with modern declarative UI frameworks, but it is not trying to
copy their runtime model.

These rough correspondences can help with the first reading:

| Familiar concept | Loka starting point |
|---|---|
| React state / `useState` | `MutableState<T>` |
| Solid.js signal | `State<T>` and `MutableState<T>` |
| SwiftUI / Compose local state | `NodeState<T>` |
| UI event callback | `EmitterState` |
| Computed value | `DerivedState<T>` |

These are conceptual analogies, not equivalent runtime or lifetime contracts.

Key differences:

- Loka does not rely on garbage collection.
- Loka does not rely on exceptions.
- Loka treats ownership as part of the app-facing model.
- Loka keeps platform projection separate from logical UI meaning.
- Loka is designed to scale down to old C++ and old operating systems.

The most useful mental model is not "this is the same as another framework."
It is:

```text
State facts + explicit ownership + Boundary-scoped composition + native projection
```

## 22. Rust / React Style Ownership Questions

From a React perspective, Loka can feel stricter because it does not encourage
arbitrary mutable state hidden behind closures or hooks.

From a Rust perspective, Loka does not use the Rust borrow checker, but it tries
to make ownership visible in the API shape:

- parent owns child-facing state by default
- shared state needs a meaningful owner
- mutable state should not be passed around casually
- Node-local state should not escape as a foreign mutation channel

`Held<T>` is deliberately narrower than Rust's `Arc<T>`. It records owner scopes,
not alias count: copies do not retain, holds are limited to the creator subtree,
and the owning clock controls release. Mutable facts still belong to a meaningful
State owner; unrelated shared immutable payloads belong in repositories or
caches.

## 23. First Instincts To Build

You do not need to understand every Boundary or tracker internal to begin.
Start with the [state types](#4-main-state-types) and
[transaction rule](#8-statetracker), and establish an owner for each fact.

When writing Loka code, ask:

1. What is the application fact?
2. Who owns it?
3. Is it immutable, mutable, or an event?
4. Which Boundary observes it?
5. Which platform projection receives it?
6. Who cleans it up?

If the answer is unclear, the API or design is probably too vague.

## 24. Scope Of Responsibility

Loka builds logical UI and state transitions and projects them into native
platform behavior. An application can keep specialized video/audio processing,
a document model, or a DOM-like editing core in another library or layer, then
use Loka for the state-driven UI above it. Choosing Loka does not require those
specialized engines to become part of the framework.

Native projection also means that detailed text-editing and control behavior
can depend on the target OS and its constraints.

### Modern Technology At The Application Edge

The portable framework keeps its C++98 baseline so the same application model
can reach older systems. Consumer applications targeting modern systems can
combine it with modern C++ or Swift in their application, use-case, or domain
layers. Keep that integration at a clear boundary so it does not impose a
modern-only dependency on the portable core. See
[Modern Code Is Welcome At The Edges](../PHILOSOPHY.md#modern-code-is-welcome-at-the-edges).

## 25. What To Read Next

After this guide, read:

- `PHILOSOPHY.md`
- `docs/TODO.md`
- `docs/BoundaryMemoryDraft.md`
- `docs/MutabilityDraft.md`
- `docs/StateUpdateResultDraft.md`
- `docs/SceneProjectionTransactionDraft.md`

These documents contain the current design direction for ownership, memory,
mutation, update results, and projection scheduling.

## Summary

Loka is built around one application model:

```text
Write once.
One application model.
One declarative UI framework.
One ownership/composition philosophy.
Many eras and platforms.
```

The practical rule is simple:

```text
Make ownership visible.
Keep state scoped.
Prefer immutable completed values.
Use Boundary as the lifecycle/update unit.
Project logical UI into native platforms.
Avoid black boxes.
```

If application code reads naturally while ownership and lifecycle remain
inspectable, it is moving in the right direction for Loka.

## Documents

The native Linux testing build provides `LokaDocGen <in.md> <out.hpp> <ClassName>`
for authoring a static page in UTF-8 Markdown. It reads the document writer’s
headings, plain text, emphasis, inline code, and links with styled labels. It also reads
bullet and numbered lists with nested lists or
fenced code, tables, rules, quotes, and standalone images. Use backtick fences
without a language tag. The FieldGuide example commits the generated header
alongside its Markdown source so cross builds can include it directly.

Include `app/doc/Heading.hpp`, `Paragraph.hpp`, `CodeBlock.hpp`, and `Inline.hpp`
from the same directory. Document blocks keep their meaning in the scene tree
and display through the existing text and Card nodes:

```cpp
using namespace loka::app;
Column()
  << doc::Heading(1, "Loka")
  << doc::Paragraph(Styled("Read ", TextStyle())
       + doc::Link("the guide", "https://example.com/guide")
       + Styled(" or try ", TextStyle()) + doc::Code("Column()"))
  << doc::CodeBlock("Column() << Text(\"hello\")");
```

Include `app/doc/Rule.hpp` to use `doc::Rule()` for a change of topic. Place
it at the document root or inside a `doc::Quote()`. A `Box` or `Column` can
wrap it in either place. Both exports refuse a rule inside a list or list
item. Markdown writes `***` on its own line, and HTML writes `<hr>`. On screen
the break appears as a centered, unwrapped `* * *`.

Include `app/doc/Table.hpp` for a table at the document root or in a quote.
A `Box` or `Column` may wrap it in either place. Put parentheses around the
whole table when placing it in a parent. The first row is the header and sets
the width, from one to eight columns. Give each later row that many single-line
cells. Use `""` for an empty cell. Cells can include links, inline code, and
styled text.

```cpp
Column() << (doc::Table()
    | doc::Row | "Platform" | "Toolchain"
    | doc::Row | "System 7" | "Retro68");
```

The Markdown export uses CommonMark plus GFM tables. It writes a pipe table
with a delimiter line below the header. HTML writes a table with a header
and includes a table body when there are data rows.

Include `app/doc/Image.hpp` to write an image block. For example,
`doc::Image("map.png", "Trail map")` writes `![Trail map](<map.png>)` in
Markdown and `<p><img src="map.png" alt="Trail map"></p>` in HTML. On screen,
an app that registers `doc::Pictures(pack)` resolves the source in that pack's
catalog for every window. A refused pack, a missing name, or a failed decode
leaves an initial picture empty. An app with no registered pack reads the
source like `ImageView().file(...)`: one file name, or one folder and a file
name, relative to the application's shipped files. On Web, those files come
from `assets`. Either source keeps the previous picture if a replacement fails.
When the authored width and height are both in the range 1 through 32767, the
view keeps that size even if empty.
Otherwise it uses the decoded picture's own size. Supply alternative text for the
exports, or pass `""` for a decorative image. An image cannot be a list item.
Pass `doc::ImageSize(480, 320)` as the third argument to supply a positive
width and height in CSS pixels. HTML adds both attributes to the image, and
Markdown emits the same raw HTML image tag as its own block.

To make the pack, keep the PNG files under the application's `assets`
directory. In the `CMakeLists.txt` beside that directory, list them once the
target exists, all in one call:

```cmake
loka_add_pictures(MyApp FILES map.png Pictures/trail.png)
```

The build then writes the pack, named `PICTURES.LRP`, and a header
`Pictures.hpp` that the target can include. Keep the pack in the app's config,
which outlives the app and its windows, and register it once:

```cpp
#include "app/doc/Pictures.hpp"
#include "Pictures.hpp"

class MyConfig : public AppConfigurable
{
public:
  explicit MyConfig(PlatformContext *context)
      : AppConfigurable(context), pictures_(Pictures::Catalog, "PICTURES.LRP")
  {
  }
  virtual void compose(AppComposition &composition)
  {
    composition << doc::Pictures(this->pictures_);
  }

private:
  doc::PicturePack pictures_;
};
```

A picture's name in `doc::Image` is its path below `assets`, such as
`"Pictures/trail.png"`. The list takes 1 to 16 files, each directly in `assets`
or one folder below it. Spell each name as it is on disk, with ASCII letters,
digits, dot, underscore, and hyphen, ending in lowercase `.png`. Two names that
differ only in letter case are refused, and so is a symbolic link. The order of
the list does not matter. `PACK <name>` after the files gives the pack another
name: ASCII letters, digits, underscore, and hyphen followed by `.LRP`, at most
31 characters in all. Use the same name in the config. Targets declared in one
`CMakeLists.txt` need different pack names, and so do packs that end up in the
same directory.

An application that lists pictures needs Loka's host tools on Web as well as
on native targets. Build them once, from the root of the Loka checkout, before
configuring:

```sh
cmake -S tools -B build/host-tools
cmake --build build/host-tools
```

With a multi-configuration generator such as Visual Studio, add
`--config Release` to the second command. A configure that cannot run the tools
stops and prints these commands. Ninja and Makefiles are the supported
generators for the application.

Each build of the target places the pack where the application reads it:
beside the executable on Windows, in `Contents/Resources` of a macOS
application bundle, and in the target's build directory for a Classic
application, to be copied beside the application on the Mac. A changed PNG
rebuilds the pack, and it is placed again even when the executable is already
up to date, so an application that signs its bundle signs it after this step.
For a Classic application the build converts each PNG to a 1-bit PICT at the
PNG's own size, and stops if it cannot: use non-interlaced PNG files of at most
4096 pixels on a side. Elsewhere the PNG bytes are packed unchanged.

The Web build makes the same header and carries the pack inside the
application, so the same config serves every target. A Web component preview
has its own config with no registered pack. It reads the files under `assets`
directly and can show a picture missing from the application's list.

The field guide in [`example/DocumentPage`](../example/DocumentPage/) is an
optional example application built this way. Its
[`CMakeLists.txt`](../example/DocumentPage/CMakeLists.txt) lists `map.png` for
each target. The Classic, macOS, Windows, and Web entry points all use the same
[`FieldGuideConfig`](../example/DocumentPage/FieldGuideConfig.hpp) to register
the pack and open the guide in a window.

A Classic application draws PICT files, not PNG. The host tool
`LokaPictGen map.png map.pict --size 480 320` turns a PNG into a 1-bit PICT
that `ImageView().file("map.pict")` can show. At 480 x 320 the picture is at
most 20,436 bytes and is held in memory while it is shown, so keep Classic
pictures within the application's memory partition. The tool's output has been
checked on a Mac II class machine only.

Include `app/doc/List.hpp` and `app/doc/Quote.hpp` to group document blocks.

```cpp
Column()
  << (doc::List() << doc::Item("Pack water.") << doc::Item("Bring a map."))
  << (doc::Quote() << doc::Paragraph("Leave no trace."));
```

On screen, each item has a bullet and its continuation lines align with its
body. A quote indents its blocks. Markdown writes tight lists for flat bullet items and
prefixes quoted lines with `>`. HTML writes `ul` with `li` children and wraps
quoted blocks in `blockquote`. An empty item shows a bullet on screen. Both
exports omit a bullet item when its body and children contribute nothing.
They also omit containers with no emitted content.

Write a numbered list as `doc::NumberedList() << doc::Item("Find the trail.") << doc::Item("Follow the signs.")`.
It accepts up to 99 items; an item added after the 99th is ignored. Numbers start at 1 and are fixed at declaration.
To change the count, swap the whole list with `Show` or `Match`.
Markdown writes numbered markers and HTML writes an `ol` with one `li` per item.
An empty numbered item keeps its number on screen and in both exports.

To nest either kind of list, attach it to the item that owns it. Keep the
parentheses around the item and its child list. An item can own several child
lists of either kind. Placing a list directly in another list does not compile.

```cpp
doc::List() << (doc::Item("Fruit") << (doc::List() << doc::Item("Apple")))
            << doc::Item("Bread");
```

The child list aligns with the parent item's body on screen. Markdown indents
it by the width of the parent marker and its following space. An empty head
shares its line with the first emitted child. HTML places each child list inside
its parent's `li`. Markdown adds one blank line after a nonempty head when its
first emitted child is a list that starts with a bare numbered marker.

An item can own code blocks and lists in any order. For example,
`doc::NumberedList() << (doc::Item("Configure:") << doc::CodeBlock("cmake --preset testing"))`
puts the command under its step, aligned with the item body. Markdown writes
an indented fenced block. HTML places `<pre><code>` directly inside the item's
`li`. Other block types under an item do not compile.

Items accept inline content and belong inside a list. A list accepts only items.
A quote accepts paragraphs, headings, images, code blocks, lists and other
quotes. Ordinary layout wrappers can surround these blocks.
Exporting a mis-nested tree returns false and
preserves the destination. From the export root, both formats accept up to 16
enclosing lists, items with children, and quotes combined.

Inline content is `AttributedString`. Use `Styled` for bold, italic, and other
styles; `doc::Link` contributes a linked segment and `doc::Code` contributes
monospace text. The latter is a visual convention, indistinguishable from
`Styled(text, Monospace)`, and promises no lossless source round trip.

Include `app/doc/Render.hpp` to render a window-independent Boundary from a
standalone tool's `main`. Call it on the main thread, outside any app transaction
and before entering an app's event loop.

```cpp
using fieldguide::FieldGuide;
std::string markdown;
if (!doc::RenderMarkdown(scene::Boundary<FieldGuide>(FieldGuide::PropsType()), markdown))
  return 1;
```

Each call mounts a fresh page, drains its queued scene updates, appends one
Markdown or HTML fragment, and detaches the page before returning. Supply any separator
after an existing prefix yourself. A reported composition refusal, work still
pending after 100 passes, or an unreadable block returns false and preserves
every destination byte. Page code runs again on each call, including immediate
watches, synchronous Flows, attach and detach hooks, and resource releasers.
Their effects persist even when export fails. Assertions and output-storage
exhaustion follow the normal process behavior.

| Page feature | Standalone behavior |
|---|---|
| Layout and scrolling | The page creates no native views and receives no measured viewport. Document children inside a ScrollView still export. Caret and scroll requests receive no response. |
| LazyView | A seeded viewport exports only its selected window, including its margin. A missing or zero-sized viewport exports zero rows. For a complete repetition, put `For` in its own container so its tagged rows form their own sibling set. |
| Window and app services | During composition, `c.componentContext()->window()` and the node's `attachedContext()` return null. The node's strict `window()`, `scene()` and `boundary()` accessors and the composition's `c.window()` are unsupported here. App and PlatformContext services are unavailable. |
| Idle and input | Idle callbacks, timers and native input never run. Animations and Flows waiting on them keep their initial state. |
| Focus, editors and menus | Focus stays none, text documents await their store, and menu commands are never dispatched. Editor bodies do not become document blocks. |
| Images | A native `ImageView` contributes no document blocks; `doc::Image` is a document block and is exported. The producer of a native image remains responsible for draining its resources. |
| Composition | Only attached document blocks contribute bytes. A page containing only ordinary controls can succeed with empty output. A fixed Component can locally discard children, including unsupported branch seats, without reporting a refusal. |

The sample tool writes Markdown by default and HTML with `--html`. To append
HTML from a standalone page, call `doc::RenderHtml(page, out)`. To export an
already mounted subtree on the main thread, include `app/doc/Html.hpp` or
`app/doc/Markdown.hpp` and call `doc::WriteHtml(root, out)` or
`doc::WriteMarkdown(root, out)`. [Sample tool](../example/DocumentPage/main.cpp)

In `doc::RenderHtmlSlides(page, out)`, a root-level `doc::Rule` separates slides.
A rule inside a quote stays a horizontal rule. If any slide emits no blocks,
the render refuses and preserves `out`. Markdown still writes a rule as `***`.

To make a standalone HTML page, wrap the fragment in a document with a title
and place it inside `main`. The example links two pages with relative
`doc::Link` destinations and shares one stylesheet with its slide deck. [DocumentSite](../example/DocumentSite/main.cpp)
The repository’s own pages use the same document vocabulary. Their source lives in
[`site/`](../site/). Build the `LokaSite` target, then run it with an existing output
directory and the stylesheet: `build/Testing/LokaSite build/site tools/site/site.css`
writes `index.html`, `start.html` and `site.css` there.

Both exits preserve the meaning of attached document blocks in declaration order.
Ordinary controls, underline, color, and font size are omitted. Empty headings
and code blocks are kept. Empty paragraphs are omitted. On both exits, link
destinations are trusted input; a tool that takes destinations from outside
must apply its own policy.

The HTML fragment is UTF-8 for a flow-content context such as a `div`, with a
newline after each block. Headings use `h1` through `h6`, paragraphs use `p`,
and code blocks use `pre` containing `code`. Paragraph breaks use `br`.
Consecutive text with the same destination shares one anchor. Bold, italic and
monospace use `strong`, `em` and `code`. Leading and trailing spaces in a styled
run keep their code and link membership, with bold and italic removed. Code
blocks keep every trailing newline. A nonempty code block ending in any other
character receives one final newline.

Markdown uses stars or inline emphasis tags according to the surrounding text.
Both exports preserve the destination on refusal. Markdown can also refuse
ambiguous padding in whitespace-only inline code and bare separators that its
readers strip at block edges. HTML can represent these directly. Reading
Markdown back into a tree and preserving the original spelling are outside
this contract.

| Heading level | Default size | Default weight |
|---|---|---|
| 1 | 24 | Bold |
| 2 | 18 | Bold |
| 3 | 14 | Bold |
| 4–6 | 12 | Bold |

Levels outside 1–6 assert in debug builds and clamp in release builds. A segment's
explicit style axes override heading defaults. Headings and paragraphs wrap at
words. Code blocks preserve explicit line breaks, do not automatically wrap,
and clip horizontally.

To change a document, update its block props in the owner. For example, editing
a paragraph in a LazyView's list updates the text on screen. `For` constructs
its items initially and does not apply later edits. Document blocks take values
and do not accept live `State<AttributedString>*` input.

Heading, Paragraph, and Item accept `.activatedLink(box)`. The box belongs to the
application. A Boundary can route its result through a lifecycle-owned Flow:

```cpp
this->open_.set(Flow() | Match<LinkTarget, bool>(0)
    .otherwise(&OpenWebLink, this->props.opener))
    .bindTrigger(this->activated_.state())
    .withTracker(this->tracker());
c.declare(doc::Paragraph(doc::Link("Visit the guide", "https://example.com/guide"))
    .activatedLink(this->activated_));
```

Here `activated_` is a declared `NodeState<LinkTarget>`, `open_` is a
`FlowSlot<FlowChain<LinkTarget, bool> >`, and `opener` borrows the config-owned
URL opener registered with the app. `OpenWebLink` posts a request; its boolean
result reports queuing, not successful OS opening. The complete Boundary is
[compiled as a C++98 sample](../tests/compile/pins/accepts_document.cpp).

On Web, a code block displays its Card's rounded frame and shadow around the text.
Web links display link styling but do not activate.
Heading height in aligned Row/Grid layouts has the same limitations as
AttributedText.

When a block's content changes, the block always holds the new value. If that
value cannot be displayed (the text is invalid, or memory for styling it ran
out), the block shows nothing instead of the old text, and the next successful
update shows it again; the old pixels are not necessarily erased at once. One
exception: when the value is fine but its text cannot be read for the moment,
native rails show nothing, while Web may keep showing the previous text until
the read succeeds. A block whose children could not be created under memory
pressure is empty; updating its content alone does not create them, but the
next time its owner attaches it they are created from the latest content.
