package org.shelf.phone

import android.Manifest.permission as P
import android.app.Activity
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.database.ContentObserver
import android.database.Cursor
import android.net.Uri
import android.provider.ContactsContract.PhoneLookup
import android.provider.Telephony
import android.telephony.PhoneNumberUtils
import android.telephony.SmsManager
import androidx.core.content.ContextCompat
import org.shelf.phone.protocol.Json
import org.shelf.phone.protocol.Message
import org.shelf.phone.protocol.Names
import java.util.concurrent.ScheduledFuture

/**
 * Conversations and sending. Everything is read from the phone when the PC asks. The app keeps only what it has sent itself: since Android 17 the phone
 * hides such texts from it (docs/phone.md), and then the PC wouldn't show what was written there.
 */
class Texts(hub: Hub) : Feature(hub, Switch.Texts) {
    private fun may(p: String) = app.checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED
    private val names = HashMap<String, String?>()
    private var watching = false
    private var newest = 0L
    private var soon: ScheduledFuture<*>? = null

    override fun words() = listOfNotNull("sms.read", "sms.send".takeIf { may(P.SEND_SMS) }, "contacts".takeIf { may(P.READ_CONTACTS) })

    private val watch = object : ContentObserver(null) {
        override fun onChange(self: Boolean) {
            soon?.cancel(false)
            soon = hub.work.schedule({ hub.safely("texts") { look() } }, 400, java.util.concurrent.TimeUnit.MILLISECONDS)
        }
    }

    override fun changed() {
        if (on && !watching) { app.contentResolver.registerContentObserver(Uri.parse("content://mms-sms/"), true, watch); watching = true }
        if (!on && watching) { app.contentResolver.unregisterContentObserver(watch); watching = false }
    }

    override fun arrived() = hub.later("texts") { names.clear(); if (on) newest = list(1).maxOfOrNull { it["when"] as Long } ?: 0 }

    private fun look() {
        if (!on || hub.state != Hub.State.Connected) return
        val news = list(10).filter { it["when"] as Long > newest }
        news.forEach { hub.say("sms.new", "thread" to it["id"]) }
        newest = maxOf(newest, news.maxOfOrNull { it["when"] as Long } ?: 0)
    }

    override fun hear(m: Message): Boolean {
        val re = m.int("re")
        when (m.name) {
            "sms.threads.get" -> if (!on) hub.done(re, "not-allowed") else hub.later("texts") {
                val count = m.int("count")
                val all = list(count + 1)
                hub.say("sms.threads", "re" to re, "threads" to all.take(count), "more" to (all.size > count))
            }
            "sms.messages.get" -> if (!on) hub.done(re, "not-allowed") else hub.later("texts") {
                val count = m.int("count")
                val all = messages(m.text("thread"), m.long("before"), count + 1)
                hub.say("sms.messages", "re" to re, "thread" to m.text("thread"), "messages" to all.take(count).reversed(), "more" to (all.size > count))
            }
            "sms.send" -> if (!on || !may(P.SEND_SMS)) hub.done(re, "not-allowed") else hub.later("send") { send(re, m.text("id"), m.text("to"), m.text("text")) }
            else -> return false
        }
        return true
    }

    private fun <T> query(uri: String, columns: Array<String>, where: String? = null, args: Array<String>? = null, order: String? = null, most: Int = Int.MAX_VALUE, row: (Cursor) -> T): List<T> =
        app.contentResolver.query(Uri.parse(uri), columns, where, args, order)?.use { c -> buildList { while (size < most && c.moveToNext()) add(row(c)) } } ?: emptyList()

    private fun name(number: String): String? = names.getOrPut(number) {
        if (number.isEmpty() || !may(P.READ_CONTACTS)) null
        else runCatching { query(Uri.withAppendedPath(PhoneLookup.CONTENT_FILTER_URI, Uri.encode(number)).toString(), arrayOf(PhoneLookup.DISPLAY_NAME), most = 1) { it.getString(0) }.firstOrNull() }.getOrNull()
    }?.let(Names::line)

    fun person(number: String): Map<String, Any?> = buildMap { put("address", number); name(number)?.let { put("name", it) } }

    private fun list(most: Int): List<Map<String, Any?>> {
        // one row for each conversation; the numbers are in a table of their own
        val rows = query("content://mms-sms/conversations?simple=true", arrayOf("_id", "recipient_ids", "date"), "message_count > 0", order = "date DESC", most = most) { c ->
            Triple(c.getLong(0), c.getString(1).orEmpty(), c.getLong(2))
        }
        return rows.mapNotNull { (id, who, date) ->
            val people = who.split(' ').filter { it.isNotEmpty() }.mapNotNull { r -> query("content://mms-sms/canonical-address/${r.toLong()}", arrayOf("address"), most = 1) { it.getString(0) }.firstOrNull() }
            val last = messages("$id", Long.MAX_VALUE, 1).firstOrNull() ?: return@mapNotNull null
            val unread = query("content://sms/inbox", arrayOf("_id"), "thread_id = ? AND read = 0", arrayOf("$id"), most = 9999) { 1 }.size
            mapOf("id" to "$id", "who" to people.map(::person), "text" to Names.line(last["text"] as String), "when" to maxOf(date, last["when"] as Long), "out" to last["out"], "unread" to unread)
        }.sortedByDescending { it["when"] as Long }
    }

    /** The newest before a moment, newest first */
    private fun messages(thread: String, before: Long, most: Int): List<Map<String, Any?>> {
        val id = thread.toLongOrNull() ?: return emptyList()
        val sms = query("content://sms", arrayOf("_id", "type", "body", "date", "address"), "thread_id = ? AND date < ? AND type != 3", arrayOf("$id", "$before"), "date DESC, _id DESC", most) { c ->
            buildMap<String, Any?> {
                put("id", "s${c.getLong(0)}"); put("out", c.getInt(1) != 1); put("text", c.getString(2).orEmpty()); put("when", c.getLong(3))
                if (c.getInt(1) == 1) put("from", c.getString(4).orEmpty())
                if (c.getInt(1) == 5) put("failed", true)
            }
        }
        // MMS count in seconds, and their text lies in parts
        val mms = query("content://mms", arrayOf("_id", "msg_box", "date"), "thread_id = ? AND date < ? AND msg_box != 3", arrayOf("$id", "${before / 1000}"), "date DESC", most) { c ->
            val mid = c.getLong(0)
            var text = ""
            var extras = 0
            query("content://mms/$mid/part", arrayOf("_id", "ct", "text")) { p ->
                when { p.getString(1) == "text/plain" -> text += p.getString(2).orEmpty(); p.getString(1) != "application/smil" -> extras++ }
            }
            val from = query("content://mms/$mid/addr", arrayOf("address"), "type = 137", most = 1) { it.getString(0).orEmpty() }.firstOrNull()
            buildMap<String, Any?> {
                put("id", "m$mid"); put("out", c.getInt(1) != 1); put("text", text); put("when", c.getLong(2) * 1000)
                if (c.getInt(1) == 1 && from != null) put("from", from)
                if (extras > 0) put("extras", minOf(99, extras))
                if (c.getInt(1) == 5) put("failed", true)
            }
        }
        return (sms + mms + own(id, before, sms)).sortedByDescending { it["when"] as Long }.take(most)
    }

    private fun own(thread: Long, before: Long, seen: List<Map<String, Any?>>): List<Map<String, Any?>> = (Json.read(hub.settings.texts.encodeToByteArray(), 4) as List<*>).mapNotNull { x ->
        val t = x as Map<*, *>
        val at = (t["when"] as Double).toLong()
        if ((t["thread"] as Double).toLong() != thread || at >= before || seen.any { it["out"] == true && it["text"] == t["text"] && kotlin.math.abs((it["when"] as Long) - at) < 120_000 }) null
        else mapOf("id" to "p${t["when"].hashCode()}", "out" to true, "text" to t["text"], "when" to at)
    }

    private fun keep(to: String, text: String) {
        val thread = runCatching { Telephony.Threads.getOrCreateThreadId(app, to) }.getOrNull() ?: return
        hub.settings.texts = Json.write((Json.read(hub.settings.texts.encodeToByteArray(), 4) as List<*>).takeLast(199) + mapOf("thread" to thread, "text" to text, "when" to System.currentTimeMillis()))
    }

    private fun send(re: Int, id: String, to: String, text: String) {
        // one plain number: nothing that Android would read as several
        if (!PhoneNumberUtils.isWellFormedSmsAddress(to) || !Regex("[+*#0-9 ()./-]{1,40}").matches(to) || text.isBlank()) { hub.done(re, "number"); return }
        if (!hub.settings.firstTime(id)) { hub.done(re); return }
        val sms = app.getSystemService(SmsManager::class.java)
        val parts = sms.divideMessage(text)
        val action = "org.shelf.phone.SENT.$id"
        var left = parts.size
        var bad: String? = null
        var open = true
        val hears = object : BroadcastReceiver() {
            override fun onReceive(c: Context, i: Intent) {
                if (resultCode != Activity.RESULT_OK) bad = if (resultCode == SmsManager.RESULT_ERROR_NO_SERVICE || resultCode == SmsManager.RESULT_ERROR_RADIO_OFF) "no-service" else "failed"
                if (--left <= 0) finish(bad)
            }
            fun finish(why: String?) {
                if (!open) return
                open = false
                app.unregisterReceiver(this)
                if (why == null) hub.later("texts") { keep(to, text) }
                hub.done(re, why)
            }
        }
        ContextCompat.registerReceiver(app, hears, IntentFilter(action), ContextCompat.RECEIVER_NOT_EXPORTED)
        val sent = ArrayList(parts.indices.map { PendingIntent.getBroadcast(app, it, Intent(action).setPackage(app.packageName), PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_ONE_SHOT) })
        sms.sendMultipartTextMessage(to, null, parts, sent, null)
        hub.after(60, "send") { hub.tell.main.post { hears.finish("timeout") } }
    }
}
