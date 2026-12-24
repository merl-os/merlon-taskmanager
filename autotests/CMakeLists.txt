# Prints what is read from this computer, to compare it with other tools. Not installed.
add_executable(sampledump sampledump.cpp)
target_link_libraries(sampledump PRIVATE taskmanager_core)

ecm_add_tests(
    readerstest.cpp
    processmodeltest.cpp
    tablestest.cpp
    performancetest.cpp
    taskactionstest.cpp
    LINK_LIBRARIES taskmanager_core Qt6::Test
)
set_tests_properties(taskactionstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(windowtest.cpp
    TEST_NAME windowtest
    LINK_LIBRARIES taskmanager_ui Qt6::Test
)
set_tests_properties(windowtest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic")

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME translations COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/translations.py)
endif()
