# Merlon Task Manager

[![CI](https://github.com/merl-os/merlon-taskmanager/actions/workflows/ci.yml/badge.svg)](https://github.com/merl-os/merlon-taskmanager/actions/workflows/ci.yml)

The Windows 11 (24H2) Task Manager for Plasma 6. It shares its colours, typography, icons and title bar
with the [Merlon Control Panel](https://github.com/merl-os/merlon-control-panel) and is part of
[MerlOS](https://github.com/merl-os/merlon-os). Written in C++20 and QML on Qt 6 and KDE Frameworks 6.

![The Processes page](docs/screenshot.png)

## Features

- **Processes.** Apps, background processes and system processes, grouped as in Windows, with the CPU,
  memory, disk, network and GPU use of each one. Sort, choose and resize columns, search by name or PID,
  show values as percentages, end a task, set the priority of an app, send it a signal, bring to front, open
  the file location. Hold `Ctrl` to pause the list.
- **Performance.** One-minute graphs of the CPU (overall or per processor, with kernel times), the memory
  and what it is made of, each disk and its health, each network and the GPU. Each one links to the page
  of the control panel that says more about it.
- **App history.** CPU time and network use of each app over the last 30 days.
- **Startup apps.** What opens when you sign in, with its publisher, its impact, how long it takes to
  open and the last BIOS time. Enable, disable, add an app (with the KDE dialog) and remove it.
- **Users.** What each signed-in user is using and, when expanded, their apps. Disconnect and sign out.
- **Details.** Every process, one by one, with 28 columns to choose from. End the process or its tree,
  set its priority and affinity, send it a signal, go to its service.
- **Services.** Those of the system and of the user: start, stop, restart, go to details.
- **Run new task**, also as administrator.
- **Settings.** Light, dark or system theme; start page; update speed (`F5` updates right away); always on
  top, minimise on use, hide when minimised; full account name and history for all processes.

While it is open, an icon next to the clock shows the CPU use. The interface is in English and Spanish.

## Install

You need Podman. It is built in a container without network access, and nothing is installed on the system.

```sh
scripts/dev.sh image        # once: prepares the container (this does need the network)
scripts/dev.sh install      # for this user only, in ~/.local
scripts/dev.sh uninstall
```

It has to be installed to tell apps from everything else: KWin only gives the list of windows to installed
programs that ask for it. Once installed, `Ctrl+Shift+Esc` opens it (you may need to sign in again).

```sh
taskmanager performance/gpu     # opens a page directly
taskmanager details/1234        # or a process
xdg-open taskmanager:startup    # from other programs, as the control panel does
```

For a distribution, `scripts/dev.sh rpm` builds the package and `scripts/rpmtest.sh <folder>` checks it
without installing anything on the system.

### Startup cost of each app

It is measured by `aegis-watchd`, the watchdog of
[Merlon Defender](https://github.com/merl-os/merlon-defender): it follows each app during its first minute and
writes its CPU, its disk and how long it takes to finish loading to `~/.local/state/aegis/startup.json`.

Without Merlon Defender, `taskmanager-startup.timer`, which is installed with the Task Manager, records the
CPU used by each app once, a minute after you sign in. Time and disk are then unknown, and only the launcher
of Flatpak apps is counted. Until you first sign in with one of the two, the impact is “Not measured”.

## Differences from Windows

- The CPU time in the history comes from the systemd journal, which records what each app has used when it
  closes. It includes what happened before this program was installed, but only goes back as far as the
  journal does. “Delete usage history” does not touch the journal: it just stops counting it.
- The network use in the history is only counted while the Task Manager is open. Counting it all the time would
  mean keeping `ksgrd_network_helper` running, which uses about 6% of a core.
- The history has no “Notifications” column: nothing on Linux keeps that count.
- The GPU column is shown from the start; Windows makes you turn it on.
- There is no “Efficiency mode”: it is the “Lowest” of the priorities that an app can have against the others. With
  it, an app only gets the CPU time that nobody else wants. Unlike in Windows, that does not save power: with a
  free processor, any priority goes at full speed.
- That priority is the CPU and disk weight of the systemd units of the app (idle, 10, 33, 100, 300 and 1000, from
  Lowest to High). It does not need a password, and lasts until the app is closed or, if it is a service, until
  you sign out. The weight of a disk only counts if its scheduler is BFQ. The “Status” column shows it when it is
  not the normal one, whoever has set it.
- “Send signal” is not in Windows.
- The disk use of system services is that of the whole service. Only the administrator can read that of each
  process; where it is unknown you see “—”.
- “Publisher” is whoever made the RPM package, and the description of a process is that of its package.
- The startup impact uses the limits of Windows (high: more than 1 s of CPU or 3 MB of disk; low: less than
  0.3 s and 300 KB). The “Startup time” column is not in Windows. It is how long the app takes to settle,
  not counting the time it waits for the password of its vault.
- In “Startup apps”, the “Add an app” button takes the place of “Run new task”. What you remove goes to the
  trash; what comes with the system can only be disabled.
- Disabling a startup app of the system only affects this user: it is done with a copy in
  `~/.config/autostart`, which goes away when you enable it again.
- “Disconnect” locks the session, which stays open: it is the closest thing there is.
- The priority in Details is the “nice” value (from Low, 19, to Realtime, −20). Raising it asks for the password.
  Linux first shares the processor out among apps and then among the processes of each one, so it only counts
  within the same app.
- Kernel threads are shown together in Details, as “System kernel”.
- Details has no “Analyze wait chain”, “UAC virtualization” or “Create dump file”: the first two do not exist on
  Linux, and the third needs administrator rights.
- Columns cannot be reordered.

## Not done or not tested

- GPU graphs are for NVIDIA only. AMD and Intel are pending.
- The health of a disk is what the SMART monitor of Plasma says. It has not been seen with a failing disk.
- Disconnect and sign out are written but not tested: that would mean closing the real session.
- Services have been tested with one of the user. Those of the system, which ask for the password, have not; nor
  has raising the priority of a process.
- The startup impact is not shown until the next time you sign in after installing it.
- The Wi-Fi page is written, but has not been tested with a real connection.
- Network use per process needs `ksgrd_network_helper`, which comes with the Plasma System Monitor. Without
  it, that column stays at zero.

## Licence

GPL-3.0-or-later. The icons and the look of the controls are those of the KDE theme in use: to look like Windows 11
it needs Merlon's (`../merlon-theme` and the icons of `../merlon-control-panel`). This project is not related to
Microsoft.
