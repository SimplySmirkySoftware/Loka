#!/usr/bin/env python3
"""Challenge each Win32 height rule against the real context on the GDI host."""
from pathlib import Path
import resource
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = root / "win32/src/context/Win32TextContext.cpp"
build = root / "build/Testing"
logs = Path(tempfile.mkdtemp(prefix="win32-text-height-", dir="/tmp"))
width_guard = "  if (width < 0 || width > SHRT_MAX)\n    return false;"
font = "const HFONT minimumFont = ResolveTextFont(style, this);"
mutations = [
    ("placed-width", "nativeLength(0, width)", "nativeLength(1, width + 1)"),
    ("ignore-wrap", "if (GeneratesLines(block))", "if (false)"),
    ("truncation-declared", "if (GeneratesLines(block))", "if (GeneratesLines(block) && !block.hasTruncation_)"),
    ("missing-inset", "measurementToLu(rc.bottom - rc.top) + 8", "measurementToLu(rc.bottom - rc.top)"),
    ("display-minimum", font, "const HFONT minimumFont = this->displayFont();"),
    ("undeclared-font", font, "const HFONT minimumFont = style.declaresFont() ? ResolveTextFont(style, this) : this->displayFont();"),
    ("unguarded-width", width_guard, ""),
    ("dc-on-refusal", "ReleaseDC(hwnd, hdc) != 0;\n    if (!measured", "(!measured || ReleaseDC(hwnd, hdc) != 0);\n    if (!measured"),
    ("minimum-release", "if (!measured || !restored || !released)", "(void)released;\n    if (!measured || !restored)"),
    ("table-release", "if (!released || !joined", "(void)released;\n    if (!joined"),
    ("rectangle-release", "return measured && restored && released;", "(void)released;\n  return measured && restored;"),
    ("height-at-max", "if (height > SHRT_MAX)", "if (height >= SHRT_MAX)"),
    ("font-restore", "RestoreFont(hdc, previousFont)", "true"),
    ("ellipsis-wrap", "&& !(block.hasTruncation_ && block.truncation_ == loka::app::TEXT_TRUNCATION_ELLIPSIS);", ";"),
    ("overwrite-refusal", width_guard, width_guard.replace("return false;", "{ out = 0; return false; }")),
]


def run(command, name, check=True):
    with (logs / name).open("wb") as log:
        return subprocess.run(command, cwd=root, stdout=log, stderr=subprocess.STDOUT, check=check)


def build_and_test(name, check=True):
    run(["cmake", "--build", str(build), "-j8", "--target", "LokaWin32AttributedTextHostTests"], name + "-build")
    return run(["ctest", "--test-dir", str(build), "-R", "^testWin32TextHeightHost$", "-j4", "--timeout", "120",
                "--output-on-failure", "--no-tests=error"], name, check)


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    original = source.read_bytes()
    for name, anchor, _ in mutations:
        if original.count(anchor.encode()) != 1:
            raise ValueError("missing or ambiguous anchor: " + name)
    print("logs", logs, flush=True)
    build_and_test("baseline")
    survived = []
    try:
        for name, anchor, replacement in mutations:
            source.write_bytes(original.replace(anchor.encode(), replacement.encode()))
            result = build_and_test(name, check=False)
            if result.returncode == 0:
                survived.append(name)
                print(name, "survived", flush=True)
            elif "Win32TextHeightPins.inc:" in (logs / name).read_text() and "LOKA_VERIFY failed" in (logs / name).read_text():
                print(name, "killed", flush=True)
            else:
                raise RuntimeError("missing height discriminator: " + name)
    finally:
        source.write_bytes(original)
        build_and_test("restored")
    return bool(survived)


if __name__ == "__main__":
    raise SystemExit(main())
