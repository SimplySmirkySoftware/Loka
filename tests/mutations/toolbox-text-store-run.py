#!/usr/bin/env python3
"""Kill host pins and package Classic-only mutants, restoring each source and build."""

import argparse
from pathlib import Path
import shutil
import signal

from window_mutations import ROOT, run

TEXT = Path("apple/toolbox/src/text")
STORE = TEXT / "ToolboxTextStore.cpp"
MARK = TEXT / "ToolboxChangeMark.hpp"
VEHICLE = Path("tests/toolbox/text-store/main.cpp")
CONTROLLER = Path("apple/toolbox/src/ToolboxScenePlatformController.cpp")
HOST_BUILD = ["cmake", "--build", "--preset", "testing", "--target", "LokaContractTests", "-j8"]
PPC_BUILD = ["cmake", "--build", "--preset", "retro68-ppc-release", "--target", "LokaToolboxTextStore_APPL", "-j8"]
BINARY = Path("build/retro68/ppc/Release/tests/toolbox/text-store/LokaToolboxTextStore.bin")

# Old text must identify exactly one edit site. Keep each mutated MacBinary in
# its own directory so the HFS application name and resource fork stay intact.
MUTATIONS = {
    "destructor-skips-parking": (CONTROLLER,
        "this->textParking_.destroy();\n#endif\n  drainNativeHandleBuckets();\n  if (clipRgn_)",
        "// omitted parking shutdown\n#endif\n  drainNativeHandleBuckets();\n  if (clipRgn_)"),
    "latch-never-clears": (MARK, "this->edited_ = false;", "// leave latched"),
    "skip-attach": (STORE, "status = TXNAttachObjectToWindow(object, parking.world(), false);", "status = noErr;"),
    "skip-entry-observations": (VEHICLE,
        "TextStoreAccess::entry(row, n + 1);\n    TextStoreAccess::entry(row, n);", "(void)n;"),
    "invert-version": (MARK, "version > 0x01008000UL", "version <= 0x01008000UL"),
    "placement-offset-ignored": (STORE,
        "placement.kind() == TextPlacement::END\n"
        "        || (placement.kind() == TextPlacement::AT_UTF8_OFFSET && source.logicalOffset() <= placement.utf8Offset())",
        "placement.kind() == TextPlacement::END"),
    "parking-refusal-class": (TEXT / "ToolboxTextParking.cpp",
        ": TEXT_STORE_REFUSED_UNSUPPORTED;", ": TEXT_STORE_REFUSED_ALLOCATION;"),
    "allocation-refusal-class": (STORE, "status == noErr || status == memFullErr ?", "status == noErr ?"),
    "capacity-refusal-class": (STORE, "return TEXT_STORE_REFUSED_CAPACITY;", "return TEXT_STORE_REFUSED_ALLOCATION;"),
    "scalar-refusal-class": (STORE, "return TEXT_STORE_REFUSED_NOT_REPRESENTABLE;", "return TEXT_STORE_REFUSED_CAPACITY;"),
}
HOST = {
    "latch-never-clears": [("testToolboxTextStoreChangeMark", "!mark.take()")],
    "invert-version": [("testToolboxTextStoreVersion10", "!TextensionAdmitsTextStore(0x01008000UL)"),
                       ("testToolboxTextStoreVersion13", "TextensionAdmitsTextStore(0x01308000UL)")],
}


def verify(name, phase, folder):
    host = name in HOST
    log = folder / f"{phase}-build.log"
    if run(HOST_BUILD if host else PPC_BUILD, log):
        raise RuntimeError(f"{name}: build failed, see {log}")
    if host:
        for pin, expression in HOST[name]:
            log = folder / f"{phase}-{pin}.log"
            command = ["ctest", "--test-dir", "build/Testing", "-R", f"^{pin}$", "--no-tests=error",
                       "-j4", "--timeout", "120", "--output-on-failure"]
            status = run(command, log)
            if phase == "mutant":
                if not status or "LOKA_VERIFY failed: " + expression not in log.read_text():
                    raise RuntimeError(f"{name}: missing expected failure, see {log}")
            elif status:
                raise RuntimeError(f"{name}: {phase} failed, see {log}")
    elif phase == "mutant":
        shutil.copy2(ROOT / BINARY, folder / BINARY.name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mutation", nargs="?", default="all", choices=["all", *MUTATIONS])
    choice = parser.parse_args().mutation

    def terminate(signum, frame):
        raise SystemExit(128 + signum)

    signal.signal(signal.SIGTERM, terminate)
    for name, (relative, old, new) in MUTATIONS.items():
        if choice not in ("all", name):
            continue
        folder = ROOT / "build/toolbox-text-store-mutations" / name
        folder.mkdir(parents=True, exist_ok=True)
        path = ROOT / relative
        original = path.read_bytes()
        if original.count(old.encode()) != 1:
            raise ValueError(f"{name}: anchor mismatch in {relative}")
        verify(name, "baseline", folder)
        try:
            path.write_bytes(original.replace(old.encode(), new.encode()))
            verify(name, "mutant", folder)
        finally:
            path.write_bytes(original)
            verify(name, "restored", folder)
        if name in HOST:
            print(f"[killed] {name}", flush=True)
        else:
            print(f"[runtime] {name}: needs ClassicMac run", flush=True)


if __name__ == "__main__":
    main()
