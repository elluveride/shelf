# Shelf's "is not responding" alert (M4 "no KDE UI"). KWin starts kwin_killer_helper when a window ignores a close
# request; it looks for that name next to kwin_wayland first (KillPrompt, src/killprompt.cpp) and only then runs its own
# /usr/lib/kwin_killer_helper. /usr/bin/kwin_killer_helper is therefore Shelf's: a script that shows Shelf's alert in
# Shelf sessions and hands everything else to KDE's helper. No KWin file is patched or replaced.
find_package(KF6WindowSystem REQUIRED)
find_package(KF6Config REQUIRED)

qt_add_executable(shelf-not-responding src/main.cpp src/hungapp.h src/hungapp.cpp
    ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.h ${CMAKE_SOURCE_DIR}/shelfkit/src/windowshadow.cpp)
foreach(f Appearance HungAlert)
    set_source_files_properties(qml/${f}.qml PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
endforeach()
qt_add_qml_module(shelf-not-responding
    URI ShelfNotResponding
    VERSION 1.0
    QML_FILES qml/Appearance.qml qml/HungAlert.qml
    SOURCES ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
)
target_include_directories(shelf-not-responding PRIVATE src ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelf-not-responding PRIVATE Qt6::Quick Qt6::DBus shelfkit KF6::WindowSystem KF6::ConfigCore)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-not-responding PRIVATE -mno-direct-extern-access)
endif()
install(TARGETS shelf-not-responding DESTINATION ${KDE_INSTALL_LIBDIR})
install(PROGRAMS kwin_killer_helper DESTINATION ${KDE_INSTALL_BINDIR})

if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME not-responding COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_not_responding.py
             $<TARGET_FILE:shelf-not-responding> ${CMAKE_CURRENT_SOURCE_DIR}/kwin_killer_helper)
endif()
