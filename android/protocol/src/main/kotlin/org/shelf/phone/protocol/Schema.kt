package org.shelf.phone.protocol

/** One message after the check: only fields the schema knows, each within its limit */
class Message(val name: String, val fields: Map<String, Any?>) {
    fun text(key: String): String = fields[key] as? String ?: ""
    fun textOrNull(key: String): String? = fields[key] as? String
    fun long(key: String): Long = (fields[key] as? Number)?.toLong() ?: 0
    fun int(key: String): Int = long(key).toInt()
    fun yes(key: String): Boolean = fields[key] == true
    fun has(key: String): Boolean = key in fields
    @Suppress("UNCHECKED_CAST")
    fun list(key: String): List<Map<String, Any?>> = fields[key] as? List<Map<String, Any?>> ?: emptyList()
    fun words(key: String): List<String> = (fields[key] as? List<*>)?.filterIsInstance<String>() ?: emptyList()
}

enum class Side(val key: String) { Phone("phone"), Pc("pc") }

/** apps/phone/protocol.json, the one schema both sides and the tests read */
@Suppress("UNCHECKED_CAST")
object Schema {
    private val spec = Json.read(Schema::class.java.getResourceAsStream("/protocol.json")!!.use { it.readBytes() }, 16) as Map<String, Any?>
    private val shapes = spec["shapes"] as Map<String, Any?>
    private val says = Side.entries.associateWith { spec[it.key] as Map<String, Map<String, String>> }
    private val limits = spec["limits"] as Map<String, Any?>

    val version = (spec["version"] as Double).toInt()
    val port = (spec["port"] as Double).toInt()
    /** What a phone can name in state.can */
    val abilities: Set<String> = ((spec["can"] as Map<String, Any?>)["phone"] as Map<String, String>).keys

    /** Confirmations, which have a limit of their own */
    val acks: Set<String> = (spec["acks"] as List<String>).toSet()

    fun limit(name: String): Int = (limits[name] as Double).toInt()

    /** The message; null for one nobody knows here; Bad for a broken one */
    fun check(side: Side, payload: ByteArray): Message? {
        val o = Json.read(payload, limit("depth")) as? Map<String, Any?> ?: throw Bad("no object")
        val name = o["t"] as? String ?: throw Bad("no name")
        val may = says.getValue(side)[name] ?: return null
        return Message(name, fields(may, o))
    }

    private fun fields(may: Map<String, String>, o: Map<String, Any?>): Map<String, Any?> {
        val out = LinkedHashMap<String, Any?>()
        for ((key, kind) in may) {
            if (key in o) out[key] = value(kind.removeSuffix("?"), o[key])
            else if (!kind.endsWith("?")) throw Bad("missing $key")
        }
        return out
    }

    private fun value(kind: String, v: Any?): Any? {
        val star = kind.indexOf('*')
        if (star > 0) {
            if (v !is List<*> || v.size > kind.substring(0, star).toInt()) throw Bad("list")
            val inner = kind.substring(star + 1)
            val shape = shapes[inner] as? Map<String, String> ?: return v.map { value(inner, it) }
            return v.map { fields(shape, it as? Map<String, Any?> ?: throw Bad("object")) }
        }
        if (kind == "b") return v as? Boolean ?: throw Bad("yes or no")
        range(kind)?.let { (low, high) ->
            if (v !is Double || v < low || v > high || v != Math.rint(v)) throw Bad("number")
            return v.toLong()
        }
        longest(kind)?.let { if (v !is String || v.length > it) throw Bad("text"); return v }
        if (v !is String || v !in kind.split('|')) throw Bad("word")
        return v
    }

    private fun range(kind: String): Pair<Double, Double>? = when {
        kind == "t" -> 0.0 to 9007199254740992.0
        kind.length > 1 && kind[0] == 'i' && kind[1].isDigit() -> kind.substring(1).split('-').let { it[0].toDouble() to it[1].toDouble() }
        else -> null
    }

    private fun longest(kind: String): Int? = if (kind.length > 1 && kind[0] == 's' && kind[1].isDigit()) kind.substring(1).toInt() else null

    /** A message of our own as a frame. Too long texts are cut and numbers kept in their range, so that the other side never has a reason to hang up. */
    fun frame(side: Side, name: String, fields: Map<String, Any?> = emptyMap()): ByteArray {
        val may = says.getValue(side)[name] ?: throw IllegalArgumentException(name)
        return Frame.of(Json.write(mapOf("t" to name) + fit(may, fields)).encodeToByteArray(), Frame.JSON)
    }

    private fun fit(may: Map<String, String>, o: Map<String, Any?>): Map<String, Any?> = buildMap {
        for ((key, kind) in may) {
            val v = o[key]
            if (v != null) put(key, fitValue(kind.removeSuffix("?"), v))
            else require(kind.endsWith("?")) { "missing $key" }
        }
    }

    private fun fitValue(kind: String, v: Any): Any {
        val star = kind.indexOf('*')
        if (star > 0) {
            val inner = kind.substring(star + 1)
            val shape = shapes[inner] as? Map<String, String>
            return (v as List<*>).take(kind.substring(0, star).toInt()).map { if (shape != null) fit(shape, it as Map<String, Any?>) else fitValue(inner, it!!) }
        }
        range(kind)?.let { (low, high) -> return (v as Number).toDouble().coerceIn(low, high).toLong() }
        longest(kind)?.let { return cut(v as String, it) }
        return v
    }

    /** At most n UTF-16 units, without half a character at the end */
    fun cut(s: String, n: Int): String = if (s.length <= n) s else s.substring(0, if (n > 0 && s[n - 1].isHighSurrogate()) n - 1 else n)
}
