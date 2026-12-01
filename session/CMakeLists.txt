install(PROGRAMS startshelf shelf-firstrun DESTINATION ${KDE_INSTALL_BINDIR})
install(FILES xdg/kwinrc DESTINATION ${KDE_INSTALL_SYSCONFDIR}/xdg/shelf)
install(FILES shelf.desktop DESTINATION ${KDE_INSTALL_DATADIR}/wayland-sessions)
install(FILES systemd/shelf-shell.service systemd/shelf-agent.service systemd/shelf-session-cleanup.service
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR})
install(FILES systemd/plasma-plasmashell.service.d/shelf.conf
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR}/plasma-plasmashell.service.d)
install(FILES systemd/plasma-krunner.service.d/shelf.conf
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR}/plasma-krunner.service.d)
install(FILES sddm/shelf.conf DESTINATION ${KDE_INSTALL_LIBDIR}/sddm/sddm.conf.d)
