#!/usr/bin/env bash
set -eu
fixture=$(cd "$(dirname "$0")" && pwd)
output=$(mktemp -d "$PWD/picture-pack.XXXXXXXX")
trap 'rm -rf "$output"' EXIT
"$1" pack "$fixture/modern/manifest.txt" -o "$output/PROBE.LRP" --pictures "$output/Pictures.hpp"
cmp "$fixture/modern/PROBE.LRP" "$output/PROBE.LRP"
cmp "$fixture/modern/Pictures.hpp" "$output/Pictures.hpp"
