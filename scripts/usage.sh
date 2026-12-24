#!/usr/bin/env bash
# Mide lo que gasta el propio administrador con los procesos reales, en una sesión aislada.
#
#   scripts/usage.sh [segundos] [página]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ "${1:-}" != "--inside" ]]; then
  out="$(mktemp -d)"
  trap 'rmdir "${out}"' EXIT
  SANDBOX_REAL=1 SANDBOX_SCALE="${SANDBOX_SCALE:-1.7}" "${ROOT}/scripts/sandbox.sh" "${out}" /tmp/app/scripts/usage.sh --inside "${1:-20}" "${2:-processes}"
  exit
fi
seconds="$2"
# Con la GPU de verdad: OpenGL por programa gastaría procesador que en el escritorio no gasta.
env -u LIBGL_ALWAYS_SOFTWARE /tmp/app/build/bin/taskmanager --screenshot /tmp/usage.png --after "$((seconds + 6))" "$3" 2>/dev/null &
pid=$!
sleep 4 # el arranque aparte
ticks() { awk '{ print $14 + $15 }' "/proc/${pid}/stat"; }
before="$(ticks)"
sleep "${seconds}"
after="$(ticks)"
awk -v t="$((after - before))" -v s="${seconds}" -v hz="$(getconf CLK_TCK)" -v page="$3" -v rss="$(awk '/^Pss:/ { print $2 }' "/proc/${pid}/smaps_rollup")" \
  'BEGIN { printf "%s: %.1f %% de un núcleo, %.0f MB\n", page, 100 * t / hz / s, rss / 1024 }'
wait "${pid}"
