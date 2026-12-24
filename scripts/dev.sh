#!/usr/bin/env bash
# Builds and tests inside the devcontainer (Podman, no network) and runs on the host.
# The container only sees this repository: no $HOME, no D-Bus, no Wayland, no processes.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMAGE="localhost/taskmanager-devcontainer:f45"
BIN="${ROOT}/build/bin/taskmanager"

in_container() {
  local tty=()
  [[ -t 0 && -t 1 ]] && tty=(-it)
  podman image exists "${IMAGE}" || build_image
  podman run --rm "${tty[@]}" \
    --network=none --userns=keep-id --cap-drop=ALL \
    --security-opt=no-new-privileges:true \
    --tmpfs /tmp:rw,nosuid,nodev,size=1g -e HOME=/tmp/dev-home \
    -v "${ROOT}:/workspace:z" -w /workspace \
    "${IMAGE}" bash -c 'mkdir -p "$HOME" && exec "$@"' -- "$@"
}

build_image() {
  podman build -t "${IMAGE}" -f "${ROOT}/.devcontainer/Containerfile" "${ROOT}/.devcontainer"
}

build() {
  in_container bash -c '
    set -e
    [[ -f build/build.ninja ]] || cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    ninja -C build
    # sandbox.sh uses it on the host, which may not have it.
    [[ -e build/tools/dbus-daemon ]] || install -D /usr/bin/dbus-daemon build/tools/dbus-daemon'
}

cmd="${1:-help}"
shift || true

case "${cmd}" in
  image) build_image ;;
  build) build ;;
  test)  build && in_container ctest --test-dir build --output-on-failure -j "$(nproc)" "$@" ;;
  run)   build && exec "${BIN}" "$@" ;;
  install|uninstall)
    # The container cannot see $HOME: it leaves the files in build/stage and they are copied from here.
    prefix="${1:-${HOME}/.local}"
    build
    in_container bash -c 'rm -rf build/stage && cmake --install build --prefix build/stage >/dev/null'
    (cd "${ROOT}/build/stage" && find . ! -type d -printf '%P\n') | while read -r file; do
      if [[ "${cmd}" == install && -L "${ROOT}/build/stage/${file}" ]]; then
        mkdir -p "$(dirname "${prefix}/${file}")"
        cp -Pf "${ROOT}/build/stage/${file}" "${prefix}/${file}"
      elif [[ "${cmd}" == install ]]; then
        install -D -m "$(stat -c %a "${ROOT}/build/stage/${file}")" "${ROOT}/build/stage/${file}" "${prefix}/${file}"
      else
        rm -f "${prefix}/${file}"
      fi
      echo "${prefix}/${file}"
    done
    # KWin only shows the list of windows to a program whose .desktop file asks for it with its full path,
    # and that path was not known at build time.
    desktop="${prefix}/share/applications/taskmanager.desktop"
    [[ "${cmd}" == uninstall ]] || sed -i "s,^Exec=[^ ]*,Exec=${prefix}/bin/taskmanager," "${desktop}"
    # So that systemd learns about the timer that measures startup; this does not start it.
    [[ "${prefix}" != "${HOME}/.local" ]] || systemctl --user daemon-reload
    ;;
  rpm)
    # Builds separately, from a copy of the files, and runs the tests. The result is in build/rpm/RPMS.
    version="$(sed -n 's/^project(taskmanager VERSION \([0-9.]*\).*/\1/p' "${ROOT}/CMakeLists.txt")"
    top="${ROOT}/build/rpm"
    rm -rf "${top:?}" && mkdir -p "${top}/SOURCES"
    tar -C "${ROOT}" --owner=0 --group=0 --transform "s,^\.,taskmanager-${version},S" \
      --exclude=./build --exclude=./.git --exclude=./.cache --exclude=./.claude --exclude='*.user' \
      --exclude=./compile_commands.json -czf "${top}/SOURCES/taskmanager-${version}.tar.gz" .
    in_container rpmbuild -ba --define '_topdir /workspace/build/rpm' packaging/taskmanager.spec
    find "${top}/RPMS" "${top}/SRPMS" -name '*.rpm' ;;
  shell) in_container /bin/bash ;;
  exec)  in_container "$@" ;;
  *)
    cat <<EOF
Usage: scripts/dev.sh <command>
  image                   Build the devcontainer image (needs the network)
  build                   Build in the container
  test [ctest args]       Build and run the tests; a single one: test -R processmodel
  run [page]              Build and open the app on the host
  install [prefix]        Install the app for this user only (~/.local)
  uninstall [prefix]      Remove what install put there
  rpm                     Build the RPM package in build/rpm
  shell | exec <cmd...>   A terminal or a command inside the container

For screenshots, scripts/shots.sh <folder>.
EOF
    ;;
esac
