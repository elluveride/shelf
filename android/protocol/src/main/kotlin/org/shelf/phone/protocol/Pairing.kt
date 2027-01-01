package org.shelf.phone.protocol

import java.security.MessageDigest
import java.util.Base64
import javax.crypto.Mac
import javax.crypto.spec.SecretKeySpec

/** The arithmetic of docs/phone.md, Pairing */
object Pairing {
    private val tag = "shelf-phone-1".encodeToByteArray()

    fun sha(vararg parts: ByteArray): ByteArray = MessageDigest.getInstance("SHA-256").apply { parts.forEach(::update) }.digest()

    fun proof(secret: ByteArray, who: String, pc: ByteArray, phone: ByteArray): ByteArray =
        Mac.getInstance("HmacSHA256").apply { init(SecretKeySpec(secret, "HmacSHA256")); update(tag); update(who.encodeToByteArray()); update(pc) }.doFinal(phone)

    fun commitment(nonce: ByteArray, pc: ByteArray, phone: ByteArray): ByteArray = sha(tag, "commit".encodeToByteArray(), nonce, pc, phone)

    fun code(pc: ByteArray, phone: ByteArray, noncePc: ByteArray, noncePhone: ByteArray): String {
        val h = sha(tag, "code".encodeToByteArray(), pc, phone, noncePc, noncePhone)
        var n = 0L
        for (i in 0 until 8) n = (n shl 8) or (h[i].toLong() and 0xff)
        return java.lang.Long.remainderUnsigned(n, 1000000).toString().padStart(6, '0')
    }

    fun text(data: ByteArray): String = Base64.getUrlEncoder().withoutPadding().encodeToString(data)

    fun data(text: String, size: Int): ByteArray {
        val out = try { Base64.getUrlDecoder().decode(text) } catch (_: IllegalArgumentException) { throw Bad("base64") }
        if (out.size != size || text(out) != text) throw Bad("base64")
        return out
    }

    fun same(a: ByteArray, b: ByteArray): Boolean = MessageDigest.isEqual(a, b)
}

/** What a PC's QR code says */
class Link(val port: Int, val pc: ByteArray, val secret: ByteArray, val addresses: List<String>) {
    companion object {
        private val form = Regex("SHELF-PHONE:1:([1-9][0-9]{0,4}):([A-Za-z0-9_-]{43}):([A-Za-z0-9_-]{22}):([0-9.,]{7,63})")
        private val four = Regex("[0-9]{1,3}([.][0-9]{1,3}){3}")

        /** An IPv4 address of a home network */
        fun isPrivate(address: String): Boolean {
            if (!four.matches(address)) return false
            val p = address.split('.')
            if (p.any { it.toInt() > 255 || it.toInt().toString() != it }) return false
            val a = p[0].toInt()
            val b = p[1].toInt()
            return a == 10 || (a == 172 && b in 16..31) || (a == 192 && b == 168) || (a == 169 && b == 254)
        }

        /** Bad for anything else. `loopback` is for tests on the same machine only. */
        fun read(text: String, loopback: Boolean = false): Link {
            val m = form.matchEntire(text) ?: throw Bad("link")
            val (port, pc, secret, list) = m.destructured
            val addresses = list.split(',')
            if (port.toInt() > 65535 || addresses.size > 4 || !addresses.all { isPrivate(it) || (loopback && it == "127.0.0.1") }) throw Bad("link")
            return Link(port.toInt(), Pairing.data(pc, 32), Pairing.data(secret, 16), addresses)
        }
    }
}
