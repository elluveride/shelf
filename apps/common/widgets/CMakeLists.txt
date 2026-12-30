# What Shelf's Qt Widgets apps share (Preview, TextEdit, Archive Utility): palette and fonts from the design tokens,
# SF symbols, Golden Gate alerts (buttons, password field) and the KWin shadow of frameless windows.
find_package(Qt6 REQUIRED COMPONENTS Widgets Svg DBus)
find_package(KF6WindowSystem QUIET)
qt_add_library(shelfwidgets STATIC
    overlayscroll.h overlayscroll.cpp ${CMAKE_SOURCE_DIR}/shelfkit/src/scrollcore.h ${CMAKE_SOURCE_DIR}/shelfkit/src/scrollcore.cpp
    ${CMAKE_SOURCE_DIR}/shelfkit/src/uifont.h ${CMAKE_SOURCE_DIR}/shelfkit/src/uifont.cpp
    theme.h theme.cpp widgetaccess.h widgetaccess.cpp widgettyping.h widgettyping.cpp symbols.h symbols.cpp alert.h alert.cpp framelessshadow.h framelessshadow.cpp
    doctabs.h doctabs.cpp documenttitle.h documenttitle.cpp panelstyle.h panelstyle.cpp printers.h printers.cpp printsheet.h printsheet.cpp ../safesave.h ../safesave.cpp
    iconsource.cpp ${CMAKE_SOURCE_DIR}/shelfkit/src/icons.h ${CMAKE_SOURCE_DIR}/shelfkit/src/icons.cpp)
# ShelfKit's icon resolver without ShelfKit (iconsource.cpp): its headers name Qt Quick, nothing of it is linked
find_package(Qt6 REQUIRED COMPONENTS Quick)
find_package(ZLIB REQUIRED)
target_include_directories(shelfwidgets PRIVATE ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_include_directories(shelfwidgets SYSTEM PRIVATE $<TARGET_PROPERTY:Qt6::Quick,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:Qt6::Qml,INTERFACE_INCLUDE_DIRECTORIES> $<TARGET_PROPERTY:Qt6::QmlIntegration,INTERFACE_INCLUDE_DIRECTORIES>)
find_package(Fontconfig REQUIRED)
target_link_libraries(shelfwidgets PRIVATE ZLIB::ZLIB Fontconfig::Fontconfig)
file(GLOB WIDGET_ICONS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shelfkit/icons/*.json ${CMAKE_SOURCE_DIR}/shelfkit/icons/logos/*.svg
     ${CMAKE_SOURCE_DIR}/shelfkit/icons/own/*.svg)
qt_add_resources(shelfwidgets "widget_icons" PREFIX /shelfkit BASE ${CMAKE_SOURCE_DIR}/shelfkit FILES ${WIDGET_ICONS})
add_dependencies(shelfwidgets shelf_tokens)
target_include_directories(shelfwidgets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_SOURCE_DIR}/shelfkit/src ${SHELF_GEN_DIR}/cpp)
target_link_libraries(shelfwidgets PUBLIC Qt6::Widgets Qt6::Svg shelftyping PRIVATE Qt6::DBus)
# ShelfKit's FOSS SF Symbol stand-ins, at the same resource path ShelfKit uses (:/shelfkit/symbols/<name>.svg)
file(GLOB WIDGET_SYMBOLS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shelfkit/symbols/*.svg)
qt_add_resources(shelfwidgets "widget_symbols" PREFIX /shelfkit BASE ${CMAKE_SOURCE_DIR}/shelfkit FILES ${WIDGET_SYMBOLS})
file(GLOB WIDGET_SF CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/apple-assets/symbols/*.svg)   # Apple's, before the stand-ins
if(WIDGET_SF)
    qt_add_resources(shelfwidgets "widget_sf" PREFIX /shelfkit/sf BASE ${CMAKE_SOURCE_DIR}/apple-assets/symbols FILES ${WIDGET_SF})
endif()
if(KF6WindowSystem_FOUND)
    target_link_libraries(shelfwidgets PRIVATE KF6::WindowSystem)
    target_compile_definitions(shelfwidgets PRIVATE SHELF_HAVE_KWINDOWSHADOW=1)
endif()
