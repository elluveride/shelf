# Archive Utility (IDEA.md 6): double-clicked archives expand beside themselves, Finder's Compress. archive-core has no
# windows (tests/tst_archive.cpp); shelf-archive-utility shows the progress and asks for passwords.
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(LibArchive REQUIRED)

qt_add_library(archive-core STATIC src/expander.h src/expander.cpp)
target_include_directories(archive-core PUBLIC src)
target_link_libraries(archive-core PUBLIC Qt6::Core LibArchive::LibArchive)

qt_add_executable(shelf-archive-utility src/main.cpp src/archivewindow.h src/archivewindow.cpp)
target_link_libraries(shelf-archive-utility PRIVATE archive-core shelfwidgets)
install(TARGETS shelf-archive-utility ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.archiveutility.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(tst_archive tests/tst_archive.cpp)
    target_link_libraries(tst_archive PRIVATE archive-core Qt6::Test)
    add_test(NAME archive-core COMMAND tst_archive WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
