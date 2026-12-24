#!/usr/bin/env bash
# Captura las páginas con los datos reales del equipo, en una sesión aislada (sandbox.sh).
#
#   scripts/shots.sh <carpeta> [página...]
#
# Sin páginas: procesos y todas las partes de Rendimiento. SHOTS_AFTER=5 son los segundos
# que se deja correr cada una antes de la captura. Si en la carpeta hay un <página>.rc, son los
# ajustes con los que se abre. Vale lo mismo que en sandbox.sh para el resto.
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
# Todas a la vez, cada una con sus propios ajustes.
running=()
for page in "$@"; do
  name="${page//[\/:]/-}"
  mkdir -p "/tmp/config/${name}"
  # KWin crea y borra ahí sus ficheros de bloqueo mientras se copia.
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
