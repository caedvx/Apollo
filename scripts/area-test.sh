#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Builds and runs one services area's tests (no debug info: disk is tight and tests don't need it) in build/area-<name>, holding a machine-wide build lock so
# parallel checkouts don't build at once and exhaust memory. Usage: scripts/area-test.sh <area> [catch args]
set -euo pipefail
cd "$(dirname "$0")/.."
area=$1; shift
deps=${APOLLO_DEPS:-$(git rev-parse --path-format=absolute --git-common-dir)/../build/dev/_deps}
dir=build/area-$area
exec 9>"${XDG_RUNTIME_DIR:-/tmp}/apollo-build.lock"
flock 9
if [ ! -f "$dir/build.ninja" ]; then
  cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS_DEBUG="-g0" -DCMAKE_CXX_SCAN_FOR_MODULES=OFF \
    -DFETCHCONTENT_SOURCE_DIR_CATCH2="$deps/catch2-src" \
    -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="$deps/nlohmann_json-src"
fi
if [ "$area" = core ]; then target=apollo_core_tests; bin=core/tests/apollo_core_tests
elif [ "$area" = ui ]; then target="apollo_ui_tests apollo apollo-spike $( (ls app/tools/demo_*.cpp 2>/dev/null || true) | sed 's|app/tools/demo_\(.*\)\.cpp|apollo-demo-\1|; s|_|-|g' | tr '\n' ' ')"; bin=app/apollo_ui_tests
else target=apollo_${area}_tests; bin=services/tests/apollo_${area}_tests; fi
cmake --build "$dir" --target $target -j3
flock -u 9
QT_QPA_PLATFORM=offscreen "$dir/$bin" "$@"
