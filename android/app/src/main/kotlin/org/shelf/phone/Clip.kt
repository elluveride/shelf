package org.shelf.phone

import android.app.PendingIntent
import android.content.ClipData
import android.content.ClipDescription
import android.content.ClipboardManager
import android.content.Intent
import android.os.Build
import android.service.quicksettings.TileService
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.shelf.phone.protocol.Message
import org.shelf.phone.protocol.Names

/** The shared clipboard: from the PC by itself, to the PC only when somebody presses something, because Android wants it so */
class Clip(hub: Hub) : Feature(hub, Switch.Clipboard) {
    private val board = app.getSystemService(ClipboardManager::class.java)
    /** There is a text that could be sent. Asking this doesn't read it, so Android shows no message. */
    var offers by mutableStateOf(false)
        private set

    override fun words() = listOf("clipboard")

    /** The app has come to the front, or the clipboard has changed while it is there */
    fun look() {
        val d = board.primaryClipDescription
        offers = d != null && d.label != MARK && text(d) && !secret(d)
    }

    private fun text(d: ClipDescription) = d.hasMimeType("text/*")
    /** Password managers say so; such a text never leaves the phone */
    private fun secret(d: ClipDescription) = d.extras?.getBoolean(ClipDescription.EXTRA_IS_SENSITIVE) == true || d.extras?.getBoolean("android.content.extra.IS_SENSITIVE") == true

    override fun hear(m: Message): Boolean {
        if (m.name != "clip") return false
        if (on && m.text("text").isNotEmpty()) hub.tell.main.post { board.setPrimaryClip(ClipData.newPlainText(MARK, m.text("text"))) }
        return true
    }

    /** What to tell the person. Only works while one of our windows is in front. */
    fun send(): String {
        val d = board.primaryClipDescription ?: return "The clipboard is empty"
        if (secret(d)) return "This is marked as a password, so it stays on the phone"
        if (!text(d)) return "Only text can be sent. Share pictures as files."
        return say(board.primaryClip?.getItemAt(0)?.coerceToText(app)?.toString().orEmpty())
    }

    fun say(text: String): String = when {
        text.isEmpty() -> "The clipboard is empty"
        text.length > 65536 -> "The text is too long for the clipboard. Send it as a file."
        "clipboard" !in hub.pcCan -> "${hub.pcName} isn't connected, or its clipboard is turned off"
        hub.say("clip", "text" to text) -> "Copied to ${hub.pcName}"
        else -> "${hub.pcName} isn't connected"
    }

    companion object { const val MARK = "Shelf" }
}

/** Quick Settings: sends the clipboard. It opens an invisible window for a moment, because only a window in front may read it. */
class ClipTile : TileService() {
    override fun onStartListening() {
        qsTile?.apply { state = android.service.quicksettings.Tile.STATE_INACTIVE; updateTile() }
    }

    override fun onClick() {
        val i = Intent(this, ClipActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        unlockAndRun {
            if (Build.VERSION.SDK_INT >= 34) startActivityAndCollapse(PendingIntent.getActivity(this, 1, i, PendingIntent.FLAG_IMMUTABLE)) else @Suppress("DEPRECATION", "StartActivityAndCollapseDeprecated") startActivityAndCollapse(i)
        }
    }
}

/** Handoff's counterpart: a page from the one device, offered on the other */
class Pages(hub: Hub) : Feature(hub, Switch.Pages) {
    override fun words() = listOf("pages")
    override fun forgotten() { hub.tell.main.post { hub.questions.removeAll { it.id == "page" }; hub.tell.hide("page", Tell.OTHER) } }

    override fun hear(m: Message): Boolean {
        if (m.name != "page") return false
        val url = m.text("url")
        if (!on || !Names.isPage(url)) return true
        // Android doesn't let an app open anything from the background: it is offered
        val view = Intent(Intent.ACTION_VIEW, android.net.Uri.parse(url)).addCategory(Intent.CATEGORY_BROWSABLE).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val title = Names.line(m.text("title")).ifEmpty { "Page from ${hub.pcName}" }
        hub.tell.show("page", Tell.OTHER, hub.tell.builder("ask").setContentTitle(title).setContentText(url).setAutoCancel(true).setContentIntent(PendingIntent.getActivity(app, 7, view, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)).build())
        if (hub.visible) hub.tell.main.post {
            lateinit var q: Question
            q = Question("page", title, url, "Open", "Not now") { yes -> hub.questions.remove(q); hub.tell.hide("page", Tell.OTHER); if (yes) hub.safely("open") { app.startActivity(view) } }
            hub.questions.removeAll { it.id == "page" }
            hub.questions += q
        }
        return true
    }

    fun send(url: String, title: String): String = when {
        !Names.isPage(url) -> "This address can't be sent"
        "pages" !in hub.pcCan -> "${hub.pcName} isn't connected, or takes no pages"
        hub.say("page", "url" to url, "title" to title.ifEmpty { null }) -> "Sent to ${hub.pcName}"
        else -> "${hub.pcName} isn't connected"
    }
}
