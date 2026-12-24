#!/usr/bin/env bash
# Checks the package built by scripts/dev.sh rpm without installing anything on this machine: contents,
# licences, dependencies and conflicts with the system, and a real installation in a
# throwaway container.
#
#   scripts/rpmtest.sh <folder>
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="$(mkdir -p "$1" && cd "$1" && pwd)"
IMAGE="localhost/taskmanager-devcontainer:f45"
mapfile -t rpms < <(find "${ROOT}/build/rpm/RPMS" -name '*.rpm' ! -name '*-debug*')
failed=0
check() { # check <what> <expected> <actual>
  if [[ "$2" == "$3" ]]; then echo "ok     $1"; else printf 'FAIL   %s: expected "%s", got:\n%s\n' "$1" "$2" "$3" && failed=1; fi
}
check "one package" 1 "${#rpms[@]}"

payload="$(mktemp -d "${OUT}/root.XXXXXX")"
(cd "${payload}" && rpm2cpio "${rpms[0]}" | cpio -idm --quiet)
list() { (cd "$1" && find . ! -type d ! -path './lib/.build-id/*' | sort); }
podman run --rm --network=none --userns=keep-id -v "${ROOT}:/workspace:z" -w /workspace "${IMAGE}" \
  bash -c 'rm -rf build/stage && cmake --install build --prefix build/stage >/dev/null'
check "it has everything that gets installed" "" "$(diff <(list "${ROOT}/build/stage") <(list "${payload}/usr"))"
check "the full path of the program" "Exec=/usr/bin/taskmanager %u" "$(grep '^Exec=' "${payload}/usr/share/applications/taskmanager.desktop")"
check "the licences of what it includes" "LICENSE fluentui-system-icons.txt" "$(rpm -qpL "${rpms[0]}" 2>/dev/null | sed 's|.*/||' | LC_ALL=C sort | xargs)"
check "nothing from the build machine" "" "$(grep -rlE "/workspace|${HOME}" "${payload}" || true)"

# On a copy of the database of this machine.
db="$(mktemp -d "${OUT}/rpmdb.XXXXXX")"
cp -rL "$(rpm --eval '%{_dbpath}')/." "${db}"
check "dependencies and conflicts with this system" "" \
  "$(LC_ALL=C rpm -U --replacepkgs --test --ignoresize --nosignature --dbpath "${db}" "${rpms[0]}" 2>&1 || true)"

# Real installation and removal. RPM requires a signature, and this one has none.
check "install and remove in a container" "" "$(podman run --rm --network=none -v "${ROOT}/build/rpm/RPMS:/rpms:ro,z" "${IMAGE}" bash -c '
  rpm -i --nodeps --nosignature $(ls /rpms/*/*.rpm | grep -v -e -debug) 2>&1
  rpm -V --nodeps taskmanager
  systemd-analyze --user verify --man=no /usr/share/systemd/user/taskmanager-startup.timer 2>&1 | grep -i taskmanager
  rpm -e taskmanager 2>&1
  find / -xdev -iname "*taskmanager-startup*" -not -path "/proc/*" 2>/dev/null
  ls /usr/bin/taskmanager 2>/dev/null' || true)"
exit "${failed}"
