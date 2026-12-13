#!/usr/bin/env bash
# Build the ESP32-C6 co-processor image for Peak.
#
# The C6 runs ESP-Hosted. Its image must be the same espressif/esp_hosted
# version as the P4 build, so this script reads the version from
# software/dependencies.lock, creates the registry example
# bluetooth/esp_hosted_nimble/bleprph_minimal/cp at exactly that version,
# applies Peak's overrides (coprocessor/sdkconfig.defaults) and builds it for
# esp32c6. See software/docs/c6-coprocessor.md.
#
# Usage: software/coprocessor/build-c6.sh [build-dir]
#   build-dir defaults to build-c6/ at the repository root (gitignored).
# Needs ESP-IDF v6.0.1 exported (. "$IDF_PATH/export.sh").
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
software_dir="$(cd "${script_dir}/.." && pwd)"
repo_dir="$(cd "${software_dir}/.." && pwd)"
lock_file="${software_dir}/dependencies.lock"
overlay="${script_dir}/sdkconfig.defaults"
example="bluetooth/esp_hosted_nimble/bleprph_minimal/cp"
work_dir="${1:-${repo_dir}/build-c6}"

die() {
  echo "build-c6: $*" >&2
  exit 1
}

command -v idf.py >/dev/null || die "idf.py not found; run . \"\$IDF_PATH/export.sh\" first"
# Without this the component manager's update check can break the build.
export IDF_COMPONENT_CHECK_NEW_VERSION=0

# The version of espressif/esp_hosted in the P4 lock file.
version="$(awk '
  /^  espressif\/esp_hosted:$/ { in_block = 1; next }
  in_block && /^  [^ ]/ { exit }
  in_block && /^    version: / { print $2; exit }
' "${lock_file}")"
[[ "${version}" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] ||
  die "could not read the espressif/esp_hosted version from ${lock_file}"

echo "build-c6: espressif/esp_hosted ${version} (from software/dependencies.lock)"
# In GitHub Actions, expose the version to later steps (artifact name).
if [[ -n "${GITHUB_OUTPUT:-}" ]]; then
  echo "esp_hosted_version=${version}" >>"${GITHUB_OUTPUT}"
fi

rm -rf "${work_dir}"
mkdir -p "${work_dir}"
(cd "${work_dir}" &&
  idf.py create-project-from-example "espressif/esp_hosted==${version}:${example}")
project="${work_dir}/cp"
[[ -f "${project}/CMakeLists.txt" ]] || die "example not created in ${project}"

# The example asks for esp_hosted '*'; pin it so the build can't resolve a
# newer release than the P4 uses.
manifest="${project}/main/idf_component.yml"
grep -q "^  espressif/esp_hosted:$" "${manifest}" ||
  die "unexpected manifest layout in ${manifest}"
sed -i.bak "/^  espressif\/esp_hosted:$/{n;s/^    version: .*/    version: '==${version}'/;}" "${manifest}"
rm -f "${manifest}.bak"
grep -q "version: '==${version}'" "${manifest}" || die "failed to pin esp_hosted in ${manifest}"

cp "${overlay}" "${project}/sdkconfig.peak"
cd "${project}"
# The example's sdkconfig.defaults (and .esp32c6), then Peak's overrides.
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.peak" set-target esp32c6
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.peak" build

# Check what was actually built.
built="$(awk '
  /^  espressif\/esp_hosted:$/ { in_block = 1; next }
  in_block && /^  [^ ]/ { exit }
  in_block && /^    version: / { print $2; exit }
' "${project}/dependencies.lock")"
[[ "${built}" == "${version}" ]] ||
  die "built esp_hosted ${built}, expected ${version}"
grep -q '^CONFIG_EH_TRANSPORT_CP_SDIO_MODE_STREAM=y$' sdkconfig ||
  die "Peak overrides were not applied (SDIO stream mode is off)"

app_bin="$(sed -n 's/.*"app_bin": *"\([^"]*\)".*/\1/p' build/project_description.json)"
[[ -n "${app_bin}" && -f "build/${app_bin}" ]] || app_bin="$(basename "$(ls build/*.bin | head -1)")"

echo
echo "build-c6: ESP-Hosted ${version} co-processor image for esp32c6"
echo "build-c6: app image  ${project}/build/${app_bin} ($(wc -c <"build/${app_bin}") bytes)"
echo "build-c6: flash with: cd ${project} && idf.py -p <C6 port> flash"
