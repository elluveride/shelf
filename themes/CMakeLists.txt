# Generated themes for third-party apps (IDEA.md 4.3). All content comes from design/tokens.json.
install(DIRECTORY ${SHELF_GEN_DIR}/colorschemes/ DESTINATION ${KDE_INSTALL_DATADIR}/color-schemes)
install(DIRECTORY ${SHELF_GEN_DIR}/kvantum/ DESTINATION ${KDE_INSTALL_DATADIR}/Kvantum)
install(FILES ${SHELF_GEN_DIR}/gtk3/gtk.css DESTINATION ${KDE_INSTALL_DATADIR}/themes/Shelf/gtk-3.0)
install(FILES ${SHELF_GEN_DIR}/gtk4/gtk.css DESTINATION ${KDE_INSTALL_DATADIR}/shelf/gtk-4.0 RENAME gtk.css)
install(FILES ${SHELF_GEN_DIR}/kwin/shelf-glass.conf DESTINATION ${KDE_INSTALL_DATADIR}/shelf/defaults)

# Login (SDDM) and lock (kscreenlocker) share themes/login/LoginScreen.qml (IDEA.md 5.9). Both have upstream fallbacks:
# SDDM loads its embedded theme and kscreenlocker its built-in locker if this QML fails.
install(DIRECTORY sddm/shelf/ DESTINATION ${KDE_INSTALL_DATADIR}/sddm/themes/shelf)
install(FILES login/LoginScreen.qml DESTINATION ${KDE_INSTALL_DATADIR}/sddm/themes/shelf)
install(DIRECTORY lockscreen/org.shelf.lockscreen/ DESTINATION ${KDE_INSTALL_DATADIR}/plasma/shells/org.shelf.lockscreen)
install(FILES login/LoginScreen.qml DESTINATION ${KDE_INSTALL_DATADIR}/plasma/shells/org.shelf.lockscreen/contents/lockscreen)
