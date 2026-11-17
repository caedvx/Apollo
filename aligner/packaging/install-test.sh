#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Installs the C++ aligner beside the the old app one for side-by-side testing: a Release build in
# ~/.local/share/apollo/aligner/, a fresh copy of the live record store, and the apollo-aligner-cpp user unit
# on 127.0.0.1:4535. The live store, the old service and port 4534 are left alone.
set -euo pipefail
repo="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$repo"
deps=${APOLLO_DEPS:-/home/caedvx/Projects/Coding/CAEDVX/Apollo/build/dev/_deps}
dir=build/aligner-release
dest="$HOME/.local/share/apollo/aligner"
copy="$HOME/.local/share/apollo/aligner-test/word-lyrics"
units="$HOME/.config/systemd/user"

exec 9>"${XDG_RUNTIME_DIR:-/tmp}/apollo-build.lock"
flock 9
if [ ! -f "$dir/build.ninja" ]; then
  cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DFETCHCONTENT_SOURCE_DIR_CATCH2="$deps/catch2-src" \
    -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="$deps/nlohmann_json-src"
fi
cmake --build "$dir" --target apollo-aligner -j3
flock -u 9

systemctl --user stop apollo-aligner-cpp 2>/dev/null || true
install -Dm755 "$dir/aligner/apollo-aligner" "$dest/apollo-aligner"
rm -rf "$copy"
mkdir -p "$(dirname "$copy")"
cp -a "$HOME/.local/share/apollo/word-lyrics" "$copy"
echo "copied $(ls "$copy" | wc -l) records to $copy"

install -Dm644 aligner/packaging/apollo-aligner-cpp.service "$units/apollo-aligner-cpp.service"
systemctl --user daemon-reload
systemctl --user restart apollo-aligner-cpp
echo "apollo-aligner-cpp running on 127.0.0.1:4535 (journalctl --user -u apollo-aligner-cpp)"
