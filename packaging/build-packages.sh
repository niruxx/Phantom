#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${PHANTOM_BUILD_DIR:-${repo_root}/build}"
dist_dir="${PHANTOM_DIST_DIR:-${repo_root}/dist}"
if [[ "$#" -eq 0 ]]; then
    set -- archlinux deb rpm
fi

cd "${repo_root}"
cmake -S "${repo_root}" -B "${build_dir}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${build_dir}" --parallel
mkdir -p "${dist_dir}"

for packager in "$@"; do
    nfpm package --config "${repo_root}/packaging/nfpm.yaml" \
        --packager "${packager}" --target "${dist_dir}"
done
