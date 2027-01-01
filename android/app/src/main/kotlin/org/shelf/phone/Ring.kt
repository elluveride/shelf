package org.shelf.phone

import android.media.AudioAttributes
import android.media.AudioManager
import android.media.MediaPlayer
import android.media.RingtoneManager
import android.os.VibrationAttributes
import android.os.VibrationEffect
import android.os.VibratorManager
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.shelf.phone.protocol.Message

/** Find my phone: rings as an alarm, so also when the phone is silent, for a minute at most */
class Ring(hub: Hub) : Feature(hub, Switch.Ring) {
    var ringing by mutableStateOf(false)
        private set
    private var player: MediaPlayer? = null
    private var before = -1
    private val audio = app.getSystemService(AudioManager::class.java)
    private val vibrator = app.getSystemService(VibratorManager::class.java).defaultVibrator

    override fun words() = listOf("ring")
    override fun changed() { if (!on && ringing) hub.tell.main.post(::stop) }

    override fun hear(m: Message): Boolean {
        if (m.name != "ring") return false
        hub.tell.main.post { if (m.yes("on") && on) start() else stop() }
        return true
    }

    private fun start() {
        if (ringing) return
        ringing = true
        before = audio.getStreamVolume(AudioManager.STREAM_ALARM)
        hub.safely("volume") { audio.setStreamVolume(AudioManager.STREAM_ALARM, audio.getStreamMaxVolume(AudioManager.STREAM_ALARM), 0) }
        hub.safely("ring") {
            player = MediaPlayer().apply {
                setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM).build())
                setDataSource(app, RingtoneManager.getActualDefaultRingtoneUri(app, RingtoneManager.TYPE_RINGTONE) ?: RingtoneManager.getActualDefaultRingtoneUri(app, RingtoneManager.TYPE_ALARM)!!)
                isLooping = true
                prepare()
                start()
            }
        }
        vibrator.vibrate(VibrationEffect.createWaveform(longArrayOf(0, 600, 400), 0), VibrationAttributes.createForUsage(VibrationAttributes.USAGE_ALARM))
        hub.tell.show("ring", Tell.OTHER, hub.tell.builder("ask").setContentTitle("${hub.pcName} is looking for this phone").setContentText("Press Stop when you have it").setCategory(android.app.Notification.CATEGORY_ALARM)
            .setOngoing(true).addAction(hub.tell.button("ring", "Stop") { hub.tell.main.post(::stop) }).build())
        hub.say("ringing", "on" to true)
        hub.tell.main.postDelayed(tired, 60000)
    }

    private val tired = Runnable { stop() }

    fun stop() {
        hub.tell.main.removeCallbacks(tired)
        if (!ringing) return
        ringing = false
        player?.release()
        player = null
        vibrator.cancel()
        if (before >= 0) hub.safely("volume") { audio.setStreamVolume(AudioManager.STREAM_ALARM, before, 0) }
        hub.tell.hide("ring", Tell.OTHER)
        hub.say("ringing", "on" to false)
    }
}
