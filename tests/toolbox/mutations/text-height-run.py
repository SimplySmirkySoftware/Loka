#!/usr/bin/env python3
"""Mutate one Toolbox height rule at a time, then restore and retest the candidate."""
from pathlib import Path
import resource
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
src = root / "apple/toolbox/src"
context = src / "context/ToolboxTextContext.cpp"
render = src / "ToolboxRender.cpp"
metrics = src / "ToolboxLayoutMetrics.hpp"
scope = src / "context/ToolboxLayoutUtil.cpp"
build_dir = root / "build/Testing"
logs = Path(tempfile.mkdtemp(prefix="toolbox-text-height-", dir="/tmp"))
seed = "state.lineHeight = ToolboxLayoutMetrics::kRootLineHeight;"
call = "state, native, WrapMode(block), TruncationMode(block)"
mutations = [
    ("query-pitch", [(context, seed, "state.lineHeight = 12;")]),
    ("root-divergence", [(render, seed, "state.lineHeight = 14;"),
                         (metrics, "kRootLineHeight = 14;", "kRootLineHeight = 15;")]),
    ("single-line", [(context, call, call.replace("WrapMode(block)", "loka::app::TEXT_WRAP_NONE"))]),
    ("missing-inset", [(context, "static_cast<short>(geometry.height + extra);",
                        "static_cast<short>(count * geometry.linePitch);")]),
    ("unguarded-width", [(context, "  if (width < 0 || width > SHRT_MAX)\n    return false;\n", "")]),
    ("default-font", [(context, "descriptor(style);\n  ToolboxTextMeasureScope measure(*this, descriptor, TOOLBOX_MEASURE_QUIET);",
                       "descriptor;\n  ToolboxTextMeasureScope measure(*this, descriptor, TOOLBOX_MEASURE_QUIET);")]),
    ("leak-port", [(scope, "  SetPort(this->previousPort_);", "  (void)this->previousPort_;")]),
    ("native-build-refusal", [(context, "if (!measure.valid() || !native.build(text))\n    return false;",
                               "if (!measure.valid())\n    return false;\n  if (!native.build(text))\n    return true;")]),
    ("word-as-char", [(context, call, call.replace("WrapMode(block)", "(WrapMode(block) == loka::app::TEXT_WRAP_WORD"
                                                     " ? loka::app::TEXT_WRAP_CHAR : WrapMode(block))"))]),
    ("count-plus-one", [(context, "return walk(native, width, wrap, 0, count);",
                         "if (!walk(native, width, wrap, 0, count))\n      return false;\n    ++count;\n    return true;")]),
    ("wrap-at-zero", [(context, "const bool wraps = state.width > 0 &&", "const bool wraps = state.width >= 0 &&")]),
    ("pitch-high", [(context, " || linePitch <= 0 || linePitch > SHRT_MAX)", " || linePitch <= 0)")]),
    ("busy-query", [(context, "measure(*this, descriptor, TOOLBOX_MEASURE_QUIET);", "measure(*this, descriptor);")]),
    ("pitch-equals-zero", [(context, " || linePitch <= 0 || linePitch > SHRT_MAX)", " || linePitch == 0 || linePitch > SHRT_MAX)")]),
    ("pitch-at-max", [(context, " || linePitch <= 0 || linePitch > SHRT_MAX)", " || linePitch <= 0 || linePitch >= SHRT_MAX)")]),
    ("count-guard-at-max", [(context, "count > static_cast<std::size_t>(SHRT_MAX / geometry.linePitch)",
                             "count >= static_cast<std::size_t>(SHRT_MAX / geometry.linePitch)")]),
    ("height-guard-at-max", [(context, "if (geometry.height + extra > SHRT_MAX)", "if (geometry.height + extra >= SHRT_MAX)")]),
    ("busy-on-refusal", [(context, "if (!measure.valid() || !native.build(text))\n    return false;",
                          "if (!measure.valid())\n    return false;\n  if (!native.build(text))\n  {\n"
                          "    BusyScope busy(this->cursorOwner());\n    return false;\n  }")]),
    ("pitch-low", [(context, " || linePitch <= 0 || linePitch > SHRT_MAX)", " || linePitch > SHRT_MAX)")]),
]


def run(command, name, check=True):
    with (logs / name).open("wb") as log:
        return subprocess.run(command, cwd=root, stdout=log, stderr=subprocess.STDOUT, check=check)


def build_and_test(name, root_pin=False, check=True):
    targets = ["LokaToolboxScrollRequestTests"]
    tests = "^testToolboxTextHeight$"
    if root_pin:
        targets.append("LokaToolboxGapTests")
        tests = "^testToolbox(TextHeight|Gap_root)$"
    run(["cmake", "--build", str(build_dir), "-j8", "--target", *targets], name + "-build")
    return run(["ctest", "--test-dir", str(build_dir), "-R", tests, "-j4", "--timeout", "120",
                "--output-on-failure", "--no-tests=error"], name, check)


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    print("logs", logs, flush=True)
    build_and_test("baseline", root_pin=True)
    survived = []
    try:
        for name, edits in mutations:
            originals = {}
            try:
                for path, old, new in edits:
                    source = path.read_bytes()
                    if source.count(old.encode()) != 1:
                        raise ValueError("missing or ambiguous mutation anchor: " + name)
                    originals[path] = source
                    path.write_bytes(source.replace(old.encode(), new.encode()))
                root_pin = name == "root-divergence"
                result = build_and_test(name, root_pin=root_pin, check=False)
                output = (logs / name).read_text()
                if result.returncode == 0:
                    survived.append(name)
                    print(name, "survived", flush=True)
                elif ("ToolboxTextHeightPins.hpp:" in output and "LOKA_VERIFY failed" in output
                      and (not root_pin or "a->offer.lineHeight == ToolboxLayoutMetrics::kRootLineHeight" in output)):
                    print(name, "killed", flush=True)
                else:
                    raise RuntimeError("missing expected height discriminator: " + name)
            finally:
                for path, original in originals.items():
                    path.write_bytes(original)
    finally:
        build_and_test("restored", root_pin=True)
    return bool(survived)


if __name__ == "__main__":
    raise SystemExit(main())
