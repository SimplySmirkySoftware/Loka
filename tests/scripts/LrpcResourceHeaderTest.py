#!/usr/bin/env python3

import os
import pathlib
import subprocess
import sys
import tempfile


def fail(message):
    raise SystemExit("LrpcResourceHeaderTest: " + message)


def run(command, expected=0, env=None):
    completed = subprocess.run(command, text=True, capture_output=True, env=env)
    if completed.returncode != expected:
        fail(
            "expected exit {}, got {}\nstdout:\n{}\nstderr:\n{}".format(
                expected, completed.returncode, completed.stdout, completed.stderr
            )
        )
    return completed


def check_picture_outputs(root, lrpc, compiler):
    manifest = root / "pictures.txt"
    package = root / "PICT.LRP"
    header = root / "Symbols.hpp"
    catalog = root / "Pictures.hpp"
    stamp = root / "PICT.stamp"
    payload = root / "icon.bin"
    outputs = (package, header, catalog, stamp)

    def pack(picture_path=catalog, expected=0, env=None):
        return run([lrpc, "pack", manifest, "-o", package, "--header", header,
                    "--pictures", picture_path, "--stamp", stamp], expected, env)

    def temporary(path):
        return path.with_name(path.name + ".tmp")

    def snapshot():
        return {p: p.read_bytes() for p in root.iterdir() if p.is_file()}

    manifest.write_bytes(b"bag Data\nasset 1 audio Sound icon.bin\n\n# comment\nbag Map\nasset 42 image \xc0\xaf icon.bin\n")
    before = snapshot()
    refused = run([lrpc, "pack", manifest, "-o", package, "--pictures", catalog], expected=1)
    if refused.stderr.splitlines() != ["lrpc: {}:6: picture name is not valid UTF-8".format(manifest)] or snapshot() != before:
        fail("invalid UTF-8 did not preserve outputs and identify the physical source line")

    manifest.write_bytes(b"bag Map\nasset 2001 image Pictures/map.png icon.bin\n")
    before = snapshot()
    if "portable C++ symbol path" not in pack(expected=1).stderr or snapshot() != before:
        fail("typed-header refusal must precede publication")

    catalog.write_bytes(b"existing catalog\x00")
    before = snapshot()
    pack(expected=1)
    if snapshot() != before:
        fail("typed-header refusal replaced a seeded catalog")

    manifest.write_bytes(b"bag Map\nasset 42 image UI/Icon icon.bin\n")
    for args in (["--pictures"], ["--pictures", ""], ["--pictures", catalog, "--pictures", header]):
        before = snapshot()
        run([lrpc, "pack", manifest, "-o", package] + args, expected=2)
        if snapshot() != before:
            fail("invalid --pictures arguments published an output")
    pack()
    if any(not p.is_file() or temporary(p).exists() for p in outputs):
        fail("combined generation did not publish exactly the requested outputs")
    source = root / "compile.cpp"
    source.write_text('#include "Pictures.hpp"\n#include "Pictures.hpp"\n'
                      'int main() { return Pictures::Catalog.rows[0].id == 42UL ? 0 : 1; }\n')
    run([compiler, "-std=c++98", "-pedantic-errors", "-I",
         pathlib.Path(__file__).resolve().parents[2] / "common", "-fsyntax-only", source])

    for other in (manifest, payload, package, header, stamp):
        for alias in (other, temporary(other)) if other in outputs else (other,):
            before = snapshot()
            refused = pack(alias, expected=1)
            if not ("same file" in refused.stderr or "overwrite" in refused.stderr) or snapshot() != before:
                fail("catalog collision changed a file or missed its diagnostic: " + str(alias))

    # Put every other role at Pictures.hpp.tmp to exercise the opposite direction.
    for other in (manifest, payload, package, header, stamp):
        alias = temporary(catalog)
        other.rename(alias)
        if other == payload:
            manifest.write_bytes(manifest.read_bytes().replace(b"icon.bin", alias.name.encode()))
        args = [lrpc, "pack", manifest, "-o", package, "--header", header,
                "--pictures", catalog, "--stamp", stamp]
        before = snapshot()
        refused = run([alias if arg == other else arg for arg in args], expected=1)
        if not ("same file" in refused.stderr or "overwrite" in refused.stderr) or snapshot() != before:
            fail("catalog staging collision changed a file or missed its diagnostic: " + str(other))
        alias.rename(other)
        if other == payload:
            manifest.write_bytes(manifest.read_bytes().replace(alias.name.encode(), b"icon.bin"))

    for blocked, message in ((catalog, "cannot write picture catalog"), (stamp, "cannot write stamp")):
        temporary(blocked).write_bytes(b"owned by another run")
        before = snapshot()
        if message not in pack(expected=1).stderr or snapshot() != before:
            fail("staging failure changed an existing file or stranded a staging file")
        temporary(blocked).unlink()

    manifest_a = manifest.read_bytes()
    manifest_b = manifest_a.replace(b"42 image", b"43 image")
    manifest.write_bytes(manifest_b)
    pack()
    generation_b = {p: p.read_bytes() for p in outputs}

    for failed in outputs:
        manifest.write_bytes(manifest_a)
        pack()
        generation_a = {p: p.read_bytes() for p in outputs}
        if any(generation_a[p] == generation_b[p] for p in outputs):
            fail("fixture must distinguish both generations of every output")
        manifest.write_bytes(manifest_b)
        env = dict(os.environ, LOKA_LRPC_TEST_FAIL_COMMIT_PATH=str(failed))
        pack(expected=1, env=env)
        if any(temporary(p).exists() for p in outputs):
            fail("commit failure stranded staging files")
        for p in outputs:
            if failed == package:
                expected = generation_a[p]
            elif p == package or (failed == stamp and p != stamp):
                expected = generation_b[p]
            else:
                expected = None
            actual = p.read_bytes() if p.exists() else None
            if actual != expected:
                fail("{} has unexpected contents after {} rename failure".format(p.name, failed.name))


def main():
    if len(sys.argv) != 3:
        fail("expected <lrpc> <c++ compiler>")
    lrpc = pathlib.Path(sys.argv[1])

    with tempfile.TemporaryDirectory(prefix="loka-lrpc-header-") as root_text:
        root = pathlib.Path(root_text)
        payload = root / "icon.bin"
        manifest = root / "manifest.txt"
        package = root / "ASSETS.LRP"
        header = root / "R.hpp"
        stamp = root / "ASSETS.stamp"
        payload.write_bytes(b"resource bytes")
        check_picture_outputs(root, lrpc, sys.argv[2])
        manifest.write_text(
            "bag Main\nasset 42 image UI/Icon icon.bin\n", encoding="ascii"
        )

        run(
            [
                str(lrpc),
                "pack",
                str(manifest),
                "-o",
                str(package),
                "--header",
                str(header),
                "--stamp",
                str(stamp),
            ]
        )
        generated = header.read_text(encoding="ascii")
        if "const AssetRef Icon = {42UL, 0," not in generated:
            fail("generated header does not contain the typed UI/Icon symbol")
        if not package.is_file():
            fail("pack did not commit ASSETS.LRP")
        if (
            package.with_name(package.name + ".tmp").exists()
            or header.with_name(header.name + ".tmp").exists()
            or stamp.with_name(stamp.name + ".tmp").exists()
        ):
            fail("successful pack stranded a staging file")

        # A generated output cannot alias an input. The check happens before
        # any staging file is created, so the manifest remains byte-identical.
        original_manifest = manifest.read_bytes()
        collision_package = root / "collision.LRP"
        refused = run(
            [
                str(lrpc),
                "pack",
                str(manifest),
                "-o",
                str(collision_package),
                "--header",
                str(manifest),
            ],
            expected=1,
        )
        if "would overwrite the input" not in refused.stderr:
            fail("input/header collision did not report the protected input")
        if manifest.read_bytes() != original_manifest or collision_package.exists():
            fail("refused input/header collision changed an input or output")

        # Invalid C++ names fail before replacing either previously good
        # artifact. This is the no-sanitize wall: ambiguity is a build error.
        manifest.write_text(
            "bag Main\nasset 42 image UI/bad-name icon.bin\n", encoding="ascii"
        )
        old_package = package.read_bytes()
        old_header = header.read_bytes()
        refused = run(
            [
                str(lrpc),
                "pack",
                str(manifest),
                "-o",
                str(package),
                "--header",
                str(header),
            ],
            expected=1,
        )
        if "portable C++ symbol path" not in refused.stderr:
            fail("bad resource symbol did not report the header contract")
        if package.read_bytes() != old_package or header.read_bytes() != old_header:
            fail("bad resource symbol replaced a previously good artifact")

        # Root values would collide with R's package-wide AssetCount and
        # Assets vocabulary. Refuse the ambiguous surface before committing.
        manifest.write_text(
            "bag Main\nasset 42 image Flat icon.bin\n", encoding="ascii"
        )
        refused = run(
            [
                str(lrpc),
                "pack",
                str(manifest),
                "-o",
                str(package),
                "--header",
                str(header),
            ],
            expected=1,
        )
        if "must include a namespace" not in refused.stderr:
            fail("flat resource symbol did not report the namespace contract")
        if package.read_bytes() != old_package or header.read_bytes() != old_header:
            fail("flat resource symbol replaced a previously good artifact")

        # Pin the unavoidable multi-file commit failure: once the package has
        # landed, neither an old header nor an old derived stamp may survive.
        manifest.write_text(
            "bag Main\nasset 43 image UI/NewIcon icon.bin\n", encoding="ascii"
        )
        environment = os.environ.copy()
        environment["LOKA_LRPC_TEST_FAIL_COMMIT_PATH"] = str(header)
        failed = run(
            [
                str(lrpc),
                "pack",
                str(manifest),
                "-o",
                str(package),
                "--header",
                str(header),
                "--stamp",
                str(stamp),
            ],
            expected=1,
            env=environment,
        )
        if "cannot commit resource header" not in failed.stderr:
            fail("injected header commit failure did not reach the intended door")
        if package.read_bytes() == old_package:
            fail("injected header commit failure did not follow package commit")
        if header.exists() or header.is_symlink():
            fail("header commit failure left a stale header")
        if stamp.exists() or stamp.is_symlink():
            fail("header commit failure left a stale companion stamp")
        if (
            package.with_name(package.name + ".tmp").exists()
            or header.with_name(header.name + ".tmp").exists()
            or stamp.with_name(stamp.name + ".tmp").exists()
        ):
            fail("header commit failure stranded a staging file")


if __name__ == "__main__":
    main()
