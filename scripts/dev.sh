#!/usr/bin/env bash
# Compila y prueba dentro del devcontainer (Podman, sin red) y ejecuta en el host.
# El contenedor solo ve este repositorio: ni $HOME, ni D-Bus, ni Wayland, ni los procesos.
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
    # sandbox.sh lo usa en el host, que puede no tenerlo.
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
    # El contenedor no ve $HOME: deja los ficheros en build/stage y se copian desde aquí.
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
    # KWin solo enseña la lista de ventanas a un programa cuyo .desktop lo diga con su ruta completa,
    # y al compilar no se sabía cuál iba a ser.
    desktop="${prefix}/share/applications/taskmanager.desktop"
    [[ "${cmd}" == uninstall ]] || sed -i "s,^Exec=[^ ]*,Exec=${prefix}/bin/taskmanager," "${desktop}"
    # Para que systemd se entere del temporizador que mide el arranque; no lo pone en marcha.
    [[ "${prefix}" != "${HOME}/.local" ]] || systemctl --user daemon-reload
    ;;
  rpm)
    # Compila aparte, desde una copia de los ficheros, y pasa las pruebas. Queda en build/rpm/RPMS.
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
Uso: scripts/dev.sh <orden>
  image                   Construye la imagen del devcontainer (necesita red)
  build                   Compila en el contenedor
  test [args de ctest]    Compila y pasa las pruebas; una sola: test -R processmodel
  run [página]            Compila y abre la aplicación en el host
  install [prefijo]       Instala la aplicación solo para este usuario (~/.local)
  uninstall [prefijo]     Quita lo que puso install
  rpm                     Crea el paquete RPM en build/rpm
  shell | exec <cmd...>   Terminal u orden dentro del contenedor

Para capturas, scripts/shots.sh <carpeta>.
EOF
    ;;
esac
