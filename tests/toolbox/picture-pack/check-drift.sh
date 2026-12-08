#!/usr/bin/env bash
set -eu
fixture=$(cd "$(dirname "$0")" && pwd)
output=$(mktemp -d "$PWD/picture-pack.XXXXXXXX")
trap 'rm -rf "$output"' EXIT
"$1" pack "$fixture/manifest.txt" -o "$output/PROBE.LRP" --pictures "$output/Pictures.hpp"
cmp "$fixture/PROBE.LRP" "$output/PROBE.LRP"
cmp "$fixture/Pictures.hpp" "$output/Pictures.hpp"
