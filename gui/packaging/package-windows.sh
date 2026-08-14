#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
gui_dir="$(cd "${script_dir}/.." && pwd)"
repo_dir="$(cd "${gui_dir}/.." && pwd)"
build_dir_input="${BUILD_DIR:-${repo_dir}/build-gui}"
if [[ ! -d "${build_dir_input}" ]]; then
  echo "BUILD_DIR does not exist: ${build_dir_input}" >&2
  exit 1
fi
build_dir="$(cd "${build_dir_input}" && pwd)"
gui_version="${GUI_VERSION:-0.3.0}"
stage_name="GreaseGUI-v${gui_version}"
stage_dir="${build_dir}/package/${stage_name}"
zip_output="${build_dir}/GreaseGUI-v${gui_version}-win64.zip"
installer_output="${build_dir}/GreaseGUI-v${gui_version}-win64-setup.exe"
installer_script="${script_dir}/windows-installer/setup.nsi"

if [[ ! -f "${build_dir}/GreaseGUI.exe" || "${build_dir}" == "/" ]]; then
  echo "BUILD_DIR must name a completed GreaseGUI build directory." >&2
  exit 1
fi

cmake -E remove_directory "${build_dir}/package"
mkdir -p "${stage_dir}"

cp "${build_dir}/GreaseGUI.exe" "${stage_dir}/"
if command -v windeployqt6 >/dev/null 2>&1; then
  deployqt="windeployqt6"
else
  deployqt="windeployqt"
fi
"${deployqt}" --release --compiler-runtime --no-translations "${stage_dir}/GreaseGUI.exe"
bash "${script_dir}/deploy-mingw-runtime.sh" "${stage_dir}"

cp "${gui_dir}/THIRD_PARTY_LICENSES.md" "${stage_dir}/"
cp "${repo_dir}/LICENSE" "${stage_dir}/LICENSE.txt"
cp "${gui_dir}/assets/licenses/ADWAITA-COPYING.txt" "${stage_dir}/"
cp "${gui_dir}/assets/licenses/GREASEWEAZLE-UNLICENSE.txt" "${stage_dir}/"
if [[ -d "${build_dir}/disk-images" ]]; then
  cp -R "${build_dir}/disk-images" "${stage_dir}/"
fi

cmake -E rm -f "${zip_output}"
if command -v 7z >/dev/null 2>&1; then
  (cd "${build_dir}/package" && 7z a -tzip "${zip_output}" "${stage_name}" >/dev/null)
else
  (cd "${build_dir}/package" && bsdtar -a -cf "${zip_output}" "${stage_name}")
fi
echo "Created ${zip_output}"

if [[ "${CREATE_INSTALLER:-1}" == "0" ]]; then
  echo "Skipped NSIS installer because CREATE_INSTALLER=0."
  exit 0
fi

if command -v makensis >/dev/null 2>&1; then
  makensis_cmd="$(command -v makensis)"
elif command -v makensis.exe >/dev/null 2>&1; then
  makensis_cmd="$(command -v makensis.exe)"
elif [[ -x "/c/Program Files (x86)/NSIS/makensis.exe" ]]; then
  makensis_cmd="/c/Program Files (x86)/NSIS/makensis.exe"
elif [[ -x "/c/Program Files/NSIS/makensis.exe" ]]; then
  makensis_cmd="/c/Program Files/NSIS/makensis.exe"
else
  echo "NSIS compiler not found. Install it in MSYS2 with:" >&2
  echo "  UCRT64:  pacman -S --needed mingw-w64-ucrt-x86_64-nsis" >&2
  echo "  MINGW64: pacman -S --needed mingw-w64-x86_64-nsis" >&2
  echo "Or set CREATE_INSTALLER=0 to create only the portable ZIP." >&2
  exit 1
fi

if command -v cygpath >/dev/null 2>&1; then
  stage_arg="$(cygpath -w "${stage_dir}")"
  icon_arg="$(cygpath -w "${gui_dir}/assets/greaseweazle.ico")"
  license_arg="$(cygpath -w "${repo_dir}/LICENSE")"
  output_arg="$(cygpath -w "${installer_output}")"
  script_arg="$(cygpath -w "${installer_script}")"
else
  stage_arg="${stage_dir}"
  icon_arg="${gui_dir}/assets/greaseweazle.ico"
  license_arg="${repo_dir}/LICENSE"
  output_arg="${installer_output}"
  script_arg="${installer_script}"
fi

if [[ ! "${gui_version}" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
  echo "GUI_VERSION must be a semantic version such as 0.3.0." >&2
  exit 1
fi

estimated_size_kib="$(du -sk "${stage_dir}" | awk '{print $1}')"
cmake -E rm -f "${installer_output}"
# MSYS2 otherwise treats NSIS /Dname=value definitions as POSIX paths and
# rewrites them before makensis receives them.
MSYS2_ARG_CONV_EXCL='*' "${makensis_cmd}" \
  "/DStage=${stage_arg}" \
  "/DAppVersion=${gui_version}" \
  "/DAppIcon=${icon_arg}" \
  "/DLicenseFile=${license_arg}" \
  "/DInstallerOutput=${output_arg}" \
  "/DEstimatedSize=${estimated_size_kib}" \
  "${script_arg}"

if [[ ! -s "${installer_output}" ]]; then
  echo "NSIS did not create the expected installer: ${installer_output}" >&2
  exit 1
fi
echo "Created ${installer_output}"
