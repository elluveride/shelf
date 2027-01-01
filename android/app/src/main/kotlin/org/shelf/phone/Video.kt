package org.shelf.phone

import android.app.Notification
import android.app.PendingIntent
import android.content.Intent
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.os.Handler
import android.os.HandlerThread
import android.view.Surface
import org.shelf.phone.protocol.Message
import org.shelf.phone.protocol.Schema
import org.shelf.phone.protocol.VideoHead

/** What the PC has asked for */
class Wanted(val re: Int, val id: Int, val what: String, val front: Boolean, val most: Int, val fps: Int)

/**
 * H.264 from a Surface to the PC (docs/phone.md, Screen and camera). Never more than a few pictures ahead of what the PC has shown: then pictures are
 * left out until the next whole one, which is asked for as soon as the PC has caught up.
 */
class Encoder(private val hub: Hub, private val id: Int, width: Int, height: Int, fps: Int, private val count: LongArray) {
    private val thread = HandlerThread("video").apply { start() }
    private val codec = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC)
    val surface: Surface
    private var head = ByteArray(0)
    private var needsKey = true
    private var over = false
    private val began = System.nanoTime()

    init {
        val format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, width, height).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            setInteger(MediaFormat.KEY_BIT_RATE, (width.toLong() * height * fps / 12).coerceIn(1_500_000, 8_000_000).toInt())
            setInteger(MediaFormat.KEY_FRAME_RATE, fps)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 10)
            setInteger(MediaFormat.KEY_PROFILE, MediaCodecInfo.CodecProfileLevel.AVCProfileBaseline)
            setInteger(MediaFormat.KEY_MAX_B_FRAMES, 0)
            setInteger(MediaFormat.KEY_LATENCY, 1)
            setInteger(MediaFormat.KEY_PRIORITY, 0)
            setFloat(MediaFormat.KEY_MAX_FPS_TO_ENCODER, fps.toFloat())
            setLong(MediaFormat.KEY_REPEAT_PREVIOUS_FRAME_AFTER, 200_000)      // a screen that stands still gets sharp, and then costs next to nothing
        }
        codec.setCallback(object : MediaCodec.Callback() {
            override fun onInputBufferAvailable(c: MediaCodec, i: Int) = Unit
            override fun onOutputFormatChanged(c: MediaCodec, f: MediaFormat) = Unit
            override fun onError(c: MediaCodec, e: MediaCodec.CodecException) { hub.video.stop("failed", id) }
            override fun onOutputBufferAvailable(c: MediaCodec, i: Int, info: MediaCodec.BufferInfo) {
                if (over) return
                val data = ByteArray(info.size)
                c.getOutputBuffer(i)?.apply { position(info.offset); get(data) }
                c.releaseOutputBuffer(i, false)
                if (data.isNotEmpty()) take(data, info.flags)
            }
        }, Handler(thread.looper))
        codec.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        surface = codec.createInputSurface()
        codec.start()
    }

    private fun take(data: ByteArray, flags: Int) {
        if (flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0) { head = data; return }      // goes in front of every whole picture
        val key = flags and MediaCodec.BUFFER_FLAG_KEY_FRAME != 0
        synchronized(count) {
            if (count[0] - count[1] > Schema.limit("videoBehind")) needsKey = true
            if (needsKey && !key) return
            if (key && count[0] - count[1] > Schema.limit("videoBehind")) return
            needsKey = false
            count[0]++
        }
        val whole = if (key && !starts(data, head)) head + data else data
        if (whole.size > Schema.limit("videoPicture")) return key()
        hub.picture(VideoHead.frames(id, count[0], if (key) VideoHead.KEY or VideoHead.CONFIG else 0, (System.nanoTime() - began) / 1_000_000, whole))
    }

    private fun starts(a: ByteArray, b: ByteArray) = a.size >= b.size && b.indices.all { a[it] == b[it] }

    /** The PC has shown one */
    fun shown(picture: Long) {
        val caughtUp = synchronized(count) { count[1] = maxOf(count[1], minOf(picture, count[0])); needsKey && count[0] - count[1] <= 1 }
        if (caughtUp) key()
    }

    fun key() { needsKey = true; runCatching { codec.setParameters(android.os.Bundle().apply { putInt(MediaCodec.PARAMETER_KEY_REQUEST_SYNC_FRAME, 0) }) } }

    fun end() {
        over = true
        runCatching { codec.stop() }
        codec.release()
        surface.release()
        thread.quitSafely()
    }

    companion object {
        /** A size the encoder takes, no longer than asked for */
        fun size(width: Int, height: Int, most: Int): Pair<Int, Int> {
            val k = minOf(1f, most.coerceIn(240, 1920) / maxOf(width, height).toFloat())
            return (width * k).toInt() / 8 * 8 to (height * k).toInt() / 8 * 8
        }
    }
}

/** The one picture that may be on at a time: the screen or a camera */
class Video(private val hub: Hub) {
    var wanted: Wanted? = null
        private set
    var encoder: Encoder? = null
        private set
    private var stopping: (() -> Unit)? = null
    /** Sent and shown; counts on when the phone is turned and a new encoder begins */
    private val count = LongArray(2)
    private var offered = ""
    private var offeredAt = 0L
    val running get() = encoder != null

    /** Somebody pressed it here: when the PC asks back, there is no second question of ours. Android's own question stays. */
    fun offer(what: String): Boolean { offered = what; offeredAt = System.nanoTime(); return hub.say("video.offer", "what" to what) }

    /** The PC wants to see something. Android only lets a window in front begin that, so a notification leads there. */
    @Synchronized fun ask(m: Message, title: String, text: String, page: Class<*>) {
        stop("stopped")
        val w = Wanted(m.int("re"), m.int("id"), m.text("what"), m.text("side") == "front", m.int("most"), m.int("fps"))
        wanted = w
        val open = Intent(hub.app, page).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        if (hub.visible && offered == w.what && System.nanoTime() - offeredAt < 20_000_000_000) hub.tell.main.post { hub.safely("open") { hub.app.startActivity(open) } }
        else {
            val go = PendingIntent.getActivity(hub.app, 9, open, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
            hub.tell.show("video", Tell.OTHER, hub.tell.builder("ask").setContentTitle(title).setContentText(text).setContentIntent(go).setAutoCancel(true).setCategory(Notification.CATEGORY_CALL)
                .addAction(Notification.Action.Builder(null, "Show", go).build()).addAction(hub.tell.button("video/no", "No") { refuse("refused") }).setTimeoutAfter(60000).build())
            hub.question("video", title, text, "Show") { yes -> if (yes) hub.app.startActivity(open) else refuse("refused") }
        }
        offered = ""
        hub.after(60, "video") { if (wanted === w && !running) refuse("timeout") }
    }

    @Synchronized fun refuse(why: String) {
        hub.unask("video")
        wanted?.let { if (!running) { hub.done(it.re, why); wanted = null } }
    }

    /** It begins: gives the surface to draw on. Called again when the size has changed. */
    @Synchronized fun begin(width: Int, height: Int, turn: Int, stop: () -> Unit): Surface? {
        val w = wanted ?: return null
        val first = encoder == null
        encoder?.end()
        hub.dropPictures()
        if (first) { count.fill(0); hub.unask("video"); hub.done(w.re) } else synchronized(count) { count[1] = count[0] }
        stopping = stop
        val e = Encoder(hub, w.id, width, height, w.fps, count)
        encoder = e
        hub.say("video.on", "id" to w.id, "what" to w.what, "width" to width, "height" to height, "turn" to turn)
        return e.surface
    }

    /** `only`: nothing happens if another one has begun meanwhile. A service that ends late must not end its successor. */
    @Synchronized fun stop(why: String?, only: Int? = null) {
        val w = wanted ?: return
        if (only != null && w.id != only) return
        if (!running) return refuse("refused")
        wanted = null
        encoder?.end()
        encoder = null
        hub.dropPictures()
        ControlService.now?.letGo()
        if (why != null) hub.say("video.stop", "id" to w.id, "why" to why)
        stopping?.let { hub.tell.main.post(it) }
        stopping = null
    }

    fun hear(m: Message): Boolean {
        val mine = m.int("id") == wanted?.id
        when (m.name) {
            "video.shown" -> if (mine) encoder?.shown(m.long("picture"))
            "video.key" -> if (mine) encoder?.key()
            "video.stop" -> if (mine) stop(null)
            else -> return false
        }
        return true
    }
}
