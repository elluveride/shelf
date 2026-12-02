# Shelf Terminal (IDEA.md 6.6): macOS Terminal look on qtermwidget (Qt 6 build).
# Optional: without qtermwidget6 the rest of Shelf still configures and builds.
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(qtermwidget6 QUIET)
set_package_properties(qtermwidget6 PROPERTIES DESCRIPTION "Qt terminal widget (Arch: qtermwidget)"
                       PURPOSE "Required for shelf-terminal" TYPE RECOMMENDED)
if(NOT qtermwidget6_FOUND)
    message(STATUS "qtermwidget6 not found: skipping shelf-terminal")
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

qt_add_executable(shelf-terminal
    src/main.cpp
    src/profile.h src/profile.cpp
    src/terminalview.h src/terminalview.cpp
    src/tabbar.h src/tabbar.cpp
    src/terminalwindow.h src/terminalwindow.cpp
)
add_dependencies(shelf-terminal shelf_tokens)
target_include_directories(shelf-terminal PRIVATE ${SHELF_GEN_DIR}/cpp)
target_compile_definitions(shelf-terminal PRIVATE
    SHELF_TERM_MONO="${SHELF_TERM_MONO}"
    SHELF_TERM_MONO_FALLBACK="${SHELF_TERM_MONO_FALLBACK}"
    SHELF_TERM_UI="${SHELF_TERM_UI}"
    SHELF_TERM_UI_FALLBACK="${SHELF_TERM_UI_FALLBACK}"
    SHELF_TERM_CAPTION_PX=${SHELF_TERM_CAPTION_PX}
    SHELF_VERSION="${PROJECT_VERSION}")
target_link_libraries(shelf-terminal PRIVATE Qt6::Widgets qtermwidget6)
# qtermwidget's public headers use the signals/slots keywords that KDECompilerSettings disables
target_compile_options(shelf-terminal PRIVATE -UQT_NO_KEYWORDS)

# Seamless block characters (tools/gen-blockfont.py): generated at build time, loaded privately by the app
find_package(Python3 COMPONENTS Interpreter)
execute_process(COMMAND ${Python3_EXECUTABLE} -c "import fontTools" RESULT_VARIABLE _no_fonttools OUTPUT_QUIET ERROR_QUIET)
if(Python3_FOUND AND NOT _no_fonttools)
    set(_blockfont ${CMAKE_CURRENT_BINARY_DIR}/ShelfTerminalBlocks.ttf)
    add_custom_command(OUTPUT ${_blockfont}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen-blockfont.py ${_blockfont}
        DEPENDS ${CMAKE_SOURCE_DIR}/tools/gen-blockfont.py VERBATIM)
    add_custom_target(shelf_blockfont ALL DEPENDS ${_blockfont})
    install(FILES ${_blockfont} DESTINATION ${KDE_INSTALL_DATADIR}/shelf-terminal)
else()
    message(STATUS "python-fonttools not found: shelf-terminal falls back to system block glyphs")
endif()

install(TARGETS shelf-terminal ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.terminal.desktop DESTINATION ${KDE_INSTALL_APPDIR})
