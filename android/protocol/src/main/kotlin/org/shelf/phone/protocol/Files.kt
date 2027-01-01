package org.shelf.phone.protocol

import java.io.IOException
import java.io.InputStream
import java.security.MessageDigest

/** A file somebody offers */
class Offered(val name: String, val size: Long, val type: String)

/** An offer from the PC */
class Offer(val id: Int, val scan: Boolean, val files: List<Offered>) {
    val size get() = files.sumOf { it.size }
}

/** Where received bytes go. A file gets its name only in keep(). */
interface Sink {
    fun begin(offer: Offer, file: Int)
    fun write(data: ByteArray, from: Int, size: Int)
    fun keep()
    fun drop()
}

private fun answer(name: String, vararg fields: Pair<String, Any?>) = Message(name, mapOf(*fields))

/**
 * Receiving (docs/phone.md, Files): takes the PC's messages and pieces, says what to answer, throws Bad for what must not come.
 * No threads and no clock of its own; the caller holds one lock around it. IOException of the sink: call stop(id, "space").
 */
class FilesIn(private val sink: (Int) -> Sink) {
    private class Open(val offer: Offer) {
        var agreed = false
        var file = 0
        var at = 0L
        var told = 0L
        var hash: MessageDigest = MessageDigest.getInstance("SHA-256")
        lateinit var sink: Sink
    }

    private val open = LinkedHashMap<Int, Open>()
    private val finished = object : LinkedHashMap<Int, Message>() {
        override fun removeEldestEntry(eldest: MutableMap.MutableEntry<Int, Message>?) = size > 32
    }
    private var stray = 0L

    val waiting: List<Offer> get() = open.values.filter { !it.agreed }.map { it.offer }
    /** Offers that are on: number, file, bytes of all files so far */
    fun progress(id: Int): Triple<Offer, Int, Long>? = open[id]?.let { o -> Triple(o.offer, o.file, o.offer.files.take(o.file).sumOf { it.size } + o.at) }
    val going: List<Int> get() = open.filterValues { it.agreed }.keys.toList()

    private fun offered(m: Message): List<Message> {
        val id = m.int("id")
        val files = m.list("files").map { Offered(Names.file(it["name"] as String), it["size"] as Long, it["type"] as? String ?: "") }
        if (id % 2 != 1 || id in open || files.isEmpty()) throw Bad("offer")
        if (open.size >= Schema.limit("fileOffers")) return listOf(answer("file.stop", "id" to id, "why" to "declined"))
        open[id] = Open(Offer(id, m.text("for") == "scan", files))
        return emptyList()
    }

    /** What the person said to an offer */
    fun decide(id: Int, yes: Boolean): List<Message> {
        val o = open[id] ?: return emptyList()
        if (o.agreed) return emptyList()
        if (!yes) return stop(id, "declined")
        o.sink = sink(id)
        o.sink.begin(o.offer, 0)
        o.agreed = true
        return listOf(where(id, o))
    }

    private fun where(id: Int, o: Open) = answer("file.answer", "id" to id, "file" to o.file, "at" to o.at)

    fun stop(id: Int, why: String): List<Message> {
        open.remove(id)?.let { if (it.agreed) it.sink.drop() }
        stray = 0
        return listOf(answer("file.stop", "id" to id, "why" to why))
    }

    fun hear(m: Message): List<Message> {
        val id = m.int("id")
        if (m.name == "file.offer") return offered(m)
        if (id % 2 != 1) return emptyList()        // about an offer of ours: FilesOut's
        val o = open[id]
        when (m.name) {
            "file.stop" -> open.remove(id)?.let { if (it.agreed) it.sink.drop() }
            "file.resume" -> {
                finished[id]?.let { return listOf(it) }    // only the last word got lost
                if (o == null || !o.agreed) return stop(id, "unknown")
                o.told = o.at
                return listOf(where(id, o))
            }
            "file.end" -> if (o != null) {
                if (!o.agreed || m.int("file") != o.file || o.at != o.offer.files[o.file].size) throw Bad("end")
                if (m.text("hash") != Pairing.text(o.hash.digest())) return stop(id, "broken")
                o.sink.keep()
                val got = answer("file.got", "id" to id, "file" to o.file, "at" to o.at)
                o.file++
                o.at = 0
                o.told = 0
                o.hash = MessageDigest.getInstance("SHA-256")
                if (o.file == o.offer.files.size) {
                    open.remove(id)
                    finished[id] = got
                } else {
                    o.sink.begin(o.offer, o.file)
                }
                return listOf(got)
            }
        }
        return emptyList()
    }

    fun piece(payload: ByteArray): List<Message> {
        val head = FileHead.of(payload)
        val size = payload.size - FileHead.SIZE
        val o = open[head.offer]
        if (o == null) {                           // still on the way when it was stopped
            stray += size
            if (stray > Schema.limit("fileWindow")) throw Bad("files nobody asked for")
            return emptyList()
        }
        if (!o.agreed || head.file != o.file || head.at != o.at || o.at + size > o.offer.files[o.file].size) throw Bad("file")
        o.sink.write(payload, FileHead.SIZE, size)
        o.hash.update(payload, FileHead.SIZE, size)
        o.at += size
        if (o.at - o.told < Schema.limit("fileWindow") / 4 || o.at == o.offer.files[o.file].size) return emptyList()
        o.told = o.at
        return listOf(answer("file.got", "id" to head.offer, "file" to o.file, "at" to o.at))
    }
}

/** A file of ours to send */
interface Source {
    val name: String
    val size: Long
    val type: String
    fun open(): InputStream
    /** Still the file that was offered? */
    fun same(): Boolean
}

/**
 * Sending. next() gives the frames one after the other, or null while there is nothing to send: the line's own thread asks for them only when
 * no message waits. Thread-safe.
 */
class FilesOut(private val random: () -> Int = { (1..0x3ffffffe).random() * 2 }) {
    enum class End { Done, Declined, Timeout, Stopped, Space, Broken, Changed, Unknown }

    private class Out(val files: List<Source>) {
        var on = false
        var file = 0
        var at = 0L
        var got = 0L
        var input: InputStream? = null
        var hash: MessageDigest = MessageDigest.getInstance("SHA-256")
        var allSent = false
        fun close() { runCatching { input?.close() }; input = null }
    }

    private val open = LinkedHashMap<Int, Out>()
    var ended: (Int, End) -> Unit = { _, _ -> }

    @Synchronized fun offer(files: List<Source>, scan: Boolean = false): Pair<Int, Message> {
        var id = random()
        while (id in open) id = random()
        open[id] = Out(files)
        return id to answer("file.offer", "id" to id, "for" to if (scan) "scan" else "files", "files" to files.map { f ->
            buildMap { put("name", f.name); put("size", f.size); if (f.type.isNotEmpty()) put("type", f.type) }
        })
    }

    @get:Synchronized val resumes: List<Message> get() = open.filterValues { it.on }.keys.map { answer("file.resume", "id" to it) }
    @get:Synchronized val asking: List<Int> get() = open.filterValues { !it.on }.keys.toList()
    @get:Synchronized val busy: Boolean get() = open.isNotEmpty()

    /** Bytes the PC has confirmed, of all */
    @Synchronized fun progress(id: Int): Pair<Long, Long>? = open[id]?.let { o -> o.files.take(o.file).sumOf { it.size } + o.got to o.files.sumOf { it.size } }

    @Synchronized private fun finish(id: Int, end: End) { open.remove(id)?.let { it.close(); ended(id, end) } }

    fun stop(id: Int, end: End = End.Stopped): Message {
        finish(id, end)
        return answer("file.stop", "id" to id, "why" to if (end == End.Changed) "changed" else if (end == End.Timeout) "timeout" else "stopped")
    }

    /** The line is gone: nothing is sent until the PC says where to go on */
    @Synchronized fun pause() = open.values.forEach { if (it.on) { it.close(); it.got = it.at; it.allSent = true } }

    @Synchronized fun hear(m: Message): List<Message> {
        val id = m.int("id")
        val o = open[id] ?: return emptyList()
        when (m.name) {
            "file.stop" -> finish(id, End.entries.firstOrNull { it.name.lowercase() == m.text("why") } ?: End.Stopped)
            "file.answer" -> {
                val file = m.int("file")
                val at = m.long("at")
                if (file >= o.files.size || at > o.files[file].size) throw Bad("answer")
                o.close()
                if (!runCatching { o.files[file].same() }.getOrDefault(false)) return listOf(stop(id, End.Changed))
                o.on = true
                o.file = file
                o.at = 0
                o.got = at
                o.allSent = false
                o.hash = MessageDigest.getInstance("SHA-256")
            }
            "file.got" -> {
                if (!o.on) throw Bad("got")
                if (m.int("file") == o.file) o.got = m.long("at")
                if (m.int("file") == o.files.size - 1 && m.long("at") == o.files.last().size) finish(id, End.Done)
            }
        }
        return emptyList()
    }

    private val piece = ByteArray(Schema.limit("fileChunk"))

    @Synchronized fun next(): ByteArray? {
        for ((id, o) in open.entries.toList()) {
            if (!o.on || o.allSent) continue
            val f = o.files[o.file]
            try {
                val input = o.input ?: f.open().also { o.input = it }
                while (o.at < o.got) {             // going on after a break: the hash needs the beginning as well
                    val n = input.read(piece, 0, minOf(piece.size.toLong(), o.got - o.at).toInt())
                    if (n <= 0) throw IOException("shorter")
                    o.hash.update(piece, 0, n)
                    o.at += n
                }
                if (o.at == f.size) {
                    if (input.read() >= 0) throw IOException("longer")
                    val end = Schema.frame(Side.Phone, "file.end", mapOf("id" to id, "file" to o.file, "hash" to Pairing.text(o.hash.digest())))
                    o.close()
                    if (o.file + 1 == o.files.size) {
                        o.allSent = true
                    } else {
                        o.file++
                        o.at = 0
                        o.got = 0
                        o.hash = MessageDigest.getInstance("SHA-256")
                    }
                    return end
                }
                val room = Schema.limit("fileWindow") - (o.at - o.got)
                if (room <= 0) continue
                val n = input.read(piece, 0, minOf(piece.size.toLong(), room, f.size - o.at).toInt())
                if (n <= 0) throw IOException("shorter")
                o.hash.update(piece, 0, n)
                return FileHead.frame(id, o.file, o.at, piece, n).also { o.at += n }
            } catch (_: Exception) {               // the file is gone or another one now
                return Schema.frame(Side.Phone, "file.stop", stop(id, End.Changed).fields)
            }
        }
        return null
    }
}
