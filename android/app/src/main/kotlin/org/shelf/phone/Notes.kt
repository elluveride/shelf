package org.shelf.phone

import android.app.Notification
import android.app.RemoteInput
import android.content.ComponentName
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.Bundle
import android.os.Parcelable
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import org.shelf.phone.protocol.Message
import org.shelf.phone.protocol.Names
import java.io.ByteArrayOutputStream
import java.util.Base64

class NoteListener : NotificationListenerService() {
    override fun onListenerConnected() { now = this; hub.refresh(); hub.later("notes") { hub.notes.all() } }
    override fun onListenerDisconnected() { now = null; hub.refresh() }
    override fun onNotificationPosted(n: StatusBarNotification) = hub.later("note") { hub.notes.posted(n, false) }
    override fun onNotificationRemoved(n: StatusBarNotification) = hub.later("note") { hub.notes.gone(n.key) }

    companion object { @Volatile var now: NoteListener? = null }
}

/** A picture as a PNG in text form, or null if it doesn't fit */
fun Bitmap.text(most: Int): String? {
    val out = ByteArrayOutputStream()
    compress(Bitmap.CompressFormat.PNG, 100, out)
    return Base64.getEncoder().encodeToString(out.toByteArray()).takeIf { it.length <= most }
}

/** Notifications on the PC, with reply and dismiss */
class Notes(hub: Hub) : Feature(hub, Switch.Notifications) {
    private val told = HashMap<String, Int>()          // what the PC shows: key, and what it said
    private val icons = HashSet<String>()

    override fun words() = if (NoteListener.now != null) listOf("notifications", "notifications.reply") else emptyList()

    override fun changed() {
        // after an update of the app Android sometimes forgets to start the listener again
        if (on && NoteListener.now == null) NotificationListenerService.requestRebind(ComponentName(app, NoteListener::class.java))
        if (!on) told.keys.toList().forEach(::gone)
    }

    override fun arrived() = hub.later("notes") { told.clear(); icons.clear(); all() }

    fun all() {
        if (hub.state != Hub.State.Connected || !on) return
        NoteListener.now?.activeNotifications?.sortedBy { it.postTime }?.takeLast(50)?.forEach { posted(it, true) }
    }

    fun posted(s: StatusBarNotification, old: Boolean) {
        if (hub.state != Hub.State.Connected || !on) return
        val n = s.notification
        // what stays: our own, silenced apps, what runs on (downloads, navigation), the line that only holds a group together, players and calls
        if (s.packageName == app.packageName || s.packageName in hub.settings.silent || s.isOngoing || n.flags and Notification.FLAG_GROUP_SUMMARY != 0) return
        if (n.visibility == Notification.VISIBILITY_SECRET || n.category in setOf(Notification.CATEGORY_TRANSPORT, Notification.CATEGORY_CALL, Notification.CATEGORY_SERVICE, Notification.CATEGORY_PROGRESS)) return
        val x = n.extras
        val title = (x.getCharSequence(Notification.EXTRA_CONVERSATION_TITLE) ?: x.getCharSequence(Notification.EXTRA_TITLE))?.toString().orEmpty()
        val text = talk(x) ?: (x.getCharSequence(Notification.EXTRA_BIG_TEXT) ?: x.getCharSequence(Notification.EXTRA_TEXT))?.toString().orEmpty()
        if (title.isBlank() && text.isBlank()) return
        val reply = answer(n) != null
        val what = listOf(title, text, reply).hashCode()
        if (told.put(s.key, what) == what) return
        icon(s.packageName)
        val rank = NotificationListenerService.Ranking()
        val quiet = NoteListener.now?.currentRanking?.getRanking(s.key, rank) == true && rank.importance < android.app.NotificationManager.IMPORTANCE_DEFAULT
        hub.say("note", "key" to s.key, "pkg" to s.packageName, "app" to label(s.packageName), "title" to Names.line(title), "text" to text, "when" to s.postTime, "reply" to reply, "quiet" to quiet, "old" to old)
    }

    /** The newest line of a conversation, with its sender in a group */
    private fun talk(x: Bundle): String? {
        val last = Notification.MessagingStyle.Message.getMessagesFromBundleArray(x.getParcelableArray(Notification.EXTRA_MESSAGES, Parcelable::class.java)).lastOrNull() ?: return null
        val who = last.senderPerson?.name?.toString() ?: return "You: ${last.text ?: ""}"     // no sender: written on this side, by reply for example
        return if (x.getBoolean(Notification.EXTRA_IS_GROUP_CONVERSATION) && who.isNotBlank()) "$who: ${last.text ?: ""}" else last.text?.toString()
    }

    fun gone(key: String) { if (told.remove(key) != null) hub.say("note.gone", "key" to key) }

    fun label(pkg: String): String = runCatching { app.packageManager.run { getApplicationLabel(getApplicationInfo(pkg, 0)).toString() } }.getOrDefault(pkg)

    private fun icon(pkg: String) {
        if (!icons.add(pkg)) return
        val d = runCatching { app.packageManager.getApplicationIcon(pkg) }.getOrNull() ?: return
        for (size in listOf(96, 64, 48)) {
            val b = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
            d.setBounds(0, 0, size, size)
            d.draw(Canvas(b))
            b.text(65536)?.let { hub.say("icon", "pkg" to pkg, "png" to it); return }
        }
    }

    private fun answer(n: Notification): Notification.Action? = n.actions?.firstOrNull { a -> a.actionIntent != null && a.remoteInputs?.any { it.allowFreeFormInput } == true }

    override fun hear(m: Message): Boolean {
        when (m.name) {
            "note.dismiss" -> if (on && m.text("key") in told) { told.remove(m.text("key")); NoteListener.now?.cancelNotification(m.text("key")) }
            "note.reply" -> {
                val n = if (on && m.text("key") in told) NoteListener.now?.getActiveNotifications(arrayOf(m.text("key")))?.firstOrNull()?.notification else null
                val a = n?.let(::answer)
                if (a == null) { hub.done(m.int("re"), if (on) "gone" else "not-allowed"); return true }
                val i = Intent()
                RemoteInput.addResultsToIntent(a.remoteInputs, i, Bundle().apply { a.remoteInputs.filter { it.allowFreeFormInput }.forEach { putCharSequence(it.resultKey, m.text("text")) } })
                hub.done(m.int("re"), if (runCatching { a.actionIntent.send(app, 0, i) }.isSuccess) null else "failed")
            }
            else -> return false
        }
        return true
    }
}
