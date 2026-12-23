# shelf-genie KWin effect: macOS Genie / Scale minimise (replaces magiclamp/squash in Shelf sessions).
# Built against the installed KWin (unstable effect ABI; rebuilt on kwin updates like shelf-glass).
find_package(Qt6 REQUIRED COMPONENTS Widgets Quick Test)
find_package(KWin REQUIRED)
find_package(KF6 REQUIRED COMPONENTS Config CoreAddons)

add_library(shelf-genie MODULE main.cpp genie.cpp)
target_link_libraries(shelf-genie PRIVATE KWin::kwin KF6::ConfigCore)
set_target_properties(shelf-genie PROPERTIES OUTPUT_NAME shelf-genie PREFIX "")
install(TARGETS shelf-genie DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/plugins)
# geniemesh.h is a port of MIT code: its notice ships with the plugin
install(FILES LICENSE.springboard DESTINATION ${KDE_INSTALL_DATADIR}/licenses/shelf-kwin)

# The mesh against fixtures generated from the reference TypeScript port (tests/README.md).
add_executable(tst_geniemesh tests/tst_geniemesh.cpp)
target_include_directories(tst_geniemesh PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tst_geniemesh PRIVATE Qt6::Core Qt6::Test)
target_compile_definitions(tst_geniemesh PRIVATE GENIE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/genie-fixtures.json")
add_test(NAME genie-mesh COMMAND tst_geniemesh)
