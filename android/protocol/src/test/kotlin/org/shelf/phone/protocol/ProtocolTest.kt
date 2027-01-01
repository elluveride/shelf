package org.shelf.phone.protocol

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.EOFException
import java.io.IOException
import java.util.Random

/** The same cases as the PC's side and the phone made of Python: apps/phone/tests/vectors.json */
@Suppress("UNCHECKED_CAST")
class ProtocolTest {
    private val v = Json.read(javaClass.getResourceAsStream("/vectors.json")!!.readBytes(), 16) as Map<String, Any?>
    private fun cases(name: String) = (v[name] as List<Map<String, Any?>>).also { assertTrue(it.isNotEmpty()) }
    private fun hex(s: Any?) = (s as String).chunked(2).map { it.toInt(16).toByte() }.toByteArray()
    private fun bad(what: String, run: () -> Unit) { try { run() } catch (_: Bad) { return }; fail("taken: $what") }
    private fun plain(x: Any?): Any? = when (x) {
        is Number -> x.toLong()
        is Map<*, *> -> x.mapValues { plain(it.value) }
        is List<*> -> x.map(::plain)
        else -> x
    }

    @Test fun pairing() {
        val p = v["pairing"] as Map<String, Any?>
        val pc = hex(p["pc"]); val phone = hex(p["phone"]); val secret = hex(p["secret"]); val n1 = hex(p["noncePc"]); val n2 = hex(p["noncePhone"])
        assertEquals(p["proofPhone"], Pairing.text(Pairing.proof(secret, "phone", pc, phone)))
        assertEquals(p["proofPc"], Pairing.text(Pairing.proof(secret, "pc", pc, phone)))
        assertEquals(p["commit"], Pairing.text(Pairing.commitment(n1, pc, phone)))
        assertEquals(p["code"], Pairing.code(pc, phone, n1, n2))
    }

    @Test fun links() = cases("links").forEach { c ->
        val text = c["text"] as String
        if ("port" in c) {
            val l = Link.read(text)
            assertEquals(plain(c["port"]), l.port.toLong())
            assertEquals(c["addresses"], l.addresses)
        } else bad(text) { Link.read(text) }
    }

    @Test fun messages() = cases("messages").forEach { c ->
        val side = if (c["side"] == "phone") Side.Phone else Side.Pc
        val raw = hex(c["hex"])
        when (c["result"]) {
            "bad" -> bad("${c["about"]} ${raw.decodeToString().take(200)}") { Schema.check(side, raw) }
            "unknown" -> assertNull(Schema.check(side, raw))
            else -> {
                val m = Schema.check(side, raw)
                assertNotNull(raw.decodeToString().take(200), m)
                assertEquals(plain(c["message"]), mapOf("t" to m!!.name) + (plain(m.fields) as Map<String, Any?>))
                // and what we write of it is read as the same again
                val frame = Schema.frame(side, m.name, m.fields)
                assertEquals(plain(m.fields), plain(Schema.check(side, frame.copyOfRange(5, frame.size))!!.fields))
            }
        }
    }

    @Test fun frames() = cases("frames").forEach { c ->
        val read = { Frame.read(ByteArrayInputStream(hex(c["hex"])), (c["limit"] as Double).toInt()) }
        when (c["needs"]) {
            "more" -> try { read(); fail() } catch (_: EOFException) { }
            "end" -> bad(c["hex"] as String) { read() }
            else -> read().let { assertEquals(plain(c["kind"]), it.kind.toLong()); assertArrayEquals(hex(c["payload"]), it.payload) }
        }
    }

    @Test fun heads() {
        cases("heads").forEach { c ->
            val raw = hex(c["payload"])
            val read: () -> Map<String, Long> = {
                when ((c["kind"] as Double).toInt()) {
                    3 -> FileHead.of(raw).let { mapOf("offer" to it.offer.toLong(), "file" to it.file.toLong(), "at" to it.at) }
                    2 -> VideoHead.of(raw).let { mapOf("video" to it.video.toLong(), "picture" to it.picture, "flags" to it.flags.toLong(), "ms" to it.ms) }
                    else -> throw Bad("kind")
                }
            }
            if ("head" in c) assertEquals(plain(c["head"]), read()) else bad(c["payload"] as String) { read() }
        }
        assertArrayEquals(hex("0000000200010000000200000000616263"), FileHead.frame(2, 1, 1L shl 33, "abc".encodeToByteArray(), 3).copyOfRange(5, 22))
        val pieces = VideoHead.frames(5, 9, VideoHead.KEY, 40, ByteArray(70000))
        assertEquals(listOf(1, 1, 5), pieces.map { VideoHead.of(it.copyOfRange(5, it.size)).flags })
    }

    @Test fun names() = cases("names").forEach { assertEquals(it["out"], Names.file(it["in"] as String)) }

    @Test fun pages() = cases("pages").forEach { assertEquals(it["url"] as String, it["ok"], Names.isPage(it["url"] as String)) }

    private class Memory(val done: MutableList<Pair<String, ByteArray>>) : Sink {
        private var name = ""
        private var out = java.io.ByteArrayOutputStream()
        override fun begin(offer: Offer, file: Int) { name = offer.files[file].name; out = java.io.ByteArrayOutputStream() }
        override fun write(data: ByteArray, from: Int, size: Int) = out.write(data, from, size)
        override fun keep() { done += name to out.toByteArray() }
        override fun drop() { out = java.io.ByteArrayOutputStream() }
    }

    @Test fun receiving() = cases("transfers").filter { it["me"] == "phone" }.forEach { c ->
        val done = mutableListOf<Pair<String, ByteArray>>()
        val files = FilesIn { Memory(done) }
        for (s in c["steps"] as List<Map<String, Any?>>) {
            val play: () -> List<Message> = {
                when {
                    "message" in s -> files.hear(Schema.check(Side.Pc, Json.write(s["message"]).encodeToByteArray())!!)
                    "yes" in s -> files.decide((s["yes"] as Double).toInt(), true)
                    "no" in s -> files.decide((s["no"] as Double).toInt(), false)
                    else -> (s["piece"] as List<Double>).let { (offer, file, at, size) ->
                        files.piece(FileHead.frame(offer.toInt(), file.toInt(), at.toLong(), ByteArray(size.toInt()) { 97 }, size.toInt()).let { it.copyOfRange(5, it.size) })
                    }
                }
            }
            if (s["bad"] == true) bad(c["about"] as String) { play() }
            else assertEquals(c["about"] as String, plain(s["answers"]), play().map { mapOf("t" to it.name) + (plain(it.fields) as Map<String, Any?>) })
        }
        assertEquals(c["about"] as String, plain(c["done"]), done.map { mapOf("name" to it.first, "size" to it.second.size.toLong()) })
    }

    private class Bytes(override val name: String, var data: ByteArray) : Source {
        private val was = data
        override val size = data.size.toLong()
        override val type = ""
        override fun open() = ByteArrayInputStream(data)
        override fun same() = data === was
    }

    /** A receiver like the PC's: the phone's numbers are even, so FilesIn can't be used */
    private class Pc(val files: List<ByteArray>) {
        var file = 0
        var at = 0
        var got = 0
        val out = files.map { java.io.ByteArrayOutputStream() }

        fun take(frame: ByteArray): Message? {
            val payload = frame.copyOfRange(5, frame.size)
            if (frame[4].toInt() == Frame.FILE) {
                val h = FileHead.of(payload)
                assertEquals(file, h.file); assertEquals(at.toLong(), h.at)
                out[file].write(payload, FileHead.SIZE, payload.size - FileHead.SIZE)
                at += payload.size - FileHead.SIZE
                assertTrue("window", at - got <= Schema.limit("fileWindow"))
                if (at - got < 262144 || at == files[file].size) return null
                got = at
                return Message("file.got", mapOf("id" to h.offer, "file" to file, "at" to at))
            }
            val m = Schema.check(Side.Phone, payload)!!
            if (m.name != "file.end") return null
            assertEquals(Pairing.text(Pairing.sha(out[file].toByteArray())), m.text("hash"))
            return Message("file.got", mapOf("id" to m.int("id"), "file" to file, "at" to at)).also { file++; at = 0; got = 0 }
        }
    }

    @Test fun sending() {
        val data = listOf(ByteArray(3000000).also { Random(1).nextBytes(it) }, ByteArray(0), ByteArray(40000) { 7 })
        val out = FilesOut()
        var end: FilesOut.End? = null
        out.ended = { _, e -> end = e }
        val (id, offer) = out.offer(data.mapIndexed { i, d -> Bytes("$i", d) })
        assertEquals(0, id % 2)
        Schema.check(Side.Phone, Schema.frame(Side.Phone, offer.name, offer.fields).let { it.copyOfRange(5, it.size) })
        assertNull("nothing before the answer", out.next())
        out.hear(Message("file.answer", mapOf("id" to id, "file" to 0, "at" to 0)))
        val pc = Pc(data)
        // without confirmation it stops at the window
        val held = mutableListOf<Message>()
        while (true) { val f = out.next() ?: break; pc.take(f)?.let(held::add) ; pc.got = pc.at - 1 }
        assertEquals(Schema.limit("fileWindow"), pc.at)
        out.hear(Message("file.got", mapOf("id" to id, "file" to 0, "at" to pc.at)))
        pc.got = pc.at
        // the line breaks; what was on the way is lost
        repeat(5) { out.next() }
        out.pause()
        assertNull(out.next())
        assertEquals(listOf("file.resume"), out.resumes.map { it.name })
        out.hear(Message("file.answer", mapOf("id" to id, "file" to 0, "at" to pc.at)))
        while (end == null) { pc.take(out.next()!!)?.let { out.hear(it) } }
        assertEquals(FilesOut.End.Done, end)
        data.forEachIndexed { i, d -> assertArrayEquals(d, pc.out[i].toByteArray()) }
        assertFalse(out.busy)
    }

    @Test fun sendingWhatChanged() {
        val file = Bytes("a", ByteArray(10))
        val out = FilesOut()
        var end: FilesOut.End? = null
        out.ended = { _, e -> end = e }
        val (id, _) = out.offer(listOf(file))
        file.data = ByteArray(11)
        assertEquals("changed", out.hear(Message("file.answer", mapOf("id" to id, "file" to 0, "at" to 0))).single().text("why"))
        assertEquals(FilesOut.End.Changed, end)
        bad("a place behind the end") { val (i, _) = out.offer(listOf(Bytes("b", ByteArray(3)))); out.hear(Message("file.answer", mapOf("id" to i, "file" to 0, "at" to 4))) }
    }

    @Test fun aFullDiskStops() {
        val files = FilesIn { object : Sink {
            override fun begin(offer: Offer, file: Int) = Unit
            override fun write(data: ByteArray, from: Int, size: Int) = throw IOException("full")
            override fun keep() = Unit
            override fun drop() = Unit
        } }
        files.hear(Message("file.offer", mapOf("id" to 1, "for" to "files", "files" to listOf(mapOf("name" to "a", "size" to 5L)))))
        files.decide(1, true)
        try { files.piece(FileHead.frame(1, 0, 0, ByteArray(5), 5).let { it.copyOfRange(5, it.size) }); fail() } catch (_: IOException) { }
        assertEquals("space", files.stop(1, "space").single().text("why"))
        assertTrue(files.going.isEmpty())
    }

    @Test fun tooManyMessages() {
        var now = 0L
        val p = Patience(20, 200) { now }
        assertEquals(200, (1..500).count { p.one() })
        now += 400_000_000_000L
        assertTrue(p.one())
    }

    /** Broken on purpose, thousands of times: either it is understood or it is Bad, and nothing else ever comes out */
    @Test fun noise() {
        val r = Random(4)
        val good = cases("messages").map { hex(it["hex"]) }
        repeat(20000) {
            val m = good[r.nextInt(good.size)].copyOf()
            if (m.isEmpty()) return@repeat
            repeat(1 + r.nextInt(4)) { m[r.nextInt(m.size)] = r.nextInt(256).toByte() }
            for (side in Side.entries) try { Schema.check(side, m.copyOf(1 + r.nextInt(m.size))); Schema.check(side, m) } catch (_: Bad) { }
            try { FileHead.of(m) } catch (_: Bad) { }
            try { VideoHead.of(m) } catch (_: Bad) { }
        }
        bad("a tower") { Schema.check(Side.Pc, ("[".repeat(200000)).encodeToByteArray()) }
    }

    @Test fun ownMessagesAreCutToFit() {
        val f = Schema.frame(Side.Phone, "note", mapOf("key" to "k", "pkg" to "p", "app" to "a", "title" to "🥖".repeat(200), "text" to "\ud83e", "when" to -5, "reply" to true))
        val m = Schema.check(Side.Phone, f.copyOfRange(5, f.size))!!
        assertEquals(256, m.text("title").length)
        assertEquals(0, m.long("when"))
    }
}
