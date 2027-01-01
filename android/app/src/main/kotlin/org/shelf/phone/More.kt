package org.shelf.phone

import android.Manifest.permission as P
import android.app.NotificationManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.media.AudioManager
import android.telecom.TelecomManager
import android.telephony.TelephonyManager
import androidx.core.content.ContextCompat
import org.shelf.phone.protocol.Message

object More {
    fun features(hub: Hub, video: Video): List<Feature> = listOf(Calls(hub), Focus(hub), Screen(hub, video), Control(hub, video), Camera(hub, video))
}

/** Who is calling; silence, decline and answer. The voices stay on the phone: docs/phone.md, Calls. */
class Calls(hub: Hub) : Feature(hub, Switch.Calls) {
    private val telecom = app.getSystemService(TelecomManager::class.java)
    private val audio = app.getSystemService(AudioManager::class.java)
    private val texts get() = hub.features.filterIsInstance<Texts>().first()
    private fun may(p: String) = app.checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED
    private var watching = false
    private var id = ""
    private var state = "ended"
    private var number: String? = null
    private var began = 0L
    private var muted = false

    override fun words() = listOfNotNull("calls", "calls.answer".takeIf { may(P.ANSWER_PHONE_CALLS) })

    private val watch = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
            val now = i.getStringExtra(TelephonyManager.EXTRA_STATE) ?: return
            @Suppress("DEPRECATION") val from = i.getStringExtra(TelephonyManager.EXTRA_INCOMING_NUMBER)
            hub.later("call") { change(now, from) }
        }
    }

    override fun changed() {
        if (on && !watching) { ContextCompat.registerReceiver(app, watch, IntentFilter(TelephonyManager.ACTION_PHONE_STATE_CHANGED), ContextCompat.RECEIVER_EXPORTED); watching = true }
        if (!on && watching) { app.unregisterReceiver(watch); watching = false }
    }

    override fun arrived() = hub.later("call") { if (on && state != "ended") tell() }

    private fun change(now: String, from: String?) {
        // Android says everything twice: without the number, and with it for those who may know it
        if (!from.isNullOrEmpty()) number = from
        when (now) {
            TelephonyManager.EXTRA_STATE_RINGING -> {
                if (state != "ringing") { began = System.currentTimeMillis(); id = "c$began" }
                state = "ringing"
                if (from == null && may(P.READ_CALL_LOG)) return
            }
            TelephonyManager.EXTRA_STATE_OFFHOOK -> {
                if (state == "active") return
                if (state == "ended") { began = System.currentTimeMillis(); id = "c$began" }
                state = "active"
            }
            else -> {
                if (state == "ended") return
                state = "ended"
            }
        }
        tell()
        if (state != "ringing") loud()
        if (state == "ended") number = null
    }

    private fun tell() {
        val can = when (state) {
            "ringing" -> listOf("silence") + if (may(P.ANSWER_PHONE_CALLS)) listOf("decline", "answer") else emptyList()
            "active" -> if (may(P.ANSWER_PHONE_CALLS)) listOf("decline") else emptyList()
            else -> emptyList()
        }
        hub.say("call", "id" to id, "state" to state, "number" to number, "name" to number?.let { texts.person(it)["name"] }, "when" to began, "can" to can)
    }

    private fun loud() { if (muted) { muted = false; hub.safely("ring") { audio.adjustStreamVolume(AudioManager.STREAM_RING, AudioManager.ADJUST_UNMUTE, 0) } } }

    @Suppress("DEPRECATION", "MissingPermission")
    override fun hear(m: Message): Boolean {
        if (m.name != "call.do") return false
        hub.later("call") {
            val re = m.int("re")
            if (!on || m.text("id") != id || state == "ended") { hub.done(re, if (on) "gone" else "not-allowed"); return@later }
            val ok = runCatching {
                when (m.text("what")) {
                    // Android keeps silenceRinger for the system: the ring's volume goes down instead, until this call is over
                    "silence" -> { audio.adjustStreamVolume(AudioManager.STREAM_RING, AudioManager.ADJUST_MUTE, 0); muted = true; true }
                    "decline" -> telecom.endCall()
                    else -> state == "ringing" && run { telecom.acceptRingingCall(); true }
                }
            }.getOrDefault(false)
            hub.done(re, if (ok) null else "failed")
        }
        return true
    }
}

/** Do Not Disturb the same on both. Only what somebody changes here is said, never an echo. */
class Focus(hub: Hub) : Feature(hub, Switch.Focus) {
    private val manager = app.getSystemService(NotificationManager::class.java)
    private var last: Boolean? = null
    private var watching = false
    override fun words() = listOf("focus")

    private fun now() = manager.currentInterruptionFilter != NotificationManager.INTERRUPTION_FILTER_ALL

    private val watch = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
            val it = now()
            if (it == last) return
            last = it
            hub.say("focus", "on" to it)
        }
    }

    override fun changed() {
        if (on && !watching) { last = now(); ContextCompat.registerReceiver(app, watch, IntentFilter(NotificationManager.ACTION_INTERRUPTION_FILTER_CHANGED), ContextCompat.RECEIVER_EXPORTED); watching = true }
        if (!on && watching) { app.unregisterReceiver(watch); watching = false }
    }

    override fun hear(m: Message): Boolean {
        if (m.name != "focus") return false
        if (on && now() != m.yes("on")) {
            last = m.yes("on")
            manager.setInterruptionFilter(if (m.yes("on")) NotificationManager.INTERRUPTION_FILTER_PRIORITY else NotificationManager.INTERRUPTION_FILTER_ALL)
        }
        return true
    }
}
