#!/usr/bin/env python3
"""Challenge macOS text height rules on the rig, or verify anchors with --check."""
import argparse
from pathlib import Path
import resource
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
SOURCE = ROOT / "apple/macos/src/context/MacTextContext.mm"
RUNNER = ROOT / "build/macos/Debug/apple/macos/LokaTestsMacOS"
AGREEMENT = "testMacTextHeightAgreement"
REFUSALS = "testMacTextHeightRefusals"
WIDTH = "  if (width < 0 || width > SHRT_MAX)\n    return false;"
BUILD = """  const MacTextVersion version =
      BuildTextVersion(TextInputs(text, style, block), this, &constraint, MacTextVersion::Measure(), 0);"""
MUTATIONS = [
    ("placed-width", "projectLength(0, width)", "projectLength(1, width)", REFUSALS),
    ("ignore-wrap", BUILD, "  loka::app::BlockStyle unwrapped(block);\n"
     "  unwrapped.wrap(loka::app::TEXT_WRAP_NONE);\n" + BUILD.replace("style, block", "style, unwrapped"), AGREEMENT),
    ("missing-inset", "measurementToLu(size.height) + 2", "measurementToLu(size.height)", REFUSALS),
    ("undeclared-style", BUILD, "  (void)style;\n" + BUILD.replace("text, style, block",
                                                                 "text, loka::app::TextStyle(), block"), AGREEMENT),
    ("always-declared", ": loka::app::TextProps::hasDeclaredLayoutStyle(this->style_, this->block);",
     ": true;", AGREEMENT),
    ("unguarded-width", WIDTH, "", REFUSALS),
    ("overwrite-refusal", WIDTH, WIDTH.replace("return false;", "{ out = 0; return false; }"), REFUSALS),
    ("natural-policy", BUILD, "  NSSize natural = NSZeroSize;\n" + BUILD.replace("Measure(), 0", "Measure(), &natural"),
     AGREEMENT),
    ("unbounded-height", "  if (height < 1 || height > SHRT_MAX)\n    return false;\n", "", REFUSALS),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    options = parser.parse_args()
    original = SOURCE.read_bytes()
    for name, anchor, _, _ in MUTATIONS:
        if original.count(anchor.encode()) != 1:
            raise ValueError("missing or ambiguous anchor: " + name)
    if options.check:
        print(f"{len(MUTATIONS)} unique mutation anchors matched")
        return 0

    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    logs = Path(tempfile.mkdtemp(prefix="mac-text-height-", dir="/tmp"))
    print(f"Logs in {logs}", flush=True)

    def run(args, name, check=True):
        with (logs / name).open("wb") as log:
            return subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=check)

    def build(tag):
        run(["cmake", "--build", "--preset", "macos-tests", "-j8"], tag + "-build")

    def baseline(tag):
        build(tag)
        for test in (AGREEMENT, REFUSALS):
            run([str(RUNNER), test], tag + "-" + test)

    baseline("baseline")
    survivors = []
    try:
        for name, anchor, replacement, test in MUTATIONS:
            try:
                SOURCE.write_bytes(original.replace(anchor.encode(), replacement.encode()))
                build(name)
                result = run([str(RUNNER), test], name, check=False)
                output = (logs / name).read_bytes()
                if result.returncode == 0:
                    survivors.append(name)
                    print(name, "survived", flush=True)
                elif b"MacTextHeightTests.mm:" in output and b"LOKA_VERIFY failed" in output:
                    print(name, "killed", flush=True)
                else:
                    raise RuntimeError("missing height discriminator: " + name)
            finally:
                SOURCE.write_bytes(original)
    finally:
        baseline("restored")
    return int(bool(survivors))


if __name__ == "__main__":
    raise SystemExit(main())
