install(PROGRAMS shelf-assets DESTINATION ${KDE_INSTALL_BINDIR})
install(FILES shelf_assets.py DESTINATION ${KDE_INSTALL_BINDIR})
# Opt-in Zen Browser look (session/zen); dry run unless --apply
install(PROGRAMS shelf-zen DESTINATION ${KDE_INSTALL_BINDIR})
install(FILES shelf_zen.py DESTINATION ${KDE_INSTALL_BINDIR})
install(PROGRAMS gpu/shelf-gpu-verify DESTINATION ${KDE_INSTALL_BINDIR})
install(PROGRAMS shelf-app-theme DESTINATION ${KDE_INSTALL_BINDIR})
install(PROGRAMS shelf-update DESTINATION ${KDE_INSTALL_BINDIR})
install(PROGRAMS placeholders.py DESTINATION ${KDE_INSTALL_LIBDIR}/shelf)
