# Picture pack standalone

From the repository root on the configured maciix rig, build the host tools and the 68K pin. The pin build converts the two source PNGs and places the pack beside the application. Stage both with the all-white loose PICT and compare the extracted Classic-CR audit with the pixel expectations.

```sh
cmake -S tools -B build/host-tools
cmake --build build/host-tools
scripts/retro68-cmake.sh --preset retro68-68k-release -DLOKA_PICTURE_PINS=ON
cmake --build --preset retro68-68k-release --target LokaPicturePack68K_APPL
pin=build/retro68/68k/Release/tests/toolbox/picture-pack
LOKA_TAB_COUNT=3 tests/toolbox/run-standalone.sh "$pin/LokaPicturePack68K.bin" \
  "$pin/PROBE.LRP" tests/toolbox/picture-pack/decoy/probe-b.png \
  --expect tests/toolbox/expected/picture-pack-maciix.audit
```

Three Finder Tabs is the initial estimate for this three-item disk, following SimpleViewer. A successful run prints `Standalone audit passed: LokaPicturePack68K`. Both packed images are 16 × 8. The loose file has the same dimensions as the second picture and different pixels. The authored 32 × 16 extent alone cannot distinguish them.
