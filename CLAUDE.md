# Administrador de tareas

El de Windows 11 (24H2) para Plasma 6, hermano de `../merlon-control-panel`: mismas convenciones, y su
decoración es la referencia para la barra de título, que aquí es propia. Lee `README.md` para
saber qué hace y qué falta.

## Órdenes

    scripts/dev.sh build            # compila en Podman, sin red; el equipo no tiene compiladores
    scripts/dev.sh test [-R nombre] # compila y pasa las pruebas
    scripts/shots.sh <carpeta> [página…]   # capturas con los datos reales, en una sesión aislada
    scripts/usage.sh [segundos] [página]   # lo que gasta el propio programa
    scripts/sandbox.sh <carpeta> <orden…>  # cualquier otra cosa en esa sesión
    scripts/dev.sh rpm && scripts/rpmtest.sh <carpeta>   # el paquete y su comprobación
    scripts/kinoite.sh                                   # lo instala en la imagen de Kinoite; es lo que pasa la CI
    build/bin/sampledump [segundos] [details]  # lo que se lee del equipo, para comparar cifras

`SANDBOX_COLORS=PlasmaCenterLight` en `shots`, `usage` y `sandbox`, para el tema claro. Con
`WINDOWTEST_SHOTS=/tmp/out`, `windowtest` guarda capturas de menús y diálogos; una sola función: `windowtest details`.
Entera tarda más de un minuto: mejor repartida en varias sesiones a la vez, por funciones. La bandeja
y ocultar la ventana solo se prueban con `SANDBOX_APPS=kded6`.

## Estructura

- `src/core`: sin interfaz. `Sampler` (en su propio hilo) junta en un `Snapshot` lo que leen
  `ProcessReader`, `SystemReader`, `Nvidia` y `NetworkUsage`. De él salen las tablas y
  `Performance` (las gráficas). `TableModel` es la base de todas las tablas (orden, filtro,
  selección): `ProcessModel` (Procesos y Usuarios), `DetailsModel`, `ServicesModel`,
  `StartupModel` y `HistoryModel`. La que no se ve tiene `active` a falso y no trabaja.
- Solo cambian algo `TaskActions` (procesos y sesiones), `Services` (servicios) y `Startup`
  (`~/.config/autostart`).
- `src/app`: `Application` lo une todo y lo da a QML como `org.taskmanager.core`; los `.qml` son
  `org.taskmanager.ui`. Los colores y medidas están en `Look.qml`.
- `Options.qml` guarda lo que se elige en Configuración y `Main.qml` lo lleva a su sitio con `Binding`:
  `Appearance` (tema), `Pace` (cada cuánto se lee), `Windows` (siempre visible), los modelos…
- `Table.qml` es la tabla de todas las páginas; cada una pone sus columnas y sus menús. Lo que el
  usuario elige se guarda con el prefijo `settings`; el de Procesos está vacío y así se queda.
- `data/systemd`: el temporizador que mide el arranque donde no está Aegis.
- `autotests`: los lectores se prueban con un `/proc` y un `/sys` de mentira.

## Lo que conviene saber

- **Arranque.** Quien mide es Aegis (`../merlon-defender`, `crates/aegis-core/src/startup.rs`) y aquí solo se
  lee su `startup.json` (`Startup::costs`). Si cambia el formato, hay que cambiarlo en los dos sitios
  y en la prueba `startupCosts`.
- **Historial.** `UsageJournal` lee lo que systemd apunta en el diario al terminar cada unidad, y
  `HistoryModel` le suma lo de las que siguen abiertas (`cpu.stat`). Entre que una se cierra y el
  diario lo dice, su cifra espera en `m_leaving`, para que el total no baje ni se cuente dos veces.
- PlasmaCenter abre las páginas con direcciones `taskmanager:performance/cpu` (en su
  `src/app/taskmanager.cpp`): si se cambia el nombre de una página, hay que cambiarlo allí.
- Wayland no dice a un programa que lo han minimizado: se sabe por la lista de ventanas.
- No arrancar por D-Bus lo que no esté ya en marcha (`setAutoStartService(false)`).
- **Finalizar procesos.** En pruebas, solo los que cree la propia prueba y comprobando el PID
  justo antes. `sandbox.sh` tiene su propia lista de procesos, pero con `SANDBOX_REAL=1`
  (`shots.sh` y `usage.sh`) se ven los de verdad: ahí no se pulsa nada.
- Un PID no identifica a un proceso: el sistema los reutiliza. Va siempre con su `startTime`.
- La agrupación sale del grupo de control que systemd da a cada aplicación (`ControlGroup`), no
  de quién lanzó a quién. La excepción es lo que se abre desde una terminal: si tiene ventana y
  es otra aplicación, forma su propio grupo.
- En `sandbox.sh` los usuarios del sistema salen como `nfsnobody` y falta la arquitectura de algunos
  procesos: es por el espacio de usuarios de bwrap. Se comprueba con `sampledump` fuera.
- No probar con lo real: iniciar o detener servicios, bloquear o cerrar la sesión.
- KWin solo da la lista de ventanas si el `.desktop` instalado tiene
  `X-KDE-Wayland-Interfaces` y su `Exec` es la ruta del programa que la pide.
- `Kirigami.Theme` solo vale en elementos de la escena: en un singleton da negro. Por eso
  `Main.qml` rellena los colores de `Look`. El acento es `focusColor`, porque el de selección se
  apaga cuando la ventana no está activa.
- Las filas de la tabla se reciclan y, mientras esperan, `row.model` no tiene nada: `?? valor`.
- NVIDIA: la primera versión de `nvmlDeviceGetMemoryInfo` cuenta como usado lo que se reserva el
  controlador. No despertar una GPU suspendida para leerla.
- `QT_FORCE_STDERR_LOGGING=1` para ver los mensajes desde una terminal.

## Convenciones

- Código, comentarios y textos de origen en inglés; documentación y scripts en español.
- Todo texto visible pasa por `i18nc()` y se traduce a mano en `po/es/taskmanager.po`, con las
  palabras del Windows en español. La prueba `translations` avisa si falta o sobra alguno.
- Nada de logotipos ni dibujos de Microsoft que no sean libres.
- `.clang-format` es el de KDE.
