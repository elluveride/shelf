# Jarvis app (IDEA.md 7.3, Siri app position): every conversation with search and pins, the transcript streaming
# live, Spotlight's confirmation sheet for consequential actions, and Finder's "Ask Jarvis" (files attached as data).
# A client of the shelf-agent daemon (org.shelf.Agent1); it follows the shell's appearance like System Settings.
find_package(Qt6 REQUIRED COMPONENTS Widgets Quick QuickControls2 DBus)
find_package(KF6WindowSystem REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WEBP REQUIRED IMPORTED_TARGET libwebp libwebpdemux)   # attached pictures (src/picture.cpp)

set(JARVIS_QML Main.qml Sidebar.qml Transcript.qml Composer.qml ChatItem.qml JarvisCard.qml CalendarSheet.qml)
set(JARVIS_QML_FILES)
foreach(f ${JARVIS_QML})
    set_source_files_properties(qml/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND JARVIS_QML_FILES qml/${f})
endforeach()
foreach(f Switch FocusRing PushButton PopupButton)   # System Settings' own
    set_source_files_properties(../settings/qml/controls/${f}.qml PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
    list(APPEND JARVIS_QML_FILES ../settings/qml/controls/${f}.qml)
endforeach()

# A static QML module so the app and the offscreen flow test load the very same QML + backend
qt_add_library(shelfjarvis STATIC)
qt_add_qml_module(shelfjarvis
    URI ShelfJarvis
    VERSION 1.0
    QML_FILES ${JARVIS_QML_FILES}
    SOURCES
        src/agent.h src/agent.cpp
        src/picture.h src/picture.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
)
target_include_directories(shelfjarvis PUBLIC src ${CMAKE_SOURCE_DIR}/apps/common ${CMAKE_SOURCE_DIR}/shell/backend
                           ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelfjarvis PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::DBus shelfkit PRIVATE PkgConfig::WEBP)

qt_add_executable(shelf-jarvis src/main.cpp)
target_link_libraries(shelf-jarvis PRIVATE shelfjarvis shelfjarvisplugin KF6::WindowSystem Qt6::Widgets)
shelf_shared_fonts(shelf-jarvis)
set(JARVIS_TARGETS shelfjarvis shelfjarvisplugin shelf-jarvis)

install(TARGETS shelf-jarvis ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.jarvis.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test QuickTest)
    # Offscreen UI flow against the real daemon + mock Messages API on a private bus (tests/app-flow.sh):
    # ask, the sheet appears, clicking Don't Allow runs nothing, Allow runs once, pin + search
    add_executable(tst_jarvisapp tests/tst_jarvisapp.cpp)
    target_link_libraries(tst_jarvisapp PRIVATE shelfjarvis shelfjarvisplugin Qt6::Test Qt6::QuickTest)
    list(APPEND JARVIS_TARGETS tst_jarvisapp)
    set(_agent_py "")
    foreach(_py ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/.venv/bin/python)
        if(EXISTS ${_py} AND NOT _agent_py)
            execute_process(COMMAND ${_py} -c "import dbus_next" RESULT_VARIABLE _rc OUTPUT_QUIET ERROR_QUIET)
            if(_rc EQUAL 0)
                set(_agent_py ${_py})
            endif()
        endif()
    endforeach()
    find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session)
    if(_agent_py AND DBUS_RUN_SESSION_EXECUTABLE)
        add_test(NAME jarvis-app-flow
                 COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/app-flow.sh $<TARGET_FILE:tst_jarvisapp> ${_agent_py}
                         ${CMAKE_SOURCE_DIR}/agent)
        set_tests_properties(jarvis-app-flow PROPERTIES TIMEOUT 120
                             ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;TMPDIR=${CMAKE_CURRENT_BINARY_DIR}")
    else()
        message(STATUS "jarvis-app-flow skipped: needs dbus_next (python-dbus-next or .venv) and dbus-run-session")
    endif()
    # the app starts offscreen with no daemon and shows its "isn't running" state without QML errors
    add_test(NAME jarvis-app-smoke COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.sh $<TARGET_FILE:shelf-jarvis>)
    set_tests_properties(jarvis-app-smoke PROPERTIES TIMEOUT 60
                         ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;TMPDIR=${CMAKE_CURRENT_BINARY_DIR}")
endif()

# libshelfkit exports PROTECTED symbols (Qt reduce-relocations); consumers must not use direct extern access
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    foreach(t ${JARVIS_TARGETS})
        target_compile_options(${t} PRIVATE -mno-direct-extern-access)
    endforeach()
endif()
