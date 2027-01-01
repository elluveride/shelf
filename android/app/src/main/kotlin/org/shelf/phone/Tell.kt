package org.shelf.phone

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.os.Handler
import android.os.Looper
import java.util.concurrent.ConcurrentHashMap

/** The app's own notifications. Their buttons come back to Doing. */
class Tell(private val hub: Hub) {
    private val app get() = hub.app
    private val manager = app.getSystemService(NotificationManager::class.java)
    private val open = PendingIntent.getActivity(app, 0, Intent(app, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE)

    fun channels() = manager.createNotificationChannels(listOf(
        NotificationChannel("line", "Connection", NotificationManager.IMPORTANCE_MIN).apply { description = "Says that Shelf is connected. Android wants it to be there." },
        NotificationChannel("ask", "Questions", NotificationManager.IMPORTANCE_HIGH).apply { description = "Files, pages and requests from your PC" },
        NotificationChannel("files", "Files", NotificationManager.IMPORTANCE_LOW).apply { description = "How far a file is" },
        NotificationChannel("media", "Playing on the PC", NotificationManager.IMPORTANCE_LOW),
    ))

    fun builder(channel: String): Notification.Builder = Notification.Builder(app, channel).setSmallIcon(R.drawable.mark).setColor(0xFF007AFF.toInt()).setContentIntent(open)

    fun lineNotification(): Notification = builder("line").setOngoing(true).setShowWhen(false)
        .setContentTitle(if (hub.state == Hub.State.Connected) "Connected to ${hub.pcName}" else "Looking for ${hub.pcName}").build()

    fun line() { if (hub.settings.pc != null) show("line", LINE, lineNotification()) }

    fun show(tag: String, id: Int, n: Notification) = hub.safely("notification") { if (manager.areNotificationsEnabled()) manager.notify(tag.takeIf { id != LINE }, id, n) }
    fun hide(tag: String, id: Int) = manager.cancel(tag, id)

    /** A button that runs something in this app; it is forgotten together with the notification */
    fun button(key: String, label: String, run: () -> Unit): Notification.Action = Notification.Action.Builder(null, label, press(key, run)).build()

    fun press(key: String, run: () -> Unit): PendingIntent {
        runs[key] = run
        return PendingIntent.getBroadcast(app, key.hashCode(), Intent(app, Doing::class.java).setAction(key), PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
    }

    /** A question as a notification, and in the app if that is open. The first answer counts. */
    fun ask(id: String, title: String, text: String, yes: String, no: String, seconds: Long, decide: (Boolean?) -> Unit) {
        var open = true
        lateinit var question: Question
        fun settle(answer: Boolean?) {
            synchronized(question) { if (!open) return; open = false }
            hide(id, ASK)
            main.post { hub.questions.remove(question) }
            runs.remove("$id/yes")
            runs.remove("$id/no")
            hub.safely("answer") { decide(answer) }
        }
        question = Question(id, title, text, yes, no) { settle(it) }
        settles[id] = { settle(null) }
        main.post { hub.questions += question }
        show(id, ASK, builder("ask").setContentTitle(title).setContentText(text).setStyle(Notification.BigTextStyle().bigText(text)).setCategory(Notification.CATEGORY_MESSAGE)
            .addAction(button("$id/yes", yes) { settle(true) }).addAction(button("$id/no", no) { settle(false) })
            .setDeleteIntent(press("$id/gone") { settle(false) }).setTimeoutAfter(seconds * 1000).build())
        hub.after(seconds, "question") { settle(null) }
    }

    /** The question isn't open any more: the PC has taken it back */
    fun settle(id: String) { settles.remove(id)?.invoke() }
    /** Unpaired: nobody is left who asked */
    fun settleAll() = settles.keys.toList().forEach(::settle)

    private val settles = ConcurrentHashMap<String, () -> Unit>()
    val main = Handler(Looper.getMainLooper())

    companion object {
        const val LINE = 1
        const val ASK = 2
        const val FILE = 3
        const val OTHER = 4
        internal val runs = ConcurrentHashMap<String, () -> Unit>()
    }
}

/** A button of one of our notifications was pressed. Not open to other apps; what it may do is only what Tell has put there. */
class Doing : BroadcastReceiver() {
    override fun onReceive(c: Context, i: Intent) { i.action?.let { key -> Tell.runs[key]?.let { c.hub.safely("button", it) } } }
}
