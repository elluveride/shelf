package org.shelf.phone

import android.app.Activity
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionConfig
import android.media.projection.MediaProjectionManager
import android.os.Build
import android.os.Bundle
import android.os.IBinder
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.app.ServiceCompat
import org.shelf.phone.protocol.Message

/** The phone's screen on the PC. Android asks for every session, shows it in the status bar and ends it when the phone is locked. */
class Screen(hub: Hub, private val video: Video) : Feature(hub, Switch.Screen) {
    override fun words() = listOf("screen")
    override fun changed() { if (!on && video.running && video.wanted?.what == "screen") video.stop("stopped") }
    override fun left() { video.stop(null) }
    override fun hear(m: Message): Boolean {
        if (m.name != "video.start") return video.hear(m)
        if (m.text("what") != "screen") return false
        if (!on) hub.done(m.int("re"), "not-allowed")
        else video.ask(m, "${hub.pcName} wants to show this phone's screen", "Android asks you once more. Everything on the screen can then be seen there.", ScreenActivity::class.java)
        return true
    }
}

/** Invisible: brings Android's own question, because only a window may ask it */
class ScreenActivity : ComponentActivity() {
    /** Who asked. Android's question may stay open while this phone is unpaired and paired with another PC: yes counts only for the one it was asked for */
    private companion object { var asked: Wanted? = null }      // outlives this window, which Android makes anew when the phone is turned
    private val ask = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { r ->
        val data = r.data
        if (asked == null || asked !== hub.video.wanted) return@registerForActivityResult finish()
        if (r.resultCode == Activity.RESULT_OK && data != null) startForegroundService(Intent(this, ScreenService::class.java).putExtra("data", data)) else hub.video.refuse("refused")
        finish()
    }

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        if (state != null) return
        asked = hub.video.wanted?.takeIf { it.what == "screen" } ?: return finish()
        val m = getSystemService(MediaProjectionManager::class.java)
        ask.launch(if (Build.VERSION.SDK_INT >= 34) m.createScreenCaptureIntent(MediaProjectionConfig.createConfigForDefaultDisplay()) else m.createScreenCaptureIntent())
    }
}

class ScreenService : Service() {
    private var projection: MediaProjection? = null
    private var display: VirtualDisplay? = null
    private var size = 0 to 0
    private var mine = 0

    override fun onBind(i: Intent?): IBinder? = null

    override fun onStartCommand(i: Intent?, flags: Int, id: Int): Int {
        val data = i?.getParcelableExtra("data", Intent::class.java) ?: return START_NOT_STICKY.also { stopSelf() }
        val n = hub.tell.builder("line").setContentTitle("${hub.pcName} shows this screen").setOngoing(true).addAction(hub.tell.button("video/stop", "Stop") { hub.video.stop("stopped") }).build()
        ServiceCompat.startForeground(this, 20, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION)
        mine = hub.video.wanted?.id ?: 0
        hub.safely("screen") {
            val p = getSystemService(MediaProjectionManager::class.java).getMediaProjection(Activity.RESULT_OK, data) ?: return@safely
            projection = p
            p.registerCallback(object : MediaProjection.Callback() {
                override fun onStop() { hub.video.stop(if (getSystemService(android.app.KeyguardManager::class.java).isKeyguardLocked) "locked" else "stopped", mine) }
            }, hub.tell.main)
            show()
            getSystemService(DisplayManager::class.java).registerDisplayListener(turned, hub.tell.main)
        }
        if (display == null) { hub.video.refuse("failed"); end() }
        return START_NOT_STICKY
    }

    private val turned = object : DisplayManager.DisplayListener {
        override fun onDisplayAdded(id: Int) = Unit
        override fun onDisplayRemoved(id: Int) = Unit
        override fun onDisplayChanged(id: Int) { hub.safely("screen") { show() } }
    }

    /** The same news on another way: the order of the two isn't promised, and show() only does something when the size is new */
    override fun onConfigurationChanged(c: android.content.res.Configuration) { super.onConfigurationChanged(c); hub.safely("screen") { if (display != null) show() } }

    private fun show() {
        val w = hub.video.wanted?.takeIf { it.id == mine } ?: return
        val b = (getSystemService(Context.WINDOW_SERVICE) as WindowManager).maximumWindowMetrics.bounds
        val now = Encoder.size(b.width(), b.height(), w.most)
        if (now == size) return
        size = now
        val surface = hub.video.begin(now.first, now.second, 0, ::end) ?: return
        val dpi = resources.configuration.densityDpi
        val d = display
        if (d == null) display = projection!!.createVirtualDisplay("Shelf", now.first, now.second, dpi, DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR, surface, null, null)
        else { d.surface = null; d.resize(now.first, now.second, dpi); d.surface = surface }
    }

    private fun end() {
        runCatching { getSystemService(DisplayManager::class.java).unregisterDisplayListener(turned) }
        display?.release()
        display = null
        projection?.stop()
        projection = null
        stopSelf()
    }

    override fun onDestroy() { hub.video.stop("stopped", mine); super.onDestroy() }
}
