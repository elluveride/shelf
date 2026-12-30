# Shelf Terminal (IDEA.md 6.6): macOS Terminal look on Konsole's terminal KPart (konsolepart), which renders
# inline images (sixel, iTerm2 OSC 1337, kitty graphics) for the fastfetch Apple logo.
# Optional: without KParts the rest of Shelf still configures and builds. konsolepart itself is a runtime plugin
# (Arch package: konsole); shelf-terminal reports it on stderr and exits if it's missing.
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(KF6Parts 6.0 QUIET)
find_package(KF6Config 6.0 QUIET)
find_package(KF6WindowSystem 6.0 REQUIRED)
set_package_properties(KF6Parts PROPERTIES DESCRIPTION "KDE KParts (hosts Konsole's terminal part, Arch package kparts)"
                       PURPOSE "Required for shelf-terminal" TYPE RECOMMENDED)
if(NOT KF6Parts_FOUND OR NOT KF6Config_FOUND)
    message(STATUS "KF6 Parts/Config not found: skipping shelf-terminal")
    return()
endif()

# Fonts have no C++ token yet: read them straight from design/tokens.json (single source of truth).
set(_tokens_json ${CMAKE_SOURCE_DIR}/design/tokens.json)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_tokens_json})
file(READ ${_tokens_json} _tokens)
string(JSON SHELF_TERM_MONO GET "${_tokens}" typography familyMono)
string(JSON SHELF_TERM_MONO_FALLBACK GET "${_tokens}" typography fallback familyMono)
string(JSON SHELF_TERM_UI GET "${_tokens}" typography familyText)
string(JSON SHELF_TERM_UI_FALLBACK GET "${_tokens}" typography fallback family)
string(JSON SHELF_TERM_CAPTION_PX GET "${_tokens}" typography roles caption size)

qt_add_library(terminal-core STATIC
    src/profile.h src/profile.cpp
    src/terminalview.h src/terminalview.cpp
    src/tabbar.h src/tabbar.cpp
    src/splitview.h src/splitview.cpp
    src/settingswindow.h src/settingswindow.cpp
    src/terminalwindow.h src/terminalwindow.cpp
)
target_include_directories(terminal-core PUBLIC src)
qt_add_executable(shelf-terminal src/main.cpp)
target_link_libraries(shelf-terminal PRIVATE terminal-core)
add_dependencies(terminal-core shelf_tokens)
target_include_directories(terminal-core PUBLIC ${SHELF_GEN_DIR}/cpp)
target_compile_definitions(terminal-core PUBLIC
    SHELF_TERM_MONO="${SHELF_TERM_MONO}"
    SHELF_TERM_MONO_FALLBACK="${SHELF_TERM_MONO_FALLBACK}"
    SHELF_TERM_UI="${SHELF_TERM_UI}"
    SHELF_TERM_UI_FALLBACK="${SHELF_TERM_UI_FALLBACK}"
    SHELF_TERM_CAPTION_PX=${SHELF_TERM_CAPTION_PX}
    SHELF_VERSION="${PROJECT_VERSION}")
target_link_libraries(terminal-core PUBLIC Qt6::Widgets KF6::Parts KF6::ConfigCore KF6::CoreAddons KF6::WindowSystem shelfwidgets)

# Block and sextant characters (fastfetch's text logo, TUI bars) need no font: Konsole draws them itself,
# cell-filling and seamless (profile UseFontLineChararacters=false). tools/gen-blockfont.py is no longer built.

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(tst_terminal tests/tst_terminal.cpp)
    target_link_libraries(tst_terminal PRIVATE terminal-core Qt6::Test)
    add_test(NAME terminal-profiles-splits COMMAND tst_terminal WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(terminal-profiles-splits PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

install(TARGETS shelf-terminal ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.terminal.desktop DESTINATION ${KDE_INSTALL_APPDIR})
