package org.shelf.phone

import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.util.Log
import org.shelf.phone.protocol.Bad
import org.shelf.phone.protocol.Frame
import org.shelf.phone.protocol.Patience
import org.shelf.phone.protocol.Schema
import org.shelf.phone.protocol.Side
import java.util.ArrayDeque
import kotlin.concurrent.thread

/**
 * Keeps the connection to the paired PC: looks for it, talks, and looks again. What is to be sent waits in three places, and the writer takes
 * messages first, then pictures, then a piece of a file.
 */
class Line(private val hub: Hub) {
    private val lock = Object()
    private var wanted = false
    private var woken = false
    private var nudged = false
    private var wire: Wire? = null
    private var handed: Wire? = null
    private val messages = ArrayDeque<ByteArray>()
    private val acks = ArrayDeque<ByteArray>()
    /** Whole pictures, each in its pieces: one that has begun is always finished */
    private val pictures = ArrayDeque<List<ByteArray>>()
    private val rest = ArrayDeque<ByteArray>()
    private var piece: ByteArray? = null
    private val cm = hub.app.getSystemService(ConnectivityManager::class.java)
    @Volatile var network: Network? = null
        private set
    private var loop: Thread? = null

    private val watch = object : ConnectivityManager.NetworkCallback() {
        override fun onAvailable(n: Network) { network = n; wake() }
        override fun onLost(n: Network) { if (network == n) { network = null; synchronized(lock) { wire }?.close() } }
    }

    init {
        // the home network, also one without internet, and also while mobile data is what the phone prefers
        cm.registerNetworkCallback(NetworkRequest.Builder().addTransportType(NetworkCapabilities.TRANSPORT_WIFI).addTransportType(NetworkCapabilities.TRANSPORT_ETHERNET)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET).build(), watch)
    }

    fun start() = synchronized(lock) {
        wanted = true
        if (loop == null) loop = thread(name = "line") { run() }
        wake()
    }

    fun stop() = synchronized(lock) { wanted = false; wire?.close(); wake() }

    /** Try again now: the network has changed, or somebody has opened the app */
    fun wake() = synchronized(lock) { woken = true; lock.notifyAll() }

    /** A connection that has just been used for pairing goes on as the line */
    fun take(w: Wire) { synchronized(lock) { handed = w; wire?.close() }; start() }

    /** False without a connection, or when the PC doesn't read any more */
    fun send(frame: ByteArray, ack: Boolean = false): Boolean = synchronized(lock) {
        if (wire == null || messages.size > 1000) return false
        (if (ack) acks else messages) += frame
        lock.notifyAll()
        true
    }

    fun picture(frames: List<ByteArray>) = synchronized(lock) { if (wire != null) { pictures.add(frames); lock.notifyAll() } }
    fun dropPictures() = synchronized(lock) { pictures.clear() }
    /** There may be a piece of a file to send */
    fun nudge() = synchronized(lock) { nudged = true; lock.notifyAll() }

    private fun run() {
        var tries = 0
        while (true) {
            val w = synchronized(lock) {
                if (!wanted) { loop = null; return }
                woken = false
                handed.also { handed = null }
            } ?: dial()
            if (w != null) {
                tries = 0
                talk(w)
                continue
            }
            synchronized(lock) {
                if (wanted && !woken) lock.wait(longArrayOf(1000, 3000, 8000, 20000, 60000, 180000)[minOf(tries++, 5)])
                if (woken) tries = 0
            }
        }
    }

    private fun dial(): Wire? {
        val pc = hub.settings.pc ?: run { stop(); return null }
        for (address in pc.addresses) {
            try {
                val w = Wire(network, address, pc.port, pc.hash)
                try {
                    val hello = w.hello(hub.name)
                    if (!hello.yes("paired")) throw Refused("not-paired")
                    hub.met(w, hello)
                    return w
                } catch (e: Exception) {
                    w.close()
                    throw e
                }
            } catch (e: Refused) {
                hub.trouble = e.why
                if (e.why == "not-paired") { hub.forget(tell = false); return null }
            } catch (e: Exception) {
                hub.trouble = when (e) { is java.net.SocketTimeoutException -> "silent"; is Vpn -> "vpn"; else -> "" }
            }
        }
        return null
    }

    private fun talk(w: Wire) {
        synchronized(lock) { wire = w; messages.clear(); acks.clear(); pictures.clear(); rest.clear(); piece = null }
        w.patience = 6 * 60000                     // the PC asks after four minutes of silence
        val writer = thread(name = "line-out") { write(w) }
        val files = thread(name = "line-files") { feed(w) }
        hub.arrived()
        val patience = Patience()
        val acks = Patience(Schema.limit("acksPerSecond"), Schema.limit("acksBurst"))
        try {
            while (true) {
                val f = w.read()
                when (f.kind) {
                    Frame.JSON -> {
                        val m = Schema.check(Side.Pc, f.payload)
                        if (!(if (m != null && m.name in Schema.acks) acks else patience).one()) throw Bad("flood")
                        m?.let(hub::hear)
                    }
                    Frame.FILE -> hub.files.piece(f.payload)
                    else -> throw Bad("kind")
                }
            }
        } catch (e: Exception) {
            // closed, or something that must not come: either way this connection is over. What was said isn't logged, only the rule it broke
            Log.i("Shelf", "line: " + if (e is Bad) e.message else e.javaClass.simpleName)
        } finally {
            w.close()
            synchronized(lock) { wire = null; lock.notifyAll() }
            writer.join()
            files.join()
            hub.left()
        }
    }

    /** The next frame to send. A little less than the PC allows, so that a burst waits here instead of ending the connection. */
    private inner class Order(private val w: Wire) {
        private val rate = Schema.limit("perSecond") * 0.9
        private val most = Schema.limit("burst") * 0.8
        private var left = most
        private var last = System.nanoTime()

        fun next(): ByteArray? = synchronized(lock) {
            while (wire === w) {
                val now = System.nanoTime()
                left = minOf(most, left + (now - last) / 1e9 * rate)
                last = now
                if (left >= 1) messages.poll()?.let { left--; return it }
                acks.poll()?.let { return it }
                if (rest.isEmpty()) pictures.poll()?.let(rest::addAll)
                rest.poll()?.let { return it }
                piece?.let {
                    if (it[4].toInt() != Frame.JSON || left >= 1) {
                        if (it[4].toInt() == Frame.JSON) left--
                        piece = null
                        lock.notifyAll()
                        return it
                    }
                }
                if (messages.isEmpty() && piece == null) lock.wait() else lock.wait(50)
            }
            null
        }
    }

    private fun write(w: Wire) {
        val order = Order(w)
        try {
            while (true) w.write(order.next() ?: return)
        } catch (_: Exception) {
            w.close()
        }
    }

    /** Reads files on a thread of its own: a slow one must not hold up a text */
    private fun feed(w: Wire) {
        while (true) {
            synchronized(lock) {
                while (piece != null && wire === w) lock.wait()
                if (wire !== w) return
                nudged = false
            }
            val next = hub.files.out.next()
            synchronized(lock) {
                if (wire !== w) return
                if (next != null) { piece = next; lock.notifyAll() } else while (!nudged && wire === w) lock.wait()
            }
        }
    }
}
