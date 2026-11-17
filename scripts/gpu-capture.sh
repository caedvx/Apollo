#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Runs a UI command on a real GPU without touching the owner's screens: a headless Hyprland output (APOLLODEV)
# plus a window rule that sends windows titled "Apollo dev" there. One run at a time (machine-wide lock).
# The command must title its window "Apollo dev" (apollo-spike does; apollo does with --dev) and capture itself
# (--capture FILE, or APOLLO_DEBUG_DIR snaps). Usage: scripts/gpu-capture.sh [--timeout SEC] -- CMD ARGS...
# scripts/gpu-capture.sh --cleanup removes the output and disables the rule.
set -euo pipefail
lock="${XDG_RUNTIME_DIR:-/tmp}/apollo-gpu-capture.lock"
if [ "${1:-}" = "--cleanup" ]; then
  exec 8>"$lock"; flock 8
  hyprctl eval 'if apollo_dev_rule then apollo_dev_rule:set_enabled(false) end' >/dev/null || true
  hyprctl output remove APOLLODEV >/dev/null 2>&1 || true
  exit 0
fi
limit=60
if [ "${1:-}" = "--timeout" ]; then limit=$2; shift 2; fi
[ "${1:-}" = "--" ] && shift
exec 8>"$lock"
flock 8
if ! hyprctl monitors -j | grep -q '"APOLLODEV"'; then
  hyprctl output create headless APOLLODEV >/dev/null
  sleep 1
  hyprctl eval 'hl.monitor({ output = "APOLLODEV", mode = "1680x1050@60", position = "auto", scale = 1 })' >/dev/null
  sleep 0.5
fi
ws=$(hyprctl monitors -j | tool -c 'import json,sys; print([m for m in json.load(sys.stdin) if m["name"]=="APOLLODEV"][0]["activeWorkspace"]["id"])')
hyprctl eval "if apollo_dev_rule then apollo_dev_rule:set_enabled(false) end; apollo_dev_rule = hl.window_rule({ match = { title = \"^Apollo dev\$\" }, workspace = \"$ws silent\" })" >/dev/null
export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0} QT_FORCE_STDERR_LOGGING=1
# 8>&-: the app and anything it starts (pactl subscribe) must not inherit the lock, or it outlives the run.
timeout "$limit" "$@" 8>&-
