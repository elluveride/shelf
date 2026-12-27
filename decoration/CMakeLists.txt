find_package(KDecoration3 REQUIRED)
find_package(KF6 REQUIRED COMPONENTS CoreAddons I18n)

add_library(shelfdecoration MODULE shelfdecoration.cpp)
add_dependencies(shelfdecoration shelf_tokens)
target_include_directories(shelfdecoration PRIVATE ${SHELF_GEN_DIR}/cpp ${CMAKE_SOURCE_DIR}/shelfkit/src)
target_link_libraries(shelfdecoration PRIVATE KDecoration3::KDecoration KF6::CoreAddons KF6::I18n Qt6::Gui Qt6::DBus)
set_target_properties(shelfdecoration PROPERTIES OUTPUT_NAME org.shelf.decoration PREFIX "")
install(TARGETS shelfdecoration DESTINATION ${KDE_INSTALL_PLUGINDIR}/org.kde.kdecoration3)
