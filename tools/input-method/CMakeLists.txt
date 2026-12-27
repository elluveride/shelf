# PROTOTYPE, never installed and off by default (docs/input-method.md): the accents of a held key in third-party apps, as a
# Wayland input method for KWin. While it runs every key goes through it.
#   cmake -DSHELF_BUILD_INPUT_METHOD=ON; try it only in a nested KWin (tools/dev/input-method-e2e.py)
enable_language(C)
find_package(Qt6 REQUIRED COMPONENTS Gui)
find_package(PkgConfig REQUIRED)
pkg_check_modules(IM REQUIRED IMPORTED_TARGET wayland-client xkbcommon)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
set(_xml ${CMAKE_CURRENT_SOURCE_DIR}/input-method-unstable-v1.xml)
add_custom_command(OUTPUT input-method-client.h input-method.c
    COMMAND ${WAYLAND_SCANNER} client-header ${_xml} input-method-client.h
    COMMAND ${WAYLAND_SCANNER} private-code ${_xml} input-method.c DEPENDS ${_xml})
add_executable(shelf-input-method main.cpp ${CMAKE_CURRENT_BINARY_DIR}/input-method-client.h ${CMAKE_CURRENT_BINARY_DIR}/input-method.c)
target_include_directories(shelf-input-method PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(shelf-input-method PRIVATE shelftyping PkgConfig::IM)
