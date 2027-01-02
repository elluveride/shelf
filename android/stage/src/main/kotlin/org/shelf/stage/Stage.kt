package org.shelf.stage

import android.app.Activity
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Person
import android.app.RemoteInput
import android.content.BroadcastReceiver
import android.content.ClipData
import android.content.ClipDescription
import android.content.ClipboardManager
import android.content.ComponentName
import android.content.ContentProvider
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.database.Cursor
import android.database.MatrixCursor
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.media.MediaMetadata
import android.media.session.MediaSession
import android.media.session.PlaybackState
import android.net.IpPrefix
import android.net.Uri
import android.net.VpnService
import android.os.Bundle
import android.os.ParcelFileDescriptor
import android.os.PersistableBundle
import android.provider.OpenableColumns
import android.util.Log
import android.view.View
import android.view.WindowInsets
import android.widget.EditText
import java.io.File
import java.net.InetAddress
import java.util.Random

/** A made-up messenger and player, so that the tests have something to read, answer and control. Started with: am start -n org.shelf.stage/.Stage --es do chat */
class Stage : Activity() {
    private var session: MediaSession? = null
    private var playing = true
    private var track = 1

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        getSystemService(NotificationManager::class.java).createNotificationChannel(NotificationChannel("chat", "Chat", NotificationManager.IMPORTANCE_HIGH))
        act(intent)
    }
    override fun onNewIntent(i: Intent) { super.onNewIntent(i); act(i) }

    private fun act(i: Intent) {
        when (i.getStringExtra("do")) {
            "chat" -> say(this, i.getStringExtra("text") ?: "Did you see the photos?")
            "play" -> play()
            "stop" -> { session?.release(); session = null }
            "copy" -> copy(i.getStringExtra("text") ?: "plain", false)
            "secret" -> copy(i.getStringExtra("text") ?: "secret", true)
            "share" -> {
                val list = ArrayList((i.getStringExtra("text") ?: "big.bin").split(' ').map { Uri.parse("content://org.shelf.stage.files/$it") })
                val clip = ClipData.newRawUri("", list[0]).apply { list.drop(1).forEach { addItem(ClipData.Item(it)) } }
                startActivity(Intent(if (list.size > 1) Intent.ACTION_SEND_MULTIPLE else Intent.ACTION_SEND).setType("*/*").setComponent(ComponentName("org.shelf.phone", "org.shelf.phone.ShareActivity")).apply { clipData = clip }
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK))
            }
            "test" -> setContentView(Pattern(this))
            "vpn" -> { VpnService.prepare(this); startService(Intent(this, Tunnel::class.java).putExtra("kind", i.getStringExtra("text"))) }
            "type" -> setContentView(EditText(this).apply { contentDescription = "Field"; setPadding(60, 400, 60, 60); requestFocus() })
        }
    }

    private fun copy(text: String, secret: Boolean) {
        val clip = ClipData.newPlainText("", text)
        if (secret) clip.description.extras = PersistableBundle().apply { putBoolean(ClipDescription.EXTRA_IS_SENSITIVE, true) }
        getSystemService(ClipboardManager::class.java).setPrimaryClip(clip)
    }

    private fun play() {
        val s = session ?: MediaSession(this, "stage").also { session = it }
        s.setCallback(object : MediaSession.Callback() {
            override fun onPlay() { playing = true; tell() }
            override fun onPause() { playing = false; tell() }
            override fun onSkipToNext() { track++; tell() }
            override fun onSkipToPrevious() { track--; tell() }
            override fun onSeekTo(p: Long) { at = p; tell() }
        })
        s.isActive = true
        tell()
    }

    private var at = 42000L
    private fun tell() {
        Log.i("Stage", "playing=$playing track=$track at=$at")
        val art = Bitmap.createBitmap(600, 600, Bitmap.Config.ARGB_8888).also { Canvas(it).apply { drawColor(0xFF224488.toInt()); drawCircle(300f, 300f, 180f, Paint().apply { color = 0xFFFFAA33.toInt() }) } }
        session?.setMetadata(MediaMetadata.Builder().putString(MediaMetadata.METADATA_KEY_TITLE, "Track $track").putString(MediaMetadata.METADATA_KEY_ARTIST, "Nobody").putLong(MediaMetadata.METADATA_KEY_DURATION, 200000).putBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART, art).build())
        session?.setPlaybackState(PlaybackState.Builder().setActions(PlaybackState.ACTION_PLAY or PlaybackState.ACTION_PAUSE or PlaybackState.ACTION_SKIP_TO_NEXT or PlaybackState.ACTION_SKIP_TO_PREVIOUS or PlaybackState.ACTION_SEEK_TO)
            .setState(if (playing) PlaybackState.STATE_PLAYING else PlaybackState.STATE_PAUSED, at, if (playing) 1f else 0f).build())
    }

    companion object {
        fun say(c: Context, text: String, mine: String? = null) {
            val mara = Person.Builder().setName("Mara Lindholm").build()
            val style = Notification.MessagingStyle(Person.Builder().setName("Me").build()).addMessage(text, System.currentTimeMillis(), mara)
            if (mine != null) style.addMessage(mine, System.currentTimeMillis(), null as Person?)
            val reply = PendingIntent.getBroadcast(c, 1, Intent(c, Reply::class.java), PendingIntent.FLAG_MUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
            val n = Notification.Builder(c, "chat").setSmallIcon(android.R.drawable.sym_action_chat).setStyle(style)
                .addAction(Notification.Action.Builder(null, "Reply", reply).addRemoteInput(RemoteInput.Builder("text").setLabel("Reply").build()).build()).build()
            c.getSystemService(NotificationManager::class.java).notify(1, n)
        }
    }
}

class Reply : BroadcastReceiver() {
    override fun onReceive(c: Context, i: Intent) {
        val text = RemoteInput.getResultsFromIntent(i)?.getCharSequence("text")
        Log.i("Stage", "reply=$text")
        Stage.say(c, "Did you see the photos?", text.toString())
    }
}

/** Files to share. big.bin has 60 MB; what begins with "pipe" comes through a pipe, as from a cloud. */
class Shelf : ContentProvider() {
    override fun onCreate() = true
    private fun file(u: Uri): File = File(context!!.cacheDir, u.lastPathSegment!!).also { f ->
        if (!f.exists()) { val r = Random(7); f.outputStream().buffered().use { o -> val b = ByteArray(100000); repeat(if (f.name.startsWith("big")) 600 else 3) { r.nextBytes(b); o.write(b) } } }
    }
    override fun openFile(u: Uri, mode: String): ParcelFileDescriptor = if (!u.lastPathSegment!!.startsWith("pipe")) ParcelFileDescriptor.open(file(u), ParcelFileDescriptor.MODE_READ_ONLY)
        else openPipeHelper(u, "*/*", null, null) { to, _, _, _, _ -> ParcelFileDescriptor.AutoCloseOutputStream(to).use { o -> file(u).inputStream().use { it.copyTo(o) } } }
    override fun query(u: Uri, p: Array<String>?, s: String?, a: Array<String>?, o: String?): Cursor = MatrixCursor(arrayOf(OpenableColumns.DISPLAY_NAME)).apply { addRow(arrayOf(u.lastPathSegment)) }
    override fun getType(u: Uri) = if (u.lastPathSegment!!.endsWith(".jpg")) "image/jpeg" else "application/octet-stream"
    override fun insert(u: Uri, v: ContentValues?) = null
    override fun delete(u: Uri, s: String?, a: Array<String>?) = 0
    override fun update(u: Uri, v: ContentValues?, s: String?, a: Array<String>?) = 0
}

/** A VPN that leads nowhere. "all": everything goes through it and nobody around it; "lan": the same, but for the home network; "open": apps may go around it */
class Tunnel : VpnService() {
    private var line: ParcelFileDescriptor? = null
    override fun onStartCommand(i: Intent?, flags: Int, id: Int): Int {
        line?.close()
        line = null
        val kind = i?.getStringExtra("kind") ?: "off"
        if (kind == "off") { stopSelf(); return START_NOT_STICKY }
        val b = Builder().setSession(kind).addAddress("172.31.0.2", 32).addRoute("0.0.0.0", 0)
        if (kind == "lan") b.excludeRoute(IpPrefix(InetAddress.getByName("10.0.2.0"), 24))
        if (kind == "open") b.allowBypass()
        line = b.establish()
        Log.i("Stage", "vpn $kind ${line != null}")
        return START_NOT_STICKY
    }
    override fun onDestroy() { line?.close() }
}

/** Something with sharp edges, to look at through glass and through the video */
class Pattern(c: Context) : View(c) {
    private val p = Paint()
    private var t = 0
    override fun onDraw(k: Canvas) {
        windowInsetsController?.hide(WindowInsets.Type.systemBars())
        t++
        for (y in 0..height / 90) for (x in 0..width / 90) { p.color = if ((x + y) % 2 == 0) 0xFFEEEEEE.toInt() else 0xFF2255CC.toInt(); k.drawRect(x * 90f, y * 90f, x * 90f + 90, y * 90f + 90, p) }
        p.color = 0xFFFF3322.toInt()
        k.drawCircle((t * 9 % width).toFloat(), height / 2f, 70f, p)
        postInvalidateOnAnimation()
    }
}
