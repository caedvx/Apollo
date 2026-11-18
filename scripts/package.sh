#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Builds the Arch package from the committed HEAD of this checkout into build/package/.
# Never installs: installing is the owner's call (docs/packaging.md).
# Usage: scripts/package.sh [--nocheck]
set -euo pipefail

repo="$(cd "$(dirname "$0")/.." && pwd)"
extra=()
for arg in "$@"; do
    case $arg in
        --nocheck) extra+=(--nocheck) ;;
        *) echo "usage: scripts/package.sh [--nocheck]" >&2; exit 2 ;;
    esac
done

if [[ -n "$(git -C "$repo" status --porcelain --untracked-files=no)" ]]; then
    echo "package.sh: uncommitted changes are not packaged; makepkg builds the committed HEAD" >&2
fi

work="$repo/build/package"
mkdir -p "$work/src-cache" "$work/out"
cp "$repo/packaging/arch/PKGBUILD" "$work/PKGBUILD"

jobs="${APOLLO_JOBS:-3}"
(( jobs > 3 )) && jobs=3

lock="${XDG_RUNTIME_DIR:-/tmp}/apollo-build.lock"
cd "$work"
APOLLO_SRC="$repo" APOLLO_JOBS="$jobs" MAKEFLAGS="-j$jobs" \
SRCDEST="$work/src-cache" PKGDEST="$work/out" BUILDDIR="$work" \
    flock "$lock" makepkg --cleanbuild --force --noconfirm "${extra[@]}"

ls -1 "$work/out"/*.pkg.tar.zst
