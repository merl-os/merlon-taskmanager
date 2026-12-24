#!/usr/bin/env bash
# Comprueba el paquete que deja scripts/dev.sh rpm, sin instalar nada en este equipo: contenido,
# licencias, dependencias y conflictos con el sistema, y una instalación de verdad en un
# contenedor desechable.
#
#   scripts/rpmtest.sh <carpeta>
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="$(mkdir -p "$1" && cd "$1" && pwd)"
IMAGE="localhost/taskmanager-devcontainer:f45"
mapfile -t rpms < <(find "${ROOT}/build/rpm/RPMS" -name '*.rpm' ! -name '*-debug*')
failed=0
check() { # check <qué> <esperado> <obtenido>
  if [[ "$2" == "$3" ]]; then echo "bien   $1"; else printf 'FALLO  %s: se esperaba «%s» y hay:\n%s\n' "$1" "$2" "$3" && failed=1; fi
}
check "un paquete" 1 "${#rpms[@]}"

payload="$(mktemp -d "${OUT}/root.XXXXXX")"
(cd "${payload}" && rpm2cpio "${rpms[0]}" | cpio -idm --quiet)
list() { (cd "$1" && find . ! -type d ! -path './lib/.build-id/*' | sort); }
podman run --rm --network=none --userns=keep-id -v "${ROOT}:/workspace:z" -w /workspace "${IMAGE}" \
  bash -c 'rm -rf build/stage && cmake --install build --prefix build/stage >/dev/null'
check "lleva todo lo que se instala" "" "$(diff <(list "${ROOT}/build/stage") <(list "${payload}/usr"))"
check "la ruta del programa, completa" "Exec=/usr/bin/taskmanager %u" "$(grep '^Exec=' "${payload}/usr/share/applications/taskmanager.desktop")"
check "las licencias de lo que incluye" "LICENSE fluentui-system-icons.txt" "$(rpm -qpL "${rpms[0]}" 2>/dev/null | sed 's|.*/||' | LC_ALL=C sort | xargs)"
check "nada del equipo donde se compila" "" "$(grep -rlE "/workspace|${HOME}" "${payload}" || true)"

# Sobre una copia de la base de datos de este equipo.
db="$(mktemp -d "${OUT}/rpmdb.XXXXXX")"
cp -rL "$(rpm --eval '%{_dbpath}')/." "${db}"
check "dependencias y conflictos con este sistema" "" \
  "$(LC_ALL=C rpm -U --replacepkgs --test --ignoresize --nosignature --dbpath "${db}" "${rpms[0]}" 2>&1 || true)"

# Instalación real y desinstalación. RPM exige firma, y este no la lleva.
check "instalar y quitar en un contenedor" "" "$(podman run --rm --network=none -v "${ROOT}/build/rpm/RPMS:/rpms:ro,z" "${IMAGE}" bash -c '
  rpm -i --nodeps --nosignature $(ls /rpms/*/*.rpm | grep -v -e -debug) 2>&1
  rpm -V --nodeps taskmanager
  systemd-analyze --user verify --man=no /usr/share/systemd/user/taskmanager-startup.timer 2>&1 | grep -i taskmanager
  rpm -e taskmanager 2>&1
  find / -xdev -iname "*taskmanager-startup*" -not -path "/proc/*" 2>/dev/null
  ls /usr/bin/taskmanager 2>/dev/null' || true)"
exit "${failed}"
