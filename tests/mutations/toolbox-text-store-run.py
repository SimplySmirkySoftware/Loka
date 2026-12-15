#!/usr/bin/env python3
"""Kill host pins and package Classic-only mutants, restoring each source and build."""

import argparse
from pathlib import Path
import shutil
import signal

from window_mutations import ROOT, run

TEXT = Path("apple/toolbox/src/text")
STORE = TEXT / "ToolboxTextStore.cpp"
MARK = TEXT / "ToolboxChangeMark.hpp"
VEHICLE = Path("tests/toolbox/text-store/main.cpp")
CONTROLLER = Path("apple/toolbox/src/ToolboxScenePlatformController.cpp")
HOST_BUILD = ["cmake", "--build", "--preset", "testing", "--target", "LokaContractTests", "LokaToolboxUnicodeEditorTests", "-j8"]
PPC_BUILD = ["cmake", "--build", "--preset", "retro68-ppc-release", "--target", "LokaToolboxTextStore_APPL", "-j8"]
BINARY = Path("build/retro68/ppc/Release/tests/toolbox/text-store/LokaToolboxTextStore.bin")

# Old text must identify exactly one edit site. Keep each mutated MacBinary in
# its own directory so the HFS application name and resource fork stay intact.
VIEW = Path("apple/toolbox/src/context/ToolboxDocumentViewContext.cpp")
SYSTEM = "system == qualified[i].system"
BUILD = "version == qualified[i].version"
FEATURES = "features == qualified[i].features"
COMPARISON = " && ".join((SYSTEM, BUILD, FEATURES))
MUTATIONS = {
    "replace-document-handler": (Path("apple/toolbox/src/ToolboxBuiltInSupport.cpp"),
        " || IsToolboxDocumentViewType(key)", ""),
    "attach-view-to-parking": (TEXT / "ToolboxTextStoreView.cpp",
        "attachToWindow(this->object_, window) == noErr", "attachToWindow(this->object_, parking.window()) == noErr"),
    "admit-view-without-witness": (VIEW, "!this->textParking_.editWitness().countsEveryEdit()", "false"),
    "close-public-view": (VIEW, "return this->prepareDocumentView(row, context, presentation);",
        "(void)row; (void)context; (void)presentation; return false;"),
    "ignore-view-triple": (VIEW, COMPARISON, "true || (" + COMPARISON + ")"),
    "ignore-view-system": (VIEW, SYSTEM, "(true || " + SYSTEM + ")"),
    "ignore-view-build": (VIEW, BUILD, "(true || " + BUILD + ")"),
    "ignore-view-features": (VIEW, FEATURES, "(true || " + FEATURES + ")"),
    "unreadable-resets-baseline": (MARK, "  void unreadable()\n  {",
        "  void unreadable()\n  {\n    this->baseline_ = 0;"),
    "witness-is-change-count": (TEXT / "ToolboxEditWitness.cpp",
        "return reinterpret_cast<ActionCount>(address);", "return 0;"),
    "ignore-witness-error": (TEXT / "ToolboxTextStoreReading.cpp", "    this->mark_.unreadable();", ""),
    "keep-row-on-privilege-error": (CONTROLLER,
        "this->retireEditTextControl(store.attachedView(), scene::NATIVE_HINT_DEFAULT);\n    this->window_->requestInvalidate();",
        "this->window_->requestInvalidate();"),
    "no-invalidate-on-privilege-error": (CONTROLLER,
        "this->retireEditTextControl(store.attachedView(), scene::NATIVE_HINT_DEFAULT);\n    this->window_->requestInvalidate();",
        "this->retireEditTextControl(store.attachedView(), scene::NATIVE_HINT_DEFAULT);"),
    "skip-privilege-on-placement": (CONTROLLER,
        "!view.store()->privileges(view.presentation().readOnly()) || !view.store()->place(rect)", "!view.store()->place(rect)"),
    "skip-blur-on-detach": (TEXT / "ToolboxTextStoreView.cpp", "  this->focus(false);", "  // Mutation: park while focused."),
    "skip-full-damage": (CONTROLLER,
        "  store.park(this->window_->window(), this->textParking_.window());\n  this->window_->requestInvalidate();",
        "  store.park(this->window_->window(), this->textParking_.window());"),
    "focus-fresh-before-park": (Path("apple/toolbox/src/context/ToolboxDocumentViewContext.cpp"),
        "  old.pending();\n  old.park", "  old.pending();\n  if (inheritFocus) replacement.focus(true);\n  old.park",
        ("  if (inheritFocus)\n    view.documentFocus(true);", "  // Mutation: focus was acquired before parking.")),
    "RO-undo-passes-through": (TEXT / "ToolboxDocumentEdit.hpp",
        "if (readOnly && verb != EDIT_COPY", "if (readOnly && verb != EDIT_UNDO && verb != EDIT_COPY"),
    "document-joins-Tab-traversal": (Path("apple/toolbox/src/ToolboxFocus.cpp"),
        "if (!AcceptsNativeFocus(row) || row.editor != 0)", "if (!AcceptsNativeFocus(row) || (row.editor && !row.isDocument()))",
        ("    TESetSelect(0, (**te).teLength, te);", "    if (te) TESetSelect(0, (**te).teLength, te);")),
    "birth-in-caller-port": (STORE, "  ToolboxTextParking::PortScope birthPort(parking);\n", ""),
    "birth-with-caller-window": (STORE, "PortScope birthPort(parking);", "PortScope birthPort(parking, FrontWindow());"),
    "drain-in-caller-port": (TEXT / "ToolboxTextParking.hpp", "      PortScope port(*this);\n", ""),
    "parking-attach-false": (TEXT / "ToolboxTextStoreView.cpp",
        "attachToWindow(this->object_, parkingWindow)",
        "TXNAttachObjectToWindow(this->object_, reinterpret_cast<GWorldPtr>(parkingWindow), false)"),
    "parking-is-gworld": (TEXT / "ToolboxTextParking.cpp",
        "  const unsigned char emptyTitle[] = {0};", "  GWorldPtr world = 0;",
        ("  this->window_ = NewCWindow(0, &bounds, emptyTitle, false, plainDBox, (WindowPtr)0 /* rear */, false, 0);",
         "  if (NewGWorld(&world, 32, &bounds, 0, 0, 0) == noErr && world)\n"
         "  {\n    if (LockPixels(GetGWorldPixMap(world)))\n      this->window_ = reinterpret_cast<WindowPtr>(world);\n"
         "    else\n      DisposeGWorld(world);\n  }"),
        ("    DisposeWindow(this->window_);", "    GWorldPtr world = reinterpret_cast<GWorldPtr>(this->window_);\n"
         "    UnlockPixels(GetGWorldPixMap(world));\n    DisposeGWorld(world);"),
        (STORE, "attachToWindow(object, parking.window())",
         "TXNAttachObjectToWindow(object, reinterpret_cast<GWorldPtr>(parking.window()), false)"),
        (TEXT / "ToolboxTextStoreView.cpp", "attachToWindow(this->object_, parkingWindow)",
         "TXNAttachObjectToWindow(this->object_, reinterpret_cast<GWorldPtr>(parkingWindow), false)")),
    "always-set-data": (STORE, "TXNNewObject(file.spec(),", "TXNNewObject(0,",
        ("    const OSErr removed", "    if (status == noErr)\n"
         "      status = TXNSetData(object, kTXNUnicodeTextData, const_cast<UInt16 *>(buffer.units()), "
         "buffer.bytes(), 0, kTXNEndOffset);\n    const OSErr removed")),
    "empty-set-data": (STORE, "    const OSErr removed", "    UInt16 empty = 0;\n"
        "    if (status == noErr && !buffer.size())\n"
        "      status = TXNSetData(object, kTXNUnicodeTextData, &empty, 0, 0, kTXNEndOffset);\n    const OSErr removed"),
    "delete-after-attach": (STORE, "openObject(const BirthBuffer &buffer", "openObject(BirthFile &file, const BirthBuffer &buffer",
        ("    BirthFile file;\n", ""),
        ("  OSStatus status = openObject(buffer, object, frame);", "  BirthFile file;\n  OSStatus status = openObject(file, buffer, object, frame);"),
        ("    const OSErr removed = file.remove();", "    const OSErr removed = noErr;"),
        ("  if (status == noErr)\n    status = TXNSetSelection", "  if (file.remove() != noErr)\n    status = paramErr;\n"
         "  if (status == noErr)\n    status = TXNSetSelection")),
    "delete-occupied": (STORE, "        if (err != dupFNErr)",
        "        if (err == dupFNErr)\n          FSpDelete(&this->spec_);\n        if (err != dupFNErr)"),
    "ignore-short-write": (STORE, "      if (count != buffer.bytes())\n        return dskFulErr;\n", ""),
    "ignore-close": (STORE, "      return closed;", "      (void)closed;\n      return noErr;"),
    "drop-byte-compare": (STORE, "    if (status == noErr && std::memcmp(imported.units(), buffer.units(), buffer.bytes()) != 0)\n"
        "      return paramErr;\n", ""),
    "wrong-volume": (STORE, "FSMakeFSSpec(volume,", "FSMakeFSSpec(0,"),
    "swap-bytes": (STORE, "      this->units_[this->size_++] = static_cast<UInt16>(scalar);",
        "      this->units_[this->size_++] = static_cast<UInt16>((scalar << 8) | ((scalar >> 8) & 255));"),
    "reread-source": (STORE, "  OSStatus status = openObject(buffer, object, frame);",
        "  BirthBuffer second;\n  while (source.next(scalar, separator))\n    second.append(separator ? '\\r' : scalar);\n"
        "  OSStatus status = openObject(second, object, frame);"),
    "publish-late-failure": (STORE, "  TXNControlTag tag", "  if (object && status == paramErr)\n"
        "    status = noErr;\n  TXNControlTag tag"),
    "pre13-file-birth": (MARK, "version >= 0x01308000UL", "version > 0x01008000UL"),
    "destructor-skips-parking": (CONTROLLER,
        "this->textParking_.destroy();\n#endif\n  drainNativeHandleBuckets();\n  if (clipRgn_)",
        "// omitted parking shutdown\n#endif\n  drainNativeHandleBuckets();\n  if (clipRgn_)"),
    "latch-never-clears": (MARK, "this->edited_ = false;", "// leave latched"),
    "skip-attach": (STORE, "status = attachToWindow(object, parking.window());", "status = noErr;"),
    "skip-entry-observations": (VEHICLE,
        "TextStoreAccess::entry(row, n + 1);\n    TextStoreAccess::entry(row, n);", "(void)n;"),
    "invert-version": (MARK, "version > 0x01008000UL", "version <= 0x01008000UL"),
    "placement-offset-ignored": (STORE,
        "placement.kind() == TextPlacement::END\n"
        "        || (placement.kind() == TextPlacement::AT_UTF8_OFFSET && source.logicalOffset() <= placement.utf8Offset())",
        "placement.kind() == TextPlacement::END"),
    "parking-refusal-class": (TEXT / "ToolboxTextParking.cpp",
        ": TEXT_STORE_REFUSED_ALLOCATION;", ": TEXT_STORE_REFUSED_UNSUPPORTED;"),
    "allocation-refusal-class": (STORE, " || status == memFullErr", ""),
    "capacity-refusal-class": (STORE, "return TEXT_STORE_REFUSED_CAPACITY;", "return TEXT_STORE_REFUSED_ALLOCATION;"),
    "scalar-refusal-class": (STORE, "return TEXT_STORE_REFUSED_NOT_REPRESENTABLE;", "return TEXT_STORE_REFUSED_CAPACITY;"),
}
REFUSAL = "root.result.get().value() == TextViewAttachment::VIEW_REFUSED_UNSUPPORTED"
SYSTEM_PIN = ("testToolboxDocumentViewOtherSystem", REFUSAL)
BUILD_PIN = ("testToolboxDocumentViewOtherBuild", REFUSAL)
FEATURES_PIN = ("testToolboxDocumentViewOtherFeatures", REFUSAL)
HOST = {
    "replace-document-handler": [("testToolboxDocumentViewQualified", "!controller.registerNodeHandler(&external)")],
    "attach-view-to-parking": [("testToolboxDocumentViewQualified", "destination == native.window()")],
    "close-public-view": [("testToolboxDocumentViewQualified",
        "root.result.get().value() == TextViewAttachment::VIEW_ATTACHED")],
    "ignore-view-triple": [SYSTEM_PIN, BUILD_PIN, FEATURES_PIN],
    "ignore-view-system": [SYSTEM_PIN],
    "ignore-view-build": [BUILD_PIN],
    "ignore-view-features": [FEATURES_PIN],
    "admit-view-without-witness": [("testToolboxStoreFailedLookupRefusesView",
        "root.result.get().value() == TextViewAttachment::VIEW_REFUSED_UNSUPPORTED")],
    "unreadable-resets-baseline": [("testToolboxStoreSameCountRecovery",
        "document.fact()->get().textRevision() == afterError")],
    "witness-is-change-count": [("testToolboxStoreTypingRun", "document.fact()->get().textRevision() == initial + 2")],
    "ignore-witness-error": [("testToolboxStoreWitnessError", "row->pending()")],
    "pre13-file-birth": [("testToolboxTextStoreVersion13", "!TextensionAdmitsTextStore(0x01300000UL, true)")],
    "latch-never-clears": [("testToolboxTextStoreChangeMark", "!mark.take()")],
    "invert-version": [("testToolboxTextStoreVersion10", "!TextensionAdmitsTextStore(0x01008000UL, false)"),
                       ("testToolboxTextStoreVersion13", "TextensionAdmitsTextStore(0x01308000UL, false)")],
}


def verify(name, phase, folder):
    host = name in HOST
    log = folder / f"{phase}-build.log"
    if run(HOST_BUILD if host else PPC_BUILD, log):
        raise RuntimeError(f"{name}: build failed, see {log}")
    if host:
        for pin, expression in HOST[name]:
            log = folder / f"{phase}-{pin}.log"
            command = ["ctest", "--test-dir", "build/Testing", "-R", f"^{pin}$", "--no-tests=error",
                       "-j4", "--timeout", "120", "--output-on-failure"]
            status = run(command, log)
            if phase == "mutant":
                if not status or "LOKA_VERIFY failed: " + expression not in log.read_text():
                    raise RuntimeError(f"{name}: missing expected failure, see {log}")
            elif status:
                raise RuntimeError(f"{name}: {phase} failed, see {log}")
    if host and phase in ("mutant", "restored") and run(PPC_BUILD, folder / f"{phase}-ppc-build.log"):
        raise RuntimeError(f"{name}: {phase} PPC build failed")
    if phase == "mutant":
        shutil.copy2(ROOT / BINARY, folder / BINARY.name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mutation", nargs="?", default="all", choices=["all", *MUTATIONS])
    choice = parser.parse_args().mutation

    def terminate(signum, frame):
        raise SystemExit(128 + signum)

    signal.signal(signal.SIGTERM, terminate)
    for name, (relative, old, new, *additional) in MUTATIONS.items():
        if choice not in ("all", name):
            continue
        folder = ROOT / "build/toolbox-text-store-mutations" / name
        folder.mkdir(parents=True, exist_ok=True)
        originals, sources = {}, {}
        for edit in [(old, new), *additional]:
            filename, before, after = edit if len(edit) == 3 else (relative, *edit)
            path = ROOT / filename
            if path not in originals:
                originals[path] = sources[path] = path.read_bytes()
            if sources[path].count(before.encode()) != 1:
                raise ValueError(f"{name}: anchor mismatch in {filename}: {before!r}")
            sources[path] = sources[path].replace(before.encode(), after.encode())
        verify(name, "baseline", folder)
        try:
            for path, mutated in sources.items():
                path.write_bytes(mutated)
            verify(name, "mutant", folder)
        finally:
            for path, original in originals.items():
                path.write_bytes(original)
            verify(name, "restored", folder)
        if name in HOST:
            print(f"[killed] {name}", flush=True)
        else:
            print(f"[runtime] {name}: needs ClassicMac run", flush=True)


if __name__ == "__main__":
    main()
