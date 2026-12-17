# Project rules

This file holds the rules an agent could break before knowing which document to
open. The rest of the contract lives in the documents linked here, and those
are equally binding: **when a line below names a document for your change, read
that section before designing, briefing, editing, or reviewing.** Follow only
the documents your change touches.

[DESIGN.md](DESIGN.md) routes design questions; headers and discriminating tests
are authoritative for exact API and behavior. For proposals and for choosing
between plausible implementations, follow [PHILOSOPHY.md](PHILOSOPHY.md).

Keep this file under 32 KiB: Codex loads no more than that by default and drops
the tail. Add a rule here as one or two sentences and a link. Counts, approvals,
revisions, and coverage status stay in their own record and are linked, not copied.

## Stop First
- Hard stop unless explicitly justified: new `dangerously*` usage; cross-boundary mutable state sharing; Node/Boundary directly owning platform handles without a projection seam; raw callbacks/thunks stored across Boundary lifetimes; update-loop or lifecycle behavior changes without tests or TODO coverage; or a public API whose ownership/lifecycle meaning is ambiguous.
- If a request is ambiguous, stop and ask before implementing. In a delegated non-interactive run (`codex exec`), stop only for a question that changes ownership, lifetime, or a frozen ruling; for anything else, mirror the nearest existing shape, record the assumption in the PR body, and continue.
- If a path looks fragile, hard to reason about, or likely to cause intermittent bugs, prefer a small refactor toward a simpler structure first. If no low-risk refactor is apparent, stop and tell the user before building on it.
- When independent findings point at the same missing concept, do not add another invisible coupling: park the fix, keep its failure-mode tests as acceptance criteria, fix the structure, then fix the bug on the new shape (PHILOSOPHY "Safe By Shape").
- When an implementation reveals a gap in the framework itself (a step every rail or next resident would repeat by hand, a fact the kernel cannot carry, a wall only a friend list can enforce), do not work around it. Name it in the PR body, open a design rally page for it (one topic, one page, REFUTE before freeze), and sequence the follow-up before the next feature that would repeat the workaround. [Worked example](docs/REVIEW_HISTORY.md#873--delivery-sites-listed-per-rail)

## Licensing
- Commit only material that is original to this repository or carries an explicit license permitting redistribution here. This includes anything embedded in a package, disk image, screenshot fixture, or test resource. If the license is uncertain, stop and ask the human.
- Third-party content may be used at development time, but pipelines that consume it must keep their outputs under `build/` (ignored) and must not offer a way to write into tracked paths. Original hand-authored assets are committable as themselves; the reproducible-from-an-in-repo-generator bar applies to pipeline outputs.

## Agent Workflow
- Agents work in git worktrees owned by an **agent-side clone**, never by the human's clone, because a worktree there takes its branch away from the human: `git -C <agent-clone> worktree add <path> -b <branch> origin/main`, on the WSL filesystem. Win32 verification places its trees differently; follow the win32-verify skill.
- Produce runtime evidence on the owning rig (Win32 VM, MAME, the macOS rigs) yourself for a class S candidate. Ask the human only when no rig covers the change, and then hand over built-and-ready: push the branch, state in one place the exact command and what a pass looks like, and keep working on the next thing.
- Handoff assets travel with the branch: commit the fixture the repro needs, or the script that generates it, and name its path. `build/` is not transferred.
- Do not amend commits, except for small fixes found immediately after a commit.

## Core Constraints
- C++98 is the baseline for code that ships, unless a narrower file- or platform-specific rule allows otherwise. Tooling that only inspects the code should use the newest compilers and analyzers aggressively, provided the check never becomes a prerequisite for building or running Loka, does not change what ships, and has its invocation and result in the PR.
- Prefer compile-time errors over runtime checks (templates, inheritance constraints, SFINAE). TypeTag checks are automatic where `static_assert` exists; in C++98 builds they stay behind explicit `LOKA_*_CHECK_TYPETAG` gates.
- C++ exceptions are disabled: no `try`/`catch`, no throwing. Use `assert` for contract violations, and explicit error handling with nothrow/nullable patterns in Classic builds.
- All UI and DSL logic runs on the Main Thread. Concurrency belongs to platform implementations, which dispatch results back to the Main Thread.
- Never hardcode secrets or PII; use env vars and avoid logging sensitive data.
- Use English for code comments, code-facing docs, and API/design notes that ship, unless a file already has a localized convention. Use `/** ... */` for shipped concepts and contracts, `//` for local implementation notes.

## Ownership And State
The full rules are in [Design rules: ownership and state](docs/DesignRules.md#ownership-and-state). Read that section before adding or changing a state, binding, Flow, owner, cache, or teardown path. Always:
- Parent owns child-facing state by default; cross-boundary sharing is explicit, through a meaningful owner or facade. `currentBoundary()` is the owner-side path, `findBoundary()` is direct-parent borrowed access only.
- Prefer immutable completed values, small scopes, and one explicit owner for each mutation. If it is unclear whether a feature should favor immutable structure or measured mutation, confirm before implementing.
- Do not add a primitive member (a `bool`, a counter, an index) to an existing type unless it has exactly one writer, its owner is its only reader, and it cannot be derived. [Gate 1 (6)](docs/ReviewPolicy.md#shape-review-gates)
- Create Node/Boundary state with `state()` / `declareStates()`, keep `NodeState<T>` inside its owner, and pass `.state()` where read-only live state is needed. Every `dangerously*` use is a design event that requires explicit review.
- Declare bindings only in `declareBindings(BindingToken&)`; `attachNode` is for attach-scoped resource work.
- Write a tracker-registered `MutableState<T>` only inside that tracker's transaction.
- Store long-lived Flow chains in `FlowSlot<T>` or an equivalent lifecycle-aware slot, and do not share mutable state between unrelated Flows.
- Detach work is synchronous; memory reclamation waits for the owning clock and fires nothing observable. Never `delete` chain residents inside rebuild/apply passes.
- Build a replacement fully before committing it; on failure, restore whatever was consumed. Failure degrades in two directions: preserve live truth, but clear derived or applied-state caches. Handle a null `clone()` at every call site.

## Requests, Input, And Focus
- Before changing rail input entries, request delivery, or a command endpoint, read [Request delivery](docs/DesignRules.md#requests-input-and-focus). Requests are delivered only at the completion of an entry operation, never from a shared helper; a request whose effect accumulates is a `RequestQueue<T, N>`.
- Before changing focus, read [Focus design](docs/FocusDesign.md#from-agentsmd). Before changing text editing, read [Text document design](docs/TextDocumentDesign.md#from-agentsmd): the body lives once, in the native editor's store. For both, rails never write the fact from native notifications.

## Design Taste
The full rules are in [Design rules: design taste](docs/DesignRules.md#design-taste). Read them before adding a type, a public API, or an internal extraction. Always:
- Make ownership, lifecycle, mutability, and update flow visible in names and types, so the code can be reviewed by shape. If a reviewer cannot quickly tell who owns a value or when it changes, split it, rename it, or document the risk.
- App-facing APIs express intent, not platform mechanics, and must not leave room for competing interpretations.
- If two sites must agree to stay correct, give the shared fact one named home, or keep the pair adjacent with a cross-reference.
- Report presence and value from one query (`bool queryX(T &out)`); do not add an independent `hasX()`.
- Use a plain `enum` for a closed set. Omit `default:` when switching over it; a trailing `_COUNT` stays last.

## DSL And Composition
- An application boundary composes once per mount. Values that change reach nodes as State props; structure that changes is a seat (Match/Show, Keyed). The kernel has no recompose door; do not reintroduce one. [Keyed declaration seats](docs/KeyedSeatDesign.md)
- For composition form, Props/Definition conventions, and example style, follow [docs/API_STYLE.md](docs/API_STYLE.md). Before changing lazy lists, read [their rules](docs/DesignRules.md#lazy-lists).
- Use DSL-style chaining and avoid local temporaries where possible. Prefer `this->` for member access.
- Prefer `deferBind` for UI projection or lazy updates; use `bind` only when immediate recompute is required.
- `dynamic_cast` is prohibited in DSL/scene code. Use virtual `asXxx()` methods or `NodeKind` checks.
- Keep default attr structs small PODs (roughly <= 16-32 bytes); route heavier payloads through extended attr types or external state handles.

## Platform Rules
Core stays neutral; UI layers follow platform-native naming and conventions. Read the matching section before designing, editing, or reviewing **any** diff on that surface:
- `win32/`: [Win32 rules](docs/PlatformRules.md#win32). Text and paths use the `W` entry points, window classes use the matching `W` register/create/default family, and no path flattened to UTF-8 reaches a narrow CRT call. The compiler does not catch every violation, so scan the diff for them.
- `apple/macos/` and macOS examples: [macOS rules](docs/PlatformRules.md#macos). Library/core is non-ARC, must run on Tiger's Objective-C 1 runtime, never uses `obj->ivar`, and synthesizes only `assign` properties.
- `apple/toolbox/`, Classic UI, and 68k hot paths: [Classic rules](docs/PlatformRules.md#classic-and-performance). Use Toolbox/Control Manager APIs, not Carbon/Cocoa; avoid iostreams; keep transient data out of DSL props. Optimize for 68030-era hardware without regressing low-end 68k.
- Mark every compatibility claim as either `build-verified` (compiles/links) or `runtime-verified` (launched/tested on target OS/hardware).

## Review And Verification
[docs/ReviewPolicy.md](docs/ReviewPolicy.md) is the one home of the review classes, gates, and evidence. Read the parts your class requires before designing, briefing, or reviewing. In short:
- Route a change by the surface it touches, never by line count, and name its class in the PR body: E (editorial), C (contract or evidence, including this file), or S (shape: any executable or configured surface, or a test expectation). Ambiguous cases take the higher class. [Review Paths](docs/ReviewPolicy.md#review-paths)
- Class C cites the source of each changed claim and gets one independent read. Class S runs Gate 1 before the brief, Gate 2 on the committed candidate before the PR, and the pre-PR fixed point in the codex-delegate skill. Each gate leaves a written list, even when it finds nothing. [Shape Review Gates](docs/ReviewPolicy.md#shape-review-gates)
- Every added door or call path carries a cost line: who calls it, how often, and whose rows it walks. Repeated findings on one axis return the change to design.
- A PR touching lifetime, ownership, or allocation answers the [lifecycle questions](docs/ReviewPolicy.md#lifecycle-review-questions) first. A non-trivial change passes the [complexity gate](docs/ReviewPolicy.md#complexity-gate) and records its `Review risk profile`.
- Bug fixes show red->green, refactoring is pinned before and after in `testing` and `testing-asan`, and wiring changes are mutation-backed. When the headless suite cannot discriminate, verify on the affected OS; print every skipped branch. [Verification Policy](docs/ReviewPolicy.md#verification-policy-for-bug-fixes-and-refactoring)

## Debugging
- Verify a failure mechanism by instrumentation before pinning it or writing it down; do not infer it from reading code.
- A silent probe proves nothing until it has been shown to fire. Give it a positive control.
- Before chasing a crash, a dirty-routing regression, or a Classic app that quits silently, read [Investigation rules](docs/debugging.md#investigation-rules).

## Build And Test
- Build and run the relevant tests before committing code or test changes whenever a runnable environment exists (e.g. Linux/WSL headless), even for "obviously correct" changes.
- Keep every generated tree under `build/` in purpose-specific subfolders; `build/Testing` is the canonical test build (`cmake -S . -B build/Testing -DTEST_BUILD=ON`).
- Unmount a Retro68 `.dsk` before rebuilding. If Classic output looks corrupted or unchanged, unmount, rebuild, and retry first.
- Before adding test-only access, a failure-injection hook, a compile-time contract pin, or an example target, read [Test and example conventions](CONTRIBUTING.md#test-and-example-conventions). Test hooks never live in production translation units.
