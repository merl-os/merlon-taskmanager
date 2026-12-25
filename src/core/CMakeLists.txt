add_library(taskmanager_core STATIC
    appcatalog.cpp
    controlgroup.cpp
    detailsmodel.cpp
    diskhealth.cpp
    files.cpp
    hardwarenames.cpp
    historymodel.cpp
    keptfile.cpp
    networkusage.cpp
    nvidia.cpp
    packages.cpp
    performance.cpp
    processmodel.cpp
    processreader.cpp
    sampler.cpp
    services.cpp
    servicesmodel.cpp
    sessions.cpp
    startup.cpp
    startupmodel.cpp
    systemreader.cpp
    tablemodel.cpp
    taskactions.cpp
    text.cpp
    usagejournal.cpp
    windowlist.cpp
)
target_include_directories(taskmanager_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(taskmanager_core
    PUBLIC Qt6::Core Qt6::DBus Qt6::Gui Qt6::Network Qt6::Qml
    PRIVATE Qt6::Concurrent KF6::CoreAddons KF6::I18n KF6::KIOGui KF6::Service KF6::ConfigCore KSysGuard::ProcessCore PkgConfig::Systemd UDev::UDev
)
