package org.shelf.phone

import android.content.Context
import android.content.SharedPreferences
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.content.edit
import org.shelf.phone.protocol.Pairing
import org.shelf.phone.protocol.Schema
import java.util.Base64

/** The PC this phone is paired with */
class Pc(val name: String, val hash: ByteArray, val addresses: List<String>, val port: Int)

/** What the app remembers, in its own private folder: the PC, the switches, the looks, and the texts that were sent from the PC (Texts.kt says why), those only encrypted */
class Settings(context: Context) {
    private val p: SharedPreferences = context.getSharedPreferences("shelf", Context.MODE_PRIVATE)

    var pc: Pc? by mutableStateOf(read())
        private set
    var contrast: Boolean by mutableStateOf(p.getBoolean("contrast", false))
        private set
    private var on: Set<String> by mutableStateOf(p.getStringSet("on", emptySet())!!.toSet())
    /** Apps whose notifications stay on the phone */
    var silent: Set<String> by mutableStateOf(p.getStringSet("silent", emptySet())!!.toSet())
        private set

    private fun read(): Pc? {
        val hash = runCatching { Pairing.data(p.getString("hash", "")!!, 32) }.getOrNull() ?: return null
        return Pc(p.getString("name", "")!!, hash, p.getString("addresses", "")!!.split(',').filter { it.isNotEmpty() }, p.getInt("port", Schema.port))
    }

    fun remember(it: Pc) {
        p.edit { putString("name", it.name); putString("hash", Pairing.text(it.hash)); putString("addresses", it.addresses.joinToString(",")); putInt("port", it.port) }
        pc = it
    }

    /** Everything that came from being paired. The switches go as well: the next PC starts with nothing. */
    fun forget() {
        p.edit { remove("name"); remove("hash"); remove("addresses"); remove("port"); remove("sent"); remove("on"); remove("sealed") }
        pc = null
        on = emptySet()
    }

    /** What was sent from the PC, the newest 200, as JSON. On the disk only encrypted, with a key that can't leave Android's keystore; what can't be opened is as if it weren't there. */
    var texts: String
        get() = p.getString("sealed", null)?.let { runCatching { Keys.open(Base64.getDecoder().decode(it)).decodeToString() }.getOrNull() } ?: "[]"
        set(it) = p.edit { putString("sealed", Base64.getEncoder().encodeToString(Keys.seal(it.encodeToByteArray()))) }

    init { if (p.contains("texts")) p.edit { remove("texts") } }      // the first builds kept them readable

    fun contrast(yes: Boolean) { p.edit { putBoolean("contrast", yes) }; contrast = yes }
    operator fun get(s: Switch): Boolean = s.name in on
    operator fun set(s: Switch, yes: Boolean) { on = if (yes) on + s.name else on - s.name; p.edit { putStringSet("on", on) } }
    fun silent(app: String, yes: Boolean) { silent = if (yes) silent + app else silent - app; p.edit { putStringSet("silent", silent) } }

    /** Numbers of the texts that were sent, so that none goes out twice */
    fun firstTime(id: String): Boolean {
        val before = p.getString("sent", "")!!.split(' ')
        if (id in before) return false
        p.edit(commit = true) { putString("sent", (before.takeLast(199) + id).joinToString(" ")) }
        return true
    }
}
