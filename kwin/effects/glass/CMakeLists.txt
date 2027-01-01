# shelf-glass KWin effect (IDEA.md 4.3, 8.3). Built against the installed KWin; KWin's effect ABI is not
# stable, so packaging/arch rebuilds this on every kwin update (pacman hook).
# KWin's exported target links Qt Widgets/Quick without finding them itself
find_package(Qt6 REQUIRED COMPONENTS Widgets Quick DBus)
find_package(KWin REQUIRED)
find_package(KDecoration3 REQUIRED)
find_package(KF6 REQUIRED COMPONENTS Config CoreAddons)
find_package(KScreenLocker REQUIRED)   # comes with kwin; saverfade.cpp asks it for the grace time

add_library(shelf-glass MODULE main.cpp glass.cpp desktopreveal.cpp devinput.cpp hotcorners.cpp shellgestures.cpp sourcezoom.cpp fullscreenbar.cpp fullscreenroom.cpp tilemenu.cpp areawatch.cpp csdshadow.cpp hungwatch.cpp hovertext.cpp spaces.cpp textfield.cpp resizekeys.cpp unlockanimation.cpp saverfade.cpp glass.qrc)
add_dependencies(shelf-glass shelf_tokens)
target_include_directories(shelf-glass PRIVATE ${SHELF_GEN_DIR}/cpp)
target_link_libraries(shelf-glass PRIVATE KWin::kwin KDecoration3::KDecoration KF6::ConfigCore Qt6::DBus PW::KScreenLocker xcb)
set_target_properties(shelf-glass PROPERTIES OUTPUT_NAME shelf-glass PREFIX "")
install(TARGETS shelf-glass DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/plugins)

find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(tst_glassquality tests/tst_glassquality.cpp)
add_dependencies(tst_glassquality shelf_tokens)
target_include_directories(tst_glassquality PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${SHELF_GEN_DIR}/cpp)
target_link_libraries(tst_glassquality PRIVATE Qt6::Core Qt6::Test)
add_test(NAME glass-quality COMMAND tst_glassquality)
add_executable(tst_fullscreenrule tests/tst_fullscreenrule.cpp)
target_include_directories(tst_fullscreenrule PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tst_fullscreenrule PRIVATE Qt6::Core Qt6::Test)
add_test(NAME full-screen-rule COMMAND tst_fullscreenrule)
