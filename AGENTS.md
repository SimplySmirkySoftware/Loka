# Project rules

This file holds the rules an agent could break before knowing which document to
open. The rest of the contract lives in the documents linked here, and those
are equally binding: **when a line below names a section for your change, read
it before designing, briefing, editing, or reviewing.** Follow only the
documents relevant to the question at hand.

[DESIGN.md](DESIGN.md) routes design questions; headers and discriminating tests
are authoritative for exact API and behavior. For proposals and for choosing
between plausible implementations, follow [PHILOSOPHY.md](PHILOSOPHY.md).

Keep this file under 32 KiB: Codex loads no more than that by default and drops
the tail. Add a rule here as one or two sentences and a link. Values
that change as work lands, including counts, approvals, revisions, and coverage
status, stay in their own record and are linked, not copied.

## Stop First
- Hard stop unless explicitly justified: new `dangerously*` usage; cross-boundary mutable state sharing; Node/Boundary directly owning platform handles without a projection seam; raw callbacks/thunks stored across Boundary lifetimes; update-loop or lifecycle behavior changes without tests or TODO coverage; or a public API whose ownership/lifecycle meaning is ambiguous.
- If a request is ambiguous, stop and ask before implementing. In a delegated non-interactive run (`codex exec`), stop only for a question that changes ownership, lifetime, or a frozen ruling; for anything else, mirror the nearest existing shape, record the assumption in the PR body, and continue.
- If a path looks fragile, hard to reason about, or likely to cause intermittent bugs, prefer a small refactor toward a simpler structure first. If no low-risk refactor is apparent, stop and tell the user before building on it.
- When a correct fix would add another invisible coupling and independent findings already point at the same missing concept, prefer parking the fix: keep its failure-mode tests as acceptance criteria, fix the structure first, then fix the bug on the new shape (PHILOSOPHY "Safe By Shape").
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
- Keep shipped code compatible with the project's target platforms. C++98 is the baseline unless a narrower file- or platform-specific rule explicitly allows otherwise. Tooling that only inspects the code should use the newest compilers and analyzers aggressively, provided the check never becomes a prerequisite for building or running Loka, does not change what ships, and has its invocation and result in the PR.
- Prefer compile-time errors over runtime checks (templates, inheritance constraints, SFINAE). TypeTag checks are automatic where `static_assert` exists; in C++98 builds they stay behind explicit `LOKA_*_CHECK_TYPETAG` gates.
- C++ exceptions are disabled: no `try`/`catch`, no throwing. Use `assert` for contract violations. Prefer explicit error handling and nothrow/nullable patterns in Classic builds.
- All UI and DSL logic runs on the Main Thread. Concurrency belongs to platform implementations, which dispatch results back to the Main Thread.
- Never hardcode secrets or PII; use env vars and avoid logging sensitive data.
- Use English for repository prose, including code comments, code-facing docs, and shipped API/design notes, unless the file already has an established localized convention. Non-English prose is otherwise for user conversation only. Use `/** ... */` for shipped concepts and contracts, `//` for local implementation notes.

## Ownership And State
The full rules are in [Design rules: ownership and state](docs/DesignRules.md#ownership-and-state). Read that section for changes involving state, new variables (especially member fields), bindings, Flows, ownership, caches, teardown, document windows, list publication or consumption, structural replacement, blob production, or scheduling from a scheduler callback. In short:
- Parent owns child-facing state and data by default. Cross-boundary sharing must be explicit and should use a meaningful owner or facade. `currentBoundary()` is the owner-side path, `findBoundary()` is direct-parent borrowed access only.
- Prefer immutable completed values, small scopes, and one explicit owner for each mutation. If it is unclear whether a feature should favor immutable structure or measured mutation, confirm before implementing.
- Do not add a primitive member (a `bool`, a counter, an index) to an existing type unless it has exactly one writer, its owner is its only reader, and it cannot be derived. [Gate 1 (6)](docs/ReviewPolicy.md#shape-review-gates)
- Create ordinary Node/Boundary-owned mutable state through lifecycle-aware APIs such as `state()` and `declareStates()`. Keep `NodeState<T>` inside its owner, except for the rail result channel in the full rule, and pass `.state()` where read-only live state is needed. Each new `dangerously*` usage requires explicit review.
- Declare bindings only in `declareBindings(BindingToken&)`; `attachNode` is for attach-scoped resource work.
- Write a tracker-registered `MutableState<T>` only inside that tracker's transaction.
- Long-lived Flow/StateStream chains owned by a Node or Boundary should live in `FlowSlot<T>` or an equivalent lifecycle-aware slot. Do not share mutable state between unrelated Flows just because a value must change.
- Detach work is synchronous; memory reclamation waits for the owning clock and fires nothing observable. Never `delete` chain residents inside rebuild/apply passes.
- Build a structural replacement fully before committing it, and restore anything consumed before a failed commit. On failure preserve live truth, but clear a derived or applied-state cache whose capture failed. Handle a null `clone()` at every call site.

## Requests, Input, And Focus
- Before changing rail input entries, request delivery, or a command endpoint, read [Request delivery](docs/DesignRules.md#requests-input-and-focus). Requests are delivered only at the completion of an entry operation, never from a shared helper; a request whose effect accumulates is a `RequestQueue<T, N>`.
- Before changing focus, read [Focus design](docs/FocusDesign.md#from-agentsmd). Before changing text editing, read [Text document design](docs/TextDocumentDesign.md#from-agentsmd): new work keeps the body once, in the native editor's store, and the shipped `TextEditor` path keeps working and takes fixes until the migration removes it. For both, rails never write the fact from native notifications.

## Design Taste
The full rules are in [Design rules: design taste](docs/DesignRules.md#design-taste). Read them when designing or changing a type, API, or internal abstraction, adding parallel logic, or maintaining an invariant across fields or sites. In short:
- Make ownership, lifecycle, mutability, and update flow visible in names and types, so the code can be reviewed by shape. If a reviewer cannot quickly tell who owns a value or when it changes, split it, rename it, or document the risk.
- App-facing APIs should express intent, ownership, and state flow rather than platform mechanics. Framework-facing names and contracts must not leave room for competing interpretations.
- If two sites must agree to stay correct, give the shared fact one named home, or keep the pair adjacent with a cross-reference.
- For a fact some targets cannot answer, report presence and value from one query (`bool queryX(T &out)`); do not add an independent `hasX()` virtual beside it.
- Use a plain `enum` where it already provides the type safety needed. Omit `default:` when switching over a closed enum. Add a trailing `_COUNT` when the set needs to be iterated, and insert new members before it.

## DSL And Composition
- An application boundary composes once per mount. Values that change reach nodes as State props; structure that changes is a seat (Match/Show, Keyed). The kernel has no recompose door; do not reintroduce one. Read [DSL and composition](docs/DesignRules.md#dsl-and-composition) before changing either path.
- For composition form, Props/Definition conventions, and example style, follow [docs/API_STYLE.md](docs/API_STYLE.md). Before changing lazy lists, read [their rules](docs/DesignRules.md#lazy-lists).
- Loka compose should use DSL-style chaining; avoid local temporaries where possible. Prefer `this->` for member access, consistently across the codebase.
- Prefer `deferBind` for UI projection or lazy updates; use `bind` only when immediate recompute is required.
- `dynamic_cast` is prohibited in DSL/scene code. Use virtual `asXxx()` methods or `NodeKind` checks. For type-specific Node access or default attr structs (small PODs, for 68k), read [Node and attr conventions](docs/DesignRules.md#node-and-attr-conventions).

## Platform Rules
Core stays neutral; UI layers should follow platform-native naming and conventions. Read the matching section before designing, editing, or reviewing **any** diff on that surface:
- `win32/`, and Win32 API use or Windows file-path handling anywhere else (tests, examples, tools): [Win32 rules](docs/PlatformRules.md#win32). User-visible text and paths use the `W` entry points (the section lists the two exceptions), window classes use the matching `W` register/create/default family, and no path flattened to UTF-8 reaches a narrow CRT call. The compiler does not catch every violation, so scan the diff for them.
- `apple/macos/`, library/core code built for macOS (including shared Apple code), macOS support claims, examples, build presets, editor tasks, and release scripts: [macOS rules](docs/PlatformRules.md#macos). Library/core is non-ARC, must run on Tiger's Objective-C 1 runtime, never uses `obj->ivar`, and synthesizes only `assign` properties.
- `apple/toolbox/`, Classic UI, 68k hot paths, container choices for heap-allocated residents, and performance work: [Classic and performance rules](docs/PlatformRules.md#classic-and-performance). Classic UI uses Toolbox/Control Manager APIs; in Classic paths avoid Carbon/Cocoa, iostream-based file I/O, and transient data in DSL props. Optimize primarily for 68030-era hardware and the repository's supported platform baselines, and avoid regressions on low-end 68k.
- Mark macOS compatibility claims, and every platform claim in a PR, as either `build-verified` (compiles/links) or `runtime-verified` (launched/tested on target OS/hardware).

## Review And Verification
[docs/ReviewPolicy.md](docs/ReviewPolicy.md) is the one home of the review classes, gates, and evidence. Read the parts your class requires before designing, briefing, or reviewing. When a condition summarized here changes there, change both in the same edit. In short:
- Route a change by the surface it touches, never by line count, and name its class in the PR body: E (editorial), C (contract or evidence, including this file), or S (shape: any executable or configured surface, or a test expectation). Ambiguous cases take the higher class. [Review Paths](docs/ReviewPolicy.md#review-paths)
- Class C cites the source of each changed claim and gets one independent read. Class S runs Gate 1 before the brief, Gate 2 on the committed candidate before the PR, and the pre-PR fixed point in the codex-delegate skill. Each gate leaves a written list, even when it finds nothing. [Shape Review Gates](docs/ReviewPolicy.md#shape-review-gates)
- Every added door or call path carries a cost line: who calls it, how often, and whose rows it walks. Repeated findings on the same design or lifecycle axis return the change to design.
- A PR touching lifetime, ownership, or allocation answers the [lifecycle questions](docs/ReviewPolicy.md#lifecycle-review-questions) first. A non-trivial change passes the [complexity gate](docs/ReviewPolicy.md#complexity-gate) and records its `Review risk profile`.
- Bug fixes show red->green, refactoring is pinned before and after in `testing` and `testing-asan`, and wiring changes are mutation-backed. When the headless suite cannot discriminate, verify on the affected OS; print every skipped branch. [Verification Policy](docs/ReviewPolicy.md#verification-policy-for-bug-fixes-and-refactoring)

## Debugging
- When a test pins known-bad behavior, verify the mechanism by instrumentation before writing the pin comment; do not infer it from code reading alone.
- A silent probe proves nothing until you show that it can fire: give it a positive control, or verify its placement against reality ([how](docs/debugging.md#investigation-rules)).
- For a cross-layer behavior change, a crash, a compose/dirty-routing regression, or a Classic app that quits silently, read [Investigation rules](docs/debugging.md#investigation-rules).

## Build And Test
- Build and run the relevant tests before committing code or test changes whenever a runnable environment exists (e.g. Linux/WSL headless), even for "obviously correct" changes.
- Keep every generated build tree under `build/` in purpose/platform-specific subfolders; `build/Testing` is the canonical test build (`cmake -S . -B build/Testing -DTEST_BUILD=ON`, then build/ctest from there).
- Unmount a Retro68 `.dsk` before rebuilding. If Classic output looks corrupted or unchanged, unmount, rebuild, and retry first.
- When adding or changing test-only access, simulating allocation or clone failure, working on or citing a compile-time contract pin, or adding an example target, read [Test and example conventions](CONTRIBUTING.md#test-and-example-conventions). `TEST_BUILD`-only hooks never live in production translation units.
