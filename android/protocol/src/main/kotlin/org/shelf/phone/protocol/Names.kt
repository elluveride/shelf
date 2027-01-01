package org.shelf.phone.protocol

/** Names and addresses from the other side are hostile: the same rules as safe_name and good_page in tools/dev/fakephone.py */
object Names {
    private fun hidden(c: Int) = c < 0x20 || c in 0x7f..0x9f || c == 0xad || c == 0x61c || c == 0x180e || c in 0x200b..0x200f || c in 0x2028..0x202e || c in 0x2060..0x206f ||
        c == 0xfeff || c in 0xfff9..0xfffb || c in 0xd800..0xdfff

    private fun clean(s: String) = buildString { s.codePoints().forEach { if (!hidden(it)) appendCodePoint(it) } }

    /** What a received file may be called: one name, no folder, not hidden */
    fun file(name: String): String {
        val n = clean(name.substring(maxOf(name.lastIndexOf('/'), name.lastIndexOf('\\')) + 1)).replace(':', '-').trim(' ').trimStart('.', ' ').trimEnd('.', ' ')
        if (n.isEmpty()) return "file"
        val dot = n.lastIndexOf('.')
        var stem = n
        var end = ""
        if (dot > 0 && n.substring(dot + 1).encodeToByteArray().size <= 16) {
            stem = n.substring(0, dot)
            end = n.substring(dot)
        }
        while ((stem + end).encodeToByteArray().size > 200) stem = stem.substring(0, stem.offsetByCodePoints(stem.length, -1))
        return stem + end
    }

    /** A name or title in one line, without characters that turn or hide text */
    fun line(s: String): String = buildString {
        s.codePoints().forEach { if (it < 0x20 || it == 0x2028 || it == 0x2029) append(' ') else if (!hidden(it)) appendCodePoint(it) }
    }.replace(Regex(" +"), " ").trim()

    private val page = Regex("[hH][tT][tT][pP][sS]?://([A-Za-z0-9.-]{1,253}|\\[[0-9A-Fa-f:.]{2,45}])(:[0-9]{1,5})?([/?#][!#-;=?-\\[\\]_a-z~]*)?")

    /** A web address that may be offered to open */
    fun isPage(url: String): Boolean = url.length <= 2048 && page.matches(url)
}
