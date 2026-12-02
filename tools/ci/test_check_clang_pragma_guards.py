from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


CHECKER = Path(__file__).with_name("check_clang_pragma_guards.py")
PRAGMA = "#pragma clang diagnostic push"


class ClangPragmaGuardTests(unittest.TestCase):
    def check(self, source, guarded, issues=()):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "fixture.mm"
            path.write_text(source, encoding="utf-8")
            result = subprocess.run([sys.executable, CHECKER, path], capture_output=True, text=True)
        expected = [f"{path}:{line}: {message}" for line, message in issues]
        expected.append(f"Files scanned: 1, guarded pragmas: {guarded}, findings: {len(issues)}")
        self.assertEqual(result.stdout.splitlines(), expected, result.stderr)
        self.assertEqual(result.returncode, int(bool(issues)))

    def test_default_scan_uses_only_tracked_shipping_sources(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            checker = root / "tools/ci" / CHECKER.name
            checker.parent.mkdir(parents=True)
            shutil.copyfile(CHECKER, checker)
            subprocess.run(["git", "init", "-q"], cwd=root, check=True)
            for name in ("common/ok.hh", "apple/notes.txt", "tests/test.cpp", "build/gen.c"):
                path = root / name
                path.parent.mkdir(exist_ok=True)
                path.write_text("" if name == "common/ok.hh" else PRAGMA, encoding="utf-8")
                subprocess.run(["git", "add", "-f", "--", name], cwd=root, check=True)
            (root / "common/untracked.h").write_text(PRAGMA, encoding="utf-8")
            result = subprocess.run([sys.executable, checker], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(result.stdout.strip(), "Files scanned: 1, guarded pragmas: 0, findings: 0")

    def test_unguarded(self):
        self.check(PRAGMA, 0, [(1, "unguarded #pragma clang")])
        for condition in ("#ifndef __clang__", "#if !defined(__clang__)", "#if ! defined __clang__",
                          "#if ! __clang__", "#if __clang___suffix", "#if X /* __clang__ */",
                          "#if defined(__clang__) || defined(__GNUC__)"):
            with self.subTest(condition=condition):
                self.check(f"{condition}\n{PRAGMA}\n#endif", 0, [(2, "unguarded #pragma clang")])

    def test_positive_mentions(self):
        for condition in ("#ifdef __clang__", "#if defined(__clang__)",
                          "#if defined(__clang__) && __clang_major__ >= 3", "#if __clang__"):
            with self.subTest(condition=condition):
                self.check(f"{condition}\n{PRAGMA}\n#endif", 1)

    def test_sibling_branches_and_outer_guard(self):
        self.check(f"""#ifdef __clang__
#if X
{PRAGMA}
#else
{PRAGMA}
#endif
#else
{PRAGMA}
#endif
#if X
#elif defined(__clang__)
{PRAGMA}
#elif OTHER
{PRAGMA}
#endif
{PRAGMA}
""", 3, [(8, "unguarded #pragma clang"), (14, "unguarded #pragma clang"),
         (16, "unguarded #pragma clang")])

    def test_comments_literals_and_other_pragmas(self):
        self.check(f'''// {PRAGMA}
/*
{PRAGMA}
*/
const char *s = "/*";
#pragma GCC diagnostic push
// continued comment \\
{PRAGMA}
{PRAGMA}
''', 0, [(9, "unguarded #pragma clang")])

    def test_continuations_and_directive_spacing(self):
        self.check("#  if defined(\\\n__clang__)\n# pragma clang diagnostic push\n#endif\n"
                   "# pragma \\\n clang diagnostic pop\n", 1, [(5, "unguarded #pragma clang")])

    def test_malformed_nesting(self):
        self.check("#endif\n#if X\n#ifdef __clang__\n#elif Y\n#endif", 0,
                   [(1, "unmatched #endif"), (2, "unterminated #if")])
