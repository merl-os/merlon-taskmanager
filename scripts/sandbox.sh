#!/usr/bin/env bash
# Ejecuta una orden en una sesión de Plasma desechable: KWin virtual, D-Bus privado, sin red
# y con un $HOME en memoria que solo lleva una copia del tema del usuario. Tiene su propia
# lista de procesos, así que lo que se finalice dentro no puede ser nada del equipo.
#
#   scripts/sandbox.sh <carpeta de salida> <orden...>
#
# SANDBOX_REAL=1 deja ver los procesos y los servicios de verdad. Solo para mirar (capturas,
# medidas): con él, «Finalizar tarea» finalizaría programas reales.
# SANDBOX_COLORS=BreezeLight cambia el esquema de colores del usuario por otro instalado.
# SANDBOX_SCALE=1.7 cambia la escala de la pantalla.
# SANDBOX_APPS="kcalc kwrite" abre antes esos programas, para que haya ventanas; con kded6, bandeja.
# Dentro, el repositorio está en /tmp/app (solo lectura) y la carpeta de salida en /tmp/out.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if [[ "${1:-}" != "--inside" ]]; then
  OUT="$(mkdir -p "$1" && cd "$1" && pwd)"
  shift
  theme=()
  for file in kdeglobals kwinrc plasmarc kcminputrc kxkbrc plasma-localerc kdedefaults; do
    [[ -e "${HOME}/.config/${file}" ]] && theme+=(--ro-bind "${HOME}/.config/${file}" "/tmp/theme/${file}")
  done
  # Los esquemas de colores y los iconos que el usuario tenga en su carpeta.
  for folder in icons color-schemes; do
    [[ -d "${HOME}/.local/share/${folder}" ]] && theme+=(--ro-bind "${HOME}/.local/share/${folder}" "/var/home/sandbox/.local/share/${folder}")
  done
  # KWin no arranca sin GPU; las de NVIDIA usan además sus propios nodos.
  gpu=()
  for device in /dev/dri /dev/nvidia*; do
    [[ -e "${device}" ]] && gpu+=(--dev-bind "${device}" "${device}")
  done
  if [[ -n "${SANDBOX_REAL:-}" ]]; then
    # Los .desktop del usuario y de Flatpak dan nombre e icono a sus programas.
    processes=(--ro-bind /proc /proc --ro-bind "/run/user/${UID}/bus" /tmp/real-bus --ro-bind /run/dbus /run/dbus)
    for folder in .local/share/applications .local/share/flatpak; do
      [[ -d "${HOME}/${folder}" ]] && processes+=(--ro-bind "${HOME}/${folder}" "/var/home/sandbox/${folder}")
    done
  else
    processes=(--unshare-pid --unshare-net --proc /proc --tmpfs /run/dbus)
  fi
  exec bwrap --ro-bind / / --dev /dev "${gpu[@]}" \
    --tmpfs /tmp --tmpfs /run/user --dir "/run/user/${UID}" \
    --tmpfs /var/home --dir /var/home/sandbox "${processes[@]}" \
    "${theme[@]}" --ro-bind "${ROOT}" /tmp/app --bind "${OUT}" /tmp/out \
    --unshare-ipc --die-with-parent --new-session \
    --clearenv --setenv PATH /usr/bin --setenv LANG "${LANG:-C.UTF-8}" \
    --setenv SANDBOX_COLORS "${SANDBOX_COLORS:-}" --setenv SANDBOX_REAL "${SANDBOX_REAL:-}" \
    --setenv SANDBOX_SCALE "${SANDBOX_SCALE:-1}" --setenv SANDBOX_APPS "${SANDBOX_APPS:-}" \
    --setenv XDG_CONFIG_DIRS "/var/home/sandbox/.config/kdedefaults:/etc/xdg:/usr/share/kde-settings/kde-profile/default/xdg" \
    --setenv XDG_DATA_DIRS "/var/home/sandbox/.local/share/flatpak/exports/share:/var/lib/flatpak/exports/share:/usr/local/share:/usr/share" \
    --setenv HOME /var/home/sandbox --setenv XDG_RUNTIME_DIR "/run/user/${UID}" \
    --chdir /tmp/out /tmp/app/scripts/sandbox.sh --inside "$@"
fi
shift

# Las caídas de aquí dentro no deben llegar al gestor de fallos del escritorio real.
ulimit -c 0
export KDE_DEBUG=1

chmod 700 "${XDG_RUNTIME_DIR}"
mkdir -p "${HOME}/.config"
[[ -d /tmp/theme ]] && cp -r /tmp/theme/. "${HOME}/.config/"
if [[ -n "${SANDBOX_COLORS}" ]]; then
  rm -rf "${HOME}/.config/kdedefaults" "${HOME}/.config/kdeglobals"
  icons=breeze
  [[ "${SANDBOX_COLORS}" == *Dark* ]] && icons=breeze-dark
  { cat "/usr/share/color-schemes/${SANDBOX_COLORS}.colors" && printf '\n[Icons]\nTheme=%s\n' "${icons}"; } >"${HOME}/.config/kdeglobals"
fi

export XDG_CURRENT_DESKTOP=KDE XDG_SESSION_TYPE=wayland KDE_FULL_SESSION=true KDE_SESSION_VERSION=6
export TASKMANAGER_SANDBOX=1 # las pruebas que finalizan procesos solo se atreven aquí
# OpenGL por programa y no QT_QUICK_BACKEND=software: ese no tiñe los iconos de Kirigami.
export QT_FORCE_STDERR_LOGGING=1 LIBGL_ALWAYS_SOFTWARE=1
export WAYLAND_DISPLAY=wayland-sandbox QT_QPA_PLATFORM=wayland
# La lista de ventanas solo se da a los programas instalados que la piden; este no lo está.
export KWIN_WAYLAND_NO_PERMISSION_CHECKS=1
DBUS_SESSION_BUS_ADDRESS="$(/tmp/app/build/tools/dbus-daemon --session --fork --print-address --address="unix:path=${XDG_RUNTIME_DIR}/bus")"
export DBUS_SESSION_BUS_ADDRESS

env -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM -u LIBGL_ALWAYS_SOFTWARE \
  kwin_wayland --virtual --width 2400 --height 1600 --no-lockscreen --socket "${WAYLAND_DISPLAY}" >/tmp/kwin.log 2>&1 &
for _ in {1..100}; do
  [[ -S "${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}" ]] && break
  sleep 0.1
done
if [[ ! -S "${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}" ]]; then
  cat /tmp/kwin.log >&2
  exit 1
fi
if [[ "${SANDBOX_SCALE}" != 1 ]]; then
  KSCREEN_BACKEND_INPROCESS=1 kscreen-doctor "output.1.scale.${SANDBOX_SCALE}" >/tmp/kscreen.log 2>&1 || cat /tmp/kscreen.log >&2
fi
for app in ${SANDBOX_APPS}; do
  "${app}" >/dev/null 2>&1 &
done
[[ -z "${SANDBOX_APPS}" ]] || sleep 2
if [[ -n "${SANDBOX_REAL}" ]]; then
  # Solo para la orden: KWin y los demás se quedan con el bus privado.
  export DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/real-bus
fi
status=0
"$@" || status=$?
# Lo que se haya abierto aquí, y nada más. Con la lista de procesos de verdad no se irían solos: los
# que arranca D-Bus no son hijos de este script, pero ven sus mismas carpetas y nadie más las ve.
jobs -p | xargs -r kill 2>/dev/null || true
if [[ -n "${SANDBOX_REAL}" ]]; then
  here="$(readlink /proc/self/ns/mnt)"
  for process in /proc/[0-9]*; do
    pid="${process#/proc/}"
    if [[ "${pid}" != "$$" && "$(readlink "${process}/ns/mnt" 2>/dev/null)" == "${here}" ]]; then
      kill "${pid}" 2>/dev/null || true
    fi
  done
fi
exit "${status}"
