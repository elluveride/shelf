# Quick Look (IDEA.md 6.3): D-Bus service org.shelf.QuickLook1 + floating preview panel (README.md has the API).
# Optional viewers, each detected here and switched on with a SHELF_QL_HAVE_* define (and its QML file):
#   QtPdf (qt6-webengine on Arch)  PDF pages          | else KIO PreviewJob first-page thumbnail | else icon
#   QtMultimedia                   video / audio      | else icon + metadata
#   KF6SyntaxHighlighting          code colours       | else plain monospace
#   KF6Service                     "Open with <App>"  | else "Open"
#   kimageformats (runtime only)   HEIC/AVIF/JXL images
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 DBus)
find_package(KF6WindowSystem REQUIRED)
find_package(LibArchive REQUIRED)   # Office files are zips
find_package(Qt6 QUIET OPTIONAL_COMPONENTS Pdf PdfQuick Multimedia MultimediaQuick)
find_package(KF6SyntaxHighlighting QUIET)
find_package(KF6KIO QUIET)
find_package(KF6Service QUIET)

qt_add_executable(shelf-quicklook src/main.cpp)
set(QL_QML Main TitleBar DiscButton ToolIcon RoundedClip ImagePreview TextPreview MarkdownPreview GenericPreview ThumbPreview OfficePreview)
set(QL_DEFS)
set(QL_LIBS)
if(TARGET Qt6::PdfQuick)
    list(APPEND QL_QML PdfPreview)
    list(APPEND QL_DEFS SHELF_QL_HAVE_PDF)
    list(APPEND QL_LIBS Qt6::PdfQuick)
endif()
if(TARGET Qt6::MultimediaQuickPrivate OR TARGET Qt6::MultimediaQuick)
    list(APPEND QL_QML MediaPreview)
    list(APPEND QL_DEFS SHELF_QL_HAVE_MULTIMEDIA)
    list(APPEND QL_LIBS Qt6::Multimedia)
endif()
if(KF6SyntaxHighlighting_FOUND)
    list(APPEND QL_DEFS SHELF_QL_HAVE_SYNTAX)
    list(APPEND QL_LIBS KF6::SyntaxHighlighting)
endif()
if(KF6KIO_FOUND)
    list(APPEND QL_DEFS SHELF_QL_HAVE_KIO)
    list(APPEND QL_LIBS KF6::KIOCore KF6::KIOGui)
endif()
if(KF6Service_FOUND)
    list(APPEND QL_DEFS SHELF_QL_HAVE_KSERVICE)
    list(APPEND QL_LIBS KF6::Service)
endif()
message(STATUS "shelf-quicklook optional viewers: ${QL_DEFS}")

set(QL_QML_FILES)
foreach(f ${QL_QML})
    set(file qml/${f}.qml)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
    list(APPEND QL_QML_FILES ${file})
endforeach()

qt_add_qml_module(shelf-quicklook
    URI ShelfQuickLook
    VERSION 1.0
    QML_FILES ${QL_QML_FILES}
    SOURCES
        src/quicklook.h src/quicklook.cpp
        src/animatedpicture.h src/animatedpicture.cpp
        ${CMAKE_SOURCE_DIR}/apps/common/animation.h ${CMAKE_SOURCE_DIR}/apps/common/animation.cpp
        src/previewinfo.h src/previewinfo.cpp
        src/sheetmodel.h src/sheetmodel.cpp
        src/officereader.h src/officereader.cpp
        ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp
)
target_include_directories(shelf-quicklook PRIVATE src ${CMAKE_SOURCE_DIR}/apps/common ${CMAKE_SOURCE_DIR}/apps/finder/src ${CMAKE_SOURCE_DIR}/shell/backend
                           ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_compile_definitions(shelf-quicklook PRIVATE ${QL_DEFS})
target_link_libraries(shelf-quicklook PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::DBus shelfkit KF6::WindowSystem LibArchive::LibArchive ${QL_LIBS})
# officereader.cpp unwinds out of nested readers with exceptions
set_source_files_properties(src/officereader.cpp PROPERTIES COMPILE_OPTIONS -fexceptions)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(shelf-quicklook PRIVATE -mno-direct-extern-access)
endif()

install(TARGETS shelf-quicklook ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
configure_file(org.shelf.QuickLook1.service.in ${CMAKE_CURRENT_BINARY_DIR}/org.shelf.QuickLook1.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.shelf.QuickLook1.service DESTINATION ${KDE_INSTALL_DBUSSERVICEDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_quicklook tests/tst_quicklook.cpp src/quicklook.cpp src/quicklook.h src/previewinfo.cpp src/previewinfo.h
        src/sheetmodel.cpp src/sheetmodel.h src/officereader.cpp src/officereader.h)
    target_include_directories(tst_quicklook PRIVATE src)
    set_target_properties(tst_quicklook PROPERTIES AUTOMOC ON)
    target_compile_definitions(tst_quicklook PRIVATE ${QL_DEFS})
    target_link_libraries(tst_quicklook PRIVATE Qt6::Test Qt6::Gui Qt6::Quick Qt6::DBus LibArchive::LibArchive ${QL_LIBS})
    add_dependencies(tst_quicklook shelf-quicklook)
    target_compile_definitions(tst_quicklook PRIVATE SHELF_QUICKLOOK="$<TARGET_FILE:shelf-quicklook>")
    # a private session bus, so the D-Bus API test runs instead of skipping
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION)
        add_test(NAME quicklook-model COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- $<TARGET_FILE:tst_quicklook>)
    else()
        add_test(NAME quicklook-model COMMAND tst_quicklook)
    endif()
    set_tests_properties(quicklook-model PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
