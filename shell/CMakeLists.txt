find_package(LayerShellQt 6.0 REQUIRED)

qt_add_executable(shelf-shell main.cpp)
qt_add_qml_module(shelf-shell
    URI ShelfShell
    VERSION 1.0
    QML_FILES
        Main.qml
        menubar/MenuBar.qml
)
target_link_libraries(shelf-shell PRIVATE Qt6::Quick Qt6::Qml Qt6::DBus LayerShellQt::Interface shelfkit)
install(TARGETS shelf-shell ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
