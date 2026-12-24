#pragma once
#include <cstddef>

// Opens fonts the cheap way. Every render thread has its own FreeType and opens the same few SF Pro faces again, and
// FreeType's CFF driver copies the font's glyph names into each face: 1.3 of the 1.8 MB one costs, 50 faces once every
// panel was open. Shelf never looks a glyph up by name. So sharedfonts.cpp puts its own FT_New_Face in front of
// FreeType's (the executable's symbol wins): one mapping of the file for all threads, in which the table of names is
// empty. Outlines, metrics and tables stay what they were (tst_sharedfonts compares them); a file it doesn't
// understand goes to FreeType's own FT_New_Face, and SHELF_SHARED_FONTS=0 (or SHELF_MEMORY_SAVERS=0) sends all of them there.
namespace SharedFonts
{
// Empties the CFF string INDEX of an OpenType font that is mapped at `font` (private, writable, whole file `fd`), in place
// and without copying: the subroutines behind it are mapped again a whole number of pages lower. Nothing else moves.
// False (and nothing changed) if there is none worth it or the font isn't laid out as expected.
bool dropGlyphNames(unsigned char *font, std::size_t size, int fd);
}
