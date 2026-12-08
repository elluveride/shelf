# Calculator (IDEA.md 6.7): macOS 27 Basic-mode calculator on ShelfKit. The engine (src/calcengine.*) is plain C++
# with QtTest coverage; the keypad UI is QML. It follows the shell's appearance live (ShellSettings, same as Settings).
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 DBus)
find_package(KF6WindowSystem REQUIRED)

qt_add_executable(shelf-calculator src/main.cpp)
set(CALC_QML Main CalcKey KeyGlyph ToolButton ModeMenu)
set(CALC_QML_FILES)
foreach(f ${CALC_QML})
    set(file qml/${f}.qml)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
    list(APPEND CALC_QML_FILES ${file})
endforeach()

qt_add_qml_module(shelf-calculator
    URI ShelfCalculator
    VERSION 1.0
    QML_FILES ${CALC_QML_FILES}
    SOURCES
        src/calcengine.h src/calcengine.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
)
target_include_directories(shelf-calculator PRIVATE src ${CMAKE_SOURCE_DIR}/apps/common ${CMAKE_SOURCE_DIR}/shell/backend
                           ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelf-calculator PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::DBus shelfkit KF6::WindowSystem)
# libshelfkit exports PROTECTED symbols (Qt reduce-relocations); consumers must not use direct extern access
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-calculator PRIVATE -mno-direct-extern-access)
endif()

install(TARGETS shelf-calculator ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.calculator.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_calcengine tests/tst_calcengine.cpp src/calcengine.cpp src/calcengine.h)
    target_include_directories(tst_calcengine PRIVATE src)
    set_target_properties(tst_calcengine PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_calcengine PRIVATE Qt6::Test Qt6::Gui Qt6::Qml)
    add_test(NAME calculator-engine COMMAND tst_calcengine)
endif()
