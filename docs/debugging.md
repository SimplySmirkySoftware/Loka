# Debugging Notes

This document collects practical debugging notes that do not fit cleanly into build instructions or API documentation.

## Older Xcode on Leopard

On some Leopard-era Xcode debugger setups, breakpoints placed in `.hpp` code may not bind or stop reliably. This tends to show up in inline or template-heavy paths and can affect both PPC and Intel builds.

If a user or AI agent is trying to debug a code path on Leopard and ordinary header-file breakpoints do not stop, check this behavior before assuming the breakpoint location is wrong.

For temporary investigation, inserting `raise(SIGTRAP);` in the executed code path is a practical workaround.

- Use it only as a local debugging aid.
- Remove it after the investigation is complete.
- Include `<signal.h>` when needed.

## Investigation Rules

- When a test pins known-bad behavior, verify the loss or failure mechanism by instrumentation before writing the pin comment; do not infer it from code reading alone.
- For cross-layer behavior changes, combine both review modes deliberately: close reading of the diff and instrumented verification of the claimed mechanism. Each catches a class the other misses.
- If a crash occurs, first confirm whether it reproduces on a modern OS build; use breakpoints, LLDB commands, and targeted logging to identify the cause quickly.
- For runtime behavior regressions in compose/dirty routing, prefer path verification before speculative edits: place breakpoints on the user action handler, observed-state thunk(s), `Scene`/`PlatformController` apply path, and the target node's `composeWithContext`/`composeNode`, then confirm where the flow stops.
- A silent instrument is indistinguishable from a healthy system. Before concluding anything from a probe that never fires — a breakpoint not hit, a log line never printed, a watch never triggered — prove the probe *can* fire: give it a positive control, or verify its placement against reality (for a breakpoint, byte-compare the target memory with the image it was derived from). [398: silent instrument](REVIEW_HISTORY.md#silent-instrument) Negative results carry evidence about the instrument first and the system second.
- A Classic application that returns to the Finder with no bomb and no dialog has usually aborted by contract, not "quit on its own": Retro68's `abort()` chain ends in `ExitToShell()`. An allocation failure is no longer silent: the Classic global `operator new` replacement (`apple/toolbox/src/ToolboxOperatorNew.cpp`) routes every plain-new/`std::vector` failure to `QuitForOutOfMemory` (`apple/toolbox/src/ToolboxOutOfMemory.cpp`), which shows the out-of-memory Stop alert before `ExitToShell()` whenever it can; the cases where it cannot are in that function. Only the `LokaNew`/`LokaAllocRaw` gate and nothrow `new` refuse with a null. [398: SIZE partition](REVIEW_HISTORY.md#size-partition) [1107: out-of-memory alert](REVIEW_HISTORY.md#1107--out-of-memory-alert)
