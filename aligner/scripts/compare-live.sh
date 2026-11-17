#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Compares GET /v1/words answers of the old service (4534) and the C++ one (4535) for every song id in a
# record store directory, byte for byte. GET only: nothing is queued or aligned. Also checks a 401 and a 404.
# Usage: aligner/scripts/compare-live.sh <store dir> [user]
set -euo pipefail
store=$1
user=${2:-Yuru}
password=$(secret-tool lookup service apollo user "$user")
salt=$(head -c 6 /dev/urandom | od -An -tx1 | tr -d ' \n')
token=$(printf '%s' "$password$salt" | md5sum | cut -d' ' -f1)
auth="u=$user&t=$token&s=$salt"

same=0
differ=0
check() {  # path, label
  local legacy cpp
  legacy=$(curl -s -w '|%{http_code}' "http://127.0.0.1:4534$1")
  cpp=$(curl -s -w '|%{http_code}' "http://127.0.0.1:4535$1")
  if [ "$legacy" = "$cpp" ]; then
    same=$((same + 1))
  else
    differ=$((differ + 1))
    echo "DIFFERS: $2"
  fi
}
for file in "$store"/*.json; do
  id=$(basename "$file" .json)
  check "/v1/words/$id?$auth" "$id"
done
check "/v1/words/neverSeenSongId?$auth" unknown-song
check "/v1/words/x" no-auth
check "/v1/words/x?u=$user&t=bad&s=$salt" bad-token
check "/nope?$auth" unknown-route
check "/v1/priority/x?$auth" get-on-priority
echo "identical: $same, different: $differ"
[ "$differ" = 0 ]
