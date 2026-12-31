# ShelfKit: shared QML + C++ toolkit ("our AppKit"). M0: tokens, glass surface, SF Symbol icon.
# Tokens.qml is generated; copy it next to the hand-written sources so qt_add_qml_module sees one tree.
set(SHELFKIT_GEN_QML ${CMAKE_CURRENT_BINARY_DIR}/Tokens.qml)
add_custom_command(OUTPUT ${SHELFKIT_GEN_QML}
    COMMAND ${CMAKE_COMMAND} -E copy ${SHELF_GEN_DIR}/qml/ShelfKit/Tokens.qml ${SHELFKIT_GEN_QML}
    DEPENDS ${SHELF_GEN_DIR}/qml/ShelfKit/Tokens.qml)
set_source_files_properties(${SHELFKIT_GEN_QML} PROPERTIES QT_QML_SINGLETON_TYPE TRUE QT_RESOURCE_ALIAS Tokens.qml)
set(SHELFKIT_QML Glass SFSymbol TrafficLights AppIcon Capsule CapsuleStroke GlassRim WindowDragArea MotionAnimation MotionColorAnimation MenuEnter MenuExit MenuBlink Sheet ConfirmSheet ThumbnailGestures SoftBlur DotRing Scroller SwipePages MenuTyping MenuAim HelpTag HelpTagClock MenuArrow MenuList TagShape SectionChevron WeatherGlyph WeatherSky)
list(TRANSFORM SHELFKIT_QML PREPEND qml/ShelfKit/ OUTPUT_VARIABLE SHELFKIT_QML_FILES)
list(TRANSFORM SHELFKIT_QML_FILES APPEND .qml)
foreach(f ${SHELFKIT_QML_FILES})
    get_filename_component(n ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${n})
endforeach()

set_source_files_properties(qml/ShelfKit/HelpTagClock.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
add_subdirectory(typing)

qt_add_library(shelfkit SHARED)
qt_add_qml_module(shelfkit
    URI ShelfKit
    VERSION 1.0
    QML_FILES
        ${SHELFKIT_GEN_QML}
        ${SHELFKIT_QML_FILES}
    SOURCES
        src/assetpaths.h src/assetpaths.cpp
        src/enginewallpapers.h src/enginewallpapers.cpp
        src/providers.h src/providers.cpp
        src/icons.h src/icons.cpp
        src/filethumb.h src/filethumb.cpp
        src/motion.h src/motion.cpp
        src/tilemenutrigger.h src/tilemenutrigger.cpp
        src/keyboardaccess.h src/keyboardaccess.cpp
        src/uifont.h src/uifont.cpp src/uifontqml.h
        src/scrollcore.h src/scrollcore.cpp
        src/scrollengine.h src/scrollengine.cpp src/menuhold.h src/menuhold.cpp
        src/swipearea.h src/swipearea.cpp
        src/xwaylandguard.h src/xwaylandguard.cpp
        src/quicktyping.h src/quicktyping.cpp
)
# Shelf's own SF Symbol stand-ins, compiled in (the asset pack's real symbols take precedence at runtime)
file(GLOB SHELFKIT_SYMBOLS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} symbols/*.svg)
qt_add_resources(shelfkit "shelfkit_symbols" PREFIX /shelfkit FILES ${SHELFKIT_SYMBOLS})
# Apple's own symbols (apple-assets/symbols, private repo) go before the stand-ins when the checkout has them
file(GLOB SHELFKIT_SF CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/apple-assets/symbols/*.svg)
if(SHELFKIT_SF)
    qt_add_resources(shelfkit "shelfkit_sf" PREFIX /shelfkit/sf BASE ${CMAKE_SOURCE_DIR}/apple-assets/symbols FILES ${SHELFKIT_SF})
endif()
# which icon every app, folder and file type gets (docs/icons.md)
file(GLOB SHELFKIT_ICON_DATA CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} icons/*.json icons/logos/*.svg icons/own/*.svg)
qt_add_resources(shelfkit "shelfkit_icons" PREFIX /shelfkit FILES ${SHELFKIT_ICON_DATA})
find_package(Qt6 REQUIRED COMPONENTS ShaderTools)
qt_add_shaders(shelfkit "shelfkit_shaders" PREFIX "/shelfkit" FILES shaders/glassrim.frag shaders/centerpanel.frag
               shaders/softblur.frag shaders/dotring.frag shaders/sidebarglass.frag)
add_dependencies(shelfkit shelf_tokens)
target_include_directories(shelfkit PUBLIC ${SHELF_GEN_DIR}/cpp ${CMAKE_CURRENT_SOURCE_DIR}/src)
find_package(Qt6 REQUIRED COMPONENTS Svg DBus QuickPrivate)
find_package(ZLIB REQUIRED)
find_package(Fontconfig REQUIRED)
target_link_libraries(shelfkit PUBLIC Qt6::Quick Qt6::Qml PRIVATE Qt6::Svg Qt6::DBus Qt6::QuickPrivate ZLIB::ZLIB Fontconfig::Fontconfig shelftyping)
install(TARGETS shelfkit ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES symbols/LICENSE.lucide DESTINATION ${KDE_INSTALL_DATADIR}/licenses/shelfkit)   # some of the symbols (symbols/README.md)
install(DIRECTORY ${QT_QML_OUTPUT_DIRECTORY}/ShelfKit/ DESTINATION ${KDE_INSTALL_QMLDIR}/ShelfKit
        FILES_MATCHING PATTERN "qmldir" PATTERN "*.qmltypes")
install(TARGETS shelfkitplugin DESTINATION ${KDE_INSTALL_QMLDIR}/ShelfKit)

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_icons tests/tst_icons.cpp)
    set_target_properties(tst_icons PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_icons PRIVATE shelfkit Qt6::Test Qt6::Gui ZLIB::ZLIB)
    target_compile_definitions(tst_icons PRIVATE SHELF_ASSETS_SOURCE="${CMAKE_SOURCE_DIR}/apple-assets/icons/pack")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_icons PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME shelfkit-icons COMMAND tst_icons)
    set_tests_properties(shelfkit-icons PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_uifont tests/tst_uifont.cpp)
    set_target_properties(tst_uifont PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_uifont PRIVATE shelfkit Qt6::Test Qt6::Quick)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_uifont PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME shelfkit-uifont COMMAND tst_uifont)
    set_tests_properties(shelfkit-uifont PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_keyboardaccess tests/tst_keyboardaccess.cpp)
    set_target_properties(tst_keyboardaccess PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_keyboardaccess PRIVATE shelfkit Qt6::Test Qt6::Quick)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_keyboardaccess PRIVATE -mno-direct-extern-access)
    endif()
    set(_access_home ${CMAKE_CURRENT_BINARY_DIR}/access-test)
    file(MAKE_DIRECTORY ${_access_home})
    add_test(NAME shelfkit-keyboard-access COMMAND sh -c "rm -rf config && exec $<TARGET_FILE:tst_keyboardaccess>" WORKING_DIRECTORY ${_access_home})
    set_tests_properties(shelfkit-keyboard-access PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${_access_home}/config")
    add_executable(tst_typing tests/tst_typing.cpp)
    set_target_properties(tst_typing PROPERTIES AUTOMOC ON)
    # the engine inside libshelfkit isn't exported: the test brings its own and runs ShelfKit's side on that one
    target_sources(tst_typing PRIVATE src/quicktyping.h src/quicktyping.cpp)
    target_include_directories(tst_typing PRIVATE src)
    target_link_libraries(tst_typing PRIVATE shelftyping Qt6::Quick Qt6::QuickPrivate Qt6::Test)
    set(_typing_home ${CMAKE_CURRENT_BINARY_DIR}/typing-test)
    file(MAKE_DIRECTORY ${_typing_home})
    # on a bus of its own: a field's menu calls the shell, and that must not be the developer's
    add_test(NAME shelfkit-typing COMMAND dbus-run-session --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf --
        env SHELF_PRIVATE_BUS=1 sh -c "rm -rf config data && exec $<TARGET_FILE:tst_typing>" WORKING_DIRECTORY ${_typing_home})
    set_tests_properties(shelfkit-typing PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;LC_ALL=C.UTF-8;XDG_CONFIG_HOME=${_typing_home}/config;XDG_DATA_HOME=${_typing_home}/data;DICPATH=${CMAKE_CURRENT_SOURCE_DIR}/tests/dict")
    add_executable(tst_sheet tests/tst_sheet.cpp)
    set_target_properties(tst_sheet PROPERTIES AUTOMOC ON)
    target_link_libraries(tst_sheet PRIVATE shelfkit Qt6::Test Qt6::Quick)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_sheet PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME shelfkit-sheet COMMAND tst_sheet)
    set_tests_properties(shelfkit-sheet PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(tst_menublink tests/tst_menublink.cpp)
    set_target_properties(tst_menublink PROPERTIES AUTOMOC ON)
    target_compile_definitions(tst_menublink PRIVATE SETTINGS_CONTROLS="${CMAKE_SOURCE_DIR}/apps/settings/qml/controls")
    target_link_libraries(tst_menublink PRIVATE shelfkit Qt6::Test Qt6::Quick)
    # only QML uses ShelfKit here, and makepkg's --as-needed then drops the library: "plugin shelfkitplugin not found"
    target_link_options(tst_menublink PRIVATE -Wl,--no-as-needed)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tst_menublink PRIVATE -mno-direct-extern-access)
    endif()
    add_test(NAME shelfkit-menublink COMMAND tst_menublink)
    set_tests_properties(shelfkit-menublink PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    foreach(t scroll menulist swipe)
        add_executable(tst_${t} tests/tst_${t}.cpp)
        set_target_properties(tst_${t} PROPERTIES AUTOMOC ON)
        target_compile_definitions(tst_${t} PRIVATE SETTINGS_CONTROLS="${CMAKE_SOURCE_DIR}/apps/settings/qml/controls")
        target_link_libraries(tst_${t} PRIVATE shelfkit Qt6::Test Qt6::Quick)
        target_link_options(tst_${t} PRIVATE -Wl,--no-as-needed)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            target_compile_options(tst_${t} PRIVATE -mno-direct-extern-access)
        endif()
        add_test(NAME shelfkit-${t} COMMAND tst_${t})
        set_tests_properties(shelfkit-${t} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()
endif()
