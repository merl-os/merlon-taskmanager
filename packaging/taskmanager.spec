# Se crea con: scripts/dev.sh rpm, y se comprueba con scripts/rpmtest.sh

Name:           taskmanager
Version:        0.1.0
Release:        1%{?dist}
Summary:        Task manager for Plasma

License:        GPL-3.0-or-later AND MIT
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.22
BuildRequires:  desktop-file-utils
BuildRequires:  extra-cmake-modules
BuildRequires:  gcc-c++
BuildRequires:  gettext
BuildRequires:  ninja-build
BuildRequires:  python3
BuildRequires:  systemd-rpm-macros
BuildRequires:  cmake(KF6ColorScheme)
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6Crash)
BuildRequires:  cmake(KF6DBusAddons)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6IconThemes)
BuildRequires:  cmake(KF6KIO)
BuildRequires:  cmake(KF6Kirigami)
BuildRequires:  cmake(KF6Service)
BuildRequires:  cmake(KF6WindowSystem)
BuildRequires:  cmake(KSysGuard)
BuildRequires:  cmake(Qt6Core)
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Quick)
BuildRequires:  pkgconfig(libsystemd)
BuildRequires:  pkgconfig(libudev)
# For the tests.
BuildRequires:  breeze-icon-theme
BuildRequires:  kf6-qqc2-desktop-style

Requires:       hicolor-icon-theme
Requires:       kf6-kirigami
Requires:       kf6-qqc2-desktop-style
# What each process sends and receives.
Requires:       libksysguard
# The list of windows, which tells the applications from the rest.
Requires:       plasma-workspace
Recommends:     plasmacenter

%description
Task manager for KDE Plasma: applications and processes with what each one uses,
graphs of the processor, the memory, the disks, the network and the graphics
card, history, startup applications, users and services.

%prep
%autosetup

%build
%cmake -G Ninja
%cmake_build

%install
%cmake_install
%find_lang %{name}

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/%{name}.desktop
%ctest

%files -f %{name}.lang
%{_bindir}/%{name}
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/scalable/apps/%{name}.svg
%dir %{_datadir}/systemd/user/graphical-session.target.wants
%{_datadir}/systemd/user/graphical-session.target.wants/%{name}-startup.timer
%{_datadir}/systemd/user/%{name}-startup.service
%{_datadir}/systemd/user/%{name}-startup.timer
%dir %{_datadir}/licenses/%{name}
%license %{_datadir}/licenses/%{name}/LICENSE
%license %{_datadir}/licenses/%{name}/fluentui-system-icons.txt

%changelog
* Thu Dec 24 2026 PlasmaCenter - 0.1.0-1
- First package
