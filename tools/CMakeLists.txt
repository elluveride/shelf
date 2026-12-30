# The icon pack (docs/icons.md): scaled at build time, installed as /usr/share/shelf/icons. A checkout without
# apple-assets/ builds without it; icons then come from `shelf-assets import` or the app's own icon.
if(EXISTS ${CMAKE_SOURCE_DIR}/apple-assets/icons/pack)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    file(GLOB SHELF_ICON_ART CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/apple-assets/icons/collected/*.png
         ${CMAKE_SOURCE_DIR}/apple-assets/icons/pack/*.png)
    set(SHELF_ICON_OUT ${CMAKE_BINARY_DIR}/share/shelf/icons)   # next to build/bin, where dev builds look
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/shelf-icons.stamp
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/build-icons.py ${CMAKE_SOURCE_DIR}/apple-assets/icons ${SHELF_ICON_OUT}
        COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/shelf-icons.stamp
        DEPENDS build-icons.py ${SHELF_ICON_ART} VERBATIM)
    add_custom_target(shelf-icons ALL DEPENDS ${CMAKE_BINARY_DIR}/shelf-icons.stamp)
    install(DIRECTORY ${SHELF_ICON_OUT}/ DESTINATION ${KDE_INSTALL_DATADIR}/shelf/icons)
endif()
install(PROGRAMS shelf-assets DESTINATION ${KDE_INSTALL_BINDIR})
install(FILES shelf_assets.py DESTINATION ${KDE_INSTALL_BINDIR})
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/apple_fonts.py)   # not in the free source tree
    install(FILES apple_fonts.py DESTINATION ${KDE_INSTALL_BINDIR})
endif()
# Opt-in Zen Browser look (session/zen); dry run unless --apply
install(PROGRAMS shelf-zen DESTINATION ${KDE_INSTALL_BINDIR})
install(FILES shelf_zen.py DESTINATION ${KDE_INSTALL_BINDIR})
# Music app (session/music, docs/music.md)
install(PROGRAMS shelf-music DESTINATION ${KDE_INSTALL_BINDIR})
install(PROGRAMS gpu/shelf-gpu-verify DESTINATION ${KDE_INSTALL_BINDIR})
install(PROGRAMS shelf-app-theme DESTINATION ${KDE_INSTALL_BINDIR})
install(PROGRAMS shelf-setup shelf-update shelf-uninstall shelf-record shelf-report shelf-sleep-check DESTINATION ${KDE_INSTALL_BINDIR})
install(FILES setup-steps.sh DESTINATION ${KDE_INSTALL_LIBDIR}/shelf)   # install.sh and shelf-setup
install(PROGRAMS placeholders.py DESTINATION ${KDE_INSTALL_LIBDIR}/shelf)

# what Shelf draws for an app, folder, file or symbol: tools/dev/icon-audit.py asks it (not installed)
find_package(Qt6 REQUIRED COMPONENTS Gui Quick)
add_executable(shelf-icon-probe dev/iconprobe/main.cpp)
target_link_libraries(shelf-icon-probe PRIVATE shelfkit Qt6::Gui Qt6::Quick)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-icon-probe PRIVATE -mno-direct-extern-access)
endif()
