#!/usr/bin/env bash
# Takes screenshots of the pages with the real data of the machine, in an isolated session (sandbox.sh).
#
#   scripts/shots.sh <folder> [page...]
#
# Without pages: processes and every part of Performance. SHOTS_AFTER=5 is how many seconds each one
# runs before the screenshot. If the folder has a <page>.rc, those are the settings it opens with.
# Everything else works as in sandbox.sh.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if [[ "${1:-}" != "--inside" ]]; then
  OUT="$1"
  shift
  [[ $# -gt 0 ]] || set -- processes performance/{cpu,memory,disk,network,gpu}
  export SANDBOX_REAL="${SANDBOX_REAL-1}" SANDBOX_SCALE="${SANDBOX_SCALE:-2}"
  exec "${ROOT}/scripts/sandbox.sh" "${OUT}" env SHOTS_AFTER="${SHOTS_AFTER:-5}" /tmp/app/scripts/shots.sh --inside "$@"
fi
shift
# All at once, each with its own settings.
running=()
for page in "$@"; do
  name="${page//[\/:]/-}"
  mkdir -p "/tmp/config/${name}"
  # KWin creates and deletes its lock files there during the copy.
  cp -r "${HOME}/.config/." "/tmp/config/${name}/" 2>/dev/null || true
  [[ -e "/tmp/out/${name}.rc" ]] && cp "/tmp/out/${name}.rc" "/tmp/config/${name}/taskmanagerrc"
  XDG_CONFIG_HOME="/tmp/config/${name}" /tmp/app/build/bin/taskmanager --screenshot "/tmp/out/${name}.png" --after "${SHOTS_AFTER}" "${page}" 2>"/tmp/out/${name}.log" &
  running+=($!)
done
status=0
for pid in "${running[@]}"; do
  wait "${pid}" || status=1
done
exit "${status}"
