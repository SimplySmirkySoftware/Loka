#!/usr/bin/env bash

set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TEST_ROOT="$(mktemp -d /tmp/loka-macos-standalone-ub1-XXXXXX)"
trap 'rm -rf "${TEST_ROOT}"' EXIT

fail() {
  echo "MacOSStandaloneUb1ReleaseTest: $*" >&2
  exit 1
}

FAKE_REPO="${TEST_ROOT}/repo"
mkdir -p \
  "${FAKE_REPO}/scripts/apple" \
  "${FAKE_REPO}/scripts/macos" \
  "${FAKE_REPO}/build/macos-10.4-ub1/universal" \
  "${FAKE_REPO}/build/macos-10.5-ub1/universal"
printf 'project(Loka VERSION 9.9.9 LANGUAGES CXX)\n' > "${FAKE_REPO}/CMakeLists.txt"
cp "${REPO_DIR}/scripts/macos-standalone-release-ub1.sh" "${FAKE_REPO}/scripts/"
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
export DEPLOYMENT_TARGET=10.4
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
  'printf "%s|%s\n" "${TARGET_SET:-}" "${ARCHS:-}" >"${LOKA_TEST_BUILD_LOG}"' \
  >"${FAKE_REPO}/scripts/macos/build-10_4.sh"
cp "${FAKE_REPO}/scripts/macos/build-10_4.sh" \
  "${FAKE_REPO}/scripts/macos/build-10_5.sh"
chmod +x \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub1.sh" \
  "${FAKE_REPO}/scripts/macos/build-10_4.sh" \
  "${FAKE_REPO}/scripts/macos/build-10_5.sh"

FAKE_LIPO="${TEST_ROOT}/lipo"
printf '%s\n' \
  '#!/usr/bin/env bash' \
  'set -euo pipefail' \
  '[[ "$1" == "-info" ]]' \
  'case "$2" in' \
  '  *leopard*) echo "Architectures in the fat file: $2 are: ppc7400 i386 x86_64" ;;' \
  '  *) echo "Architectures in the fat file: $2 are: ppc i386" ;;' \
  'esac' \
  >"${FAKE_LIPO}"
chmod +x "${FAKE_LIPO}"

ROOT_DIR="${FAKE_REPO}"
source "${FAKE_REPO}/scripts/macos/lib-common.sh"
UNIVERSAL_ROOT="${FAKE_REPO}/build/macos-10.4-ub1/universal"
while IFS='|' read -r target_name memberships output_shape rel_path; do
  loka_target_has_selection "${memberships}" standalone-release || continue
  case "${output_shape}" in
    executable)
      output_path="${UNIVERSAL_ROOT}/$(basename "${rel_path}")"
      mkdir -p "$(dirname "${output_path}")"
      printf '%s\n' "${target_name}" >"${output_path}"
      chmod +x "${output_path}"
      ;;
    bundle)
      bundle_rel_path="${rel_path%%/Contents/MacOS/*}"
      bundle_root="${UNIVERSAL_ROOT}/$(basename "${bundle_rel_path}")"
      output_path="${bundle_root}/Contents/MacOS/$(basename "${rel_path}")"
      mkdir -p "$(dirname "${output_path}")" "${bundle_root}/Contents/Resources/Pictures"
      printf '%s\n' "metadata-${target_name}" >"${bundle_root}/Contents/Info.plist"
      printf '%s\n' "${target_name}" >"${output_path}"
      chmod +x "${output_path}"
      if [[ "${target_name}" == "LokaScrapbookStandaloneLoopMacOS" ]]; then
        printf '%s\n' assets >"${bundle_root}/Contents/Resources/ASSETS.LRP"
      fi
      if [[ "${target_name}" == "LokaFieldGuideMacOS" ]]; then
        cp "${reference}" "${bundle_root}/Contents/Resources/"
      fi
      if [[ "${target_name}" == "LokaSmirkyCardMacOS" ]]; then
        while IFS= read -r script; do
          printf '// %s\n' "${script}" >"${bundle_root}/Contents/Resources/${script}"
        done < <(smirkycard_scripts)
      fi
      ;;
  esac
done < <(loka_target_manifest)
cp -R "${FAKE_REPO}/build/macos-10.4-ub1/universal/." \
  "${FAKE_REPO}/build/macos-10.5-ub1/universal/"

LOKA_TEST_BUILD_LOG="${BUILD_LOG}" LOKA_LIPO_BIN="${FAKE_LIPO}" \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub1.sh" tiger >/dev/null

[[ "$(cat "${BUILD_LOG}")" == "standalone-release|ppc;i386" ]] ||
  fail "the Tiger build did not select the complete standalone UB1 set"

RELEASE_ROOT="${FAKE_REPO}/build/release/macos-tiger-ub1"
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
  [[ -f "${RELEASE_ROOT}/LokaSmirkyCardMacOS.app/Contents/Resources/${script}" ]] ||
    fail "the release SmirkyCard bundle lost Resources/${script}"
done < <(smirkycard_scripts)
grep -Fq 'LokaSmirkyCardMacOS (experimental) loads MAIN.JS from its bundle' "${RELEASE_ROOT}/README.txt" ||
  fail "the release README omitted SmirkyCard"
grep -Fq 'LokaSimpleViewerMacOS, LokaSimpleTextMacOS and LokaFieldGuideMacOS remain interactive.' "${RELEASE_ROOT}/README.txt" ||
  fail "the release README omitted the interactive applications"
[[ -x "${RELEASE_ROOT}/LokaSimpleViewerMacOS.app/Contents/MacOS/LokaSimpleViewerMacOS" ]] ||
  fail "the UB1 release omitted SimpleViewer"
[[ "$(cat "${RELEASE_ROOT}/LokaSimpleViewerMacOS.app/Contents/Info.plist")" == "metadata-LokaSimpleViewerMacOS" ]] ||
  fail "the release lost SimpleViewer bundle metadata"
[[ ! -e "${RELEASE_ROOT}/LokaSimpleViewerMacOS" ]] ||
  fail "the release retained an unbundled SimpleViewer executable"
[[ -x "${RELEASE_ROOT}/LokaHelloWorldStandaloneLoopMacOS.app/Contents/MacOS/LokaHelloWorldStandaloneLoopMacOS" ]] ||
  fail "the UB1 release omitted an autonomous loop"
[[ -f "${RELEASE_ROOT}/LokaScrapbookStandaloneLoopMacOS.app/Contents/Resources/ASSETS.LRP" ]] ||
  fail "the UB1 release lost Scrapbook assets"
[[ "$(find "${RELEASE_ROOT}" -maxdepth 1 -name '*StandaloneLoopMacOS.app' | wc -l | tr -d ' ')" == "5" ]] ||
  fail "the UB1 release did not contain exactly five loop bundles"
grep -Fq 'Architectures: ppc;i386' "${RELEASE_ROOT}/README.txt" ||
  fail "the UB1 release README did not record its architectures"
grep -q '^Loka 9.9.9 ' "${RELEASE_ROOT}/README.txt" ||
  fail "the staged README does not carry the fixture source version (label must derive from CMakeLists, not a hardcode)"

: >"${LOKA_TEST_ORDER}"
LOKA_TEST_BUILD_LOG="${BUILD_LOG}" LOKA_LIPO_BIN="${FAKE_LIPO}" \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub1.sh" leopard >/dev/null
[[ "$(cat "${BUILD_LOG}")" == "standalone-release|ppc;i386;x86_64" ]] ||
  fail "the Leopard build did not select the complete standalone UB1 set"
[[ "$(cat "${LOKA_TEST_ORDER}")" == "${expected_order}" ]] ||
  fail "expected one native lrpc build before the Leopard target build"
LEOPARD_RELEASE_ROOT="${FAKE_REPO}/build/release/macos-leopard-ub1"
grep -Fq 'Architectures: ppc7400;i386;x86_64' \
  "${LEOPARD_RELEASE_ROOT}/README.txt" ||
  fail "the Leopard stage did not validate and record the GCC 4.2 ppc7400 subtype"

built_pack="${UNIVERSAL_ROOT}/${guide_pack}"
touch "${RELEASE_ROOT}/prior-stage"
for fault in different missing; do
  if [[ "${fault}" == different ]]; then
    printf 'X' | dd of="${built_pack}" bs=1 seek=4 conv=notrunc 2>/dev/null
  else
    rm "${built_pack}"
  fi
  if output="$(LOKA_TEST_BUILD_LOG="${BUILD_LOG}" LOKA_LIPO_BIN="${FAKE_LIPO}" \
    "${FAKE_REPO}/scripts/macos-standalone-release-ub1.sh" tiger 2>&1)"; then
    fail "accepted a ${fault} field guide pack"
  fi
  [[ "${output}" == *"${reference}"* && "${output}" == *"${guide_pack}"* ]] ||
    fail "missing compared paths for ${fault} pack: ${output}"
  [[ -f "${RELEASE_ROOT}/prior-stage" ]] || fail "replaced the previous stage"
done
cp "${reference}" "${built_pack}"
cp "${RELEASE_ROOT}/README.txt" "${TEST_ROOT}/previous-readme"
rm -rf "${UNIVERSAL_ROOT}/LokaHelloWorldStandaloneLoopMacOS.app"
set +e
LOKA_TEST_BUILD_LOG="${BUILD_LOG}" LOKA_LIPO_BIN="${FAKE_LIPO}" \
  "${FAKE_REPO}/scripts/macos-standalone-release-ub1.sh" tiger >/dev/null 2>&1
FAILURE_STATUS=$?
set -e
[[ "${FAILURE_STATUS}" -ne 0 ]] ||
  fail "an incomplete UB1 input set was reported as success"
cmp -s "${TEST_ROOT}/previous-readme" "${RELEASE_ROOT}/README.txt" ||
  fail "an incomplete UB1 input set replaced the previous release"

echo "MacOSStandaloneUb1ReleaseTest: PASS"
