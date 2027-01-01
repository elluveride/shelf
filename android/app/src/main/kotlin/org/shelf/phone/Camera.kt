package org.shelf.phone

import android.app.Service
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Bundle
import android.os.IBinder
import android.util.Size
import android.view.Surface
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.camera.core.CameraSelector
import androidx.camera.core.Preview
import androidx.camera.core.resolutionselector.AspectRatioStrategy
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.LifecycleRegistry
import org.shelf.phone.protocol.Message
import org.shelf.phone.ui.GlassButton
import org.shelf.phone.ui.ShelfLook
import org.shelf.phone.ui.Text
import org.shelf.phone.ui.Type
import org.shelf.phone.ui.backdrop
import org.shelf.phone.ui.dusk
import org.shelf.phone.ui.glass
import org.shelf.phone.ui.rememberBackdrop

/** The phone as the PC's camera, and for scanning. The PC can ask; the camera only starts with a press here. */
class Camera(hub: Hub, private val video: Video) : Feature(hub, Switch.Camera) {
    override fun words() = listOf("camera", "scan")
    override fun changed() { if (!on && video.running && video.wanted?.what == "camera") video.stop("stopped") }

    override fun forgotten() = hub.unask("scan")

    override fun hear(m: Message): Boolean {
        when {
            m.name == "scan.start" -> {
                hub.done(m.int("re"), if (on) null else "not-allowed")
                if (!on) return true
                val open = Intent(app, ScanActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                val go = android.app.PendingIntent.getActivity(app, 11, open, android.app.PendingIntent.FLAG_IMMUTABLE)
                hub.tell.show("scan", Tell.OTHER, hub.tell.builder("ask").setContentTitle("${hub.pcName} wants a scanned document").setContentText("Press here to scan it").setContentIntent(go).setAutoCancel(true).setTimeoutAfter(600_000).build())
                hub.question("scan", "${hub.pcName} wants a scanned document", "Take the pages with this phone's camera. They go to the PC as one file.", "Scan") { yes -> hub.unask("scan"); if (yes) app.startActivity(open) }
            }
            m.name == "video.start" && m.text("what") == "camera" -> {
                if (!on) hub.done(m.int("re"), "not-allowed") else video.ask(m, "${hub.pcName} wants to use this camera", "It starts when you press here, and stops when you say so.", CameraActivity::class.java)
            }
            else -> return false
        }
        return true
    }
}

/** What is on while the PC sees through the camera */
class CameraActivity : ComponentActivity() {
    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        edges()
        window.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (hub.video.wanted?.what != "camera") return finish()
        if (state == null && !hub.video.running) startForegroundService(Intent(this, CameraService::class.java))
        setContent {
            ShelfLook(hub) {
                val behind = rememberBackdrop()
                Box(Modifier.fillMaxSize()) {
                    Box(Modifier.fillMaxSize().backdrop(behind, Color.Black).dusk())
                    Column(Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(18.dp).fillMaxWidth().glass(behind, radius = 34.dp).padding(24.dp), Arrangement.spacedBy(14.dp)) {
                        Text("${hub.pcName} sees through this camera", Type.title)
                        Text("It goes on while you use another app. A notification and Android's green dot say so.")
                        androidx.compose.runtime.CompositionLocalProvider(org.shelf.phone.ui.LocalOnGlass provides true) {
                        GlassButton("Other side", behind, Modifier.fillMaxWidth()) { CameraService.flip() }
                        GlassButton("Stop", behind, Modifier.fillMaxWidth(), strong = true) { hub.video.stop("stopped"); finish() }
                        }
                    }
                }
            }
        }
    }

    override fun onResume() { super.onResume(); CameraService.ended = ::finish }
}

class CameraService : Service(), LifecycleOwner {
    override val lifecycle = LifecycleRegistry(this)
    private var provider: ProcessCameraProvider? = null
    private var front = false
    private var mine = 0

    override fun onBind(i: Intent?): IBinder? = null

    override fun onStartCommand(i: Intent?, flags: Int, id: Int): Int {
        val n = hub.tell.builder("line").setContentTitle("${hub.pcName} sees through the camera").setOngoing(true).addAction(hub.tell.button("video/stop", "Stop") { hub.video.stop("stopped") }).build()
        ServiceCompat.startForeground(this, 21, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_CAMERA)
        front = hub.video.wanted?.front == true
        mine = hub.video.wanted?.id ?: 0
        now = this
        lifecycle.currentState = Lifecycle.State.RESUMED
        val coming = ProcessCameraProvider.getInstance(this)
        coming.addListener({ hub.safely("camera") { provider = coming.get(); bind() } ; if (provider == null) { hub.video.refuse("failed"); stopSelf() } }, ContextCompat.getMainExecutor(this))
        return START_NOT_STICKY
    }

    private fun bind() {
        val w = hub.video.wanted?.takeIf { it.id == mine } ?: return end()      // taken back meanwhile (unpaired, say): no service that holds the camera for nobody
        val p = provider ?: return
        // the side asked for, or the one there is
        val sides = listOf(CameraSelector.DEFAULT_FRONT_CAMERA, CameraSelector.DEFAULT_BACK_CAMERA).let { if (front) it else it.reversed() }
        val side = sides.firstOrNull { p.hasCamera(it) } ?: run { hub.video.refuse("failed"); return stopSelf() }
        val size = if (w.most >= 1920) Size(1920, 1080) else Size(1280, 720)
        val preview = Preview.Builder().setResolutionSelector(ResolutionSelector.Builder().setAspectRatioStrategy(AspectRatioStrategy.RATIO_16_9_FALLBACK_AUTO_STRATEGY).setResolutionStrategy(ResolutionStrategy(size, ResolutionStrategy.FALLBACK_RULE_CLOSEST_LOWER_THEN_HIGHER)).build())
            .setTargetRotation(Surface.ROTATION_0).build()
        preview.setSurfaceProvider(ContextCompat.getMainExecutor(this)) { request ->
            val turn = p.getCameraInfo(side).getSensorRotationDegrees(Surface.ROTATION_0) / 90
            val to = hub.video.begin(request.resolution.width, request.resolution.height, turn, ::end)
            if (to == null) request.willNotProvideSurface() else request.provideSurface(to, ContextCompat.getMainExecutor(this)) { }
        }
        p.unbindAll()
        p.bindToLifecycle(this, side, preview)
    }

    private fun end() {
        provider?.unbindAll()
        lifecycle.currentState = Lifecycle.State.DESTROYED
        now = null
        ended?.invoke()
        ended = null
        stopSelf()
    }

    override fun onDestroy() { hub.video.stop("stopped", mine); super.onDestroy() }

    companion object {
        private var now: CameraService? = null
        var ended: (() -> Unit)? = null
        fun flip() { now?.run { front = !front; hub.safely("camera") { bind() } } }
    }
}
