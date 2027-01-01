package org.shelf.phone

import android.net.Network
import org.shelf.phone.protocol.Bad
import org.shelf.phone.protocol.Frame
import org.shelf.phone.protocol.Message
import org.shelf.phone.protocol.Schema
import org.shelf.phone.protocol.Side
import java.io.DataInputStream
import java.io.EOFException
import java.net.InetSocketAddress
import java.net.Socket
import javax.net.ssl.SSLSocket

/** One TLS connection to a PC, and frames on it. Reading and writing may happen on two threads. */
class Wire(network: Network?, address: String, port: Int, pin: ByteArray?) {
    private val raw: Socket = if (network == null || address == "127.0.0.1") Socket() else network.socketFactory.createSocket()
    private val socket: SSLSocket
    private val from: DataInputStream
    var pc: ByteArray = ByteArray(0)
        private set
    val address: String = address

    init {
        try {
            raw.connect(InetSocketAddress(address, port), 4000)
            raw.tcpNoDelay = true
            raw.keepAlive = true
            raw.soTimeout = Schema.limit("seconds") * 1000
            socket = Keys.tls(pin) { pc = it }.socketFactory.createSocket(raw, address, port, true) as SSLSocket
            socket.enabledProtocols = arrayOf("TLSv1.3")
            socket.startHandshake()
            if (pc.size != 32) throw Bad("no certificate")
            from = DataInputStream(socket.inputStream.buffered(65536))
        } catch (e: Exception) {
            runCatching { raw.close() }
            throw e
        }
    }

    var patience: Int
        get() = socket.soTimeout
        set(ms) { socket.soTimeout = ms }

    fun write(frame: ByteArray) = socket.outputStream.write(frame)
    fun say(name: String, vararg fields: Pair<String, Any?>) = write(Schema.frame(Side.Phone, name, mapOf(*fields)))
    fun read(limit: Int = Schema.limit("frame")): Frame = Frame.read(from, limit)

    /** Waits for one message while nobody is paired yet; Refused when the PC says no */
    fun want(name: String): Message {
        while (true) {
            val f = read()
            if (f.kind != Frame.JSON) throw Bad("frame")
            val m = Schema.check(Side.Pc, f.payload) ?: continue
            if (m.name == name) return m
            if (m.name == "bye") throw Refused(m.text("why"))
            if (m.name == "pair.no") throw Refused("declined")
        }
    }

    fun hello(name: String): Message {
        say("hello", "v" to Schema.version, "name" to name, "app" to BuildConfig.VERSION_NAME)
        return want("hello")
    }

    fun close() { runCatching { raw.close() } }
    val closed get() = raw.isClosed
}

/** The PC said goodbye, and why */
class Refused(val why: String) : EOFException(why)
