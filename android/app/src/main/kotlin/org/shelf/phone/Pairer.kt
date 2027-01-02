package org.shelf.phone

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.shelf.phone.protocol.Bad
import org.shelf.phone.protocol.Link
import org.shelf.phone.protocol.Message
import org.shelf.phone.protocol.Names
import org.shelf.phone.protocol.Pairing
import org.shelf.phone.protocol.Schema
import java.net.SocketTimeoutException
import java.security.SecureRandom
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

/** Its packets come to nothing: another network, or a firewall that drops them without a word. The PC's pairing page has the command. */
const val SILENT = "The computer doesn't answer. Are both in the same Wi-Fi? If so, its firewall may be blocking this phone: the page with the code on the PC says what to do."

const val VPN = "A VPN on this phone keeps Shelf away from the PC. In the VPN app, allow local network devices, or leave Shelf out of the VPN (split tunneling)."

/** Pairing as in docs/phone.md: with the QR code, or by comparing six digits */
class Pairer(private val hub: Hub) {
    enum class Step { Idle, Looking, Compare, Waiting, Done, Failed }

    var step by mutableStateOf(Step.Idle)
        private set
    var code by mutableStateOf("")
        private set
    var pcName by mutableStateOf("")
        private set
    var why by mutableStateOf("")
        private set
    private var wire: Wire? = null
    private val answers = LinkedBlockingQueue<Boolean>()

    /** An emulator reaches its PC only over the loopback; a real phone never uses it */
    private val loopback = BuildConfig.DEBUG && android.os.Build.HARDWARE in setOf("ranchu", "goldfish")

    fun cancel() { wire?.close(); answers.offer(false); step = Step.Idle }
    fun answer(same: Boolean) { answers.offer(same) }

    private fun go(run: () -> Unit) {
        if (step == Step.Looking || step == Step.Compare || step == Step.Waiting) return
        step = Step.Looking
        why = ""
        answers.clear()
        thread(name = "pairing") {
            try {
                run()
                step = Step.Done
            } catch (e: Exception) {
                wire?.close()
                if (step == Step.Idle) return@thread      // somebody pressed Cancel
                why = when {
                    e is Refused && e.why == "version" -> "The PC has another version of Shelf. Update both."
                    e is Refused && e.why == "declined" -> "It was declined on the PC."
                    e is Refused -> "The PC isn't waiting for a phone. Press “Pair a phone” there, then try again."
                    e is Bad && e.message == "link" -> "This isn't a code from Shelf."
                    e is Bad -> "The PC didn't answer as expected. Nothing was paired."
                    e is SocketTimeoutException -> SILENT
                    e is Vpn -> VPN
                    else -> "The PC can't be reached. Are both in the same network?"
                }
                step = Step.Failed
            }
        }
    }

    private fun connect(addresses: List<String>, port: Int, pin: ByteArray?): Pair<Wire, Message> {
        var last: Exception = Bad("no address")
        for (address in addresses) {
            val w = try { Wire(hub.network, address, port, pin) } catch (e: Exception) { if (last !is SocketTimeoutException) last = e; continue }
            wire = w
            val hello = w.hello(hub.name)
            pcName = Names.line(hello.text("name")).ifEmpty { "PC" }
            return w to hello
        }
        throw last
    }

    private fun finish(w: Wire, port: Int, addresses: List<String>) = hub.paired(Pc(pcName, w.pc, (listOf(w.address) + addresses).distinct(), port), w)

    fun scan(text: String) = go {
        val link = Link.read(text, loopback)
        val (w, hello) = connect(link.addresses, link.port, link.pc)
        if (!hello.yes("paired")) {
            val mine = Keys.hash
            w.say("pair.qr", "proof" to Pairing.text(Pairing.proof(link.secret, "phone", link.pc, mine)))
            val theirs = Pairing.data(w.want("pair.done").text("proof"), 32)
            if (!Pairing.same(theirs, Pairing.proof(link.secret, "pc", link.pc, mine))) throw Bad("the PC doesn't know the secret")
        }
        finish(w, link.port, link.addresses)
    }

    fun compare(address: String, port: Int = Schema.port) = go {
        if (!Link.isPrivate(address) && !(loopback && address == "127.0.0.1")) throw Bad("address")
        val (w, hello) = connect(listOf(address), port, null)
        if (hello.yes("paired")) throw Bad("paired already")      // it knows our certificate, but this phone has forgotten it
        val mine = Keys.hash
        w.say("pair.start")
        val promise = Pairing.data(w.want("pair.commit").text("commit"), 32)
        val nonce = ByteArray(32).also { SecureRandom().nextBytes(it) }
        w.say("pair.nonce", "nonce" to Pairing.text(nonce))
        val theirs = Pairing.data(w.want("pair.reveal").text("nonce"), 32)
        if (!Pairing.same(promise, Pairing.commitment(theirs, w.pc, mine))) throw Bad("the PC changed its number")
        code = Pairing.code(w.pc, mine, theirs, nonce)
        step = Step.Compare
        if (answers.poll(Schema.limit("pairSeconds").toLong(), TimeUnit.SECONDS) != true) {
            runCatching { w.say("pair.no") }
            w.close()
            step = Step.Idle
            throw Bad("no")
        }
        step = Step.Waiting
        w.say("pair.ok")
        w.patience = Schema.limit("pairSeconds") * 1000
        w.want("pair.ok")
        finish(w, port, emptyList())
    }
}
