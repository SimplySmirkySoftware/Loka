#!/usr/bin/env bash
set -eu
fixture=$(cd "$(dirname "$0")" && pwd)
classic="$fixture/../toolbox/picture-pack"
bash "$classic/check-drift.sh" "$1"
output=$(mktemp -d "$PWD/picture-pack.XXXXXXXX")
trap 'rm -rf "$output"' EXIT
"$1" pack "$fixture/modern/manifest.txt" -o "$output/PROBE.LRP" --pictures "$output/Pictures.hpp"
cmp "$fixture/modern/PROBE.LRP" "$output/PROBE.LRP"
cmp "$fixture/modern/Pictures.hpp" "$output/Pictures.hpp"
cmp "$classic/Pictures.hpp" "$fixture/modern/Pictures.hpp"
