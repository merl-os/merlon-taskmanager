# Merlon Task Manager

The Windows 11 (24H2) Task Manager for Plasma 6, a sibling of `../merlon-control-panel`: same conventions, and
the window decoration there is the reference for the title bar, which here is our own. Read `README.md` for
what it does and what is missing.

## Commands

    scripts/dev.sh build            # builds in Podman, without network; the host has no compilers
    scripts/dev.sh test [-R name]   # builds and runs the tests
    scripts/shots.sh <folder> [page…]      # screenshots with real data, in an isolated session
    scripts/usage.sh [seconds] [page]      # what the program itself uses
    scripts/sandbox.sh <folder> <command…> # anything else in that session
    scripts/dev.sh rpm && scripts/rpmtest.sh <folder>    # the package and its checks
    scripts/kinoite.sh                                   # installs it on the Kinoite image; this is what CI runs
    build/bin/sampledump [seconds] [details]   # what is read from the machine, to compare figures

`SANDBOX_COLORS=PlasmaCenterLight` in `shots`, `usage` and `sandbox` gives the light theme. With
`WINDOWTEST_SHOTS=/tmp/out`, `windowtest` saves screenshots of menus and dialogs; for a single function:
`windowtest details`. The whole of it takes over a minute: better split by function across several sessions at
once. The tray icon and hiding the window are only tested with `SANDBOX_APPS=kded6`.

## Structure

- `src/core`: no interface. `Sampler`, in its own thread, puts together in a `Snapshot` what `ProcessReader`,
  `SystemReader`, `Nvidia` and `NetworkUsage` read. The tables and `Performance` (the graphs) come from it.
  `TableModel` is the base of every table (sorting, filter, selection): `ProcessModel` (Processes and Users),
  `DetailsModel`, `ServicesModel`, `StartupModel` and `HistoryModel`. One that is not on screen has `active` set
  to false and does no work.
- `KeptFile` keeps open the files of `/proc` and `/sys` that are read in every reading, which is most of what a
  reading costs. What seldom changes is not looked at every time: see `s_checkEvery` and `s_probeEvery`.
- Only `TaskActions` (processes and sessions), `Services` (services) and `Startup` (`~/.config/autostart`)
  change anything.
- `src/app`: `Application` ties everything together and hands it to QML as `org.taskmanager.core`; the `.qml` files
  are `org.taskmanager.ui`. The colours and sizes of what is not a control are in `Look.qml`.
- Controls are those of QtQuick Controls and icons those of the icon theme, by their KDE names. Their look belongs to
  the theme: if one has to change, it is changed in `../merlon-theme` (or in the icons of `../merlon-control-panel`), not
  here. `ComboBox`, `Dialog`, `Menu`, `CommandButton`… only add behaviour. `SANDBOX_MERLON=Light|Dark` opens the sandbox
  with both themes, from `MERLON_THEME` and `MERLON_ICONS` if they are set.
- `Options.qml` stores what is chosen in Settings, and `Main.qml` takes it where it belongs with `Binding`:
  `Appearance` (theme), `Pace` (how often to read), `Windows` (always on top), the models…
- `Page.qml` makes each page the first time it is opened, not before: in `Main.qml`, what is inside is its `item`.
- `Table.qml` is the table of every page; each page sets its columns and menus. What the user chooses is stored
  with the `settings` prefix; that of Processes is empty and stays that way.
- `data/systemd`: the timer that measures startup where Merlon Defender is missing.
- `autotests`: the readers are tested with a fake `/proc` and `/sys`.

## Good to know

- **Startup.** Merlon Defender does the measuring (`../merlon-defender`, `crates/aegis-core/src/startup.rs`); here we
  only read its `startup.json` (`Startup::costs`). If the format changes, change it in both places and in the
  `startupCosts` test.
- **History.** `UsageJournal` reads what systemd writes to the journal when each unit ends, and `HistoryModel` adds
  what is still open (`cpu.stat`). Between a unit closing and the journal saying so, its figure waits in
  `m_leaving`, so that the total neither drops nor is counted twice.
- The control panel opens pages with addresses such as `taskmanager:performance/cpu` (in its
  `src/app/taskmanager.cpp`): if you rename a page, rename it there too.
- Wayland does not tell a program that it has been minimised: we know from the list of windows.
- KWin does tell when the window cannot be seen (minimised, hidden or in another virtual desktop, not just covered):
  it is no longer exposed. Then the snapshots are `brief`: what goes in the graphs, the tray and the history, without
  the processes. Whoever takes a snapshot has to look at that.
- Do not start over D-Bus anything that is not already running (`setAutoStartService(false)`).
- **Ending processes.** In tests, only those created by the test itself, checking the PID right before.
  `sandbox.sh` has its own list of processes, but with `SANDBOX_REAL=1` (`shots.sh` and `usage.sh`) you see the
  real ones: do not click on anything there.
- A PID does not identify a process: the system reuses them. It always goes with its `startTime`.
- Grouping comes from the control group systemd gives each app (`ControlGroup`), not from who launched whom.
  The exception is what is opened from a terminal: if it has a window and is another app, it gets its own group.
- The niceness of a process only counts within its control group, and each app has its own: against other apps it does
  nothing. That is what the weight of the units is for (`TaskActions::setUnitPriority`).
- In `sandbox.sh`, system users show up as `nfsnobody` and the architecture of some processes is missing: that is
  due to the user namespace of bwrap. Check it with `sampledump` outside.
- Do not test against the real thing: starting or stopping services, locking or closing the session.
- KWin only gives the list of windows if the installed `.desktop` file has `X-KDE-Wayland-Interfaces` and its `Exec` is
  the path of the program asking for it.
- `Kirigami.Theme` only works in items that are in the scene: in a singleton it is black. That is why `Main.qml`
  fills in the colours of `Look`. The accent is `focusColor`, because the selection one fades when the window is
  not active.
- `DialogButtonBox` (Qt 6.12) sets `highlighted` to false in its buttons when it gets them and when it opens: `Dialog.qml`
  puts it back.
- Table rows are recycled and, while they wait, `row.model` holds nothing: `?? value`.
- NVIDIA: the first version of `nvmlDeviceGetMemoryInfo` counts as used what the driver reserves. Do not wake up a
  suspended GPU to read it. Its power takes longer to read than all the rest: only while it is on screen.
- `QT_FORCE_STDERR_LOGGING=1` shows the messages in a terminal.

## Conventions

- Everything in the repository is in English: code, comments, documentation, scripts and commit messages.
- All visible text goes through `i18nc()` and is translated by hand in `po/es/taskmanager.po`, with the words of the
  Spanish Windows. The `translations` test tells if any is missing or left over.
- No Microsoft logos or artwork that are not free.
- `.clang-format` is that of KDE.
