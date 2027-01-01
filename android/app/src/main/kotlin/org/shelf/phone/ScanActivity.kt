package org.shelf.phone

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Matrix
import android.graphics.Paint
import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.camera.core.ImageCapture
import androidx.camera.core.ImageCaptureException
import androidx.camera.core.ImageProxy
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import org.shelf.phone.protocol.Scan
import org.shelf.phone.ui.CameraView
import org.shelf.phone.ui.GlassButton
import org.shelf.phone.ui.GlassDisc
import org.shelf.phone.ui.GlassWord
import org.shelf.phone.ui.ShelfLook
import org.shelf.phone.ui.Symbol
import org.shelf.phone.ui.backdrop
import org.shelf.phone.ui.rememberBackdrop
import java.io.ByteArrayOutputStream
import java.io.File
import java.time.LocalDateTime
import java.time.format.DateTimeFormatter
import kotlin.math.hypot
import kotlin.math.roundToInt

/** Takes pages with the camera, straightens them and sends them to the PC as one PDF. Nothing of it stays on the phone. */
class ScanActivity : ComponentActivity() {
    private val pages = ArrayList<Scan.Page>()
    private var taken by mutableStateOf<Bitmap?>(null)
    private var corners by mutableStateOf(emptyList<Pair<Float, Float>>())
    private var count by mutableIntStateOf(0)
    private var word by mutableStateOf<String?>("Put the page on something darker")

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        enableEdgeToEdge()
        if (checkSelfPermission(android.Manifest.permission.CAMERA) != android.content.pm.PackageManager.PERMISSION_GRANTED) return finish()
        val capture = ImageCapture.Builder().setCaptureMode(ImageCapture.CAPTURE_MODE_MAXIMIZE_QUALITY).build()
        setContent {
            ShelfLook(hub) {
                val behind = rememberBackdrop()
                Box(Modifier.fillMaxSize()) {
                    val picture = taken
                    if (picture == null) {
                        CameraView(Modifier.fillMaxSize().backdrop(behind, Color.Black), more = listOf(capture)) { word = "This phone's camera can't be used" }
                        Row(Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(24.dp), Arrangement.spacedBy(24.dp), Alignment.CenterVertically) {
                            GlassDisc(Symbol.Close, "Close", behind, size = 56) { finish() }
                            GlassDisc(Symbol.Camera, "Take the page", behind, size = 80) { take(capture) }
                            GlassDisc(Symbol.Check, "Send $count pages", behind, size = 56, enabled = count > 0) { send() }
                        }
                    } else {
                        Box(Modifier.fillMaxSize().backdrop(behind, Color.Black), Alignment.Center) { Corners(picture) }
                        Row(Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(24.dp), Arrangement.spacedBy(12.dp)) {
                            GlassButton("Again", behind) { taken = null }
                            GlassButton("Another page", behind) { keep(); taken = null }
                            GlassButton("Send", behind, strong = true) { keep(); send() }
                        }
                    }
                    GlassWord(word, behind, Modifier.align(Alignment.TopCenter).statusBarsPadding().padding(12.dp))
                }
            }
        }
    }

    @androidx.compose.runtime.Composable
    private fun Corners(picture: Bitmap) = BoxWithConstraints(Modifier.padding(24.dp).aspectRatio(picture.width / picture.height.toFloat())) {
        val w = constraints.maxWidth.toFloat()
        val h = constraints.maxHeight.toFloat()
        Image(remember(picture) { picture.asImageBitmap() }, "The page", Modifier.fillMaxSize())
        Canvas(Modifier.fillMaxSize()) {
            val path = Path().apply { corners.forEachIndexed { i, (x, y) -> if (i == 0) moveTo(x * w, y * h) else lineTo(x * w, y * h) }; close() }
            drawPath(path, Color(0xFF0A84FF).copy(alpha = 0.18f))
            drawPath(path, Color(0xFF0A84FF), style = Stroke(3.dp.toPx()))
        }
        corners.forEachIndexed { i, (x, y) ->
            Box(Modifier.offset { IntOffset((x * w).roundToInt() - 24.dp.roundToPx(), (y * h).roundToInt() - 24.dp.roundToPx()) }.size(48.dp).semantics { contentDescription = "Corner ${i + 1}" }
                .pointerInput(i) { detectDragGestures { change, by -> change.consume(); corners = corners.toMutableList().also { val (a, b) = it[i]; it[i] = (a + by.x / w).coerceIn(0f, 1f) to (b + by.y / h).coerceIn(0f, 1f) } } }) {
                Canvas(Modifier.fillMaxSize()) { drawCircle(Color.White, 11.dp.toPx(), Offset(size.width / 2, size.height / 2)); drawCircle(Color(0xFF0A84FF), 8.dp.toPx(), Offset(size.width / 2, size.height / 2)) }
            }
        }
    }

    private fun take(capture: ImageCapture) {
        word = null
        capture.takePicture(ContextCompat.getMainExecutor(this), object : ImageCapture.OnImageCapturedCallback() {
            override fun onCaptureSuccess(image: ImageProxy) {
                val raw = image.use { i -> val b = i.planes[0].buffer; ByteArray(b.remaining()).also(b::get) to i.imageInfo.rotationDegrees }
                hub.later("scan") {
                    val full = BitmapFactory.decodeByteArray(raw.first, 0, raw.first.size)
                    val k = minOf(1f, 2400f / maxOf(full.width, full.height))
                    val right = Bitmap.createBitmap(full, 0, 0, full.width, full.height, Matrix().apply { postScale(k, k); postRotate(raw.second.toFloat()) }, true)
                    val found = find(right)
                    hub.tell.main.post {
                        corners = found ?: listOf(0.08f to 0.08f, 0.92f to 0.08f, 0.92f to 0.92f, 0.08f to 0.92f)
                        word = if (found == null) "Pull the corners onto the page" else null
                        taken = right
                    }
                }
            }
            override fun onError(e: ImageCaptureException) { word = "That didn't work. Try again." }
        })
    }

    private fun find(b: Bitmap): List<Pair<Float, Float>>? {
        val w = 240
        val h = w * b.height / b.width
        val small = Bitmap.createScaledBitmap(b, w, h, true)
        val px = IntArray(w * h).also { small.getPixels(it, 0, w, 0, 0, w, h) }
        return Scan.corners(ByteArray(w * h) { i -> ((px[i] shr 16 and 255) * 54 + (px[i] shr 8 and 255) * 183 + (px[i] and 255) * 19 shr 8).toByte() }, w, h)
    }

    /** The four corners pulled out to a rectangle */
    private fun keep() {
        val b = taken ?: return
        val c = corners.map { (x, y) -> Offset(x * b.width, y * b.height) }
        fun far(a: Offset, d: Offset) = hypot(a.x - d.x, a.y - d.y)
        val w = maxOf(far(c[0], c[1]), far(c[3], c[2])).roundToInt().coerceIn(50, 3000)
        val h = maxOf(far(c[0], c[3]), far(c[1], c[2])).roundToInt().coerceIn(50, 3000)
        val out = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        val m = Matrix().apply { setPolyToPoly(c.flatMap { listOf(it.x, it.y) }.toFloatArray(), 0, floatArrayOf(0f, 0f, w.toFloat(), 0f, w.toFloat(), h.toFloat(), 0f, h.toFloat()), 0, 4) }
        Canvas(out).drawBitmap(b, m, Paint(Paint.FILTER_BITMAP_FLAG))
        val jpeg = ByteArrayOutputStream().also { out.compress(Bitmap.CompressFormat.JPEG, 85, it) }.toByteArray()
        pages += Scan.Page(jpeg, w, h)
        count = pages.size
    }

    private fun send() = hub.later("scan") {
        val name = "Scan " + LocalDateTime.now().format(DateTimeFormatter.ofPattern("yyyy-MM-dd HH.mm")) + ".pdf"
        val copy = File.createTempFile("scan", null, cacheDir).apply { writeBytes(Scan.pdf(pages)) }
        val ok = hub.files.send(listOf(Shared.of(name, "application/pdf", copy)), scan = true)
        hub.tell.main.post { Toast.makeText(this, if (ok) "Sent to ${hub.pcName}" else "${hub.pcName} isn't connected, or takes no files", Toast.LENGTH_SHORT).show(); if (ok) finish() }
    }
}
