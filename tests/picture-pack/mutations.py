#!/usr/bin/env python3
"""Run each picture pack mutation against a baseline-green worktree and restore it."""

import os
from pathlib import Path
import shutil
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
    ("swap Classic payload references",
     r'string(APPEND manifest "bag ${id}\nasset ${id} image ${name} ${relative}\n")',
     r'''set(row_payload "${relative}")
    if(kind STREQUAL "retro68" AND id LESS_EQUAL 2)
      math(EXPR other "3 - ${id}")
      set(row_payload "payload/${other}.pict")
    endif()
    string(APPEND manifest "bag ${id}\nasset ${id} image ${name} ${row_payload}\n")''',
     "Classic pack differs from the independent oracle"),
    ("drop payload dependencies", ' ${payloads} "${LOKA_LRPC}"', ' "${LOKA_LRPC}"',
     "cannot read asset payload"),
    ("drop placement", ' ${placement} DEPENDS', ' DEPENDS', "initial Classic placement missing"),
    ("admit 17 files", "count GREATER 16", "count GREATER 17",
     "configure accepted 'FILES contains 17'"),
    ("admit folded duplicates", "if(folded IN_LIST seen)", "if(FALSE)",
     "configure accepted 'pictures/A.png'"),
    ("skip tool check", "if(NOT result STREQUAL expected)", "if(FALSE)",
     "configure accepted 'LOKA_LRPC'"),
    ("drop clean registration", "  if(destination)\n", "  if(FALSE)\n",
     "clean left the placed pack"),
    ("drop producer dependency", 'add_dependencies("${target}" "${target}-pictures")', "",
     "Pictures.hpp: No such file"),
]


# Each Web mutation keeps the producer and the loose PNGs in place.
WEB_MUTATIONS = [
    ("drop pack embed", 'target_link_options("${target}" PRIVATE "${mapping}")', "",
     "Web module omitted the picture pack"),
    ("drop pack link dependency", 'target_link_options("${target}" PRIVATE "${mapping}")',
     '''target_link_options("${target}" PRIVATE "${mapping}")
    get_property(deps TARGET "${target}" PROPERTY LINK_DEPENDS)
    list(REMOVE_ITEM deps "${pack}")
    set_property(TARGET "${target}" PROPERTY LINK_DEPENDS "${deps}")''',
     "pack alone did not relink the Web module"),
    ("skip pack collision check", '_loka_web_embed_mapping("${target}" "${pack}" "${pic_PACK}" file mapping)',
     '''string(REPLACE "@" "@@" source "${pack}")
    set(mapping "--embed-file=${source}@/app/${pic_PACK}")
    set_property(TARGET "${target}" APPEND PROPERTY LINK_DEPENDS "${pack}")''',
     "configure accepted 'conflicting destination'"),
]


def main():
    root = Path(sys.argv[1]).resolve()
    module = root / "cmake/LokaPictures.cmake"
    original = module.read_bytes()
    mutations = MUTATIONS
    if shutil.which("emcmake"):
        mutations = mutations + WEB_MUTATIONS
    else:
        print("[skip] Web picture pack mutations require emcmake", flush=True)
    for name, old, _, _ in mutations:
        if original.count(old.encode()) != 1:
            raise ValueError(f"{name}: expected exactly one mutation site before starting")
    env = dict(os.environ, LC_ALL="C")
    command = [sys.executable, str(root / "tests/scripts/PicturePackBuildTest.py"),
               str(root), str(root / "build/picture-pack-mutations")]
    subprocess.run(command, check=True, env=env)
    failed = []
    for name, old, new, evidence in mutations:
        mutated = original.replace(old.encode(), new.encode())
        try:
            module.write_bytes(mutated)
            result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    text=True, env=env)
        finally:
            module.write_bytes(original)
        _, exception, message = result.stdout.rpartition("\nAssertionError:")
        if result.returncode and exception and evidence in message:
            print(f"[killed] {name}: {evidence}", flush=True)
        else:
            print(f"[{'unclassified' if result.returncode else 'survived'}] {name}\n{result.stdout}",
                  flush=True)
            failed.append(name)
    if module.read_bytes() != original:
        raise RuntimeError("module differs from its pre-run bytes")
    print("module restored")
    return bool(failed)


if __name__ == "__main__":
    sys.exit(main())
