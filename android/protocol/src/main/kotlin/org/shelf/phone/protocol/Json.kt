package org.shelf.phone.protocol

import java.nio.ByteBuffer
import java.nio.charset.CharacterCodingException
import java.nio.charset.CodingErrorAction

/** Something the other side must not say. Whoever catches it hangs up. */
class Bad(why: String) : Exception(why)

/** Strict JSON and nothing more: Android's own reader takes single quotes, comments and half sentences. Numbers become Double. */
object Json {
    fun read(bytes: ByteArray, depth: Int): Any? {
        val text = try {
            Charsets.UTF_8.newDecoder().onMalformedInput(CodingErrorAction.REPORT).onUnmappableCharacter(CodingErrorAction.REPORT).decode(ByteBuffer.wrap(bytes)).toString()
        } catch (_: CharacterCodingException) {
            throw Bad("not UTF-8")
        }
        return Reader(text, depth).whole()
    }

    private val number = Regex("-?(0|[1-9][0-9]*)([.][0-9]+)?([eE][+-]?[0-9]+)?")

    private class Reader(val s: String, val most: Int) {
        var at = 0

        fun whole(): Any? {
            val v = value(0)
            space()
            if (at != s.length) bad()
            return v
        }

        fun bad(): Nothing = throw Bad("not JSON")
        fun space() { while (at < s.length && s[at] in " \t\r\n") at++ }
        fun next(c: Char): Boolean { space(); return (at < s.length && s[at] == c).also { if (it) at++ } }
        fun word(w: String, v: Any?): Any? { if (!s.startsWith(w, at)) bad(); at += w.length; return v }

        fun value(level: Int): Any? {
            space()
            if (at >= s.length) bad()
            return when (s[at]) {
                '{' -> {
                    if (level >= most) throw Bad("too deep")
                    at++
                    val out = LinkedHashMap<String, Any?>()
                    if (next('}')) return out
                    do {
                        space()
                        if (at >= s.length || s[at] != '"') bad()
                        val key = text()
                        if (!next(':')) bad()
                        out[key] = value(level + 1)
                    } while (next(','))
                    if (!next('}')) bad()
                    out
                }
                '[' -> {
                    if (level >= most) throw Bad("too deep")
                    at++
                    val out = ArrayList<Any?>()
                    if (next(']')) return out
                    do out += value(level + 1) while (next(','))
                    if (!next(']')) bad()
                    out
                }
                '"' -> text()
                't' -> word("true", true)
                'f' -> word("false", false)
                'n' -> word("null", null)
                else -> {
                    val m = number.matchAt(s, at) ?: bad()
                    at = m.range.last + 1
                    m.value.toDouble()
                }
            }
        }

        fun text(): String {
            at++
            val out = StringBuilder()
            while (true) {
                if (at >= s.length) bad()
                when (val c = s[at++]) {
                    '"' -> return out.toString()
                    '\\' -> {
                        if (at >= s.length) bad()
                        when (val e = s[at++]) {
                            '"', '\\', '/' -> out.append(e)
                            'b' -> out.append('\b')
                            'f' -> out.append('\u000c')
                            'n' -> out.append('\n')
                            'r' -> out.append('\r')
                            't' -> out.append('\t')
                            'u' -> {
                                val hex = s.substring(at, minOf(at + 4, s.length))
                                if (hex.length < 4 || !hex.all { it in '0'..'9' || it in 'a'..'f' || it in 'A'..'F' }) bad()
                                out.append(hex.toInt(16).toChar())
                                at += 4
                            }
                            else -> bad()
                        }
                    }
                    else -> if (c < ' ') bad() else out.append(c)
                }
            }
        }
    }

    fun write(v: Any?): String = StringBuilder().also { write(v, it) }.toString()

    private fun write(v: Any?, out: StringBuilder) {
        when (v) {
            null -> out.append("null")
            is Boolean, is Int, is Long -> out.append(v.toString())
            is Double -> out.append(if (v == Math.rint(v) && Math.abs(v) <= 9007199254740992.0) v.toLong().toString() else v.toString())
            is String -> {
                out.append('"')
                for ((i, c) in v.withIndex()) when {
                    c == '"' || c == '\\' -> out.append('\\').append(c)
                    c < ' ' || alone(v, i) -> out.append("\\u%04x".format(c.code))
                    else -> out.append(c)
                }
                out.append('"')
            }
            is Map<*, *> -> {
                out.append('{')
                v.entries.forEachIndexed { i, (k, x) -> if (i > 0) out.append(','); write(k as String, out); out.append(':'); write(x, out) }
                out.append('}')
            }
            is List<*> -> {
                out.append('[')
                v.forEachIndexed { i, x -> if (i > 0) out.append(','); write(x, out) }
                out.append(']')
            }
            else -> throw IllegalArgumentException(v.javaClass.name)
        }
    }

    /** Half of a surrogate pair: UTF-8 has no way to write it */
    internal fun alone(s: String, i: Int): Boolean = when {
        s[i].isHighSurrogate() -> i + 1 >= s.length || !s[i + 1].isLowSurrogate()
        s[i].isLowSurrogate() -> i == 0 || !s[i - 1].isHighSurrogate()
        else -> false
    }
}
