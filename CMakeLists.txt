cmake_minimum_required(VERSION 3.22)
project(taskmanager VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ECM 6.16 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMAddTests)
include(FeatureSummary)

find_package(Qt6 6.8 REQUIRED COMPONENTS Concurrent Core DBus Gui Network Widgets Qml Quick QuickControls2 Test)
find_package(KF6 6.18 REQUIRED COMPONENTS ColorScheme Config CoreAddons Crash DBusAddons I18n IconThemes KIO Kirigami Service WindowSystem)
find_package(KSysGuard REQUIRED)
find_package(UDev REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(Systemd REQUIRED IMPORTED_TARGET libsystemd)
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

add_definitions(-DTRANSLATION_DOMAIN="taskmanager")

add_subdirectory(src/core)
add_subdirectory(src/app)
if(BUILD_TESTING)
    add_subdirectory(autotests)
endif()

ki18n_install(po)
# KWin only gives the list of windows to a program whose file says it with its whole path.
configure_file(data/taskmanager.desktop.in taskmanager.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/taskmanager.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES data/systemd/taskmanager-startup.service data/systemd/taskmanager-startup.timer DESTINATION ${KDE_INSTALL_DATADIR}/systemd/user)
# In share and not in lib because that is also where systemd looks in the folder of a user. It is asked
# for by the session itself, without anybody having to turn it on.
install(CODE "
    set(wants \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${KDE_INSTALL_DATADIR}/systemd/user/graphical-session.target.wants\")
    file(MAKE_DIRECTORY \"\${wants}\")
    file(CREATE_LINK ../taskmanager-startup.timer \"\${wants}/taskmanager-startup.timer\" SYMBOLIC)
")
install(FILES data/taskmanager.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
