# Everything but main(), so that the tests can use it too.
qt_add_library(taskmanager_ui STATIC
    appchooser.cpp
    appearance.cpp
    application.cpp
    captionglyph.cpp
    graph.cpp
    pace.cpp
    settings.cpp
    tray.cpp
    windowframe.cpp
)
file(GLOB icons RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS icons/*.svg icons/color/*.svg)
file(GLOB pages RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS qml/*.qml)
set_source_files_properties(qml/Look.qml qml/Options.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(page ${pages})
    get_filename_component(name ${page} NAME)
    set_source_files_properties(${page} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
set_source_files_properties(${PROJECT_SOURCE_DIR}/data/taskmanager.svg PROPERTIES QT_RESOURCE_ALIAS taskmanager.svg)
qt_add_qml_module(taskmanager_ui
    URI org.taskmanager.ui
    VERSION 1.0
    NO_PLUGIN
    QML_FILES ${pages}
    RESOURCES ${icons} ${PROJECT_SOURCE_DIR}/data/taskmanager.svg
)
target_include_directories(taskmanager_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(taskmanager_ui PUBLIC
    taskmanager_core
    Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Widgets
    KF6::ColorScheme KF6::ConfigCore KF6::ConfigGui KF6::I18n KF6::I18nQml KF6::KIOWidgets KF6::WindowSystem
)

add_executable(taskmanager main.cpp)
target_link_libraries(taskmanager PRIVATE taskmanager_ui KF6::CoreAddons KF6::Crash KF6::DBusAddons KF6::IconThemes)
install(TARGETS taskmanager ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE DESTINATION ${KDE_INSTALL_DATADIR}/licenses/taskmanager)
# The licence of the icons asks for it to go with every copy.
install(FILES icons/LICENSE DESTINATION ${KDE_INSTALL_DATADIR}/licenses/taskmanager RENAME fluentui-system-icons.txt)
