# TextEdit (IDEA.md 6): plain text and simple rich text on Qt Widgets. textedit-core is everything that touches files and
# has no windows (tests/tst_document.cpp); shelf-textedit is the app on top.
find_package(Qt6 REQUIRED COMPONENTS Widgets DBus)

qt_add_library(textedit-core STATIC
    ${CMAKE_SOURCE_DIR}/apps/common/safesave.h ${CMAKE_SOURCE_DIR}/apps/common/safesave.cpp
    src/textcodec.h src/textcodec.cpp
    src/rtf.h src/rtf.cpp
    src/document.h src/document.cpp)
target_include_directories(textedit-core PUBLIC src ${CMAKE_SOURCE_DIR}/apps/common)
target_link_libraries(textedit-core PUBLIC Qt6::Gui Qt6::Widgets)

find_package(KF6WindowSystem REQUIRED)
qt_add_library(textedit-ui STATIC
    src/editor.h src/editor.cpp src/bars.h src/bars.cpp src/editorwindow.h src/editorwindow.cpp src/app.h src/app.cpp)
target_link_libraries(textedit-ui PUBLIC textedit-core shelfwidgets Qt6::DBus KF6::WindowSystem)
qt_add_executable(shelf-textedit src/main.cpp)
target_link_libraries(shelf-textedit PRIVATE textedit-ui)
install(TARGETS shelf-textedit ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.textedit.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(tst_textedit_document tests/tst_document.cpp)
    target_link_libraries(tst_textedit_document PRIVATE textedit-core Qt6::Test)
    add_test(NAME textedit-document COMMAND tst_textedit_document WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    qt_add_executable(tst_textedit_window tests/tst_window.cpp)
    target_link_libraries(tst_textedit_window PRIVATE textedit-ui Qt6::Test)
    add_test(NAME textedit-window COMMAND tst_textedit_window WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(textedit-document textedit-window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
