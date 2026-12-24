#!/usr/bin/env bash
# Instala los paquetes de scripts/dev.sh rpm en la imagen de Kinoite, en un contenedor desechable, y
# comprueba que la aplicación arranca con las bibliotecas de esa versión de Plasma. Es lo que pasa la
# CI. Necesita red.
#
#   scripts/kinoite.sh
#
# KINOITE_IMAGE=<imagen> prueba con otra, como la de la próxima Fedora.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMAGE="${KINOITE_IMAGE:-quay.io/fedora-ostree-desktops/kinoite:45}"

podman run --rm -i --tmpfs /tmp:rw,size=1g -v "${ROOT}/build/rpm/RPMS:/rpms:ro,z" "${IMAGE}" bash -s <<'INSIDE'
set -euo pipefail
. /etc/os-release && echo "${PRETTY_NAME}"
mapfile -t rpms < <(find /rpms -name '*.rpm' ! -name '*-debug*')
((${#rpms[@]} == 1)) || { echo "FALLO  se esperaba un paquete y hay ${#rpms[@]}: scripts/dev.sh rpm" >&2; exit 1; }
mapfile -t names < <(rpm -qp --nosignature --qf '%{NAME}\n' "${rpms[@]}")
# Los servidores de Fedora fallan a ratos, mientras se actualizan: se reintenta la descarga del índice, no las pruebas.
for _ in 1 2 3; do dnf makecache >/tmp/log 2>&1 && break || sleep 20; done
dnf install -y --setopt=install_weak_deps=False "${rpms[@]}" >/tmp/log 2>&1 || { cat /tmp/log; exit 1; }
rpm -V "${names[@]}"
echo "bien   se instalan: ${names[*]}"

failed=0
while read -r file; do
  # Una biblioteca que falta, o una función que esta versión de Plasma ya no tiene.
  if problems="$(ldd -r "${file}" 2>&1 | grep -E 'not found|undefined symbol')"; then
    printf 'FALLO  %s:\n%s\n' "${file}" "${problems}"
    failed=1
  else
    echo "bien   carga ${file}"
  fi
done < <(rpm -ql "${names[@]}" | grep -E '^/usr/bin/|\.so$')

export HOME=/tmp/home XDG_RUNTIME_DIR=/tmp/run QT_QPA_PLATFORM=offscreen
mkdir -p "${HOME}" && mkdir -pm 700 "${XDG_RUNTIME_DIR}"
if ! timeout 60 taskmanager --screenshot /tmp/shot.png >/tmp/log 2>&1 || [[ ! -s /tmp/shot.png ]]; then
  echo "FALLO  la aplicación no arranca:"
  cat /tmp/log
  exit 1
fi
echo "bien   la aplicación arranca y se dibuja"
exit "${failed}"
INSIDE
