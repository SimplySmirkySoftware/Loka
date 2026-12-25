# Keyed declaration seats

> **Status:** Normative
> **Owns:** Declaration ownership and replacement sequencing for Keyed
> **Does not own:** API signatures, allocation implementation, or scheduler policy
> **Code truth:** `common/app/nodes/nestable/Keyed.hpp`,
> `common/app/scene/boundary/detail/BranchSeatDeclaration.hpp`,
> `common/app/scene/KeySnapshot.hpp`,
> `KeyedGenerationDeclaration` in `common/app/scene/boundary/GenerationRoot.hpp`,
> `BoundaryNode::replaceSeatBranch`
> **Verification:** Keyed contract pins in `tests/NodeMatchTests.cpp` and the
> MineSweeper scenario and ownership pins

A Keyed definition borrows its enclosing boundary and a member declarer. The
boundary must outlive the definition. Each committed declaration owns its key
snapshot, definitions, and nested seat plans. A fresh candidate owns those same
facts separately until materialization succeeds. A replacement retires its old
occupant first and waits for its node slots to return. The vacant interval is
observable; a refused candidate never restores the old incarnation. The surviving
request resamples the current key when it can build again.

Every keyed consumer shares one rule: the consumer needs a new walk if and only
if there is no committed result or the committed result no longer matches the
live key. How the match is taken is each consumer's own: a Boundary seat and the
App's window seat keep a copy of the key in the committed result
(`KeySnapshot`); the Window's Scene seat compares two identities, the desired
Scene and the installed one, so the installed pointer is its own snapshot. What
a commit records, and where a failure is recorded, is each consumer's own policy
and is not shared. A Boundary seat (Keyed, LazyScope) commits a declaration it
built as a candidate, or an empty seat (vacated before a reserved build, cleared
after rejected initial children, or cleared when its enclosing declaration
retires): the Boundary owns the candidate until it is complete, a failed
candidate never touches the committed declaration (for a reserved seat, already
vacated), and the failure is recorded in the request's phase (a refusal) or the
Boundary's compose allocation record, never in the key. The App's window seat
has no candidate: one admission walk is its unit, it commits the revision read
at the start of the walk whether or not every window was adopted, and it records
a runtime refusal by dropping the refused document from the roster, which edits
its own key source (launch takes the bootstrap door). The Window's Scene seat
(`SceneManager`) carries two keyed parts: replacement commits only on a
successful install and records no failure, because a refused candidate leaves
the desired identity standing and the next admission sees the mismatch again;
the detach and rearm request is a last-wins value whose refused renewal is
recorded by re-posting the request unless newer intent was recorded meanwhile.
The consumers therefore share the needs rule, not a snapshot type or a
declaration mechanism; see
[Document-driven window set](#document-driven-window-set) and the ruling in
[REVIEW_HISTORY](REVIEW_HISTORY.md#dsl-unification-topic-5).

The seat window uses a separate NodeComposition and a runtime generation state
owner. States created inside a Keyed/LazyScope runtime generation use the tagged
heap state gate; a Section stays their logical owner; Boundary-lifetime states
and Sections outside such generations keep the StateArena. It never opens the
boundary's declaring window: boundary composition and bindings persist. Nodes created beneath the candidate still
open their ordinary binding windows at attach. The declarer supplies a root
with `c.declare`; the declaration encloses that definition in a Fragment so a
nested seat can switch its root without changing the outer seat's root identity.

Nested plans belong to their declaration scope. A scoped plan key refers to
that owner, so two declarations can reuse anonymous slots without aliasing.
Runtime rows remain in the existing boundary ledger. Candidate runtime rows
are staged until the outgoing subtree and its nested parked residents have
crossed the detach/retire line. Only then are the new declaration and runtime
rows published. No subtree reconciliation or parking applies to Keyed's own
outgoing branch. Before replacing a committed declaration, the boundary drains
all runtime and parked references to its scope, including nested declaration
scopes. The scope-destruction wall checks that no ledger reference survives;
it remains active in lifecycle-audit builds even with NDEBUG. Plan keys always
carry their real scope; a scope-less key cannot be default-constructed.

Definitions may copy the uncommitted declarer instruction. A committed
Declaration is not cloneable: its plan identities belong to its own scope.
Lifecycle-audit builds reject copying a definition after declaration commit.

Key changes enter the normal boundary UPDATE path. Destructive replacement
first detaches and retires the outgoing branch. Reclamation runs at the owning
clock boundary; the next eligible admission can build the replacement from those
same slots and report structural work. Several key writes before that admission
coalesce. Address inequality does not distinguish fresh generations.

Observation registration describes the committed tree. An ObservedStatePassScope
begins before traversal and completes on every exit, including a non-nestable
boundary; DETACH is a no-op. Both root and nested boundary paths finish their
compose result before the scope completes. Begin registers the current seat
sources so writes during composition keep their CHILD|LAYOUT classification.
Replacement withdraws outgoing declaration sources before destroying their
scope, then registers committed seat sources and the boundary's own sources.
Seat evaluation precedes the descendant composition walk, so surviving child
nodes subsequently register their own shared-source uses in the same pass.
Newly committed declaration sources register at publication. Completion only
finishes the existing observation pass. A removed declaration's source loses
its observation; a source still used by another node or seat remains registered.
Failed candidates never publish observations. No additional flags, counters,
or per-source reference counts describe the pass.

## Document-driven window set

The App's window seat is a keyed consumer under the shared needs rule above,
with the window seat's own commit and failure policy; its driver is App
admission. A config-owned `DocumentRoster<T, N>` owns the list
and its tracker. The application removes a document with `DocumentRoster::close`.
The factory receives the document's `ItemId` so the window's content can close its
own document with `close`.
Within one walk the seat adds windows for new documents, then closes the windows
of documents that left the roster, through the same `requestWindowClose` a native
close takes. This order keeps a close-then-open replacement from emptying the
group between the two. The guarantee assumes the rail admits a second logical
Window for the duration of one walk: a rail that refuses adoption while one
window is open cannot tell a replacement from an addition, because the desired
copy is never shown to the rail; on such a rail a close-then-open replacement
drops the new document and quits (#1399, decided with the first one-window
rail). The seat always advances its snapshot to the revision
read at the start of the walk. It copies desired identities first, so edits
during a factory or mount leave structural work for a following admission.
The walk copies identities at its start but reads each entry's facts live at
apply time and copies them into its Window (#1245). A moved roster revision
is pending window admission work, including an edit after a tail's last admission.

Cost: one ListRevision compare per admission (two per Win32 tail, every Toolbox
pass, every macOS flush tick); when the revision moved, increase walks desired x
group rows and decrease walks group rows x desired once per stale row plus one
final full scan, all over this App's group and its own seat's desired copy.
Facts application adds one roster lookup and value copy per desired row with a
Window, then at most two State sets (equal values are no-ops). A content-only
revision after the tail's last admission costs one extra Win32 loop iteration,
not a spin; admission commits the starting revision even without creates (#1245).

A document whose window cannot be created or adopted at runtime is dropped from
the roster, never retried; the application observes removal as a list fact
(A′, ruling of 2026-10-10, Window rally page 2). At launch a refused adoption
takes the bootstrap door (#1186). A terminal native removal of a keyed window removes its
document. Runtime refusal uses the existing close batching: group removal and
scene detach occur in the refusal tail, while the Window is reclaimed at the
next tail. Closing remains a decided fact. Window rally 3b d0 (owner ruling, 2026-10-13)
adds a separate native close request: App writes the roster's `closeAsked`
box, and the document node either removes its own row or writes a decline to
`closeAnswer`. Each request carries identity and sequence; repeated requests
for the same document are distinct. Null routes native asks in d0; d1 routes the production rails
(Win32 `WM_CLOSE`, macOS `windowShouldClose:`, Toolbox after `TrackGoAway`)
through the same `App::closeAsked` door, and the three menu Quit commands call
`App::requestQuit`; terminal removal and factory refusal never ask. SimpleText declines edited or
busy documents in d0; a clean document's menu Close uses the same node policy.

`requestQuit` asks the first roster document, then advances at the admission
tail when that row disappears. A matching decline cancels the attempt. Empty
rosters quit even when static windows remain. Because the roster only appends
and removes, the asked first row's disappearance is answered by count and first
identity, without a row walk. The two boxes and their writer walls live in
[DocumentRoster.hpp](../common/app/core/DocumentRoster.hpp); the serial attempt
lives in [App.cpp](../common/app/core/App.cpp).

Win32 answers `WM_QUERYENDSESSION` FALSE only while a roster document reports
edited; CRITICAL answers TRUE without asking, while Restart Manager's CLOSEAPP
answers FALSE for edited documents without reserving a Quit. An ordinary refusal
reserves Quit in App, coalescing with a pending or active attempt; delivery waits
for the next eligible App admission tail, including until a modal loop returns.
The query writes no State and runs no application callback. A pointer-free wake
and the pre-sleep pending check keep the reservation serviceable; loop exit
abandons an undelivered reservation. Vista+ owns the full-screen "preventing
sign-out" screen; XP cancels logoff without UI. Completing Quit does not promise
that logoff resumes. Loka does not call `ShutdownBlockReasonCreate`, static
windows' contents are not covered, and `WM_ENDSESSION(FALSE)` does not stop a
started Quit.

macOS answers the quit Apple Event itself (Dock Quit, logout, and `osascript … quit`).
[MacApp.mm](../apple/macos/src/MacApp.mm) reserves Loka's usual Quit and
[MacQuitEventReply](../apple/macos/src/MacQuitEvent.hpp) holds one reply, answered
once: success in `quit()`, or `userCanceledErr` when the attempt ends without
quitting or the App goes away. Teardown follows menu Quit. A second event while
one is held, or an event that cannot be held, is refused immediately; other
`terminate:` paths cancel and reserve Quit. An unedited but busy document (for
example during Save As) declines. Code after `[NSApp run]` now runs, and a
standalone host running several Apps sees the event end only the current pass.
Inside a modal loop, the reserved Quit can be declined by the busy document
before the modal returns: earlier than Win32, with the same meaning. Loka does
not bind how long the OS waits, its cancellation UI, or whether it waits for
teardown to finish.

On Classic, Shut Down reaches a Loka application as its menu Quit. The
examples' Classic SIZE resources declare them not high-level-event aware, and
for such applications the Process Manager brings the application forward and
sends a mouse-down in the menu bar for which `MenuSelect` returns File > Quit
(Inside Macintosh: Processes). The Toolbox rail places Quit as
the last item of File (#1519) and the command calls `App::requestQuit`, the
same path as Command-Q, so an edited document asks. Observed once each on MAME
maciix (KanjiTalk 7.1, 68K) at `ce134b61` with SimpleText instrumented to log
each event (#1307): Cancel kept the document open and the machine stayed up
for the 10 seconds watched, with the Finder usable afterwards; Don't Save let
the shutdown reach the "safe to turn off" screen. Not run: Restart, Save, an
unedited document, several documents, PPC or later Mac OS, real hardware, and
an application whose File or Quit title differs from those words.

**Window-less launch.** Every static `WindowDef` can be refused, a roster whose
attach was refused can seed nothing, or every launch document create can be
refused. After static hooks and launch admission, `App::run` checks the group
once, whether or not a document seat exists, and calls `bootstrapWindowless()`
only when it is empty (#1215, extending the refused-adoption door of #1186).
The default quits. Toolbox treats this as out of memory and uses the existing
#1107 Stop alert before quitting without returning. macOS does not enter its
run loop; living without windows is deferred until a reopen path exists.
A multi-window static app with one refused `WindowDef` and others created stays
silent today and after; that is not #1215's claim. Runtime emptiness is answered
by `requestWindowClose`, where the last-window quit check remains (A′).

## Review risk profile

Four flags require explicit review under the
[complexity gate](ReviewPolicy.md#complexity-gate): new definition ownership
and cleanup; multiple new borrowed context fields; State/Boundary interaction;
and dirty/attach/detach behavior. This note records the combined design rather
than treating those changes as independent conveniences. Review lenses are
allocation refusal, scope lifetime, observation cancellation, and clock order.
The contract pins cover same-key writes, failure/retry, enclosing Section
ownership, nested seats and parked reentry, a direct nested-seat root, candidate
observation refusal, and removed/shared observations. MineSweeper pins preserve
the click and drain sequence and all board audits.

Validity invariant: a published runtime seat row borrows a live declaration plan
and a runtime parent/state owner that outlive that row. Replacement, outer-arm
retirement, detach, and boundary teardown remove runtime rows before destroying
their definition scope or reclaiming their runtime owner. A failed candidate
publishes neither rows nor observations. Memory reclamation cannot invoke the
declarer or write application State.

The declarer and candidate materialization visit only the seat's new subtree;
retirement visits its old subtree and existing nested parked residents. Existing
boundary routing still visits its seat rows once per UPDATE. Observation pass
completion walks the observed ledger owned by that boundary once per pass,
matching the ownership of the existing begin-pass walk. There is no per-node or
per-key scan of another boundary's ledgers. Successful replacements restore all
committed seat sources in their own boundary, each using the existing linear
observed-entry lookup: K replacements across S seat sources and E observed
entries can cost O(K * S * E). Scope retirement likewise filters the owning
boundary's runtime and parked ledgers per outgoing declaration scope.

## Candidate 68K size evidence

The delegator measured candidate 95e41429 against
`tools/ci/retro68_68k_size_baseline.json` at main 70e85250:
LokaMine68K +6272 bytes (about +5900 from E2), LokaSmirkBench68K +4224
(E2 share about +1280), LokaHello68K +3584 (E2 share about +1150), and the
other four applications +1536..+1920. The MineSweeper E2 attribution was
48% shared seat-scope/context plumbing present in every app, 31%
KeyedDefinition<int>/Declaration/MemberDeclarer, and 20% newly instantiated
NodeState<int> family, minus 664 bytes for the retired boundary declaration adapter.
E3 removal of the local-recompose family (about 6.8 KB of symbols measured in
LokaMine68K) is expected to return most of it. This is supplied candidate
evidence, not a fresh measurement of the corrections or a passing size gate.

## LazyScope

LazyScope is a keyed declaration seat whose arm root is a LazyScopeNode.
Its props are copied values; its key is borrowed live State. The runtime root
is constructed through the ordinary node factory before its member declarer
runs. The root owns generation-scoped state through its concrete inner owner,
without introducing a nested Boundary. Its states use the tagged heap gate,
never the enclosing Boundary's bump-only StateArena: destroying an arena state
does not reclaim its block, so repeated replacements would otherwise accumulate
storage for the Boundary's lifetime. Heap state storage is reclaimed with the
generation through the existing retirement clock.

Applications may use the two-argument LazyScope with unreserved, fallible storage.
On a successful warm replacement, the installed generation stays linked and
attached while the replacement is declared and materialized. The parent
exchanges the child, the old generation detaches synchronously in that update,
and the new generation receives ordinary ATTACH in the ensuing walk. The old
storage is reclaimed on the existing retirement clock. The API sets no limit on
the number of simultaneously live generation roots. A refusal inside the
candidate's children need not reject the candidate (#2034).

Constructor state declarations queue registrations; the candidate window
connects them to the root's concrete inner owner before bindings and declareScope.
A refusal of those root-owned registrations records LAZY_SCOPE_STATES_REFUSED
and rejects the candidate,
preserving the committed arm and key snapshot. A descendant Section reports its
allocation refusal to the enclosing Boundary without changing the generation
root's status. No attach-time declaration commits
structure. The completed declaration supplies its prepared root at materialization.
Nested seat plans live in that declaration, and runtime rows live in the enclosing
Boundary. Discovery, source registration, replacement, and scope retirement use
Keyed's existing recursion. Inner tracker commits invalidate the enclosing Boundary.
Children and registrations are released before the inner owner is destroyed.
Each UPDATE visits the scope's seats; tracker begin/end visits its own states.
Each binding window allocates one callback entry per watch, in addition to binding
storage. These costs do not make a scope update constant-time.

## Typed reservation and strict node route

Keyed requires a `reservation::SeatNodes<List>` argument at both the helper and
its direct definition constructor. `Nodes<T, N, Tail>` describes completed,
accessible, unambiguous Node-derived runtime types and positive counts; `End`
terminates the list. An explicit empty payload is legal. The internal recipe
adds the generation root and declaration Fragment. Applications declare authored
payloads, including component ATTACH descendants. Equal size/alignment pairs
merge with checked addition; the envelope accounts for layouts, not type names.

At cold installation the enclosing Boundary owns an immutable normalized table
and its checked byte count, and boots its embedded NodePartition through the
existing tagged allocation gate. Failed metadata or backing acquisition publishes
nothing and follows nullable mount refusal. Successful installation never boots
again for later keys. Uncommitted definition clones install separate reservations;
no clone borrows another instruction's mutable installation state.

Every materialization reached in a Keyed build uses a stack-local
`SeatNodeStorageView`: generation root, Fragment scaffold, ordinary definition
recursion, contextless recursion, local rebuilding and component ATTACH children.
The view borrows a noncopyable ticket. The partition owns one bounded remaining
quota per layout class, reset only at admission. Consumption precedes placement
construction. Unknown or exhausted classes assert educationally in Debug and
return the existing materialization refusal in Release, without heap fallback or
another reservation. Returning an unconstructed slot does not refund quota.

Cold declaration and materialization precede the surrounding normal ATTACH walk.
The class quota remains with the Boundary-owned partition until that walk reaches
its nodes; a new stack-local ticket resumes the same quota, without resetting it.
This preserves sibling order, including an earlier sibling that creates a Held
payload. Warm replacement holds its ticket through candidate ATTACH before
publication. The existing compose-attach lifecycle records that the subtree has
already attached, so the ordinary traversal does not attach or update it twice
in that admission. No borrowed stack view is stored on a runtime node.

Node storage provenance carries a typed arena-or-partition landlord in one union.
`arenaOwner()` remains a NodeArena pointer and is null for partition nodes.
Partition nodes are never classified as heap by child cleanup or arena snapshots.
The deallocation-function guard is a no-op for partition storage, as for arenas;
normal destruction and slot return still belong exclusively to the partition's
reclaim protocol. The live child tree is reclaimed before orphan partition roots,
so nested partition providers cannot be destroyed ahead of enclosing borrowers.
Failed declaration roots queue on the Boundary clock. Unpublished component
children keep their registered resident-owner edge until whole-candidate reclaim.

## Waiting admission and completion

Each reservation contains one enabled `SeatBuildRequest`. It stores coalescing
demand, not a captured key or candidate. A committed source marks that demand.
Destructive retirement removes the active child and retains its insertion position
in the surviving reservation. It cancels descendant requests and observations
before disposing their declaration scopes and queues the old root on the existing
clock. Cancellation does not discard the outgoing node-return obligation.

Admission visits valid requests serially in the existing scope/seat order. The
bank checks current free class counts and the outgoing obligation. Unavailable
capacity pending known returns waits without partial entitlement; an unsupported
envelope asserts and refuses. `AdmittedSeatStorage` authorizes the subsequent
build. Node return includes registered provider dependents, parked descendants,
unpublished residents and complete owned nested-landlord destruction. The bounded
reclaim paths report completion for every destroyed node; bounded generation
snapshots use a stack-local callback. No completion callback escapes its landlord.

The drain requests structural refresh when surviving demand remains; it does not
invoke the factory. A following admission can therefore build without another
State event. A failed candidate keeps demand pending while its occupied slots
return. Parked arms remain occupied residents until actually retired.

A Keyed re-declaration refused for memory after the mount (or a For batch
inside one) leaves its seat vacant, because `RETIRE_BEFORE_BUILD` has already
retired the outgoing generation, and retries at the next admission once memory
returns. A terminal warm refusal at LazyView's reserved seat keeps its installed
generation linked and settles until the key changes (`PRESERVE_INSTALLED`, see
"LazyView reserved generations"). For the unreserved seat, see "LazyScope".
No rail reports either case; only a launch mount refused for memory is reported (the Toolbox Stop alert, #1186); a runtime document whose window
is refused is dropped from its roster, see [Document-driven window set](#document-driven-window-set). Ruling of 2026-10-10, Window
rally page 1 topic 2: a per-seat "refused and still vacant" fact is deferred
until an application needs to show it. The Keyed retry cadence is tracked in
#1194.

Costs remain explicit: notification marks one request; admission scans its bank's
class free lists up to the requested counts; allocation searches that bank's
layout classes. The traversal reads storage provenance in O(1) and walks the
candidate's children. Vacant-child edits walk that parent's children and the
owning Boundary's reservation rows. Complete node return visits that Boundary's
request rows. Legacy snapshot completion matches outstanding requests against
its own snapshot identities; bounded completion uses its existing planned rows.

## Migration and certification limits

This route certifies Keyed node storage, not non-node State, Flow, Held or String
storage and not whole-cycle zero acquisition. Those returns remain named later
slices. Show and Conditional/Match retained-arm routing remain separate follow-ups, with no
permanent app-facing bypass. Later transitions through those doors still use their
existing routes; descendants materialized as part of a strict Keyed build consume
that build's declared envelope.

Sections are logical owners within the declared Keyed payload; they are not by
that fact independent allocation landlords. A nested Boundary node belongs to
its outer payload, while the nested Boundary's residents and banks belong to it.
Nested Keyed seats install their own reservations. Ancestor-backed provisioning
for repeatedly remounted nested landlords remains excluded from the warmed-cycle
claim. The outer occupant's completion still waits for owned nested teardown.

Verification lives in StrictNodeRouteTests, the Keyed/request/reclaim contract
pins, and the unchanged MineSweeper scenario goldens. The legacy bump-arena
retirement fixtures explicitly use their isolated arena route; they do not
establish production Keyed behavior.

## From AGENTS.md

For LazyView (#990), a viewport or list revision notification enters one
selection writer whose interval calculation is O(1). Props binding windows use the same writer. The completed
`(first, count, structureRevision)` key drives the existing LazyScope route:
an unchanged key makes no replacement; a changed key declares only `count`
items, including overlap. There are no per-item visibility states or Show seats.
All item-local state and focus are lost on a successful key change. Native focus
acceptance on target systems remains a runtime-verification follow-up.

The stable view owns its viewport copy and key State. The generation records its
construction source, full key and content revision. Before any item constructor,
kind probe or attach, it checks the source structure and bounds and captures the
window into typed definitions. Each clone owns one value. A refused child capture
or deep clone rejects the candidate. The public live `LazyItem` requires a valid
index at each read.

The installed generation indexes its own fixed child chain in O(count) at attach.
The non-detach owner compose tail services that generation after replacement and
outgoing detach. A matching sample costs O(1). A new list with the same key or a
content revision missed during installation requires one full-window pass.
Settled content delivery visits only the changed range intersecting the window.
A batch, same-key props rebind or cancellation back to the installed key visits
the full window once. Pending structural replacement defers delivery.

Every live application checks the source, full key, structure and bounds, then
copies the row before calling its bindings. Every retained item must accept
application of its declared component Props, including any specialized Props
compatibility or application policy. Debug asserts on refusal. Release skips
the refused application, continues with the remaining rows, and accepts later
edits to the refused row.

The generation clips every request to its window. Its item index queues each
owed row once. The walk saves the queue tail on entry and removes each row
before applying its Props. A nested edit of an unread queued row is covered by
its upcoming live read. Edits to visited rows (including the current or final
row) and to visible rows outside this pass append behind the saved tail. Empty
intersections add no work. A stable pass finishes through its saved tail.
When rows remain, the generation requests layout after the run. Each owner
compose tail services at most one walk. A source, structure or key mismatch
stops the walk and leaves the full window owed. Replacement discards the old
index and its debt.
A generation reattached after parking re-indexes its children, drops the old
queue and owes its full window, since edits made while it was parked may not
have been delivered.

`LazyLayout` is the props-owned policy value, answering extent, selection and
placement. `FixedGrid` supplies both axes and a default margin of one main-axis
row. The box clamps selection through the policy's current list bound. Canvas's
completed placement input separates full-list extent from the resident interval;
LazyView places every resident at its global content coordinates. ScrollView
alone translates those coordinates. Standalone Canvas keeps its historical
conservative clipping and viewport subtraction.
Horizontal viewport movement selects the window and leaves residents in absolute
content coordinates; the ScrollView above translates both axes (#580,
[ScrollViewDesign.md](ScrollViewDesign.md)), so a horizontal window follows the
viewport's `x`.

Candidate declaration refusal preserves the old LazyScope generation. At an
already moved ScrollView viewport origin, that old window may be stale or vacant; no
old-offset/pixel atomicity is promised. The full-list extent still follows current
list size. A pending declaration requests layout through the existing Scene
after-run door, so retry needs no fresh scroll and does not spin the current
scheduler drain. The reserved seat's request phase determines whether the after-run poll asks
for another run. A terminal warm declaration refusal settles until a key change.
A stale key or range detected before capture requests layout after the run so a
cold reset can recover. Genuine cold allocation refusal waits for an external update.

### LazyMatch window identity

LazyMatch extends the variable-height window key with the selected **arm
ordinal** of each row, in declaration order. Range, structure revision and
all 32 ordinal bytes participate in equality. Local row zero occupies the
low nibble of byte zero. Unused nibbles are zero. Empty and over-M windows
keep the actual range and structure with an empty payload. Each declaration
and generation captures the complete value. During warm replacement, a candidate that
becomes stale during ATTACH is cancelled before commit. Returning to the
installed sequence preserves that generation and replays its compatible Props
debt. A cold first install publishes its candidate after ATTACH and converges
on the current selection on the next flush.

The prefix table measures projected Props from the source. Its scan classifies
each measured row once. A matched full build measures N rows, an eligible immediate
UPDATE or INSERT from a READY predecessor measures one, and an eligible REMOVE
measures none. A rebuild reuses any row already sampled. After binary range
selection the owner classifies W admissible window rows without projecting
them. With the same completed measurement stamp and range it reuses the last
desired sequence. A scroll to a new range costs W classifications, an
off-window text update costs 1+W, and a cold or width rebuild costs N+W.
One classification tests up to eight arms. Packing an empty or over-M range
reads zero rows. FixedGrid and homogeneous LazyList retain their scalar key.

Capture and compatible delivery dispatch through each generation's own key.
Each captured or delivered row constructs its selected Props once. A settled
full delivery checks the root's key W+3 times across the callback boundaries.
At W=64 this compares up to 2,144 payload bytes, in addition to seat queries.
The owner's State and the two snapshot/root pairs during warm overlap hold
160 bytes of additional ordinal payload. The individual State registration also
retains its empty key initializer. The Canvas height reader uses the
**installed** component Props and current width. Extent queries and clean
layout passes read zero rows. A dirty preparation measures up to R residents
of that generation and keeps its slice lent through the last child. These
costs apply even when a refused replacement leaves an older arm on screen.

### LazyView reserved generations (#704)

`LazyColumn`, `LazyRow`, direct `LazyView`, and `LazyViewProps` require a typed
per-item recipe and positive maximum M. The surviving LazyView Boundary owns
one seat reservation with immutable one-build quota E: M item recipes plus one
generation root, Fragment and WindowCanvas. A temporary doubled table boots the
backing with 2E slots; the stored table and every build ticket still grant E.
Recipe identity and M participate in generic definition compatibility, including
clones and custom LazyView-derived nodes. Changing either requires a new Boundary.

The warmed zero-node-upstream claim covers **only the outer generation allocation
domain**. Nested Boundary residents and nested seats are excluded from both this
claim and preserve-installed failure handling; the nested Boundary node itself
uses an outer slot. A LazyView remounted inside an outer generation obtains a new
bank. States, definition clones, ItemIndex, strings and native allocations are
also outside the node-storage certificate.

The closed replacement policy keeps Keyed's `RETIRE_BEFORE_BUILD` behavior and
single E backing. LazyView uses `PRESERVE_INSTALLED`: WAITING demand, no outstanding
root return, and free E capacity admit one strict candidate while the installed
generation stays linked. Candidate B ATTACHes before A synchronously DETACHes at
commit. Warm-up must cover the observed-state A+B peak. Incomplete candidates
use the same discard doors; the installed generation and bindings survive.

A shared retirement helper records only the old or discarded generation root,
never descendants, as the request's single return obligation. Recording does not
mark demand. Detach remains synchronous; slots return only after child-first
reclaim. The existing drain tail wakes waiting demand without a fresh State event.
Unknown/exhausted classes have no heap fallback, and terminal warm refusals do
not poll themselves. Window selection always publishes the window and structure
revision as facts, including counts above M. Declaration refuses an over-M key
before constructing a generation; the same wall covers cold and direct entry.

Costs: recipe emission walks its own at-most-32 leaves once at installation;
normalization is quadratic in those leaves. Admission examines its own class
free lists up to E slots. Reclaim walks E residents against 2E backing rows,
O(M²) for a fixed item recipe; no foreign Boundary rows are searched. Two envelopes
remain resident for the Boundary lifetime. These are structural costs, not native
runtime timing claims. Pins live in LazyViewTests, SeatBuildRequestTests,
SeatReservationTests and the C++98 compile pairs.

Selection is bounded in total list size N for fixed window size K. Declaration,
indexing, projection, and retirement visit O(K) owned residents; existing generic
seat-ledger/observation matching can add K-dependent costs described above. This
is not a measured native timing claim. PR 1's N-dependent counters remain
historical baseline evidence; PR 2 renews Null counts and allocation ceilings.
The #639 LazyFlex page-flip timings apply only to that former all-N Show policy.
Toolbox timing and golden acceptance belong to #990 PR 3.

`LOKA_LAZYFLEX_MAX_ITEMS` remains a reserved-list-capacity admission contract,
not a window or timing bound. `LazyFlex`, its Props/Node/status family and its
header are removed; `LazyColumn` and `LazyRow` are fixed-grid helpers for
`LazyView`. See [LazyView.hpp](../common/app/nodes/nestable/LazyView.hpp),
[LazyLayout.hpp](../common/app/layout/LazyLayout.hpp), and the LazyView/LazyLayout
contract tests for exact surfaces and evidence.

### Vertical variable-height lists

`LazyList` shares LazyView's key, reservation, bounded value capture and
saved-tail delivery. Each owner maintains one prefix table of capacity+1 ints.
Cold mount, width/source changes and missed publications cost up to N height
queries. For eligible immediate deltas from a READY predecessor, UPDATE and
INSERT sample one source row and repair the suffix, and REMOVE samples none.
A fallback rebuild reuses any sampled row. Scrolling a completed table needs two binary
searches and no height queries.

Each source or resident height evaluation borrows a fresh stack offer. Within
one evaluation the app can issue zero or more plain Text queries. Scene forwards
each query in constant time from mount, including the first composition. The
loan closes before the detach or unmount walk and opens again on attach. The rail measures one
string, synchronously, without pumping or walking rows. A missing Scene or
unsupported controller declines. LazyMatch classifies a source value before
projecting it and measures a resident through its installed arm ordinal.

A refused query in a source scan aborts before committing the sampled row.
The prefix owner discards its completed stamp (earlier ends may already have
changed), records the attempted stamp and admission, and publishes INVALID.
Equal notifications and clean drains perform no work. The next distinct
admission, including position-only scrolling, can retry that stamp. Invalid
dimensions and sum overflow retain their permanent per-stamp failure. Within
one row, any rail refusal takes precedence over invalid inputs and later successes.

Each generation allocates K index rows and K+1 aligned integer ends in one
block (zero bytes for an empty window). Replacement can hold both blocks
until retirement. Capture seeds the absolute origin from the same checked
table as the captured values. Each completed matching-source/structure table
rechecks the installed base, including pending replacement. Source rebinding
retains the old base until full replay settles. Delivery marks local ends stale
before calling the item's Props applier. Without an active loan, each admitted
preparation during delivery measures the currently installed Props and leaves
the ends stale. Such a layout sees the old height before assignment and the
new height afterward. The first independent layout after delivery measures
again. A refusal earns no item wake. The owning entry combines accepted work,
width, extent/status and base changes into one layout request.
The compose tail services carried debt and checks the installed base after
replacement.

Canvas preflight reads the current owner extent in O(1). Only an admitted
nonempty pass prepares local ends. A new width, attempted Props application or
reattach costs up to K measurements of actual resident Props. Equal clean
offers reuse completed results and permanent bad-input failures. A transient
measurement refusal leaves the local slice incomplete and the preparation key
empty. Canvas visits zero children and reports the full owner bottom even when
the owner is READY. Its next actual traversal retries at the same width.
Previously placed native children can remain visible. Neither failure path
schedules its own retry. During traversal the generation
lends its ends and snapshots its base, width and extent. Nested admission of
the same Canvas borrows the outer pass by reference and queues one later layout
on release, including when delivery is in progress. After current-extent
admission, the rail checks the borrowed bottom before visiting a child. A
successful variable traversal reports width and bottom from that same loan.
No child can alter its siblings' offers within that pass. Local invalid height
skips every child while retaining the current source's full bottom. ScrollView
owns translation and range. Native timing and runtime evidence are rig-specific.
