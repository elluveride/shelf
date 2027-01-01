package org.shelf.phone.ui

import android.graphics.SurfaceTexture
import android.view.Surface
import android.view.TextureView
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
import androidx.camera.core.Preview
import androidx.camera.core.UseCase
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.content.ContextCompat
import androidx.lifecycle.compose.LocalLifecycleOwner
import com.google.zxing.BarcodeFormat
import com.google.zxing.BinaryBitmap
import com.google.zxing.DecodeHintType
import com.google.zxing.MultiFormatReader
import com.google.zxing.PlanarYUVLuminanceSource
import com.google.zxing.common.GlobalHistogramBinarizer
import com.google.zxing.common.HybridBinarizer
import java.util.concurrent.Executors

/** What the back camera sees, filling its place. `more` are further uses of the same camera; `failed` is called when there is none. */
@Composable
fun CameraView(modifier: Modifier = Modifier, selector: CameraSelector = CameraSelector.DEFAULT_BACK_CAMERA, more: List<UseCase> = emptyList(), failed: () -> Unit = {}) {
    val context = LocalContext.current
    val owner = LocalLifecycleOwner.current
    val view = remember { TextureView(context) }
    DisposableEffect(selector) {
        val preview = Preview.Builder().build()
        val coming = ProcessCameraProvider.getInstance(context)
        var gone = false
        preview.setSurfaceProvider(ContextCompat.getMainExecutor(context)) { request ->
            val size = request.resolution
            fun give(t: SurfaceTexture) {
                t.setDefaultBufferSize(size.width, size.height)
                val s = Surface(t)
                request.provideSurface(s, ContextCompat.getMainExecutor(context)) { s.release() }
            }
            // the picture comes lying on its side; TextureView stretches it to its own size, so it is put right to fill the place
            fun fit(w: Int, h: Int) {
                val k = maxOf(w / size.height.toFloat(), h / size.width.toFloat())
                view.setTransform(android.graphics.Matrix().apply { setScale(size.height * k / w, size.width * k / h, w / 2f, h / 2f) })
            }
            view.surfaceTextureListener = object : TextureView.SurfaceTextureListener {
                override fun onSurfaceTextureAvailable(t: SurfaceTexture, w: Int, h: Int) { give(t); fit(w, h) }
                override fun onSurfaceTextureSizeChanged(t: SurfaceTexture, w: Int, h: Int) = fit(w, h)
                override fun onSurfaceTextureDestroyed(t: SurfaceTexture) = true
                override fun onSurfaceTextureUpdated(t: SurfaceTexture) = Unit
            }
            view.surfaceTexture?.let { give(it); fit(view.width, view.height) }
        }
        coming.addListener({
            if (!gone) runCatching { coming.get().run { unbindAll(); bindToLifecycle(owner, selector, preview, *more.toTypedArray()) } }.onFailure { failed() }
        }, ContextCompat.getMainExecutor(context))
        onDispose { gone = true; if (coming.isDone) runCatching { coming.get().unbindAll() } }
    }
    AndroidView({ view }, modifier)
}

/** Reads QR codes, ten times a second at most, and hands on the first that looks like ours. `other`: there is a code, but not one of ours. */
class CodeReader(private val other: () -> Unit = {}, private val found: (String) -> Unit) : ImageAnalysis.Analyzer {
    private val reader = MultiFormatReader().apply { setHints(mapOf(DecodeHintType.POSSIBLE_FORMATS to listOf(BarcodeFormat.QR_CODE), DecodeHintType.TRY_HARDER to true)) }
    private var last = 0L
    private var done = false

    override fun analyze(image: ImageProxy): Unit = image.use {
        val now = System.nanoTime()
        if (done || now - last < 100_000_000) return@use
        last = now
        val p = it.planes[0]
        val bytes = ByteArray(p.buffer.remaining()).also(p.buffer::get)
        text(bytes, p.rowStride, it.width, it.height)?.let { t -> if (t.startsWith("SHELF-PHONE:")) { done = true; found(t) } else other() }
        Unit
    }

    /** Two ways to tell black from white: one copes with shadows, the other with a code so near that its squares are large */
    fun text(grey: ByteArray, stride: Int, width: Int, height: Int): String? {
        val source = PlanarYUVLuminanceSource(grey, stride, height, 0, 0, width, height, false)
        for (way in listOf(HybridBinarizer(source), GlobalHistogramBinarizer(source))) {
            try { return reader.decodeWithState(BinaryBitmap(way)).text } catch (_: Exception) { } finally { reader.reset() }
        }
        return null
    }

    fun use(): ImageAnalysis = ImageAnalysis.Builder().setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST).build().also { it.setAnalyzer(Executors.newSingleThreadExecutor(), this) }
}
