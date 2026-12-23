# Shelf Preview (IDEA.md: images and PDFs — thumbnails, zoom, rotate, crop, adjust size, export, Markup).
find_package(Qt6 REQUIRED COMPONENTS Widgets Svg Test)
find_package(KF6WindowSystem QUIET)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(POPPLER_QT6 QUIET IMPORTED_TARGET poppler-qt6)
endif()

qt_add_library(preview-core STATIC
    src/document.h src/document.cpp
    src/annotation.h src/annotation.cpp
    src/adjustsize.h src/adjustsize.cpp
    src/theme.h src/theme.cpp
    src/symbols.h src/symbols.cpp
    src/chrome.h src/chrome.cpp
    src/alert.h src/alert.cpp
    src/pagecanvas.h src/pagecanvas.cpp
    src/windowshadow.h src/windowshadow.cpp
    src/previewwindow.h src/previewwindow.cpp
    src/launch.h src/launch.cpp)
add_dependencies(preview-core shelf_tokens)
target_include_directories(preview-core PUBLIC src ${SHELF_GEN_DIR}/cpp)
target_link_libraries(preview-core PUBLIC Qt6::Widgets Qt6::Svg Qt6::DBus)
target_include_directories(preview-core PUBLIC ${CMAKE_SOURCE_DIR}/shelfkit/src)
# ShelfKit's FOSS SF Symbol stand-ins, at the same resource path ShelfKit uses (:/shelfkit/symbols/<name>.svg)
file(GLOB PREVIEW_SYMBOLS ${CMAKE_SOURCE_DIR}/shelfkit/symbols/*.svg)
qt_add_resources(preview-core "preview_symbols" PREFIX /shelfkit BASE ${CMAKE_SOURCE_DIR}/shelfkit FILES ${PREVIEW_SYMBOLS})
file(GLOB PREVIEW_SF CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/apple-assets/symbols/*.svg)   # Apple's, before the stand-ins
if(PREVIEW_SF)
    qt_add_resources(preview-core "preview_sf" PREFIX /shelfkit/sf BASE ${CMAKE_SOURCE_DIR}/apple-assets/symbols FILES ${PREVIEW_SF})
endif()
if(TARGET PkgConfig::POPPLER_QT6)
    target_link_libraries(preview-core PRIVATE PkgConfig::POPPLER_QT6)
    target_compile_definitions(preview-core PRIVATE SHELF_HAVE_POPPLER=1)
endif()
if(KF6WindowSystem_FOUND)
    target_link_libraries(preview-core PRIVATE KF6::WindowSystem)
    target_compile_definitions(preview-core PRIVATE SHELF_HAVE_KWINDOWSHADOW=1)
endif()

qt_add_executable(shelf-preview src/main.cpp)
target_link_libraries(shelf-preview PRIVATE preview-core)

include(CTest)
if(BUILD_TESTING)
    foreach(test document adjustsize integration)
        set(src ${test})
        if(test STREQUAL "integration")
            set(src preview_integration)
        endif()
        qt_add_executable(preview-${test}-test tests/${src}_test.cpp)
        target_link_libraries(preview-${test}-test PRIVATE preview-core Qt6::Test)
        add_test(NAME preview-${test}-test COMMAND preview-${test}-test)
        set_tests_properties(preview-${test}-test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()
endif()

install(TARGETS shelf-preview ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.preview.desktop DESTINATION ${KDE_INSTALL_APPDIR})
