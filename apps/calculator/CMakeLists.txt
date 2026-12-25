# Calculator (IDEA.md 6.7): macOS 27 calculator (Basic, Scientific, Programmer) on ShelfKit. The engines (src/) are plain C++
# with QtTest coverage; their numbers are GMP fractions and MPFR (src/number.h); the keypad UI is QML. It follows the shell's appearance live (ShellSettings, same as Settings).
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 DBus Network)
find_package(KF6WindowSystem REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(CALC_MATH REQUIRED IMPORTED_TARGET gmpxx gmp mpfr)

qt_add_executable(shelf-calculator src/main.cpp)
set(CALC_QML Main CalcKey KeyGlyph ToolButton ModeMenu UnitMenu ConvertRows BitView Picker Keys.js)
set(CALC_QML_FILES)
foreach(f ${CALC_QML})
    if(f MATCHES "\\.js$")
        set(file qml/${f})
    else()
        set(file qml/${f}.qml)
    endif()
    get_filename_component(n ${file} NAME)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${n})
    list(APPEND CALC_QML_FILES ${file})
endforeach()

qt_add_qml_module(shelf-calculator
    URI ShelfCalculator
    VERSION 1.0
    QML_FILES ${CALC_QML_FILES}
    SOURCES
        src/calcengine.h src/calcengine.cpp src/progengine.h src/progengine.cpp src/number.h src/number.cpp src/converter.h src/converter.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
)
target_include_directories(shelf-calculator PRIVATE src ${CMAKE_SOURCE_DIR}/apps/common ${CMAKE_SOURCE_DIR}/shell/backend
                           ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelf-calculator PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Network shelfkit KF6::WindowSystem PkgConfig::CALC_MATH)
target_compile_options(shelf-calculator PRIVATE -fexceptions)   # gmpxx.h has a throw
# libshelfkit exports PROTECTED symbols (Qt reduce-relocations); consumers must not use direct extern access
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-calculator PRIVATE -mno-direct-extern-access)
endif()

install(TARGETS shelf-calculator ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.calculator.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    foreach(t calcengine progengine converter)
        add_executable(tst_${t} tests/tst_${t}.cpp src/calcengine.cpp src/calcengine.h src/progengine.cpp src/progengine.h src/number.cpp src/number.h src/converter.cpp src/converter.h)
        target_include_directories(tst_${t} PRIVATE src)
        set_target_properties(tst_${t} PROPERTIES AUTOMOC ON)
        target_compile_options(tst_${t} PRIVATE -fexceptions)
        target_link_libraries(tst_${t} PRIVATE Qt6::Test Qt6::Gui Qt6::Qml Qt6::Network PkgConfig::CALC_MATH)
    endforeach()
    add_test(NAME calculator-engine COMMAND tst_calcengine)
    add_test(NAME calculator-programmer COMMAND tst_progengine)
    add_test(NAME calculator-convert COMMAND tst_converter)
endif()
