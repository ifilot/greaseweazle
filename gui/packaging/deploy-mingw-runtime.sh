#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || ! -d "$1" ]]; then
  echo "Usage: $0 <deployed-application-directory>" >&2
  exit 2
fi
if ! command -v objdump >/dev/null 2>&1; then
  echo "objdump is required to inspect Windows runtime dependencies." >&2
  exit 1
fi

stage_dir="$(cd "$1" && pwd)"

normalise_msys_path()
{
  local path="$1"
  if command -v cygpath >/dev/null 2>&1 && [[ "${path}" =~ ^[A-Za-z]:[\\/] ]]; then
    cygpath -u "${path}"
  else
    printf '%s\n' "${path}"
  fi
}

declare -a runtime_dirs=()
if [[ -n "${MINGW_RUNTIME_DIR:-}" ]]; then
  runtime_dirs+=("$(normalise_msys_path "${MINGW_RUNTIME_DIR}")")
fi

compiler="$(command -v "${CXX:-c++}" 2>/dev/null || true)"
if [[ -n "${compiler}" ]]; then
  runtime_dirs+=("$(cd "$(dirname "${compiler}")" && pwd)")
fi

qtpaths="$(command -v qtpaths6 2>/dev/null || command -v qtpaths 2>/dev/null || true)"
if [[ -n "${qtpaths}" ]]; then
  qt_bin="$(${qtpaths} --query QT_INSTALL_BINS 2>/dev/null || true)"
  if [[ -n "${qt_bin}" ]]; then
    runtime_dirs+=("$(normalise_msys_path "${qt_bin}")")
  fi
fi

declare -A source_by_name=()
for runtime_dir in "${runtime_dirs[@]}"; do
  [[ -d "${runtime_dir}" ]] || continue
  while IFS= read -r -d '' candidate; do
    name="$(basename "${candidate}")"
    source_by_name["${name,,}"]="${candidate}"
  done < <(find "${runtime_dir}" -maxdepth 1 -type f -iname '*.dll' -print0)
done

if [[ ${#source_by_name[@]} -eq 0 ]]; then
  echo "No MinGW runtime DLL directory could be found." >&2
  exit 1
fi

declare -A staged_by_name=()
while IFS= read -r -d '' candidate; do
  name="$(basename "${candidate}")"
  staged_by_name["${name,,}"]="${candidate}"
done < <(find "${stage_dir}" -maxdepth 1 -type f -iname '*.dll' -print0)

declare -a copied=()
declare -A deployed_sources=()
for required_runtime in libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll; do
  source="${source_by_name[${required_runtime}]-}"
  if [[ -z "${source}" ]]; then
    echo "Required MinGW runtime is unavailable: ${required_runtime}" >&2
    exit 1
  fi
  target="${stage_dir}/$(basename "${source}")"
  cp -f "${source}" "${target}"
  staged_by_name["${required_runtime}"]="${target}"
  deployed_sources["${required_runtime}"]="${source}"
  copied+=("$(basename "${target}")")
done

declare -a queue=()
while IFS= read -r -d '' binary; do
  queue+=("${binary}")
done < <(find "${stage_dir}" -type f \( -iname '*.exe' -o -iname '*.dll' \) -print0)

declare -A inspected=()
queue_index=0
while [[ ${queue_index} -lt ${#queue[@]} ]]; do
  binary="${queue[${queue_index}]}"
  queue_index=$((queue_index + 1))
  binary_key="${binary,,}"
  [[ -z "${inspected[${binary_key}]-}" ]] || continue
  inspected["${binary_key}"]=1

  while IFS= read -r dependency; do
    dependency="${dependency%$'\r'}"
    key="${dependency,,}"
    source="${source_by_name[${key}]-}"
    [[ -n "${source}" ]] || continue
    deployed_sources["${key}"]="${source}"
    [[ -z "${staged_by_name[${key}]-}" ]] || continue

    target="${stage_dir}/$(basename "${source}")"
    cp -f "${source}" "${target}"
    staged_by_name["${key}"]="${target}"
    queue+=("${target}")
    copied+=("$(basename "${target}")")
  done < <(
    objdump -p "${binary}" 2>/dev/null |
      sed -n 's/^[[:space:]]*DLL Name:[[:space:]]*//p'
  )
done

if command -v pacman >/dev/null 2>&1 && [[ ${#deployed_sources[@]} -gt 0 ]]; then
  license_root="${stage_dir}/licenses/msys2-runtime"
  mkdir -p "${license_root}"

  source_files=("${deployed_sources[@]}")
  mapfile -t runtime_packages < <(pacman -Qqo "${source_files[@]}" | sort -u)
  if [[ ${#runtime_packages[@]} -gt 0 ]]; then
    pacman -Q "${runtime_packages[@]}" > "${license_root}/PACKAGES.txt"
    while IFS= read -r license_file; do
      [[ -f "${license_file}" ]] || continue
      relative_path="${license_file#*/share/licenses/}"
      target="${license_root}/${relative_path}"
      mkdir -p "$(dirname "${target}")"
      cp -f "${license_file}" "${target}"
    done < <(
      pacman -Ql "${runtime_packages[@]}" |
        awk '$2 ~ /\/share\/licenses\/.+/ && $2 !~ /\/$/ { print $2 }'
    )
  fi
fi

if [[ ${#copied[@]} -gt 0 ]]; then
  printf 'Deployed MinGW runtime dependency: %s\n' "${copied[@]}"
else
  echo "MinGW runtime dependency closure was already complete."
fi
