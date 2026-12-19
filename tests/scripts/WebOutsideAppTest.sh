#!/usr/bin/env bash
set -euo pipefail

if ! command -v emcmake >/dev/null; then
  if [[ ${LOKA_REQUIRE_EMSDK:-} == 1 ]]; then
    echo 'Outside Web app requires emcmake' >&2
    exit 1
  fi
  echo '[skip] Outside Web app requires emcmake'
  exit 77
fi

repo=$(cd "$(dirname "$0")/../.." && pwd -P)
scratch=$(mktemp -d /tmp/loka-outside-app.XXXXXXXX)
trap 'rm -rf "$scratch"' EXIT
src="$scratch/source"
build="$scratch/build"
cp -R "$repo/tests/web/OutsideApp" "$src"

refuse() {
  local expected=$1
  shift
  if "$@" >"$scratch/refusal.log" 2>&1; then
    echo "Expected configure to refuse: $expected" >&2
    exit 1
  fi
  grep -Fq "$expected" "$scratch/refusal.log" || { cat "$scratch/refusal.log" >&2; exit 1; }
}

# An early include by the consumer only loads helper definitions.
refuse 'Only the Web rail supports use as a subproject today' \
  cmake -S "$src" -B "$scratch/native" -G Ninja "-DLOKA_DIR=$repo" \
  "-DCMAKE_PROJECT_OutsideApp_INCLUDE=$repo/cmake/LokaWebApp.cmake"

configure() {
  emcmake cmake -S "$src" -B "$build" -G Ninja "-DLOKA_DIR=$repo" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON "$@"
}
check_flags() {
  node - "$build/compile_commands.json" "$1" <<'JS'
const assert = require('node:assert/strict');
const commands = require(process.argv[2]);
const enabled = process.argv[3] === 'ON';
for (const row of commands)
  assert.equal(row.command.split(/\s+/).includes('-DLOKA_LIFECYCLE_AUDIT'), enabled, row.file + ' audit');
for (const file of ['src/WebMain.cpp', 'previews/Picture.cpp']) {
  const rows = commands.filter(row => row.file.endsWith('/' + file));
  assert.equal(rows.length, 1, file);
  const flags = rows[0].command.split(/\s+/);
  for (const flag of ['-UTEST_BUILD', '-ULOKA_DIAG', '-fno-exceptions', '-fno-rtti', '-Wall', '-Wextra'])
    assert.ok(flags.includes(flag), file + ' missing ' + flag);
  assert.ok(flags.some(flag => /^-std=(gnu|c)\+\+98$/.test(flag)), file + ' missing C++98');
  assert.equal(flags.includes('-Werror'), enabled, file + ' -Werror');
}
JS
}

# Ask CMake for all logical targets, including custom and excluded ones.
mkdir -p "$build/.cmake/api/v1/query"
touch "$build/.cmake/api/v1/query/codemodel-v2"
configure
node - "$build"/.cmake/api/v1/reply/codemodel-v2-*.json <<'JS'
const assert = require('node:assert/strict');
const [config] = require(process.argv[2]).configurations;
assert.deepEqual(config.targets.map(target => target.name).sort(),
  ['LokaWebCommon', 'LokaWebCore', 'OutsidePreview_Picture', 'OutsideWeb']);
JS
check_flags OFF
cmake --build "$build" --target OutsideWeb OutsidePreview_Picture

node - "$build" "$src" "$repo/tools/style-vocab.json" <<'JS'
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const build = process.argv[2];
const message = fs.readFileSync(path.join(process.argv[3], 'assets/message.txt'));
const picture = fs.readFileSync(path.join(process.argv[3], 'previews/assets/picture.png'));
async function run() {
  const apps = [
    {id: 'OutsideWeb', name: 'OutsideApp', target: 'OutsideWeb', exportName: 'OutsideFactory',
      sourceDir: '.', js: 'loka-web/OutsideWeb/OutsideFactory.js'},
    {id: 'OutsidePreview_Picture', name: 'OutsideApp / Picture', target: 'OutsidePreview_Picture',
      exportName: 'OutsidePreview_Picture', sourceDir: '.',
      js: 'loka-web/OutsidePreview_Picture/OutsidePreview_Picture.js', source: 'previews/Picture.cpp'}
  ];
  const skins = require(process.argv[4]).webSkins.map(row => row.name);
  assert.deepEqual(require(path.join(build, 'loka-web-apps.json')), {version: 2, skins, apps});
  for (const row of apps) {
    const js = path.join(build, row.js);
    const wasm = fs.readFileSync(js.replace(/\.js$/, '.wasm'));
    // A page finds the factory by the catalog's name, not through CommonJS:
    // the module runs in the global scope, wrapped so its top-level names stay local.
    const factory = vm.runInThisContext('(function () {\n' + fs.readFileSync(js, 'utf8')
      + '\nreturn typeof ' + row.exportName + ' === "function" ? ' + row.exportName + ' : undefined;\n})',
      {filename: js})();
    assert.equal(typeof factory, 'function', row.exportName);
    const module = await factory({locateFile: () => 'data:application/wasm;base64,' + wasm.toString('base64')});
    assert.equal(typeof module._web_start, 'function', row.target);
    // Packaged bytes: both carry assets/, only the preview carries previews/assets/.
    assert.ok(wasm.includes(message), row.target + ' lacks assets/message.txt');
    assert.equal(wasm.includes(picture), row.source !== undefined, row.target + ' previews/assets membership');
  }
}
run().catch(error => { console.error(error); process.exitCode = 1; });
JS

configure -DLOKA_WARNINGS_AS_ERRORS=ON -DLOKA_LIFECYCLE_AUDIT=ON
check_flags ON

# A sibling can join the CMake graph but cannot be represented in the catalog.
mkdir "$scratch/sibling"
echo 'loka_add_web_app(Foreign Foreign)' >"$scratch/sibling/CMakeLists.txt"
sed -i.bak '/^loka_finalize_web_apps()/i\
add_subdirectory(../sibling foreign)' "$src/CMakeLists.txt"
refuse 'Foreign is outside the top-level source tree' configure
# Publish only the linked modules and catalog for the independent Chromium run.
if [[ -n ${LOKA_OUTSIDE_APP_STAGE:-} ]]; then
  mkdir "$LOKA_OUTSIDE_APP_STAGE"
  cp -R "$build/loka-web" "$build/loka-web-apps.json" "$LOKA_OUTSIDE_APP_STAGE/"
fi
echo '[pass] Outside Web app and preview linked and instantiated'
