#!/usr/bin/env bash

set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TEST_ROOT="$(mktemp -d /tmp/loka-macos-standalone-ub2-XXXXXX)"
trap 'rm -rf "${TEST_ROOT}"' EXIT

fail() {
  echo "MacOSStandaloneUb2ReleaseTest: $*" >&2
  exit 1
}

FAKE_REPO="${TEST_ROOT}/repo"
mkdir -p \
  "${FAKE_REPO}/scripts/apple" \
  "${FAKE_REPO}/scripts/macos"
printf 'project(Loka VERSION 9.9.9 LANGUAGES CXX)\n' > "${FAKE_REPO}/CMakeLists.txt"
cp "${REPO_DIR}/scripts/macos-standalone-release-ub2.sh" "${FAKE_REPO}/scripts/"
cp "${REPO_DIR}/scripts/presentation-stage.sh" "${FAKE_REPO}/scripts/"
cp "${REPO_DIR}/scripts/apple/lib-xcode.sh" "${FAKE_REPO}/scripts/apple/"
cp "${REPO_DIR}/scripts/macos/lib-common.sh" "${FAKE_REPO}/scripts/macos/"
cp "${REPO_DIR}/scripts/macos/standalone-release-stage.sh" \
  "${FAKE_REPO}/scripts/macos/"
mkdir -p "${FAKE_REPO}/example/SmirkyCard"
cp "${REPO_DIR}/example/SmirkyCard/disk-scripts.txt" "${FAKE_REPO}/example/SmirkyCard/"
cp "${REPO_DIR}/example/SmirkyCard/disk-pictures.txt" "${FAKE_REPO}/example/SmirkyCard/"
smirkycard_scripts() {
  local script
  while IFS=$' \t\r' read -r script || [ -n "${script}" ]; do
    case "${script}" in ''|\#*) continue ;; esac
    printf '%s\n' "${script}"
  done < "${FAKE_REPO}/example/SmirkyCard/disk-scripts.txt"
  # Deliberate twin of the script grammar above.
  while IFS=$' \t\r' read -r script || [ -n "${script}" ]; do
    case "${script}" in ''|\#*) continue ;; esac
    printf '%s\n' "Pictures/${script}.PNG"
  done < "${FAKE_REPO}/example/SmirkyCard/disk-pictures.txt"
}

reference="${FAKE_REPO}/example/DocumentPage/PICTURES.LRP"
mkdir -p "$(dirname "${reference}")" "${TEST_ROOT}/bin"
cp "${REPO_DIR}/example/DocumentPage/PICTURES.LRP" "${reference}"
export CC=target-cc CXX=target-cxx SDKROOT=target-sdk MACOSX_DEPLOYMENT_TARGET=target-version
export OSX_SYSROOT=target-sysroot DEVELOPER_DIR=target-developer
export CFLAGS=target-c CXXFLAGS=target-cxx LDFLAGS=target-ld CMAKE_TOOLCHAIN_FILE=target-toolchain CMAKE_OSX_ARCHITECTURES=target-arch
export LOKA_TEST_ORDER="${TEST_ROOT}/order"
cat >"${TEST_ROOT}/bin/cmake" <<'CMAKE'
#!/usr/bin/env bash
set -eu
[[ -z "${CC+x}${CXX+x}${SDKROOT+x}${MACOSX_DEPLOYMENT_TARGET+x}${ARCHS+x}${OSX_SYSROOT+x}${DEPLOYMENT_TARGET+x}${DEVELOPER_DIR+x}${CFLAGS+x}${CXXFLAGS+x}${LDFLAGS+x}${CMAKE_TOOLCHAIN_FILE+x}${CMAKE_OSX_ARCHITECTURES+x}" ]] || {
  echo "host CMake inherited the target environment" >&2
  exit 1
}
echo "$*" >>"${LOKA_TEST_ORDER}"
CMAKE
chmod +x "${TEST_ROOT}/bin/cmake"
export PATH="${TEST_ROOT}/bin:${PATH}"

BUILD_LOG="${TEST_ROOT}/build.log"
printf '%s\n' \
  '#!/usr/bin/env bash' \
  'set -euo pipefail' \
  'echo "target $CC $CXX" >>"${LOKA_TEST_ORDER}"' \
  'printf "%s|%s|%s|%s\n" "${TARGET_SET:-}" "${ARCHS:-}" "${BUILD_DIR:-}" "${DEPLOYMENT_TARGET:-}" >"${LOKA_TEST_BUILD_LOG}"' \
  >"${FAKE_REPO}/scripts/macos/build-ub2.sh"
chmod +x \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub2.sh" \
  "${FAKE_REPO}/scripts/macos/build-ub2.sh"

FAKE_LIPO="${TEST_ROOT}/lipo"
printf '%s\n' \
  '#!/usr/bin/env bash' \
  'set -euo pipefail' \
  '[[ "$1" == "-info" ]]' \
  'echo "Architectures in the fat file: $2 are: arm64 x86_64"' \
  >"${FAKE_LIPO}"
chmod +x "${FAKE_LIPO}"

ROOT_DIR="${FAKE_REPO}"
source "${FAKE_REPO}/scripts/macos/lib-common.sh"
DEFAULT_BUILD_ROOT="${FAKE_REPO}/build/macos-ub2/Release"
BUILD_ROOT="${FAKE_REPO}/custom build/Release"

stage_fake_build() {
  local build_root="$1"
  local marker="$2"
  while IFS='|' read -r target_name memberships output_shape rel_path; do
    loka_target_has_selection "${memberships}" standalone-release || continue
    output_path="${build_root}/${rel_path}"
    mkdir -p "$(dirname "${output_path}")"
    printf '%s\n' "${marker}-${target_name}" >"${output_path}"
    chmod +x "${output_path}"
    if [[ "${output_shape}" == "bundle" ]]; then
      bundle_root="${output_path%%/Contents/MacOS/*}"
      mkdir -p "${bundle_root}/Contents/Resources/Pictures"
      printf '%s\n' "metadata-${target_name}" >"${bundle_root}/Contents/Info.plist"
      if [[ "${target_name}" == "LokaScrapbookStandaloneLoopMacOS" ]]; then
        printf '%s\n' "${marker}-assets" \
          >"${bundle_root}/Contents/Resources/ASSETS.LRP"
      fi
      if [[ "${target_name}" == "LokaFieldGuideMacOS" ]]; then
        cp "${reference}" "${bundle_root}/Contents/Resources/"
      fi
      if [[ "${target_name}" == "LokaSmirkyCardMacOS" ]]; then
        while IFS= read -r script; do
          printf '%s\n' "${marker}-${script}" >"${bundle_root}/Contents/Resources/${script}"
        done < <(smirkycard_scripts)
      fi
    fi
  done < <(loka_target_manifest)
}

stage_fake_build "${DEFAULT_BUILD_ROOT}" stale
stage_fake_build "${BUILD_ROOT}" custom

BUILD_DIR="${BUILD_ROOT}" LOKA_TEST_BUILD_LOG="${BUILD_LOG}" \
  LOKA_LIPO_BIN="${FAKE_LIPO}" \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub2.sh" >/dev/null

[[ "$(cat "${BUILD_LOG}")" == "standalone-release|arm64;x86_64|${BUILD_ROOT}|10.13" ]] ||
  fail "the UB2 build did not select the complete standalone target set at the 10.13 floor"

RELEASE_ROOT="${FAKE_REPO}/build/release/macos-ub2"
expected_order="-S ${FAKE_REPO}/tools -B ${FAKE_REPO}/build/host-tools
--build ${FAKE_REPO}/build/host-tools --target lrpc
target target-cc target-cxx"
[[ "$(cat "${LOKA_TEST_ORDER}")" == "${expected_order}" ]] ||
  fail "expected one native lrpc build before the target build"
guide_pack="LokaFieldGuideMacOS.app/Contents/Resources/PICTURES.LRP"
cmp "${reference}" "${RELEASE_ROOT}/${guide_pack}" || fail "staged field guide pack differs"
[[ -x "${RELEASE_ROOT}/LokaFieldGuideMacOS.app/Contents/MacOS/LokaFieldGuideMacOS" ]] ||
  fail "the release omitted the field guide executable"
[[ -x "${RELEASE_ROOT}/LokaSimpleTextMacOS.app/Contents/MacOS/LokaSimpleTextMacOS" ]] ||
  fail "the release omitted SimpleText"
[[ "$(cat "${RELEASE_ROOT}/LokaSimpleTextMacOS.app/Contents/Info.plist")" == "metadata-LokaSimpleTextMacOS" ]] ||
  fail "the release lost SimpleText bundle metadata"
[[ "$(find "${RELEASE_ROOT}" -maxdepth 1 -name '*.app' | wc -l | tr -d ' ')" == "9" ]] ||
  fail "the release did not contain exactly nine application bundles"
[[ -x "${RELEASE_ROOT}/LokaSmirkyCardMacOS.app/Contents/MacOS/LokaSmirkyCardMacOS" ]] ||
  fail "the release omitted SmirkyCard"
while IFS= read -r script; do
  [[ "$(cat "${RELEASE_ROOT}/LokaSmirkyCardMacOS.app/Contents/Resources/${script}")" == "custom-${script}" ]] ||
    fail "the release SmirkyCard bundle lost Resources/${script}"
done < <(smirkycard_scripts)
grep -Fq 'LokaSmirkyCardMacOS (experimental) loads MAIN.JS from its bundle' "${RELEASE_ROOT}/README.txt" ||
  fail "the release README omitted SmirkyCard"
grep -Fq 'LokaSimpleViewerMacOS, LokaSimpleTextMacOS and LokaFieldGuideMacOS remain interactive.' "${RELEASE_ROOT}/README.txt" ||
  fail "the release README omitted the interactive applications"
[[ -x "${RELEASE_ROOT}/LokaSimpleViewerMacOS.app/Contents/MacOS/LokaSimpleViewerMacOS" ]] ||
  fail "the UB2 release omitted SimpleViewer"
[[ "$(cat "${RELEASE_ROOT}/LokaSimpleViewerMacOS.app/Contents/Info.plist")" == "metadata-LokaSimpleViewerMacOS" ]] ||
  fail "the release lost SimpleViewer bundle metadata"
[[ ! -e "${RELEASE_ROOT}/LokaSimpleViewerMacOS" ]] ||
  fail "the release retained an unbundled SimpleViewer executable"
[[ "$(cat "${RELEASE_ROOT}/LokaSimpleViewerMacOS.app/Contents/MacOS/LokaSimpleViewerMacOS")" == \
  "custom-LokaSimpleViewerMacOS" ]] ||
  fail "the UB2 release staged stale output instead of the configured BUILD_DIR"
[[ -x "${RELEASE_ROOT}/LokaHelloWorldStandaloneLoopMacOS.app/Contents/MacOS/LokaHelloWorldStandaloneLoopMacOS" ]] ||
  fail "the UB2 release omitted an autonomous loop"
[[ -f "${RELEASE_ROOT}/LokaScrapbookStandaloneLoopMacOS.app/Contents/Resources/ASSETS.LRP" ]] ||
  fail "the UB2 release lost Scrapbook assets"
[[ "$(find "${RELEASE_ROOT}" -maxdepth 1 -name '*StandaloneLoopMacOS.app' | wc -l | tr -d ' ')" == "5" ]] ||
  fail "the UB2 release did not contain exactly five loop bundles"
grep -Fq 'Architectures: arm64;x86_64' "${RELEASE_ROOT}/README.txt" ||
  fail "the UB2 release README did not record both architectures"

grep -q "^Loka 9.9.9 " "${RELEASE_ROOT}/README.txt" \
  || fail "the staged README does not carry the fixture source version (label must derive from CMakeLists, not a hardcode)"
# One trimmed manifest line is one filename, as for CMake and the Win32 reader:
# a name with a space and a glob character is checked whole, not split.
printf '  %s  \n' 'CARD [ONE].JS' >>"${FAKE_REPO}/example/SmirkyCard/disk-scripts.txt"
printf '%s\n' custom-card >"${BUILD_ROOT}/example/SmirkyCard/LokaSmirkyCardMacOS.app/Contents/Resources/CARD [ONE].JS"
set +e
SPACED_OUTPUT="$(BUILD_DIR="${BUILD_ROOT}" LOKA_TEST_BUILD_LOG="${BUILD_LOG}" \
  LOKA_LIPO_BIN="${FAKE_LIPO}" \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub2.sh" 2>&1)"
SPACED_STATUS=$?
set -e
[[ "${SPACED_STATUS}" -eq 0 ]] ||
  fail "a manifest filename with a space and a glob character was split: ${SPACED_OUTPUT}"
[[ "$(cat "${RELEASE_ROOT}/LokaSmirkyCardMacOS.app/Contents/Resources/CARD [ONE].JS")" == "custom-card" ]] ||
  fail "the release SmirkyCard bundle lost Resources/CARD [ONE].JS"

built_pack="${BUILD_ROOT}/example/DocumentPage/${guide_pack}"
touch "${RELEASE_ROOT}/prior-stage"
for fault in different missing; do
  if [[ "${fault}" == different ]]; then
    printf 'X' | dd of="${built_pack}" bs=1 seek=4 conv=notrunc 2>/dev/null
  else
    rm "${built_pack}"
  fi
  if output="$(BUILD_DIR="${BUILD_ROOT}" LOKA_TEST_BUILD_LOG="${BUILD_LOG}" LOKA_LIPO_BIN="${FAKE_LIPO}" \
    "${FAKE_REPO}/scripts/macos-standalone-release-ub2.sh" 2>&1)"; then
    fail "accepted a ${fault} field guide pack"
  fi
  [[ "${output}" == *"${reference}"* && "${output}" == *"${guide_pack}"* ]] ||
    fail "missing compared paths for ${fault} pack: ${output}"
  [[ -f "${RELEASE_ROOT}/prior-stage" ]] || fail "replaced the previous stage"
done
cp "${reference}" "${built_pack}"
cp "${RELEASE_ROOT}/README.txt" "${TEST_ROOT}/previous-readme"
# A SmirkyCard bundle without one of its manifest scripts is refused.
LAST_SCRIPT="$(smirkycard_scripts | tail -1)"
SMIRKY_RESOURCES="${BUILD_ROOT}/example/SmirkyCard/LokaSmirkyCardMacOS.app/Contents/Resources"
mv "${SMIRKY_RESOURCES}/${LAST_SCRIPT}" "${TEST_ROOT}/parked-script"
set +e
SCRIPT_OUTPUT="$(BUILD_DIR="${BUILD_ROOT}" LOKA_TEST_BUILD_LOG="${BUILD_LOG}" \
  LOKA_LIPO_BIN="${FAKE_LIPO}" \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub2.sh" 2>&1)"
SCRIPT_STATUS=$?
set -e
mv "${TEST_ROOT}/parked-script" "${SMIRKY_RESOURCES}/${LAST_SCRIPT}"
[[ "${SCRIPT_STATUS}" -ne 0 && "${SCRIPT_OUTPUT}" == *"SmirkyCard bundle lacks Resources/${LAST_SCRIPT}"* ]] ||
  fail "a SmirkyCard bundle without ${LAST_SCRIPT} was not refused clearly"
cmp -s "${TEST_ROOT}/previous-readme" "${RELEASE_ROOT}/README.txt" ||
  fail "a refused SmirkyCard bundle replaced the previous release"
rm -rf "${BUILD_ROOT}/apple/macos/LokaHelloWorldStandaloneLoopMacOS.app"
set +e
BUILD_DIR="${BUILD_ROOT}" LOKA_TEST_BUILD_LOG="${BUILD_LOG}" \
  LOKA_LIPO_BIN="${FAKE_LIPO}" \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub2.sh" >/dev/null 2>&1
FAILURE_STATUS=$?
set -e
[[ "${FAILURE_STATUS}" -ne 0 ]] ||
  fail "an incomplete UB2 input set was reported as success"
cmp -s "${TEST_ROOT}/previous-readme" "${RELEASE_ROOT}/README.txt" ||
  fail "an incomplete UB2 input set replaced the previous release"

set +e
INVALID_OUTPUT="$(ARCHS=x86_64 BUILD_DIR="${BUILD_ROOT}" \
  LOKA_TEST_BUILD_LOG="${BUILD_LOG}" \
  LOKA_LIPO_BIN="${FAKE_LIPO}" \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub2.sh" 2>&1)"
INVALID_STATUS=$?
set -e
[[ "${INVALID_STATUS}" -eq 2 && "${INVALID_OUTPUT}" == *'ARCHS=arm64;x86_64'* ]] ||
  fail "a thin UB2 release architecture set was not refused clearly"

set +e
INVALID_OUTPUT="$(DEPLOYMENT_TARGET=11.0 BUILD_DIR="${BUILD_ROOT}" \
  LOKA_TEST_BUILD_LOG="${BUILD_LOG}" \
  LOKA_LIPO_BIN="${FAKE_LIPO}" \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub2.sh" 2>&1)"
INVALID_STATUS=$?
set -e
[[ "${INVALID_STATUS}" -eq 2 && "${INVALID_OUTPUT}" == *'DEPLOYMENT_TARGET=10.13'* ]] ||
  fail "a UB2 release floor other than 10.13 was not refused clearly"

echo "MacOSStandaloneUb2ReleaseTest: PASS"
