install(PROGRAMS startshelf shelf-firstrun DESTINATION ${KDE_INSTALL_BINDIR})
# Session kwinrc = hand-written defaults + token-generated motion settings (no token values in this tree)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/kwinrc
    COMMAND ${CMAKE_COMMAND} -E cat ${CMAKE_CURRENT_SOURCE_DIR}/xdg/kwinrc ${SHELF_GEN_DIR}/kwin/kwinrc-motion > ${CMAKE_CURRENT_BINARY_DIR}/kwinrc
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/xdg/kwinrc ${SHELF_GEN_DIR}/kwin/kwinrc-motion
    VERBATIM)
add_custom_target(shelf-session-kwinrc ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/kwinrc)
add_dependencies(shelf-session-kwinrc shelf_tokens)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kwinrc DESTINATION ${KDE_INSTALL_SYSCONFDIR}/xdg/shelf)
# Session kdeglobals = the ShelfDark scheme (Dark is the default appearance). KWin reads window/title-bar colours
# from kdeglobals when it starts, before the shell runs plasma-apply-colorscheme; without this default the first
# login opens with light title bars. ~/.config/kdeglobals (written on every appearance switch) still wins.
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/kdeglobals
    COMMAND ${CMAKE_COMMAND} -E cat ${SHELF_GEN_DIR}/colorschemes/ShelfDark.colors ${CMAKE_CURRENT_SOURCE_DIR}/xdg/kdeglobals-lnf > ${CMAKE_CURRENT_BINARY_DIR}/kdeglobals
    DEPENDS ${SHELF_GEN_DIR}/colorschemes/ShelfDark.colors ${CMAKE_CURRENT_SOURCE_DIR}/xdg/kdeglobals-lnf
    VERBATIM)
add_custom_target(shelf-session-kdeglobals ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/kdeglobals)
add_dependencies(shelf-session-kdeglobals shelf_tokens)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kdeglobals DESTINATION ${KDE_INSTALL_SYSCONFDIR}/xdg/shelf)
install(FILES xdg/mimeapps.list DESTINATION ${KDE_INSTALL_SYSCONFDIR}/xdg/shelf)   # default apps
install(FILES xdg/kded6rc xdg/powerdevil.notifyrc DESTINATION ${KDE_INSTALL_SYSCONFDIR}/xdg/shelf)
install(FILES shelf.desktop shelf-safe.desktop DESTINATION ${KDE_INSTALL_DATADIR}/wayland-sessions)
# when Shelf couldn't start: the login screen says so, and the next desktop does
install(FILES shelf-session.tmpfiles DESTINATION ${KDE_INSTALL_LIBDIR}/tmpfiles.d RENAME shelf-session.conf)
install(PROGRAMS shelf-start-report shelf-link-check shelf-kwin-rescue DESTINATION ${KDE_INSTALL_LIBDIR}/shelf)
install(FILES org.shelf.startreport.desktop DESTINATION ${KDE_INSTALL_AUTOSTARTDIR})
# Portal routing for Shelf logins only (/etc/xdg/shelf is on XDG_CONFIG_DIRS in startshelf alone): dialogs go to
# xdg-desktop-portal-shelf (portal/), the rest to the kde backend. See the file's header.
install(FILES xdg-desktop-portal/kde-portals.conf DESTINATION ${KDE_INSTALL_SYSCONFDIR}/xdg/shelf/xdg-desktop-portal)
install(FILES systemd/shelf-shell.service systemd/shelf-shell-again.service systemd/shelf-agent.service systemd/shelf-session-cleanup.service
              systemd/shelf-kwin-gone.service systemd/shelf-link-check.service systemd/shelf-kwin-rescue.service systemd/shelf-polkit-agent.service systemd/shelf-polkit-fallback.service systemd/shelf-net-agent.service
              systemd/shelf-phone.service
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR})
# Enable the shell and the env cleanup for every user, as packages do (WantedBy alone does nothing until enabled;
# all units are gated on SHELF_SESSION=1, so Plasma/Hyprland sessions skip them). shelf-agent (Jarvis) idles until asked;
# it is also D-Bus activatable (agent/org.shelf.Agent1.service).
# The link dir uses the install-time prefix, so `cmake --install --prefix <dir>` (kwin-shot) stays inside <dir>.
if(IS_ABSOLUTE "${KDE_INSTALL_SYSTEMDUSERUNITDIR}")
    set(_shelf_units "${KDE_INSTALL_SYSTEMDUSERUNITDIR}")
else()
    set(_shelf_units "\${CMAKE_INSTALL_PREFIX}/${KDE_INSTALL_SYSTEMDUSERUNITDIR}")
endif()
foreach(_unit shelf-shell.service shelf-session-cleanup.service shelf-agent.service shelf-polkit-agent.service
              shelf-net-agent.service shelf-link-check.service shelf-kwin-rescue.service shelf-phone.service)
    install(CODE "
        set(_wants \"\$ENV{DESTDIR}${_shelf_units}/plasma-workspace.target.wants\")
        file(MAKE_DIRECTORY \"\${_wants}\")
        file(CREATE_LINK ../${_unit} \"\${_wants}/${_unit}\" SYMBOLIC)
        message(STATUS \"Enabled: \${_wants}/${_unit}\")")
endforeach()
install(FILES systemd/plasma-plasmashell.service.d/shelf.conf
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR}/plasma-plasmashell.service.d)
install(FILES systemd/plasma-kwin_wayland.service.d/shelf.conf
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR}/plasma-kwin_wayland.service.d)
install(FILES systemd/plasma-krunner.service.d/shelf.conf
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR}/plasma-krunner.service.d)
# KDE's polkit agent stays out of Shelf logins (shelf-polkit-agent.service replaces it)
install(FILES systemd/plasma-polkit-agent.service.d/shelf.conf
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR}/plasma-polkit-agent.service.d)
# ... and KScreen's display-switch OSD (Meta+P) out of Shelf logins
install(FILES systemd/plasma-kscreen-osd.service.d/shelf.conf
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR}/plasma-kscreen-osd.service.d)
# ... and the login splash
install(FILES systemd/plasma-ksplash.service.d/shelf.conf
        DESTINATION ${KDE_INSTALL_SYSTEMDUSERUNITDIR}/plasma-ksplash.service.d)
# offered, not switched on: docs/sleep.md, shelf-sleep-check
install(FILES sleep/50-shelf-sleep.conf sleep/90-shelf-wakeup.rules DESTINATION ${KDE_INSTALL_DATADIR}/shelf/sleep)
install(FILES sddm/shelf.conf DESTINATION ${KDE_INSTALL_LIBDIR}/sddm/sddm.conf.d)
install(PROGRAMS sddm/login-displays DESTINATION ${KDE_INSTALL_LIBDIR}/shelf)
# Terminal look (session/fastfetch/README.md): fastfetch config + Apple logo, and a fish vendor conf.d snippet
# that runs it in Shelf sessions only. Vendor dir keeps the user's ~/.config/fish untouched.
install(FILES fastfetch/config.jsonc DESTINATION ${KDE_INSTALL_DATADIR}/shelf/fastfetch)
if(EXISTS ${CMAKE_SOURCE_DIR}/apple-assets/icons/pack)   # the block art is Apple's logo: like the icons, not in a build without them
    install(FILES fastfetch/apple.txt DESTINATION ${KDE_INSTALL_DATADIR}/shelf/fastfetch)
else()
    install(FILES fastfetch/disc.txt RENAME apple.txt DESTINATION ${KDE_INSTALL_DATADIR}/shelf/fastfetch)
endif()
install(FILES fish/shelf.fish DESTINATION ${KDE_INSTALL_DATADIR}/fish/vendor_conf.d)
# Zen Browser look (session/zen/README.md): copied into a profile only by the opt-in `shelf-zen install --apply`
install(FILES zen/userChrome.css zen/user.js zen/README.md DESTINATION ${KDE_INSTALL_DATADIR}/shelf/zen)
# Music app (docs/music.md): what `shelf-music` puts into the app's own Zen profile, page look included when it is there
file(GLOB SHELF_MUSIC_CSS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/music/*.css)
install(FILES music/user.js music/first-theme.py ${SHELF_MUSIC_CSS} DESTINATION ${KDE_INSTALL_DATADIR}/shelf/music)
install(DIRECTORY music/companion music/apple DESTINATION ${KDE_INSTALL_DATADIR}/shelf/music)
install(FILES music/org.shelf.music.desktop DESTINATION ${KDE_INSTALL_APPDIR})
