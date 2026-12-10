# Picture pack standalone

From the repository root, regenerate the pack and catalog from the two original hand-specified PICTs. The manifest describes each bitmap in scanline order.

```sh
cmake -S tools/lrpc -B build/host/lrpc
cmake --build build/host/lrpc
fixture=tests/toolbox/picture-pack
build/host/lrpc/lrpc pack "$fixture/manifest.txt" -o "$fixture/PROBE.LRP" --pictures "$fixture/Pictures.hpp"
```

On the configured maciix rig, stage the app, pack and all-white loose PICT, run headless, and compare the extracted Classic-CR audit with the pixel expectations.

```sh
cmake --preset retro68-68k-release
cmake --build --preset retro68-68k-release --target LokaPicturePack68K_APPL
fixture=tests/toolbox/picture-pack
LOKA_TAB_COUNT=3 tests/toolbox/run-standalone.sh \
  build/retro68/68k/Release/tests/toolbox/LokaPicturePack68K.bin \
  "$fixture/PROBE.LRP" "$fixture/decoy/probe-b.png" \
  --expect tests/toolbox/expected/picture-pack-maciix.audit
```

Three Finder Tabs is the initial estimate for this three-item disk, following SimpleViewer. A successful run prints `Standalone audit passed: LokaPicturePack68K`. Both packed images are 16 × 8. The loose file has the same dimensions as the second picture and different pixels. The authored 32 × 16 extent alone cannot distinguish them.
