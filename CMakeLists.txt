cmake_minimum_required(VERSION 3.25)
execute_process(COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tools/version.sh" --short OUTPUT_VARIABLE _shelf_version OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
project(Shelf VERSION ${_shelf_version} LANGUAGES CXX)   # as of the last configure; packages always configure anew

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(FeatureSummary)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 DBus)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
qt_standard_project_setup(REQUIRES 6.8)
# QML modules land next to the binaries, which is on the default import path, so build/bin/shelf-shell runs uninstalled.
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(SHELF_BUILD_SHELL "Build shelf-shell" ON)
option(SHELF_BUILD_KWIN "Build KWin effects/decoration (needs kwin dev headers)" OFF)

# ---- design tokens: one source, generated at build time (IDEA.md 4.3)
set(SHELF_GEN_DIR ${CMAKE_BINARY_DIR}/generated)
set(SHELF_TOKEN_OUTPUTS
    ${SHELF_GEN_DIR}/qml/ShelfKit/Tokens.qml
    ${SHELF_GEN_DIR}/cpp/shelf_tokens.h
    ${SHELF_GEN_DIR}/kwin/shelf-glass.conf
    ${SHELF_GEN_DIR}/kwin/kwinrc-motion
    ${SHELF_GEN_DIR}/kwin/missioncontrol/MCTokens.qml
    ${SHELF_GEN_DIR}/gtk3/Shelf/gtk.css
    ${SHELF_GEN_DIR}/gtk3/Shelf-Dark/gtk.css
    ${SHELF_GEN_DIR}/gtk4/gtk.css
    ${SHELF_GEN_DIR}/gtk4/gtk-dark.css
    ${SHELF_GEN_DIR}/kvantum/Shelf/Shelf.kvconfig
    ${SHELF_GEN_DIR}/kvantum/ShelfDark/ShelfDark.kvconfig
    ${SHELF_GEN_DIR}/kvantum/Shelf/Shelf.svg
    ${SHELF_GEN_DIR}/kvantum/ShelfDark/ShelfDark.svg
    ${SHELF_GEN_DIR}/colorschemes/ShelfLight.colors
    ${SHELF_GEN_DIR}/colorschemes/ShelfDark.colors)
add_custom_command(
    OUTPUT ${SHELF_TOKEN_OUTPUTS}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen-tokens.py
            --tokens ${CMAKE_SOURCE_DIR}/design/tokens.json --out ${SHELF_GEN_DIR}
    DEPENDS ${CMAKE_SOURCE_DIR}/design/tokens.json ${CMAKE_SOURCE_DIR}/tools/gen-tokens.py
    COMMENT "Generating design tokens")
add_custom_target(shelf_tokens ALL DEPENDS ${SHELF_TOKEN_OUTPUTS})

# Opens fonts the cheap way in a program that stays (shell/backend/sharedfonts.h; the shell has it too). FreeType's functions have to
# be in the dynamic symbols, or everything silently works as before.
find_package(Freetype REQUIRED)
function(shelf_shared_fonts target)
    target_sources(${target} PRIVATE ${CMAKE_SOURCE_DIR}/shell/backend/sharedfonts.h ${CMAKE_SOURCE_DIR}/shell/backend/sharedfonts.cpp)
    target_link_libraries(${target} PRIVATE Freetype::Freetype ${CMAKE_DL_LIBS})
    target_link_options(${target} PRIVATE LINKER:--export-dynamic-symbol=FT_New_Face LINKER:--export-dynamic-symbol=FT_Init_FreeType)
    if(BUILD_TESTING)
        add_test(NAME ${target}-shared-fonts COMMAND sh -c "nm -D --defined-only $<TARGET_FILE:${target}> | grep -cE ' T (FT_New_Face|FT_Init_FreeType)$' | grep -qx 2")
    endif()
endfunction()

add_subdirectory(shelfkit)
add_subdirectory(data)
if(SHELF_BUILD_SHELL)
    add_subdirectory(shell)
endif()
if(SHELF_BUILD_KWIN)
    add_subdirectory(kwin/effects/glass)
    add_subdirectory(kwin/effects/genie)
    add_subdirectory(decoration)
endif()
# Mission Control is a declarative (QML) KWin effect: no build step, just the package (IDEA.md 5.8)
install(DIRECTORY kwin/effects/windowmotion/package/ DESTINATION ${KDE_INSTALL_DATADIR}/kwin/effects/org.shelf.windowmotion)
install(DIRECTORY kwin/effects/missioncontrol/package/ DESTINATION ${KDE_INSTALL_DATADIR}/kwin/effects/org.shelf.missioncontrol)
# its token object (the effect can't import ShelfKit) sits next to its QML
install(FILES ${SHELF_GEN_DIR}/kwin/missioncontrol/MCTokens.qml
        DESTINATION ${KDE_INSTALL_DATADIR}/kwin/effects/org.shelf.missioncontrol/contents/ui)
# The drag-to-edge tile preview (session/xdg/kwinrc [Outline] QmlPath), with the same token object beside it
install(FILES kwin/outline/outline.qml ${SHELF_GEN_DIR}/kwin/missioncontrol/MCTokens.qml
        DESTINATION ${KDE_INSTALL_DATADIR}/kwin/outline/shelf)
add_subdirectory(apps/common/widgets)
add_subdirectory(apps/terminal)
add_subdirectory(apps/textedit)
add_subdirectory(apps/archive-utility)
add_subdirectory(apps/settings)
add_subdirectory(apps/finder)
add_subdirectory(apps/calculator)
add_subdirectory(apps/quicklook)
add_subdirectory(apps/screenshot)
add_subdirectory(apps/preview)
add_subdirectory(apps/activity-monitor)
add_subdirectory(apps/setup-assistant)
add_subdirectory(agent)
add_subdirectory(apps/appstore)
add_subdirectory(apps/jarvis)
add_subdirectory(portal)
add_subdirectory(apps/polkit-agent)
add_subdirectory(apps/net-agent)
add_subdirectory(apps/phone)
add_subdirectory(apps/not-responding)
add_subdirectory(keyd)
add_subdirectory(session)
add_subdirectory(themes)
add_subdirectory(tools)
add_subdirectory(tools/overlay)
option(SHELF_BUILD_INPUT_METHOD "Build the input method prototype (docs/input-method.md; never installed)" OFF)
if(SHELF_BUILD_INPUT_METHOD)
    add_subdirectory(tools/input-method)
endif()

enable_testing()
find_program(QMLTESTRUNNER_EXECUTABLE NAMES qmltestrunner qmltestrunner6 PATHS /usr/lib/qt6/bin)
if(QMLTESTRUNNER_EXECUTABLE)
    add_test(NAME login-screen-hover-geometry
             COMMAND ${QMLTESTRUNNER_EXECUTABLE} -input ${CMAKE_SOURCE_DIR}/themes/login/tests)
    set_tests_properties(login-screen-hover-geometry PROPERTIES
                         ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    # Run the lock-screen tests against the installed layout (LoginScreen.qml is copied next to LockScreen.qml)
    set(_lock_src ${CMAKE_SOURCE_DIR}/themes/lockscreen/org.shelf.lockscreen/contents/lockscreen)
    set(_lock_stage ${CMAKE_BINARY_DIR}/lockscreen-stage)
    file(GLOB_RECURSE _lock_files CONFIGURE_DEPENDS RELATIVE ${_lock_src} ${_lock_src}/*.qml ${_lock_src}/qmldir)
    foreach(f ${_lock_files})
        configure_file(${_lock_src}/${f} ${_lock_stage}/${f} COPYONLY)
    endforeach()
    configure_file(${CMAKE_SOURCE_DIR}/themes/login/LoginScreen.qml ${_lock_stage}/LoginScreen.qml COPYONLY)
    add_test(NAME lock-screen-unlock-flow COMMAND ${QMLTESTRUNNER_EXECUTABLE} -input ${_lock_stage}/tests)
    # LockFeed.qml reads $XDG_RUNTIME_DIR/shelf-lock: never the developer's own
    file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/lockscreen-runtime)
    file(CHMOD ${CMAKE_BINARY_DIR}/lockscreen-runtime PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
    set_tests_properties(lock-screen-unlock-flow PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;XDG_RUNTIME_DIR=${CMAKE_BINARY_DIR}/lockscreen-runtime;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/lockscreen-runtime/config;XDG_CACHE_HOME=${CMAKE_BINARY_DIR}/lockscreen-runtime/cache")
endif()
# One test for each file: together they need two minutes on a busy PC, mostly waiting, and side by side the longest one's time
file(GLOB _tools_tests CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR}/tools/tests ${CMAKE_SOURCE_DIR}/tools/tests/test_*.py)
foreach(_file IN LISTS _tools_tests)
    string(REGEX REPLACE "^test_(.*)\\.py$" "tools-\\1" _name ${_file})
    add_test(NAME ${_name} COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_SOURCE_DIR}/tools/tests -p ${_file})
    set_tests_properties(${_name} PROPERTIES ENVIRONMENT "SHELF_BUILD_DIR=${CMAKE_BINARY_DIR}")   # test_icons.py
endforeach()
find_program(KEYD_EXECUTABLE keyd)
if(KEYD_EXECUTABLE)
    # Check each layout from an installed-like dir (alone in "/etc/keyd", includes resolved from a "shelf/" subdir the
    # way /usr/share/keyd/shelf/ serves them): a layout that only parses next to its siblings in the source tree fails.
    set(_keyd_etc ${CMAKE_BINARY_DIR}/keyd-etc)
    configure_file(${CMAKE_SOURCE_DIR}/keyd/base.conf ${_keyd_etc}/shelf/base.conf COPYONLY)
    foreach(conf base mac-layout)
        configure_file(${CMAKE_SOURCE_DIR}/keyd/${conf}.conf ${_keyd_etc}/${conf}.conf COPYONLY)
        add_test(NAME keyd-${conf} COMMAND ${KEYD_EXECUTABLE} check ${_keyd_etc}/${conf}.conf)
        set_tests_properties(keyd-${conf} PROPERTIES PASS_REGULAR_EXPRESSION "No errors found" FAIL_REGULAR_EXPRESSION "WARNING")
    endforeach()
endif()
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
    add_test(NAME spotlight-calculator COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/tests/calculator.test.mjs)
    add_test(NAME spotlight-conversions COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/tests/conversions.test.mjs)
    add_test(NAME desktop-layout COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/tests/desktop-layout.test.mjs)
    add_test(NAME menubar-overflow COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/tests/menubar-overflow.test.mjs)
    add_test(NAME menubar-clock COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/tests/clock-format.test.mjs)
    add_test(NAME menubar-services COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/tests/menus.test.mjs)
    add_test(NAME menubar-order COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/tests/menubar-order.test.mjs)
    add_test(NAME spotlight-actions COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/tests/spotlight-actions.test.mjs)
    add_test(NAME screenshot-region-geometry COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/apps/screenshot/tests/region-geometry.test.mjs)
endif()

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
