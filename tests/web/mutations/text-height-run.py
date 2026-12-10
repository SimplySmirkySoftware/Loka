#!/usr/bin/env python3
"""Build and test twelve Web text-height mutations, then restore and verify the candidate."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
controller = root / "web/src/WebScenePlatformController.cpp"
build_dir = root / "build/wasm/testing"
build = ["cmake", "--build", str(build_dir), "--target", "LokaWebTests", "-j8"]
test = ["ctest", "--test-dir", str(build_dir), "-R", "^webRail$", "-j4",
        "--timeout", "300", "--output-on-failure", "--no-tests=error"]
log_dir = Path(tempfile.mkdtemp(prefix="web-text-height-", dir="/tmp"))
mutations = [
    ("width", "out = TextAdvance(*built);", "out = built->extent().width;"),
    ("single-line", "build(text, constraint, false, built)", "build(text, constraint, true, built)"),
    ("non-ok", "!= WEB_MEASURE_OK)\n    return false;", "!= WEB_MEASURE_OK)\n    return true;"),
    ("unguarded-width", "  if (width < 0 || width > SHRT_MAX)\n    return false;\n", ""),
    ("default-font", "const WebTextConstraint constraint(WebFontKey(style)",
     "(void)style;\n  const WebTextConstraint constraint(WebFontKey(TextStyle())"),
    ("button-inset", "out = TextAdvance(*built);", "out = TextAdvance(*built) + 2 * (kWebButtonInsetY + kWebButtonBorder);"),
    ("leak-success", "  temporary.replace(built);\n", "  (void)temporary;\n"),
    ("drop-truncation", "const WebTextConstraint constraint(WebFontKey(style), block,",
     "BlockStyle plain = block;\n  plain.hasTruncation_ = false;\n  const WebTextConstraint constraint(WebFontKey(style), plain,"),
    ("clamp-width", "static_cast<short>(width)", "static_cast<short>(width < 1 ? 1 : width)"),
    ("width-low-byte", "constraint(WebFontKey(style), block, static_cast<short>(width))",
     "constraint(WebFontKey(style), block, static_cast<short>(width & 0xff))"),
    ("take-token", "  WebTextSnapshot *built = 0;\n", "  WebTextSnapshot *built = 0;\n  (void)this->session_.tokens().take();\n"),
    ("word-as-char", "const WebTextConstraint constraint(WebFontKey(style), block,",
     "BlockStyle wrapping = block;\n  if (wrapping.hasWrap_ && wrapping.wrap_ == TEXT_WRAP_WORD)\n"
     "    wrapping.wrap(TEXT_WRAP_CHAR);\n  const WebTextConstraint constraint(WebFontKey(style), wrapping,"),
]


def run(command, name, check=True):
    with (log_dir / name).open("wb") as log:
        return subprocess.run(command, cwd=root, stdout=log, stderr=subprocess.STDOUT, check=check)


def main():
    original = controller.read_bytes()
    start = original.index(b"bool WebScenePlatformController::queryTextHeight(")
    end = original.index(b"bool WebScenePlatformController::queryNaturalWidth(", start)
    body = original[start:end]
    run(build, "baseline-build")
    run(test, "baseline-test")
    survived = []
    try:
        for name, old, new in mutations:
            if body.count(old.encode()) != 1:
                raise ValueError("missing or ambiguous mutation anchor: " + name)
            controller.write_bytes(original[:start] + body.replace(old.encode(), new.encode()) + original[end:])
            run(build, name + "-build")
            result = run(test, name, check=False)
            output = (log_dir / name).read_text()
            if result.returncode == 0:
                survived.append(name)
                print(name, "survived", flush=True)
            elif "TextProjectionTests.cpp:" in output and "LOKA_VERIFY failed" in output:
                print(name, "killed", flush=True)
            else:
                raise RuntimeError("test failed without the height discriminator: " + name)
    finally:
        controller.write_bytes(original)
        run(build, "restored-build")
        run(test, "restored-test")
    return bool(survived)


if __name__ == "__main__":
    print("logs", log_dir, flush=True)
    raise SystemExit(main())
