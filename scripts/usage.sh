#!/usr/bin/env bash
# Measures what the task manager itself uses with the real processes, in an isolated session.
#
#   scripts/usage.sh [seconds] [page]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ "${1:-}" != "--inside" ]]; then
  out="$(mktemp -d)"
  trap 'rmdir "${out}"' EXIT
  SANDBOX_REAL=1 SANDBOX_SCALE="${SANDBOX_SCALE:-1.7}" "${ROOT}/scripts/sandbox.sh" "${out}" /tmp/app/scripts/usage.sh --inside "${1:-20}" "${2:-processes}"
  exit
fi
seconds="$2"
# With the real GPU: software OpenGL would use CPU that is not used on the desktop.
env -u LIBGL_ALWAYS_SOFTWARE /tmp/app/build/bin/taskmanager --screenshot /tmp/usage.png --after "$((seconds + 6))" "$3" 2>/dev/null &
pid=$!
sleep 4 # startup is not counted
ticks() { awk '{ print $14 + $15 }' "/proc/${pid}/stat"; }
before="$(ticks)"
sleep "${seconds}"
after="$(ticks)"
awk -v t="$((after - before))" -v s="${seconds}" -v hz="$(getconf CLK_TCK)" -v page="$3" -v rss="$(awk '/^Pss:/ { print $2 }' "/proc/${pid}/smaps_rollup")" \
  'BEGIN { printf "%s: %.1f%% of a core, %.0f MB\n", page, 100 * t / hz / s, rss / 1024 }'
wait "${pid}"
