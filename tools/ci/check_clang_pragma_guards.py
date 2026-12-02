#!/usr/bin/env python3
"""Reject #pragma clang outside a branch that positively mentions __clang__.

This is a token check. It excludes immediate negation of __clang__ or
defined(__clang__), but does not evaluate expressions or expand macros.
A condition containing || never guards, because another operand can enable
the branch on a compiler that is not Clang. Each #elif starts
a fresh condition and #else supplies none. Multiline raw strings are outside
the scope of this directive scanner.
"""

import os
from pathlib import Path
import re
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[2]
SHIPPING = ("apple", "common", "win32", "web", "example")
SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inc", ".m", ".mm")
DIRECTIVE = re.compile(r"\s*#\s*(\w+)\b(.*)")
COMMENT_OR_LITERAL = re.compile(r"""//.*|/\*.*?(?:\*/|$)|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'""")
CLANG_TERM = re.compile(r"(!\s*\(*\s*)?(?:\bdefined\s*\(?\s*)?\b__clang__\b")


def logical_lines(source):
    """Splice backslash-newlines while retaining each directive's physical start."""
    pending = ""
    start = 1
    for number, line in enumerate(source, 1):
        if line.endswith("\\\n"):
            pending += line[:-2]
            continue
        yield start, pending + line.rstrip("\n")
        pending = ""
        start = number + 1
    if pending:
        yield start, pending


def directives(source):
    in_comment = False
    for number, line in logical_lines(source):
        if in_comment:
            _, end, line = line.partition("*/")
            if not end:
                continue
            in_comment = False

        def mask(match):
            nonlocal in_comment
            token = match[0]
            if token.startswith("/*"):
                in_comment = token.find("*/", 2) < 0
            return " " if token.startswith("/") else "0"

        match = DIRECTIVE.match(COMMENT_OR_LITERAL.sub(mask, line))
        if match:
            yield number, match[1], match[2].strip()


def scan(path):
    branches = []
    findings = []
    guarded = 0
    with path.open(encoding="utf-8", errors="replace") as source:
        for number, kind, argument in directives(source):
            if kind in ("if", "ifdef", "ifndef", "elif", "else"):
                positive = (
                    kind not in ("ifndef", "else")
                    and "||" not in argument
                    and any(term[1] is None for term in CLANG_TERM.finditer(argument))
                )
                if kind in ("elif", "else"):
                    if not branches:
                        findings.append((number, f"unmatched #{kind}"))
                        continue
                    branches[-1] = (branches[-1][0], positive)
                else:
                    branches.append((number, positive))
            elif kind == "endif":
                if branches:
                    branches.pop()
                else:
                    findings.append((number, "unmatched #endif"))
            elif kind == "pragma" and re.match(r"clang\b", argument):
                if any(positive for _, positive in branches):
                    guarded += 1
                else:
                    findings.append((number, "unguarded #pragma clang"))
    findings.extend((opening, "unterminated #if") for opening, _ in branches)
    return guarded, findings


def main(paths):
    if not paths:
        tracked = subprocess.check_output(["git", "ls-files", "-z", "--", *SHIPPING], cwd=ROOT)
        paths = [ROOT / name for name in os.fsdecode(tracked).split("\0") if name.endswith(SUFFIXES)]
    guarded = findings = 0
    for path in map(Path, paths):
        count, issues = scan(path)
        guarded += count
        findings += len(issues)
        for number, message in issues:
            display = path.relative_to(ROOT) if ROOT in path.parents else path
            print(f"{display}:{number}: {message}")
    print(f"Files scanned: {len(paths)}, guarded pragmas: {guarded}, findings: {findings}")
    return int(bool(findings))


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
