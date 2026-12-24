# Administrador de tareas

El Administrador de tareas de Windows 11 (24H2) para Plasma 6, hecho para ir con
[PlasmaCenter](https://github.com/merl-os/merlon-control-panel): mismos colores, tipografía, iconos y barra de título que el
resto del escritorio. C++20 y QML sobre Qt 6 y KDE Frameworks 6.

## Qué hace

**Procesos.** Aplicaciones, procesos en segundo plano y del sistema, agrupados como en Windows
y con el uso de CPU, memoria, disco, red y GPU de cada uno. Ordenar por columnas, elegirlas y
cambiar su ancho, buscar por nombre o PID, valores en porcentaje, finalizar tarea, modo de
eficiencia, traer al frente, abrir la ubicación del archivo. Mantener pulsado `Ctrl` detiene la
lista.

**Rendimiento.** CPU (general o por procesadores, con tiempos de kernel), memoria y su
composición, cada disco con su salud, cada red y la GPU, con sus gráficas de un minuto. Cada una
enlaza con la página de PlasmaCenter que dice más de lo mismo.

**Historial de aplicaciones.** El tiempo de CPU y la red de cada aplicación en los últimos 30 días.

**Aplicaciones de arranque.** Lo que se abre al iniciar sesión, con su editor, su impacto, lo que
tarda en abrirse y el último tiempo de BIOS. Habilitar, deshabilitar, añadir una aplicación (con el
diálogo de KDE) y quitarla.

**Usuarios.** Lo que gasta cada usuario con la sesión abierta y, al desplegarlo, sus aplicaciones.
Desconectar y cerrar sesión.

**Detalles.** Todos los procesos, uno por uno, con 28 columnas a elegir. Finalizar el proceso o su
árbol, prioridad, afinidad, ir al servicio.

**Servicios.** Los del sistema y los del usuario: iniciar, detener, reiniciar, ir a detalles.

**Ejecutar nueva tarea**, también como administrador.

**Configuración.** Tema claro, oscuro o el del sistema; página de inicio; velocidad de
actualización (`F5` actualiza al momento); siempre visible, minimizar al usar, ocultar al
minimizar; nombre de cuenta completo, historial de todos los procesos y preguntar antes del modo de
eficiencia.

Mientras está abierto hay un icono junto al reloj con el uso de CPU.

## Usarlo

    scripts/dev.sh install      # solo para este usuario, en ~/.local
    scripts/dev.sh uninstall

Se compila en un contenedor de Podman sin red; en el equipo no hace falta instalar nada. La
primera vez, `scripts/dev.sh image` prepara el contenedor (eso sí necesita red).

Hay que instalarlo para que distinga bien las aplicaciones de lo demás: KWin solo da la lista de
ventanas a los programas instalados que la piden. Al instalarlo, `Ctrl+Mayús+Esc` lo abre (puede
hacer falta volver a iniciar sesión).

    taskmanager performance/gpu     # abre directamente una parte
    taskmanager details/1234        # o un proceso
    xdg-open taskmanager:startup    # desde otros programas; así lo abre PlasmaCenter

Para la distribución, `scripts/dev.sh rpm` crea el paquete y `scripts/rpmtest.sh <carpeta>` lo
comprueba sin instalar nada en el equipo.

### Lo que gasta cada aplicación al arrancar

Lo mide el daemon de [Aegis](https://github.com/merl-os/merlon-defender), `aegis-watchd`: sigue a cada
aplicación durante su primer minuto y apunta en `~/.local/state/aegis/startup.json` su procesador,
su disco y lo que tarda en terminar de cargar.

Si no está Aegis, `taskmanager-startup.timer` (se instala con el Administrador) apunta una sola vez,
un minuto después de iniciar sesión, el procesador que ha gastado cada una. Entonces no se saben el
tiempo ni el disco, y de las Flatpak solo se cuenta su lanzador. Hasta el primer inicio de sesión con
uno de los dos, el impacto sale «Sin medir».

## En qué se aparta de Windows

- El tiempo de CPU del historial sale del diario de systemd, que apunta lo que ha gastado cada
  aplicación al cerrarse: cuenta también lo de antes de instalar este programa, pero solo llega
  hasta donde llegue el diario. «Eliminar historial de uso» no toca el diario, solo deja de contarlo.
- La red del historial solo se cuenta mientras el Administrador está abierto. Contarla siempre
  exigiría tener en marcha `ksgrd_network_helper`, que gasta en torno al 6 % de un núcleo.
- El historial no tiene la columna «Notificaciones»: en Linux nadie lleva esa cuenta.
- La columna GPU está a la vista desde el principio; en Windows hay que activarla.
- El modo de eficiencia es de la aplicación entera y no de un proceso suelto: así lo hace
  systemd y así se puede quitar sin contraseña. Dura hasta que la aplicación se cierra.
- El disco de los servicios del sistema es el de todo el servicio: el de cada proceso solo lo
  puede leer el administrador, y donde no se sabe se ve «—».
- «Editor» es quien ha hecho el paquete RPM, y la descripción de un proceso, la de su paquete.
- El impacto de inicio usa los límites de Windows (alto: más de 1 s de procesador o 3 MB de disco;
  bajo: menos de 0,3 s y 300 KB). La columna «Tiempo de inicio» no está en Windows. Es lo que tarda
  en quedarse en reposo, sin contar lo que espera a que se escriba la contraseña de su bóveda.
- En «Aplicaciones de arranque», el botón «Añadir aplicación» está en el sitio de «Ejecutar nueva
  tarea». Lo que se quita va a la papelera; lo que viene con el sistema solo se puede deshabilitar.
- Deshabilitar una aplicación de arranque del sistema es solo para este usuario: se hace con una
  copia en `~/.config/autostart`, que desaparece al volver a habilitarla.
- «Desconectar» bloquea la sesión, que sigue abierta: es lo más parecido que hay.
- La prioridad es el valor «nice» (de Baja, 19, a Tiempo real, −20). Subirla pide la contraseña.
- Los subprocesos del kernel salen juntos en Detalles, como «Núcleo del sistema».
- En Detalles no están «Analizar cadena de espera», «Virtualización de UAC» ni «Crear archivo de
  volcado»: los dos primeros no existen en Linux y el tercero necesita permisos de administrador.
- Las columnas no se pueden cambiar de sitio.

## Lo que falta o no se ha probado

- La salud de un disco es lo que dice el vigilante SMART de Plasma. No se ha podido ver con un disco
  que falle.
- Las gráficas de GPU son solo para NVIDIA. AMD e Intel están pendientes.
- Desconectar y cerrar sesión están hechos, pero sin probar: habría que cerrar la de verdad.
- Los servicios se han probado con uno del usuario. Con los del sistema, que piden la contraseña,
  no; tampoco subir la prioridad de un proceso.
- El impacto de inicio no se ve hasta el siguiente inicio de sesión después de instalarlo.
- La página de Wi-Fi está hecha, pero no se ha podido probar con una conexión real.
- El uso de red por proceso necesita `ksgrd_network_helper`, que instala el Monitor del sistema
  de Plasma. Sin él, esa columna queda a cero.

## Licencia

GPL-3.0-or-later. Los iconos son de Fluent System Icons, de Microsoft, con licencia MIT
(`src/app/icons`), menos los propios que se dicen allí. Este proyecto no tiene relación con
Microsoft.
