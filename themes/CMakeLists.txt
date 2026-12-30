# Generated themes for third-party apps (IDEA.md 4.3). All content comes from design/tokens.json.
install(DIRECTORY ${SHELF_GEN_DIR}/colorschemes/ DESTINATION ${KDE_INSTALL_DATADIR}/color-schemes)
install(DIRECTORY ${SHELF_GEN_DIR}/kvantum/ DESTINATION ${KDE_INSTALL_DATADIR}/Kvantum)
# nothing selects these by itself: tools/shelf-app-theme (Settings > Appearance > Other Apps, off by default)
install(FILES ${SHELF_GEN_DIR}/gtk3/Shelf/gtk.css DESTINATION ${KDE_INSTALL_DATADIR}/themes/Shelf/gtk-3.0)
install(FILES ${SHELF_GEN_DIR}/gtk3/Shelf-Dark/gtk.css DESTINATION ${KDE_INSTALL_DATADIR}/themes/Shelf-Dark/gtk-3.0)
install(FILES ${SHELF_GEN_DIR}/gtk4/gtk.css ${SHELF_GEN_DIR}/gtk4/gtk-dark.css DESTINATION ${KDE_INSTALL_DATADIR}/shelf/gtk-4.0)
install(FILES ${SHELF_GEN_DIR}/kwin/shelf-glass.conf DESTINATION ${KDE_INSTALL_DATADIR}/shelf/defaults)

# Login (SDDM) and lock (kscreenlocker) share themes/login/LoginScreen.qml (IDEA.md 5.9). Both have upstream fallbacks:
# SDDM loads its embedded theme and kscreenlocker its built-in locker if this QML fails.
install(DIRECTORY sddm/shelf/ DESTINATION ${KDE_INSTALL_DATADIR}/sddm/themes/shelf)
if(NOT EXISTS ${CMAKE_SOURCE_DIR}/apple-assets/icons/pack)   # these packages bring a wallpaper (data/CMakeLists.txt)
    file(READ sddm/shelf/theme.conf SHELF_LOGIN_CONF)
    string(REGEX REPLACE "background=[^\n]*" "background=${KDE_INSTALL_FULL_DATADIR}/shelf/own/wallpapers/tide-light.jpg" SHELF_LOGIN_CONF "${SHELF_LOGIN_CONF}")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/login/theme.conf "${SHELF_LOGIN_CONF}")
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/login/theme.conf DESTINATION ${KDE_INSTALL_DATADIR}/sddm/themes/shelf)
endif()
install(FILES login/LoginScreen.qml DESTINATION ${KDE_INSTALL_DATADIR}/sddm/themes/shelf)
install(DIRECTORY lockscreen/org.shelf.lockscreen/ DESTINATION ${KDE_INSTALL_DATADIR}/plasma/shells/org.shelf.lockscreen
        PATTERN tests EXCLUDE)
# Look-and-Feel package selected by the Shelf session only (session/xdg/kdeglobals-lnf): its defaults reach
# ~/.config/kdedefaults, which outranks /etc/xdg/shelf
install(DIRECTORY lookandfeel/org.shelf.desktop/ DESTINATION ${KDE_INSTALL_DATADIR}/plasma/look-and-feel/org.shelf.desktop)
install(FILES login/LoginScreen.qml DESTINATION ${KDE_INSTALL_DATADIR}/plasma/shells/org.shelf.lockscreen/contents/lockscreen)

# Plymouth (5.9): script theme + images drawn by tools/gen-plymouth.py (Shelf's mark; pack-logo.png wins)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(SHELF_PLYMOUTH_DIR ${CMAKE_CURRENT_BINARY_DIR}/plymouth)
add_custom_command(
    OUTPUT ${SHELF_PLYMOUTH_DIR}/logo.png
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen-plymouth.py ${SHELF_PLYMOUTH_DIR}
    DEPENDS ${CMAKE_SOURCE_DIR}/tools/gen-plymouth.py
    COMMENT "Drawing Plymouth images")
add_custom_target(shelf-plymouth-images ALL DEPENDS ${SHELF_PLYMOUTH_DIR}/logo.png)
install(FILES plymouth/shelf.plymouth plymouth/shelf.script DESTINATION ${KDE_INSTALL_DATADIR}/plymouth/themes/shelf)
install(DIRECTORY ${SHELF_PLYMOUTH_DIR}/ DESTINATION ${KDE_INSTALL_DATADIR}/plymouth/themes/shelf FILES_MATCHING PATTERN "*.png")
