#!/usr/bin/env python3
"""Exercise the application's picture build graph using real host tools."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


NAMES = ["Pictures/probe-a.png", "probe-b.png"]
PACK = "PROBE.LRP"
CLASSIC = ["_LOKA_TEST_TARGET_KIND", "retro68"]


def run(*args, refusal=None):
    command = list(map(str, args))
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            encoding="utf-8", errors="replace")
    if refusal is None:
        if result.returncode:
            raise AssertionError(f"{command} failed:\n{result.stdout}")
    else:
        if result.returncode == 0:
            raise AssertionError(f"configure accepted {refusal[0]!r}")
        message = " ".join(result.stdout.split())
        for fragment in refusal:
            if fragment not in message:
                raise AssertionError(f"missing diagnostic {fragment!r}:\n{result.stdout}")
    return result.stdout


def build(tree):
    run("cmake", "--build", tree, "--target", "probe", "-j", "4")


def declaration(names, pack=PACK):
    return ["FILES", *names, "PACK", pack]


def configure(source, tree, generator, loka, tools, args, *, second="", refusal=None):
    lrpc, pictgen = tools
    return run("cmake", "-S", source, "-B", tree, "-G", generator, f"-DLOKA_SOURCE_DIR={loka}",
               f"-DLOKA_LRPC={lrpc}", f"-DLOKA_PICTGEN={pictgen}", f"-DSECOND_TARGET={second}",
               "-DPICTURE_ARGS=" + ";".join(args), refusal=refusal)


def outputs(tree):
    stage = tree / "probe-pictures"
    return stage / PACK, stage / "Pictures.hpp"


def project_copy(fixture, source):
    source.mkdir(parents=True)
    for name in ("CMakeLists.txt", "probe.cpp"):
        shutil.copy(fixture / "fixture" / name, source / name)
    shutil.copytree(fixture / "assets", source / "assets")


def exercise_builds(loka, work, generator, tools):
    fixture = loka / "tests/picture-pack"
    source = work / "app"
    project_copy(fixture, source)
    names = list(reversed(NAMES))
    oracle = tuple((fixture / "modern" / name).read_bytes() for name in (PACK, "Pictures.hpp"))
    tree = work / "modern"
    pack, catalog = outputs(tree)
    configure(source, tree, generator, loka, tools, declaration(names))
    build(tree)
    run(tree / "probe")
    assert pack.read_bytes() == oracle[0], "modern pack differs from the oracle"
    assert catalog.read_bytes() == oracle[1], "modern catalog differs from the oracle"
    assert not (tree / PACK).exists(), "generic kind placed a pack"

    configure(source, tree, generator, loka, tools, declaration(NAMES))
    build(tree)
    assert (pack.read_bytes(), catalog.read_bytes()) == oracle, "reversing FILES changed output"

    watched = (pack, catalog, tree / "probe", *(pack.parent / "payload").iterdir())
    before = [f.stat().st_mtime_ns for f in watched]
    build(tree)
    assert before == [f.stat().st_mtime_ns for f in watched], "untouched build rewrote output"

    # Make does not compare recipes. Reusing ordinal 1 for an older source
    # still has to replace the payload when configure changes the list.
    configure(source, tree, generator, loka, tools, ["FILES", NAMES[1]])
    build(tree)
    expected = (source / "assets" / NAMES[1]).read_bytes()
    assert (pack.parent / "payload/1.png").read_bytes() == expected, "ordinal kept stale bytes"
    assert expected in (pack.parent / "PICTURES.LRP").read_bytes(), "default pack missing payload"
    configure(source, tree, generator, loka, tools, declaration(names))
    build(tree)
    assert pack.read_bytes() == oracle[0], "restoring FILES did not restore the pack"
    pack_time = pack.stat().st_mtime_ns

    classic = work / "retro68"
    configure(source, classic, generator, loka, tools, declaration(names) + CLASSIC)
    build(classic)
    classic_pack, classic_catalog = outputs(classic)
    assert classic_catalog.read_bytes() == oracle[1], "Classic catalog differs from the oracle"
    original = classic_pack.read_bytes()
    placed = classic / PACK
    assert (classic / "placed.txt").read_text() == str(placed), "wrong LOKA_PICTURE_PACK"
    assert placed.is_file(), "initial Classic placement missing"
    assert placed.read_bytes() == original, "initial Classic placement differs"
    for ordinal, name in enumerate(NAMES, start=1):
        payload = classic_pack.parent / "payload" / f"{ordinal}.pict"
        direct = work / f"{ordinal}.pict"
        run(tools[1], source / "assets" / name, direct)
        assert payload.is_file(), f"missing Classic payload {ordinal}.pict"
        data = payload.read_bytes()
        assert data[:512] == bytes(512) and data[522:528] == bytes.fromhex("001102ff0c00"), \
            f"{payload.name} lacks its PICT v2 header"
        assert data == direct.read_bytes(), f"wrong staged PICT for {name}"

    manifest = work / "classic-oracle.txt"
    manifest.write_text("bag 1\nasset 1 image Pictures/probe-a.png 1.pict\n"
                        "bag 2\nasset 2 image probe-b.png 2.pict\n")
    oracle_pack = work / "classic-oracle.LRP"
    run(tools[0], "pack", manifest, "-o", oracle_pack)
    assert original == oracle_pack.read_bytes(), "Classic pack differs from the independent oracle"
    placed.unlink()
    build(classic)
    assert placed.read_bytes() == original, "deleted placed pack was not restored"

    shutil.copyfile(source / "assets" / NAMES[1], source / "assets" / NAMES[0])
    build(tree)
    assert pack.stat().st_mtime_ns != pack_time and pack.read_bytes() != oracle[0], \
        "PNG edit did not rebuild the modern pack"
    assert catalog.read_bytes() == oracle[1], "PNG edit changed the catalog"
    build(classic)
    assert classic_pack.read_bytes() != original, "PNG edit did not rebuild the Classic pack"
    assert placed.read_bytes() == classic_pack.read_bytes(), "placed pack stale after PNG edit"
    run("cmake", "--build", classic, "--target", "clean")
    assert not placed.exists(), "clean left the placed pack"
    return source


def exercise_web(loka, work, generator, tools):
    fixture = loka / "tests/picture-pack"
    source = work / "web source"
    tree = work / "web @ build"
    project_copy(fixture, source)
    args = ["emcmake", "cmake", "-S", source, "-B", tree, "-G", generator,
            f"-DLOKA_SOURCE_DIR={loka}", f"-DLOKA_PICTGEN={work / 'missing-pictgen'}"]
    missing = work / "missing-lrpc"
    run(*args, f"-DLOKA_LRPC={missing}", refusal=("LOKA_LRPC", str(missing)))
    args.append(f"-DLOKA_LRPC={tools[0]}")
    run(*args)
    build(tree)
    pack, header = outputs(tree)
    oracle = (fixture / "modern" / PACK).read_bytes()
    assert pack.read_bytes() == oracle, "Web pack differs from the modern oracle"
    assert header.read_bytes() == (fixture / "modern/Pictures.hpp").read_bytes()
    wasm = tree / "probe.wasm"
    assert oracle in wasm.read_bytes(), "Web module omitted the picture pack"

    # The plain executable above includes only LokaPictures. Now add the loose
    # inventory to exercise the same shared namespace as a Web application.
    args.append("-DEMBED_LOOSE_ASSETS=ON")
    run(*args)
    build(tree)

    # An edited PNG can also relink through the loose asset or compiled header.
    # Touch only the generated pack first to discriminate the pack's link edge.
    js = tree / "probe.js"
    before = js.stat().st_mtime_ns
    pack.touch()
    build(tree)
    assert js.stat().st_mtime_ns != before, "pack alone did not relink the Web module"
    shutil.copyfile(source / "assets" / NAMES[1], source / "assets" / NAMES[0])
    build(tree)
    changed = pack.read_bytes()
    assert changed != oracle and changed in wasm.read_bytes(), "PNG edit left a stale Web module"

    for name, diagnostic in [(PACK, "conflicting destination"), ("PROBE-LRP", "assembler symbols conflict")]:
        collision = source / "assets" / name
        collision.touch()
        run(*args, refusal=(diagnostic, name))
        collision.unlink()
    print(f"[pass] {generator} Web embed, relink and collisions")


def exercise_refusals(loka, work, generator, tools, source):
    tree = work / "refusals"
    assets = source / "assets"
    sample = assets / NAMES[1]
    (assets / "folder.png").mkdir()
    (assets / "link.png").symlink_to(sample)
    (assets / "linked").symlink_to("Pictures", target_is_directory=True)
    (assets / "pictures").mkdir(exist_ok=True)
    for name in ("Map.png", "Pictures/a.png", "pictures/A.png"):
        shutil.copyfile(sample, assets / name)
    many = [f"{i}.png" for i in range(17)]
    for name in many:
        shutil.copyfile(sample, assets / name)

    def reject(args, *diagnostic, **options):
        configure(source, tree, generator, loka, tools, args, refusal=diagnostic, **options)

    reject(["FILES"], "FILES contains 0")
    reject(declaration(many), "FILES contains 17")
    reject(declaration(["absent.png"]), "absent.png", "missing")
    reject(declaration(["map.png"]), "map.png", "on-disk spelling 'Map.png'")
    reject(declaration(["folder.png"]), "folder.png", "supply a PNG file")
    for name in ("link.png", "linked/probe-a.png"):
        reject(declaration([name]), name, "symbolic link")
    for name in ("x.PNG", "x.jpg", str(sample), "./x.png", "../x.png", "a/b/x.png",
                 "two words.png", "a#b.png", "a@b.png", "café.png", ".png", "Pictures/.png"):
        reject(declaration([name]), name, "use an ASCII .png")
    reject(declaration(["Pictures/a.png", "pictures/A.png"]), "pictures/A.png", "case folding")
    for pack in ("pictures.lrp", "A" * 28 + ".LRP", "CON.LRP", "A B.LRP", "PICTURES"):
        reject(declaration(NAMES, pack), pack, "non-device name")
    args = declaration(NAMES)
    reject(args, "probe already declared", second="probe")
    reject(args, PACK, "already claimed by probe", second="other")
    host_commands = ["cmake -S tools -B build/host-tools", "cmake --build build/host-tools"]
    missing = work / "absent-tool"
    non_executable = work / "tool.txt"
    non_executable.write_text("not an executable\n")
    exits_127 = work / "exits-127"
    exits_127.write_text("#!/bin/sh\nexit 127\n")
    exits_127.chmod(0o755)

    def reject_tool(tool_pair, declaration_args, diagnostic):
        output = configure(source, tree, generator, loka, tool_pair, declaration_args, refusal=diagnostic)
        assert "this machine's own architecture" in " ".join(output.split()), output
        commands = [line.strip() for line in output.splitlines() if line.strip().startswith("cmake ")]
        assert commands == host_commands, f"expected separate host build commands, got {commands!r}"

    for lrpc in (missing, non_executable, exits_127, Path("/bin/false")):
        reject_tool((lrpc, tools[1]), args, ("LOKA_LRPC", str(lrpc)))
    reject_tool((tools[0], missing), args + CLASSIC, ("LOKA_PICTGEN", str(missing)))
    configure(source, tree, generator, loka, (tools[0], missing), args)


def main():
    if not __debug__:
        sys.exit("Run PicturePackBuildTest.py without -O")
    start = time.monotonic()
    loka, scratch = (Path(arg).resolve() for arg in sys.argv[1:])
    scratch.mkdir(parents=True, exist_ok=True)
    generators = ["Unix Makefiles"]
    if shutil.which("ninja"):
        generators.insert(0, "Ninja")
    else:
        print("[skip] ninja not found")
    with tempfile.TemporaryDirectory(dir=scratch) as temp:
        root = Path(temp)
        host = root / "host"
        run("cmake", "-S", loka / "tools", "-B", host, "-G", generators[0])
        run("cmake", "--build", host, "-j", "4")
        tools = (host / "bin/lrpc", host / "bin/LokaPictGen")
        assert all(tool.is_file() for tool in tools), "host project omitted a bin/ executable"
        guide = loka / "example/DocumentPage"
        guide_source = root / "guide"
        project_copy(loka / "tests/picture-pack", guide_source)
        shutil.copy(guide / "assets/map.png", guide_source / "assets")
        guide_tree = root / "guide-build"
        configure(guide_source, guide_tree, generators[0], loka, tools, ["FILES", "map.png"])
        run("cmake", "--build", guide_tree, "--target", "probe-pictures")
        assert (guide_tree / "probe-pictures/PICTURES.LRP").read_bytes() == (guide / "PICTURES.LRP").read_bytes(), \
            "field guide pack differs from the tracked release copy"

        for generator in generators:
            work = root / generator
            source = exercise_builds(loka, work, generator, tools)
            exercise_refusals(loka, work, generator, tools, source)
            print(f"[pass] {generator}")
        if shutil.which("emcmake"):
            for generator in generators:
                exercise_web(loka, root / generator, generator, tools)
        else:
            print("[skip] Web picture pack requires emcmake")
        checkout = root / "checkout [1] with spaces"
        # Copy the module and its complete fixture, including the catalog's one include.
        for name in ("cmake/LokaPictures.cmake", "common/app/doc/PictureCatalog.hpp"):
            dest = checkout / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(loka / name, dest)
        fixture = checkout / "tests/picture-pack"
        project_copy(loka / "tests/picture-pack", fixture)
        with (fixture / "CMakeLists.txt").open("a") as project:
            project.write('add_executable(PACK probe.cpp)\nloka_add_pictures(PACK FILES Pictures/probe-a.png probe-b.png)\n')
        tree = checkout / "build"
        configure(fixture, tree, generators[0], checkout, tools, declaration(NAMES))
        build(tree)
        run("cmake", "--build", tree, "--target", "PACK-pictures")
        expected = (loka / "tests/picture-pack/modern" / PACK).read_bytes()
        assert outputs(tree)[0].read_bytes() == expected
        assert (tree / "PACK-pictures/PICTURES.LRP").read_bytes() == expected
    print(f"PicturePackBuild passed in {time.monotonic() - start:.2f}s")


if __name__ == "__main__":
    main()
