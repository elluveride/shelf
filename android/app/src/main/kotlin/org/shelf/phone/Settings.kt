package org.shelf.phone

import android.content.Context
import android.content.SharedPreferences
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.content.edit
import org.shelf.phone.protocol.Pairing
import org.shelf.phone.protocol.Schema

/** The PC this phone is paired with */
class Pc(val name: String, val hash: ByteArray, val addresses: List<String>, val port: Int)

/** What the app remembers, in its own private folder: the PC, the switches, the looks, and the texts that were sent from the PC (Texts.kt says why) */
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
        p.edit { remove("name"); remove("hash"); remove("addresses"); remove("port"); remove("sent"); remove("on"); remove("texts") }
        pc = null
        on = emptySet()
    }

    /** What was sent from the PC, the newest 200, as JSON */
    var texts: String
        get() = p.getString("texts", "[]")!!
        set(it) = p.edit { putString("texts", it) }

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
