package org.shelf.phone

import android.app.Notification
import android.content.ComponentName
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.media.MediaMetadata
import android.media.session.MediaController
import android.media.session.MediaSession
import android.media.session.MediaSessionManager
import android.media.session.PlaybackState
import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.shelf.phone.protocol.Message
import org.shelf.phone.protocol.Names
import java.util.Base64

/** Now Playing both ways: the phone's players for the PC, and the PC's player in the phone's own media controls */
class Media(hub: Hub) : Feature(hub, Switch.Media) {
    private val manager = app.getSystemService(MediaSessionManager::class.java)
    private val me = ComponentName(app, NoteListener::class.java)

    override fun words() = if (NoteListener.now != null) listOf("media") else emptyList()

    // ---- the phone's players
    private inner class Player(val c: MediaController) : MediaController.Callback() {
        val id = c.packageName + "/" + Integer.toHexString(c.sessionToken.hashCode())
        private var said: List<Any?> = emptyList()
        private var art: Any? = null
        override fun onPlaybackStateChanged(s: PlaybackState?) = tell()
        override fun onMetadataChanged(m: MediaMetadata?) = tell()

        fun tell(again: Boolean = false) {
            if (hub.state != Hub.State.Connected || !on) return
            val m = c.metadata ?: return
            val s = c.playbackState ?: return
            val title = m.getString(MediaMetadata.METADATA_KEY_DISPLAY_TITLE) ?: m.getString(MediaMetadata.METADATA_KEY_TITLE) ?: return
            val playing = s.state == PlaybackState.STATE_PLAYING || s.state == PlaybackState.STATE_BUFFERING
            val at = if (playing && s.lastPositionUpdateTime > 0) s.position + ((SystemClock.elapsedRealtime() - s.lastPositionUpdateTime) * s.playbackSpeed).toLong() else s.position
            val can = listOf("play" to (PlaybackState.ACTION_PLAY or PlaybackState.ACTION_PLAY_PAUSE), "pause" to (PlaybackState.ACTION_PAUSE or PlaybackState.ACTION_PLAY_PAUSE), "next" to PlaybackState.ACTION_SKIP_TO_NEXT,
                "previous" to PlaybackState.ACTION_SKIP_TO_PREVIOUS, "seek" to PlaybackState.ACTION_SEEK_TO).filter { s.actions and it.second != 0L }.map { it.first }
            val news = listOf(title, m.getString(MediaMetadata.METADATA_KEY_ARTIST), playing, can, s.position, m.getLong(MediaMetadata.METADATA_KEY_DURATION))
            if (!again && news == said) return
            said = news
            hub.say("media", "id" to id, "app" to hub.notes.label(c.packageName), "title" to Names.line(title), "artist" to Names.line(m.getString(MediaMetadata.METADATA_KEY_ARTIST).orEmpty()),
                "album" to Names.line(m.getString(MediaMetadata.METADATA_KEY_ALBUM).orEmpty()), "playing" to playing, "at" to maxOf(0, at), "length" to maxOf(0, m.getLong(MediaMetadata.METADATA_KEY_DURATION)), "can" to can)
            val picture = m.getBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART) ?: m.getBitmap(MediaMetadata.METADATA_KEY_ART) ?: m.getBitmap(MediaMetadata.METADATA_KEY_DISPLAY_ICON)
            val which = listOf(title, picture?.width, picture?.getPixel(picture.width / 2, picture.height / 2))
            if (picture == null || (!again && which == art)) return
            art = which
            val soft = picture.copy(Bitmap.Config.ARGB_8888, false)
            for (size in listOf(256, 192, 128, 96)) {
                val k = size.toFloat() / maxOf(soft.width, soft.height)
                val small = if (k >= 1) soft else Bitmap.createScaledBitmap(soft, maxOf(1, (soft.width * k).toInt()), maxOf(1, (soft.height * k).toInt()), true)
                small.text(131072)?.let { hub.say("media.art", "id" to id, "png" to it); return }
            }
        }
    }

    private var players = emptyList<Player>()
    private val watch = MediaSessionManager.OnActiveSessionsChangedListener { take(it.orEmpty()) }
    private var watching = false

    private fun take(all: List<MediaController>) {
        val now = all.filter { it.packageName != app.packageName }.distinctBy { it.packageName }.take(3)
        val (keep, old) = players.partition { p -> now.any { it.sessionToken == p.c.sessionToken } }
        old.forEach { it.c.unregisterCallback(it); hub.say("media.gone", "id" to it.id) }
        players = now.map { c -> keep.firstOrNull { it.c.sessionToken == c.sessionToken } ?: Player(c).also { c.registerCallback(it, hub.tell.main); it.tell() } }
    }

    override fun changed() {
        hub.tell.main.post {
            hub.safely("players") {
                if (on && NoteListener.now != null && !watching) {
                    manager.addOnActiveSessionsChangedListener(watch, me, hub.tell.main)
                    watching = true
                    take(manager.getActiveSessions(me))
                } else if (!(on && NoteListener.now != null) && watching) {
                    manager.removeOnActiveSessionsChangedListener(watch)
                    watching = false
                    take(emptyList())
                }
                if (!on) clear()
            }
        }
    }

    override fun arrived() { hub.tell.main.post { players.forEach { it.tell(again = true) } } }
    override fun left() { hub.tell.main.post(::clear) }

    // ---- the PC's player
    class Playing(val id: String, val app: String, val title: String, val artist: String, val album: String, val playing: Boolean, val at: Long, val length: Long, val can: List<String>)

    var pc by mutableStateOf<Playing?>(null)
        private set
    var art by mutableStateOf<Bitmap?>(null)
        private set
    private var artOf = ""
    private var session: MediaSession? = null

    fun ask(what: String, at: Long? = null) { pc?.let { if (what in it.can) hub.say("media.do", "id" to it.id, "what" to what, "at" to at) } }

    private fun clear() {
        pc = null
        art = null
        session?.release()
        session = null
        hub.tell.hide("media", Tell.OTHER)
    }

    private fun show() {
        val p = pc ?: return clear()
        val s = session ?: MediaSession(app, "PC").also {
            session = it
            it.setCallback(object : MediaSession.Callback() {
                override fun onPlay() = ask("play")
                override fun onPause() = ask("pause")
                override fun onSkipToNext() = ask("next")
                override fun onSkipToPrevious() = ask("previous")
                override fun onSeekTo(pos: Long) = ask("seek", pos)
            })
            it.isActive = true
        }
        s.setMetadata(MediaMetadata.Builder().putString(MediaMetadata.METADATA_KEY_TITLE, p.title).putString(MediaMetadata.METADATA_KEY_ARTIST, p.artist).putString(MediaMetadata.METADATA_KEY_ALBUM, p.album)
            .putLong(MediaMetadata.METADATA_KEY_DURATION, p.length).putBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART, art.takeIf { artOf == p.id }).build())
        var can = 0L
        for ((word, bit) in listOf("play" to PlaybackState.ACTION_PLAY, "pause" to PlaybackState.ACTION_PAUSE, "next" to PlaybackState.ACTION_SKIP_TO_NEXT, "previous" to PlaybackState.ACTION_SKIP_TO_PREVIOUS, "seek" to PlaybackState.ACTION_SEEK_TO)) if (word in p.can) can = can or bit
        s.setPlaybackState(PlaybackState.Builder().setActions(can).setState(if (p.playing) PlaybackState.STATE_PLAYING else PlaybackState.STATE_PAUSED, p.at, if (p.playing) 1f else 0f).build())
        hub.tell.show("media", Tell.OTHER, hub.tell.builder("media").setContentTitle(p.title).setContentText(p.artist).setSubText(hub.pcName).setOngoing(p.playing)
            .setStyle(Notification.MediaStyle().setMediaSession(s.sessionToken)).build())
    }

    override fun hear(m: Message): Boolean {
        when (m.name) {
            "media" -> if (on) hub.tell.main.post {
                val p = Playing(m.text("id"), Names.line(m.text("app")), Names.line(m.text("title")), Names.line(m.text("artist")), Names.line(m.text("album")), m.yes("playing"), m.long("at"), m.long("length"), m.words("can"))
                // of several players the one that plays; another one's pause doesn't push it away
                if (pc == null || pc!!.id == p.id || p.playing) { pc = p; show() }
            }
            "media.art" -> if (on) {
                val picture = picture(m.text("png"))
                hub.tell.main.post { if (picture != null) { art = picture; artOf = m.text("id"); show() } }
            }
            "media.gone" -> hub.tell.main.post { if (pc?.id == m.text("id")) clear() }
            "media.do" -> if (on) hub.tell.main.post {
                val c = players.firstOrNull { it.id == m.text("id") }?.c?.transportControls
                when (m.text("what")) {
                    "play" -> c?.play()
                    "pause" -> c?.pause()
                    "next" -> c?.skipToNext()
                    "previous" -> c?.skipToPrevious()
                    "seek" -> c?.seekTo(m.long("at"))
                }
            }
            else -> return false
        }
        return true
    }

    /** Only PNG, and only small ones: the size is looked at before anything is decoded */
    private fun picture(text: String): Bitmap? = runCatching {
        val data = Base64.getDecoder().decode(text)
        val size = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeByteArray(data, 0, data.size, size)
        if (size.outMimeType != "image/png" || size.outWidth !in 1..1024 || size.outHeight !in 1..1024) null else BitmapFactory.decodeByteArray(data, 0, data.size)
    }.getOrNull()
}
