# Spotlight's dictionary (data/dictionary/README.md): from the release kept in the repository, no network
set(SHELF_DICT_DIR ${CMAKE_BINARY_DIR}/generated/dictionary)
add_custom_command(
    OUTPUT ${SHELF_DICT_DIR}/english.dict ${SHELF_DICT_DIR}/LICENSE.txt
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen-dictionary.py --out ${SHELF_DICT_DIR}
    DEPENDS ${CMAKE_SOURCE_DIR}/tools/gen-dictionary.py ${CMAKE_CURRENT_SOURCE_DIR}/dictionary/english-wordnet-2026-plus-json.zip
            ${CMAKE_CURRENT_SOURCE_DIR}/dictionary/LICENSE.md ${CMAKE_CURRENT_SOURCE_DIR}/dictionary/WNDB_License.txt
    COMMENT "Building Spotlight's dictionary" VERBATIM)
add_custom_target(shelf_dictionary ALL DEPENDS ${SHELF_DICT_DIR}/english.dict)
install(FILES ${SHELF_DICT_DIR}/english.dict ${SHELF_DICT_DIR}/LICENSE.txt DESTINATION ${KDE_INSTALL_DATADIR}/shelf/dictionary)

# The Emoji & Symbols viewer's names and keywords (data/emoji/README.md)
install(FILES emoji/emoji.tsv emoji/LICENSE.txt DESTINATION ${KDE_INSTALL_DATADIR}/shelf/emoji)

# A checkout without Apple's files (docs/icons.md) brings Shelf's own wallpapers, sounds, account pictures and pointers
if(NOT EXISTS ${CMAKE_SOURCE_DIR}/apple-assets/icons/pack)
    set(SHELF_OWN_DIR ${CMAKE_BINARY_DIR}/share/shelf/own)   # next to build/bin, where dev builds look (shell/backend/ownart.h)
    file(GLOB SHELF_OWN_PICTURES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/pictures/*.svg)
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/shelf-own.stamp
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/placeholders.py --own ${SHELF_OWN_DIR}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${SHELF_OWN_DIR}/pictures
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SHELF_OWN_PICTURES} ${SHELF_OWN_DIR}/pictures
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen-cursors.py ${CMAKE_BINARY_DIR}/generated/pointers/Shelf
        COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/shelf-own.stamp
        DEPENDS ${CMAKE_SOURCE_DIR}/tools/placeholders.py ${CMAKE_SOURCE_DIR}/tools/gen-cursors.py ${SHELF_OWN_PICTURES}
        COMMENT "Drawing Shelf's own wallpapers, sounds and pointers" VERBATIM)
    add_custom_target(shelf-own-art ALL DEPENDS ${CMAKE_BINARY_DIR}/shelf-own.stamp)
    install(DIRECTORY ${SHELF_OWN_DIR}/ DESTINATION ${KDE_INSTALL_DATADIR}/shelf/own)
    install(DIRECTORY ${CMAKE_BINARY_DIR}/generated/pointers/Shelf DESTINATION ${KDE_INSTALL_DATADIR}/icons)
endif()
