#!/usr/bin/env python3
"""Run each page 27 mutation against a baseline-green worktree and restore it."""

from pathlib import Path
import subprocess
import sys


# Match the observed failure as well as the exit code. An unrelated failure
# (for example a host compiler error) cannot kill a mutation.
MUTATIONS = [
    ("skip sort", "list(SORT pic_FILES COMPARE STRING CASE SENSITIVE)", "",
     "modern pack differs from the oracle"),
    ("IDs from zero", "set(id 0)", "set(id -1)", "modern pack differs from the oracle"),
    ("Classic PNG payload names", "set(extension pict)", "set(extension png)",
     "missing Classic payload 1.pict"),
    ("drop payload dependencies", ' ${payloads} "${LOKA_LRPC}"', ' "${LOKA_LRPC}"',
     "cannot read asset payload"),
    ("drop placement", ' ${placement} DEPENDS', ' DEPENDS', "initial Classic placement missing"),
    ("admit 17 files", "count GREATER 16", "count GREATER 17",
     "configure accepted 'FILES contains 17'"),
    ("admit folded duplicates", "if(folded IN_LIST seen)", "if(FALSE)",
     "configure accepted 'pictures/A.png'"),
    ("skip tool check", "function(_loka_picture_check_tool variable)",
     "function(_loka_picture_check_tool variable)\n  return()",
     "configure accepted 'LOKA_LRPC'"),
    ("drop producer dependency", 'add_dependencies("${target}" "${target}-pictures")', "",
     "Pictures.hpp: No such file"),
]


def main():
    root = Path(sys.argv[1]).resolve()
    module = root / "cmake/LokaPictures.cmake"
    original = module.read_bytes()
    command = [sys.executable, str(root / "tests/scripts/PicturePackBuildTest.py"),
               str(root), str(root / "build/picture-pack-mutations")]
    subprocess.run(command, check=True)
    failed = []
    for name, old, new, evidence in MUTATIONS:
        if original.count(old.encode()) != 1:
            raise ValueError(f"{name}: mutation site is not unique")
        mutated = original.replace(old.encode(), new.encode())
        try:
            module.write_bytes(mutated)
            result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    text=True)
        finally:
            module.write_bytes(original)
        if result.returncode and evidence in result.stdout:
            print(f"[killed] {name}: {evidence}", flush=True)
        else:
            print(f"[{'unclassified' if result.returncode else 'survived'}] {name}\n{result.stdout}",
                  flush=True)
            failed.append(name)
    return bool(failed)


if __name__ == "__main__":
    sys.exit(main())
