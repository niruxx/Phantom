#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${PHANTOM_BUILD_DIR:-${repo_root}/build}"
dist_dir="${PHANTOM_DIST_DIR:-${repo_root}/dist}"
if [[ "$#" -eq 0 ]]; then
    set -- archlinux deb rpm
fi

if ! command -v nfpm >/dev/null 2>&1; then
    echo "nfpm is required to build distribution packages." >&2
    exit 127
fi

for packager in "$@"; do
    case "$packager" in
        archlinux|deb|rpm) ;;
        *)
            echo "Unsupported packager '$packager'; use archlinux, deb, or rpm." >&2
            exit 2
            ;;
    esac
done

cd "${repo_root}"
cmake -S "${repo_root}" -B "${build_dir}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${build_dir}" --parallel
mkdir -p "${dist_dir}"

for packager in "$@"; do
    nfpm package --config "${repo_root}/packaging/nfpm.yaml" \
        --packager "${packager}" --target "${dist_dir}"
done
