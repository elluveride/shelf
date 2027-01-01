# Phone (docs/phone.md): shelf-phone-link, the service that talks to the phone, and the apps Phone and Messages
find_package(Qt6 REQUIRED COMPONENTS Network DBus Gui)
find_package(OpenSSL REQUIRED)

# what is said and how (no window, no bus): the service and the tests use the same code
qt_add_library(shelfphonelink STATIC
    src/protocol.h src/protocol.cpp
    src/identity.h src/identity.cpp
    src/link.h src/link.cpp
    src/notes.h src/notes.cpp
    src/files.h src/files.cpp
    src/mpris.h src/mpris.cpp
    src/video.h src/video.cpp
    src/service.h src/service.cpp)
qt_add_resources(shelfphonelink "phone_protocol" PREFIX /phone FILES protocol.json)
target_include_directories(shelfphonelink PUBLIC src)
target_link_libraries(shelfphonelink PUBLIC Qt6::Core Qt6::Network Qt6::DBus Qt6::Gui PRIVATE OpenSSL::Crypto)

qt_add_executable(shelf-phone-link src/servicemain.cpp)
target_link_libraries(shelf-phone-link PRIVATE shelfphonelink)
install(TARGETS shelf-phone-link DESTINATION ${KDE_INSTALL_LIBDIR})

# decodes the pictures of the phone's screen in a sandbox of its own; no Qt in it
find_package(PkgConfig REQUIRED)
pkg_check_modules(PHONE_AV REQUIRED IMPORTED_TARGET libavcodec libavutil libswscale)
add_executable(shelf-phone-decode decode/main.cpp)
target_link_libraries(shelf-phone-decode PRIVATE PkgConfig::PHONE_AV)
install(TARGETS shelf-phone-decode DESTINATION ${KDE_INSTALL_LIBDIR})

if(NOT PHONE_CORE_ONLY)   # the apps (a quick build of the service alone leaves them out)
    find_package(Qt6 REQUIRED COMPONENTS Widgets Quick QuickControls2)
    find_package(KF6WindowSystem REQUIRED)
    find_package(KF6Prison REQUIRED)   # the QR code
    pkg_check_modules(PHONE_PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)   # the phone as a camera
    set(PHONE_QML_FILES)
    foreach(f Main Look Hero OffPage StartingPage FirewallNote PairPage PhonePage PowerRow Messages Avatar Bubble RoundButton Mirror Camera)
        set_source_files_properties(qml/${f}.qml PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
        list(APPEND PHONE_QML_FILES qml/${f}.qml)
    endforeach()
    foreach(f Switch FocusRing PushButton Group SettingRow SectionHeader PaneIcon CheckBox AlertSheet)   # System Settings' own
        set_source_files_properties(../settings/qml/controls/${f}.qml PROPERTIES QT_RESOURCE_ALIAS ${f}.qml)
        list(APPEND PHONE_QML_FILES ../settings/qml/controls/${f}.qml)
    endforeach()
    set_source_files_properties(../quicklook/qml/RoundedClip.qml PROPERTIES QT_RESOURCE_ALIAS RoundedClip.qml)
    list(APPEND PHONE_QML_FILES ../quicklook/qml/RoundedClip.qml)
    qt_add_library(shelfphone STATIC)
    qt_add_qml_module(shelfphone URI ShelfPhone VERSION 1.0
        QML_FILES ${PHONE_QML_FILES}
        SOURCES app/client.h app/client.cpp app/firewall.h app/texts.h app/texts.cpp app/screen.h app/screen.cpp app/cameranode.h app/cameranode.cpp
                ${CMAKE_SOURCE_DIR}/shell/backend/settings.h ${CMAKE_SOURCE_DIR}/shell/backend/settings.cpp)
    target_include_directories(shelfphone PUBLIC app ${CMAKE_SOURCE_DIR}/apps/common ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/shelfkit/src)
    target_link_libraries(shelfphone PUBLIC shelfphonelink Qt6::Quick Qt6::QuickControls2 Qt6::DBus shelfkit PkgConfig::PHONE_PIPEWIRE)
    qt_add_executable(shelf-phone app/main.cpp)
    target_link_libraries(shelf-phone PRIVATE shelfphone shelfphoneplugin KF6::WindowSystem KF6::Prison Qt6::Widgets)
    shelf_shared_fonts(shelf-phone)
    install(TARGETS shelf-phone ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
    install(FILES org.shelf.phone.desktop org.shelf.messages.desktop org.shelf.phonemirroring.desktop DESTINATION ${KDE_INSTALL_APPDIR})
    # libshelfkit exports PROTECTED symbols; consumers must not use direct extern access
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        foreach(t shelfphone shelfphoneplugin shelf-phone)
            target_compile_options(${t} PRIVATE -mno-direct-extern-access)
        endforeach()
    endif()
    if(BUILD_TESTING)
        find_package(Qt6 REQUIRED COMPONENTS Test)
        find_package(Qt6 QUIET OPTIONAL_COMPONENTS Multimedia)   # Prison's scanner asks for it; only this test reads codes
        if(TARGET Qt6::Multimedia)
            find_package(KF6PrisonScanner QUIET)
        endif()
        if(TARGET KF6::PrisonScanner)
            add_executable(tst_phoneqr tests/tst_qr.cpp)
            set_target_properties(tst_phoneqr PROPERTIES AUTOMOC ON)
            target_include_directories(tst_phoneqr PRIVATE app)
            target_link_libraries(tst_phoneqr PRIVATE KF6::Prison KF6::PrisonScanner Qt6::Quick Qt6::Test)
            add_test(NAME phone-qr COMMAND tst_phoneqr)
            set_tests_properties(phone-qr PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        endif()
        add_test(NAME phone-qml-smoke COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml-smoke.sh $<TARGET_FILE:shelf-phone>)
    endif()
endif()

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_phoneprotocol tests/tst_protocol.cpp)
    target_link_libraries(tst_phoneprotocol PRIVATE shelfphonelink Qt6::Test)
    target_compile_definitions(tst_phoneprotocol PRIVATE VECTORS="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors.json")
    add_test(NAME phone-protocol COMMAND tst_phoneprotocol)

    add_executable(tst_phonefirewall tests/tst_firewall.cpp)
    set_target_properties(tst_phonefirewall PROPERTIES AUTOMOC ON)
    target_include_directories(tst_phonefirewall PRIVATE app)
    target_link_libraries(tst_phonefirewall PRIVATE Qt6::DBus Qt6::Test)
    add_test(NAME phone-firewall COMMAND tst_phonefirewall)
    set_tests_properties(phone-firewall PROPERTIES ENVIRONMENT "DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent")

    add_executable(tst_phonedoor tests/tst_door.cpp)
    add_test(NAME phone-decode-door COMMAND tst_phonedoor)
    add_test(NAME phone-decode COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_decode.py $<TARGET_FILE:shelf-phone-decode>)
    set_tests_properties(phone-decode PROPERTIES TIMEOUT 200)

    # the real service against a phone made of Python, on loopback and a private bus
    find_program(OPENSSL_EXECUTABLE openssl)
    execute_process(COMMAND ${Python3_EXECUTABLE} -c "import gi" RESULT_VARIABLE _rc OUTPUT_QUIET ERROR_QUIET)
    if(OPENSSL_EXECUTABLE AND _rc EQUAL 0)
        add_test(NAME phone-link COMMAND dbus-run-session --config-file=${CMAKE_SOURCE_DIR}/tools/dev/bare-bus.conf -- ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_link.py $<TARGET_FILE:shelf-phone-link>)
        set_tests_properties(phone-link PROPERTIES TIMEOUT 500)
    endif()
endif()
