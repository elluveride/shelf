# What typing does in every Shelf text field (IDEA2.0.md 12.3, "Text and typing"; docs/typing.md): one engine for Qt Quick and
# Qt Widgets. It knows no toolkit: ShelfKit (src/quicktyping.cpp) and apps/common/widgets (widgettyping.cpp) add the little
# that differs. Static and private to each: no process has both.
find_package(Qt6 REQUIRED COMPONENTS Gui DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(HUNSPELL REQUIRED IMPORTED_TARGET hunspell)
add_library(shelftyping STATIC
    textinputsettings.h textinputsettings.cpp accents.h accents.cpp smarttext.h smarttext.cpp
    speller.h speller.cpp spellmarks.h spellmarks.cpp choicepopover.h choicepopover.cpp typing.h typing.cpp
    textbridge.h textbridge.cpp fieldreply.h)
set_target_properties(shelftyping PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
add_dependencies(shelftyping shelf_tokens)
target_include_directories(shelftyping PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${SHELF_GEN_DIR}/cpp)
target_link_libraries(shelftyping PUBLIC Qt6::Gui Qt6::DBus PRIVATE PkgConfig::HUNSPELL)
