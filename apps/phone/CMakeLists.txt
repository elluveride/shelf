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
    src/service.h src/service.cpp)
qt_add_resources(shelfphonelink "phone_protocol" PREFIX /phone FILES protocol.json)
target_include_directories(shelfphonelink PUBLIC src)
target_link_libraries(shelfphonelink PUBLIC Qt6::Core Qt6::Network Qt6::DBus Qt6::Gui PRIVATE OpenSSL::Crypto)

qt_add_executable(shelf-phone-link src/servicemain.cpp)
target_link_libraries(shelf-phone-link PRIVATE shelfphonelink)
install(TARGETS shelf-phone-link DESTINATION ${KDE_INSTALL_LIBDIR})

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(tst_phoneprotocol tests/tst_protocol.cpp)
    target_link_libraries(tst_phoneprotocol PRIVATE shelfphonelink Qt6::Test)
    target_compile_definitions(tst_phoneprotocol PRIVATE VECTORS="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors.json")
    add_test(NAME phone-protocol COMMAND tst_phoneprotocol)

    # the real service against a phone made of Python, on loopback and a private bus
    find_program(OPENSSL_EXECUTABLE openssl)
    execute_process(COMMAND ${Python3_EXECUTABLE} -c "import dbus, gi" RESULT_VARIABLE _rc OUTPUT_QUIET ERROR_QUIET)
    if(OPENSSL_EXECUTABLE AND _rc EQUAL 0)
        add_test(NAME phone-link COMMAND dbus-run-session -- ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_link.py $<TARGET_FILE:shelf-phone-link>)
        set_tests_properties(phone-link PROPERTIES TIMEOUT 240)
    endif()
endif()
