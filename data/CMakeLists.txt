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
