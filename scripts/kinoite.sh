#!/usr/bin/env bash
# Installs the packages built by scripts/dev.sh rpm on the Kinoite image, in a throwaway container, and
# checks that the app starts with the libraries of that version of Plasma. This is what CI runs.
# Needs the network.
#
#   scripts/kinoite.sh
#
# KINOITE_IMAGE=<image> tests with another one, such as that of the next Fedora.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMAGE="${KINOITE_IMAGE:-quay.io/fedora-ostree-desktops/kinoite:45}"

podman run --rm -i --tmpfs /tmp:rw,size=1g -v "${ROOT}/build/rpm/RPMS:/rpms:ro,z" "${IMAGE}" bash -s <<'INSIDE'
set -euo pipefail
. /etc/os-release && echo "${PRETTY_NAME}"
mapfile -t rpms < <(find /rpms -name '*.rpm' ! -name '*-debug*')
((${#rpms[@]} == 1)) || { echo "FAIL   expected one package, got ${#rpms[@]}: scripts/dev.sh rpm" >&2; exit 1; }
mapfile -t names < <(rpm -qp --nosignature --qf '%{NAME}\n' "${rpms[@]}")
# Fedora servers fail now and then while they are being updated: retry the index download, not the tests.
for _ in 1 2 3; do dnf makecache >/tmp/log 2>&1 && break || sleep 20; done
dnf install -y --setopt=install_weak_deps=False "${rpms[@]}" >/tmp/log 2>&1 || { cat /tmp/log; exit 1; }
rpm -V "${names[@]}"
echo "ok     installs: ${names[*]}"

failed=0
while read -r file; do
  # A missing library, or a function that this version of Plasma no longer has.
  if problems="$(ldd -r "${file}" 2>&1 | grep -E 'not found|undefined symbol')"; then
    printf 'FAIL   %s:\n%s\n' "${file}" "${problems}"
    failed=1
  else
    echo "ok     loads ${file}"
  fi
done < <(rpm -ql "${names[@]}" | grep -E '^/usr/bin/|\.so$')

export HOME=/tmp/home XDG_RUNTIME_DIR=/tmp/run QT_QPA_PLATFORM=offscreen
mkdir -p "${HOME}" && mkdir -pm 700 "${XDG_RUNTIME_DIR}"
if ! timeout 60 taskmanager --screenshot /tmp/shot.png >/tmp/log 2>&1 || [[ ! -s /tmp/shot.png ]]; then
  echo "FAIL   the app does not start:"
  cat /tmp/log
  exit 1
fi
echo "ok     the app starts and draws itself"
exit "${failed}"
INSIDE
