#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Builds the aligner (Release, in build/aligner-release), installs it as ~/.local/share/apollo/aligner/apollo-aligner
# with the apollo-aligner user unit, and restarts the unit. The models are expected in
# ~/.local/share/apollo/aligner/models (see docs/cpp-notes/aligner.md).
set -euo pipefail
cd "$(dirname "$0")/../.."
deps=${APOLLO_DEPS:-$(git rev-parse --path-format=absolute --git-common-dir)/../build/dev/_deps}
dir=build/aligner-release
dest="$HOME/.local/share/apollo/aligner"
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

for model in htdemucs wav2vec2-en wav2vec2-ru; do
  [ -f "$dest/models/$model.onnx" ] || echo "warning: $dest/models/$model.onnx is missing" >&2
done
install -Dm755 "$dir/aligner/apollo-aligner" "$dest/apollo-aligner.new"
mv "$dest/apollo-aligner.new" "$dest/apollo-aligner"
install -Dm644 aligner/packaging/apollo-aligner.service "$units/apollo-aligner.service"
systemctl --user daemon-reload
systemctl --user restart apollo-aligner
echo "apollo-aligner restarted (journalctl --user -u apollo-aligner)"
