#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Builds and runs the aligner's tests in build/area-aligner, holding the machine-wide build lock that
# scripts/area-test.sh uses, so parallel checkouts don't build at once and run out of memory.
# Usage: aligner/scripts/test.sh [catch args]   Set BUILD_ONLY=1 to also build apollo-aligner and skip the tests.
set -euo pipefail
cd "$(dirname "$0")/../.."
deps=${APOLLO_DEPS:-$(git rev-parse --path-format=absolute --git-common-dir)/../build/dev/_deps}
dir=build/area-aligner
exec 9>"${XDG_RUNTIME_DIR:-/tmp}/apollo-build.lock"
flock 9
if [ ! -f "$dir/build.ninja" ]; then
  cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DFETCHCONTENT_SOURCE_DIR_CATCH2="$deps/catch2-src" \
    -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="$deps/nlohmann_json-src"
fi
cmake --build "$dir" --target apollo_aligner_tests apollo-aligner -j3
flock -u 9
[ "${BUILD_ONLY:-0}" = 1 ] && exit 0
QT_QPA_PLATFORM=offscreen "$dir/aligner/apollo_aligner_tests" "$@"
