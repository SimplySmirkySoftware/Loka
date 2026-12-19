# Platform rules

> **Status:** Normative
>
> **Owns:** Repository-wide rules for Win32, macOS, and Classic/68k code
>
> **Does not own:** Exact API signatures, current counts, or approval status

`AGENTS.md` carries the short form of these rules and says when to read each
section. The wording below was relocated from it.

## Win32
- Win32 wide-API policy: for any Win32 entry point that carries user-visible text or a file path, use the `W` (UTF-16) variant and build the logical `String` from the UTF-16 buffer (`CreateWin32StringFromUtf16`) — never from an `A` variant's bytes. [Win32 wide API history](REVIEW_HISTORY.md#win32-wide-api) It applies to controls, common dialogs, window text and paths alike. Two exceptions: diagnostics (`OutputDebugStringA` and friends), which go `const char*` to the diagnostic seam by design and never reach an end user; and **documented test-only negative controls**, where a pin deliberately holds the loss mechanism in place so a regression fails instead of passing quietly, either by calling the `A` form (`tests/Win32EditTextBridgeTests.cpp`) or by building the code-page bytes an `A` form would return, without calling it (`tests/Win32FilePathTests.cpp`). A negative control must say in a comment why it is one.
- Win32 window-class corollary: register, create, and default windows with the matching `RegisterClassW`/`CreateWindowExW`/`DefWindowProcW` family even when the window name is empty. [Win32 wide API history](REVIEW_HISTORY.md#win32-wide-api)
- Win32 path policy: never hand a path flattened to UTF-8 to a narrow CRT call (`fopen`, `_open`, `stat`); go through `loka::platform::file::OpenRead` or another seam that materializes the native path. The Toolbox preference for `fopen`/`fread` under [Classic And Performance](#classic-and-performance) is about Classic paths and does not license a narrow open on Win32.
- Review lens for any diff touching `win32/`: scan the added lines for Win32 entry points ending in `A` (`...A(`, `OPENFILENAMEA`, `char buffer[MAX_PATH]`-shaped path handling). An `A` entry point on a text or path payload is a defect regardless of whether the current test data happens to be ASCII — the failure appears only with a full-width payload, and it appears far from the line that caused it.
- **The compile-time wide-API wall does not retire the review lens** (repository Win32 targets build with `UNICODE` and `_UNICODE`; [history](REVIEW_HISTORY.md#compile-time-wide-api-contract)). Explicit `...A` calls still compile, and a text-bearing message payload stays invisible because `LPARAM` erases the pointer type — `SendMessage(hwnd, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(bytes))` compiles under any setting. Those two shapes remain the reviewer's job permanently; the wall removes only the accidental unsuffixed case.
- The same lens must look past the added lines: when a diff gives an existing window new text or path traffic (`SetWindowTextW`, `SendMessageW(..., WM_SETTEXT, ...)`, `GetWindowText*`), check how that window's class was registered and created. [Win32 wide API history](REVIEW_HISTORY.md#win32-wide-api) A new custom window class must pair its register/create/default family and extend the class-family contract test.

## macOS
- macOS support policy: library/core implementation targets Tiger through Snow Leopard compatibility; consumer applications are expected to run on Big Sur and newer and may integrate modern Swift/C++ features at the app layer.
- Consumer-application boundary: the rule above applies to applications built on top of Loka, not to this repository's library/core/example/platform code unless a repository-specific rule says otherwise.
- macOS architecture policy: default local debug/test builds in `CMakePresets.json` and `.vscode` should follow the host's native architecture (do not pin `CMAKE_OSX_ARCHITECTURES` for the default debug path). Cross-arch/universal release work should use the dedicated external scripts such as `ub2`, not the default VSCode debug tasks.
- macOS Objective-C policy: library/core code must stay ObjC1-style manual memory management (non-ARC); `@property`/`@synthesize` are allowed, but direct ivar access (`obj->ivar`) is forbidden in all library/core Objective-C(++) under `apple/macos/src` and internal state access must go through private getter/setter methods (examples may diverge only when explicitly documented). Only `assign` properties may be synthesized: a synthesized `retain` or `copy` setter calls `objc_setProperty`, which Tiger's Objective-C 1 runtime lacks, so those accessors are written by hand; `tools/ci/check_macos_objc1_runtime.py` refuses that and every other runtime name Tiger does not export.
- macOS examples policy: example targets default to non-ARC for consistency with library/core; ARC is allowed only as an explicit per-target opt-in when integration requirements demand it.
- Objective-C property policy (library/core): when using `@property`, always declare explicit ownership semantics (`retain`/`assign`/`copy`) and avoid implicit/default memory behavior.
- macOS support terminology: mark compatibility claims explicitly as either `build-verified` (compiles/links) or `runtime-verified` (launched/tested on target OS/hardware); do not mix these terms.

## Classic And Performance
- Classic Mac UI uses Toolbox/Control Manager APIs; avoid Carbon/Cocoa in Classic paths.
- Classic stability: avoid transient data in DSL props (e.g., pass stable pointers/references); if props own data, ensure copy/clone rebinds internal pointers safely.
- Toolbox/68k binary size policy: avoid `std::fstream`/iostream-based file I/O in Classic paths because it pulls large libstdc++ locale/stream machinery; prefer C stdio (`fopen`/`fread`) or platform file APIs.
- Prefer intrusive linked lists over `std::vector` when elements are heap-allocated anyway; adding a `next_` pointer avoids separate allocations and reallocation costs. On 68k, this primitive approach often outperforms "smart" containers.
- Performance targeting policy: optimize primarily for 68030-era hardware and the repository's supported platform baselines; avoid regressions on low-end 68k (68000 / 68020) targets, but do not force 68k-first micro-optimizations without evidence.
- On 68k hot paths, avoid `StateStream` unless justified; manual `bind` + compute can be significantly faster for startup/compose.
- Performance triage steps: 1) reproduce on modern OS with profiling on, 2) capture tick breakdown, 3) isolate by commenting out components or toggling features, 4) optimize top hotspots first, 5) re-measure, 6) record findings in docs/TODO.md.
- For animated Classic UIs, prefer quantized output gating before expensive updates: if integer-position/rendered output is unchanged, skip rebuilding props/models and avoid `MutableState::set()`.
- On Toolbox hot paths, prefer simple `NodeContext`-local previous-state caching over pushing detailed dirty metadata through shared DSL/app models when the optimization is platform-specific.
- The dirty-rect heuristics from before the paint ledger (redraw triage order, redraw-area reduction, moving-rect erase) are superseded by context-owned damage with a counted fallback and kept only as [history](REVIEW_HISTORY.md#classic-redraw-heuristics-pre-paint-ledger).
