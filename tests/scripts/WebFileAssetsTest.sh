#!/usr/bin/env bash
set -euo pipefail
if ! command -v emcmake >/dev/null; then
  if [ -n "${LOKA_REQUIRE_EMSDK:-}" ]; then echo 'Web file assets: emcmake is required but missing' >&2; exit 1; fi
  echo '[skip] Web file assets require emcmake'
  exit 0
fi

repo=$(cd "$(dirname "$0")/../.." && pwd)
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
src="$scratch/source [literal] @ space"
build="$scratch/build"
mkdir -p "$src/previews"
cat >"$src/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.15)
project(Inventory LANGUAGES C)
include("${LOKA_HELPER}")
# Exercise both public registrations with a tiny executable that can inspect
# MEMFS under Node. The browser fixture separately exercises the shipping link.
function(_loka_web_executable target export_name)
  add_executable(${target} reader.c)
  target_link_options(${target} PRIVATE -sENVIRONMENT=node)
endfunction()
loka_add_web_app(App App)
loka_add_web_previews(Preview)
CMAKE
touch "$src/previews/Cell.cpp"
cat >"$src/reader.c" <<'C'
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
  if (argc != 3) return 2;
  FILE *f = fopen(argv[1], "rb");
  int actual = f ? fgetc(f) : -1;
  int missing = !f && errno == ENOENT;
  int wanted = atoi(argv[2]);
  int matched = wanted < 0 ? missing : f && actual == wanted;
  if (f) fclose(f);
  if (matched) return 0;
  fprintf(stderr, "%s: expected %d, got %d\n", argv[1], wanted, actual);
  return 1;
}
C
configure() {
  emcmake cmake -S "$src" -B "$build" -G Ninja "-DLOKA_HELPER=$repo/cmake/LokaWebApp.cmake"
}
rebuild() { cmake --build "$build"; }
read_byte() { node "$build/$1.js" "/app/$2" "$3"; }
configure
rebuild
read_byte App 'Dir/a @ b' -1
mkdir -p "$src/assets/Dir"
printf A >"$src/assets/Dir/a @ b"
printf I >"$src/assets/icon-NOTFOUND"
rebuild
read_byte App 'Dir/a @ b' 65
read_byte App icon-NOTFOUND 73
read_byte Preview_Cell 'Dir/a @ b' 65
mkdir -p "$src/previews/assets/Dir"
printf P >"$src/previews/assets/Dir/extra"
printf B >"$src/assets/Dir/a @ b"
rebuild
read_byte App 'Dir/a @ b' 66
read_byte Preview_Cell 'Dir/extra' 80
read_byte App 'Dir/extra' -1
printf C >"$src/assets/Dir/a @ b"
rebuild
read_byte App 'Dir/a @ b' 67
read_byte Preview_Cell 'Dir/a @ b' 67
rm "$src/assets/Dir/a @ b"
rebuild
read_byte App 'Dir/a @ b' -1
read_byte Preview_Cell 'Dir/a @ b' -1
read_byte Preview_Cell 'Dir/extra' 80

refusal() {
  local operation=${2:-configure}
  if "$operation" >"$scratch/error" 2>&1; then
    echo "expected Web asset refusal for $1" >&2
    exit 1
  fi
  grep -Fq 'Web assets:' "$scratch/error" && grep -Fq -- "$1" "$scratch/error" || {
    cat "$scratch/error" >&2; exit 1;
  }
}
# The previous label owner is a path ending in CMake's false suffix.
touch "$src/assets/icon_NOTFOUND"
refusal 'assembler symbols conflict'
rm "$src/assets/icon_NOTFOUND" "$src/assets/icon-NOTFOUND"
# Name membership stays identical when a regular file becomes a symlink.
printf A >"$src/assets/Dir/kind"
rebuild
read_byte App 'Dir/kind' 65
printf B >"$scratch/external"
rm "$src/assets/Dir/kind"
ln -s "$scratch/external" "$src/assets/Dir/kind"
refusal 'Dir/kind' rebuild
rm "$src/assets/Dir/kind"
mkdir -p "$src/assets/Dir/sub"
touch "$src/assets/Dir/sub/deep"
refusal 'Dir/sub/deep'
rm -r "$src/assets/Dir/sub"
touch "$src/assets/Dir/extra"
refusal 'Dir/extra'
rm "$src/assets/Dir/extra"
rmdir "$src/assets/Dir"
touch "$src/assets/Dir"
refusal '/Dir'
rm "$src/assets/Dir"
for name in '写真.png' 'semi;colon' 'bad:name' 'back\slash' 'bracket['; do
  touch "$src/assets/$name"
  refusal "$name"
  rm "$src/assets/$name"
done
touch "$src/assets/file" "$src/assets/file_name"
refusal 'file_name'
rm "$src/assets/file" "$src/assets/file_name"
for target in "$src/reader.c" "$src/previews" "$scratch/no-such-file"; do
  ln -s "$target" "$src/assets/linked"
  refusal 'assets/linked'
  rm "$src/assets/linked"
done
rmdir "$src/assets"
ln -s "$src/previews/assets" "$src/assets"
refusal '/assets'
echo '[pass] Web app and preview inventories, rebuilds and configure refusals'
