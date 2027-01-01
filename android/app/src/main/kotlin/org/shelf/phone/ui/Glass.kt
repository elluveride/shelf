package org.shelf.phone.ui

import android.graphics.RenderEffect
import android.graphics.RuntimeShader
import android.graphics.Shader
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.AnimationVector1D
import androidx.compose.animation.core.spring
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.runtime.Composable
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.RoundRect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.asComposeRenderEffect
import androidx.compose.ui.graphics.drawscope.ContentDrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.layer.GraphicsLayer
import androidx.compose.ui.graphics.layer.drawLayer
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.LayoutCoordinates
import androidx.compose.ui.layout.positionInRoot
import androidx.compose.ui.node.CompositionLocalConsumerModifierNode
import androidx.compose.ui.node.DrawModifierNode
import androidx.compose.ui.node.GlobalPositionAwareModifierNode
import androidx.compose.ui.node.ModifierNodeElement
import androidx.compose.ui.node.ObserverModifierNode
import androidx.compose.ui.node.currentValueOf
import androidx.compose.ui.node.invalidateDraw
import androidx.compose.ui.node.observeReads
import androidx.compose.ui.node.requireGraphicsContext
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.launch
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.min
import kotlin.math.tanh

/*
 * Liquid Glass for the phone. What lies behind is drawn into a layer (Backdrop); each piece of glass draws its part of that layer again, a little
 * blurred, bent at the edge as by a lens, and lit along the rim. It is the same lens as kwin/effects/glass/shaders/onscreen_glass.frag, with the same
 * values from design/tokens.json. Glass is for bars, buttons and sheets; lists and texts stand on solid ground.
 *
 * Without the lens (power saving, "Less transparency") the same pieces are plain surfaces with a hairline.
 */

/**
 * The phone's own numbers. The desktop's blur (12-15 pt) and its tint hide the bend on something as small as a button, so small glass is clear and blurs
 * little; a sheet with sentences on it is thicker. What keeps labels readable is LIMIT: as contrast counts it, black at 85 % has at least 4.5:1 on a grey of
 * 0.54, white on one of 0.34 (tools/dev/phone-glass.py measures it).
 */
private const val BLUR_SMALL = 2f
private const val BLUR_LARGE = 7f
private const val TINT_SMALL = 0.34f
private const val LIMIT_LIGHT = 0.46f
private const val LIMIT_DARK = 0.34f
private const val LIMIT_TINTED = 0.42f
private val MARGIN = 20.dp

private const val LENS = """
uniform shader content;
uniform float4 box;
uniform float limit, dark;
uniform float radius, band, strength, px, saturation, glow, rimAlpha, edgeAlpha, noise, press;
uniform float2 touch;
layout(color) uniform half4 tint;

half4 main(float2 p) {
    float2 h = (box.zw - box.xy) * 0.5;
    float2 from0 = p - (box.xy + box.zw) * 0.5;
    float2 side = float2(from0.x < 0.0 ? -1.0 : 1.0, from0.y < 0.0 ? -1.0 : 1.0);
    float2 q = abs(from0) - h + radius;
    float2 out1 = max(q, float2(0.0));
    float d = min(max(q.x, q.y), 0.0) + length(out1) - radius;
    half cover = half(clamp(0.5 - d, 0.0, 1.0));
    if (cover <= 0.0) return half4(0.0);
    float depth = max(-d, 0.0);
    // two edges' bands may meet in the middle of something small but not overlap: that would be a seam
    float b = min(band, min(h.x, h.y));
    bool edge = depth < b;
    float2 n = side * (q.x > 0.0 && q.y > 0.0 ? normalize(q) : (q.x > q.y ? float2(1.0, 0.0) : float2(0.0, 1.0)));
    float t = edge ? 1.0 - depth / b : 0.0;
    half3 c = content.eval(p - n * strength * (b / band) * t * t).rgb;
    half grey = dot(c, half3(0.2126, 0.7152, 0.0722));
    c = clamp(mix(half3(grey), c, half(saturation)), 0.0, 1.0);
    c = mix(c, tint.rgb, tint.a);           // a colour uniform is not premultiplied
    // whatever lies behind, black labels stand on something light enough and white ones on something dark enough; the colour stays
    float bright = dot(c, half3(0.2126, 0.7152, 0.0722));
    float x = dark > 0.5 ? bright : 1.0 - bright;
    float from = limit * 0.6;
    if (limit > 0.0 && x > from) {
        float y = from + (limit - from) * (1.0 - exp((from - x) / (limit - from)));
        c = clamp(c + half3(half(dark > 0.5 ? y - x : x - y)), 0.0, 1.0);
    }
    c += half(noise * (fract(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453) - 0.5));
    if (depth < glow * 1.5) {
    // light from above left: the rim facing it and the one across from it shine, the sides less
    float facing = 0.35 + 0.65 * abs(dot(n, normalize(float2(-0.45, -0.9))));
    float line = smoothstep(2.0 * px, 0.6 * px, depth);
    float fade = exp(-3.0 * depth / glow);
    c = mix(c, half3(1.0), half(rimAlpha * facing * max(line, 0.25 * fade)));
    c *= half(1.0 - edgeAlpha * (1.0 - facing) * line);
    }
    // the finger's light
    if (press > 0.0) c += half3(half(press * 0.16 * exp(-dot(p - touch, p - touch) / (h.y * h.y * 3.0 + 1.0))));
    return half4(clamp(c, 0.0, 1.0), 1.0) * cover;
}
"""

/** What lies behind the glass. Put Modifier.backdrop on it and the glass beside it, never inside. */
@Stable
class Backdrop {
    internal var layer by mutableStateOf<GraphicsLayer?>(null)
    internal var at by mutableStateOf(Offset.Zero)
    internal var ground by mutableStateOf(Color.Transparent)
}

@Composable fun rememberBackdrop() = remember { Backdrop() }

fun Modifier.backdrop(b: Backdrop, ground: Color = Color.Transparent): Modifier = this then BackdropElement(b, ground)

private data class BackdropElement(val b: Backdrop, val ground: Color) : ModifierNodeElement<BackdropNode>() {
    override fun create() = BackdropNode(b, ground)
    override fun update(node: BackdropNode) { node.b = b; node.ground = ground; node.invalidateDraw() }
}

private class BackdropNode(var b: Backdrop, var ground: Color) : Modifier.Node(), DrawModifierNode, GlobalPositionAwareModifierNode {
    private var layer: GraphicsLayer? = null
    override fun onAttach() { layer = requireGraphicsContext().createGraphicsLayer() }
    override fun onDetach() {
        layer?.let(requireGraphicsContext()::releaseGraphicsLayer)
        if (b.layer === layer) b.layer = null
        layer = null
    }
    override fun onGloballyPositioned(coordinates: LayoutCoordinates) { b.at = coordinates.positionInRoot() }
    override fun ContentDrawScope.draw() {
        val l = layer ?: return drawContent()
        l.record { if (ground != Color.Transparent) drawRect(ground); this@draw.drawContent() }
        drawLayer(l)
        b.layer = l
    }
}

/** How a piece of glass is pressed: it gives a little towards the finger, swells, and is lit there */
@Stable
class Press(private val calm: Boolean) {
    internal val down = Animatable(0f)
    internal val dx = Animatable(0f)
    internal val dy = Animatable(0f)
    internal var at by mutableStateOf(Offset.Zero)
    val amount: Float get() = down.value

    internal suspend fun follow(touch: Offset, moved: Offset) {
        at = touch
        if (calm) return
        dx.snapTo(moved.x)
        dy.snapTo(moved.y)
    }

    internal fun springBack(scope: kotlinx.coroutines.CoroutineScope) {
        scope.launch { down.animateTo(0f, Springs.momentum) }
        scope.launch { dx.animateTo(0f, Springs.momentum) }
        scope.launch { dy.animateTo(0f, Springs.momentum) }
    }
}

object Springs {
    /** Apple's response in seconds as stiffness: (2 pi / response) squared */
    private fun stiffness(response: Float) = (2 * PI / response).let { (it * it).toFloat() }
    val calm = spring<Float>(Tokens.springDamping, stiffness(Tokens.springResponse))
    val momentum = spring<Float>(Tokens.momentumDamping, stiffness(Tokens.springResponse))
    val grow = spring<Float>(Tokens.growDamping, stiffness(Tokens.growResponse))
}

@Composable fun rememberPress(): Press { val calm = LocalLook.current.calm; return remember(calm) { Press(calm) } }

/** Swells and leans after the finger, like a drop. Goes in front of Modifier.glass. Clicks still work: nothing is consumed. */
fun Modifier.pressable(p: Press): Modifier = composed {
    val scope = rememberCoroutineScope()
    val calm = LocalLook.current.calm
    graphicsLayer {
        if (calm) return@graphicsLayer
        val w = size.width.coerceAtLeast(1f)
        val h = size.height.coerceAtLeast(1f)
        val reach = 14.dp.toPx()                     // it never leaves its place by more than a part of this
        val x = tanh(p.dx.value / (reach * 6)) * reach
        val y = tanh(p.dy.value / (reach * 6)) * reach
        translationX = x * 0.55f
        translationY = y * 0.55f
        val swell = p.down.value * 5.dp.toPx()
        scaleX = 1f + swell / w + (abs(x) - abs(y) * 0.5f) / w * 0.6f
        scaleY = 1f + swell / h + (abs(y) - abs(x) * 0.5f) / h * 0.35f
    }.pointerInput(p) {
        awaitEachGesture {
            val first = awaitFirstDown(requireUnconsumed = false)
            scope.launch { p.follow(first.position, Offset.Zero) }
            scope.launch { p.down.animateTo(1f, Springs.grow) }
            while (true) {
                val change = awaitPointerEvent().changes.firstOrNull { it.id == first.id } ?: break
                if (!change.pressed) break
                val now = change.position
                scope.launch { p.follow(now, now - first.position) }
            }
            p.springBack(scope)
        }
    }
}

/**
 * Glass over what the backdrops hold, the lowest first. `clear` leaves the tint out: for a drop that moves over something which has to stay readable
 * through it. `tint` replaces the usual one, for a prominent button.
 */
fun Modifier.glass(vararg behind: Backdrop, radius: Dp = 1000.dp, tint: Color? = null, clear: Float = 0f, press: Press? = null, shadow: Boolean = true): Modifier =
    this then GlassElement(behind.toList(), radius, tint, clear, press, shadow)

private data class GlassElement(val behind: List<Backdrop>, val radius: Dp, val tint: Color?, val clear: Float, val press: Press?, val shadow: Boolean) : ModifierNodeElement<GlassNode>() {
    override fun create() = GlassNode(this)
    override fun update(node: GlassNode) { node.e = this; node.invalidateDraw() }
}

/** Where a piece of glass stands, as if it weren't swollen: seen through it, things are bigger, but in the same place */
private fun LayoutCoordinates.still() = localToRoot(Offset(size.width / 2f, size.height / 2f)) - Offset(size.width / 2f, size.height / 2f)

private class GlassNode(var e: GlassElement) : Modifier.Node(), DrawModifierNode, GlobalPositionAwareModifierNode, CompositionLocalConsumerModifierNode, ObserverModifierNode {
    private var layer: GraphicsLayer? = null
    private var shade: GraphicsLayer? = null
    private var at by mutableStateOf(Offset.Zero)
    private var look: Look? = null
    private val shader by lazy { RuntimeShader(LENS) }
    private var made: List<Any?> = emptyList()
    private var shaded: List<Any?> = emptyList()

    override fun onAttach() {
        layer = requireGraphicsContext().createGraphicsLayer()
        shade = requireGraphicsContext().createGraphicsLayer()
        onObservedReadsChanged()
    }
    override fun onDetach() {
        layer?.let(requireGraphicsContext()::releaseGraphicsLayer)
        shade?.let(requireGraphicsContext()::releaseGraphicsLayer)
        layer = null
        shade = null
        made = emptyList()
        shaded = emptyList()
    }
    override fun onObservedReadsChanged() { observeReads { look = currentValueOf(LocalLook) }; invalidateDraw() }
    override fun onGloballyPositioned(coordinates: LayoutCoordinates) { at = coordinates.still() }

    override fun ContentDrawScope.draw() {
        val look = look ?: return drawContent()
        val r = min(e.radius.toPx(), size.minDimension / 2)
        val shape = Path().apply { addRoundRect(RoundRect(Rect(Offset.Zero, size), CornerRadius(r))) }
        if (e.shadow) shadow(shape, r, look)
        val l = layer
        val ground = (e.tint ?: look.colors.glassTint)
        if (l == null || !look.glass || e.behind.any { it.layer == null }) {
            // solid ground: no lens, a hairline that says where it ends
            if (e.clear < 1f) drawPath(shape, ground.copy(alpha = 1f - e.clear * 0.85f))
            else drawPath(shape, look.colors.control)
            drawPath(shape, look.colors.separator, style = Stroke(1.dp.toPx()))
            return drawContent()
        }
        val m = ceil(MARGIN.toPx())                 // what the blur and the lens may see of beyond the edge
        val whole = IntSize(ceil(size.width + 2 * m).toInt(), ceil(size.height + 2 * m).toInt())
        l.record(Density(density, fontScale), LayoutDirection.Ltr, whole) {
            drawRect(look.colors.page)
            for (b in e.behind) b.layer?.let { translate(m + b.at.x - at.x, m + b.at.y - at.y) { drawLayer(it) } }
        }
        val thick = ((size.minDimension / density - 72f) / 90f).coerceIn(0f, 1f)
        val alpha = (if (e.tint != null) 0.82f else TINT_SMALL + (Tokens.glassTintAlpha - TINT_SMALL) * thick) * (1f - e.clear)
        val p = e.press
        val key = listOf(size, r, ground, alpha, look.dark, p?.amount, p?.at, density)
        if (key != made) {                           // a new effect only when something about the glass has changed, not when the page scrolls
            made = key
            shader.setFloatUniform("box", m, m, m + size.width, m + size.height)
            shader.setFloatUniform("radius", r)
            // the drop over the tab bar is a thinner lens, so that the names stay readable in it
            val thin = 1f - 0.45f * e.clear
            shader.setFloatUniform("band", Tokens.glassBand.dp.toPx() * thin)
            shader.setFloatUniform("strength", Tokens.glassStrength.dp.toPx() * thin)
            shader.setFloatUniform("px", Tokens.glassRimWidth.dp.toPx())
            shader.setFloatUniform("glow", Tokens.glassGlow.dp.toPx())
            shader.setFloatUniform("rimAlpha", Tokens.glassRimAlpha * (if (look.dark) 0.7f else 1f))
            shader.setFloatUniform("edgeAlpha", Tokens.glassEdgeAlpha)
            shader.setFloatUniform("saturation", if (e.clear > 0.5f) 1f else Tokens.glassSaturation)
            shader.setFloatUniform("noise", Tokens.glassNoise)
            shader.setFloatUniform("dark", if (look.dark || e.tint != null) 1f else 0f)        // a tinted one has white labels
            shader.setFloatUniform("limit", if (e.clear > 0.5f) 0f else if (e.tint != null) LIMIT_TINTED else if (look.dark) LIMIT_DARK else LIMIT_LIGHT)
            shader.setFloatUniform("press", p?.amount ?: 0f)
            shader.setFloatUniform("touch", m + (p?.at?.x ?: 0f), m + (p?.at?.y ?: 0f))
            shader.setColorUniform("tint", ground.copy(alpha = alpha).toArgb())
            val lens = RenderEffect.createRuntimeShaderEffect(shader, "content")
            val blur = (BLUR_SMALL + (BLUR_LARGE - BLUR_SMALL) * thick).dp.toPx() * (1f - 0.8f * e.clear)
            l.renderEffect = RenderEffect.createChainEffect(lens, RenderEffect.createBlurEffect(blur, blur, Shader.TileMode.CLAMP)).asComposeRenderEffect()
        }
        l.topLeft = IntOffset.Zero
        translate(-m, -m) { drawLayer(l) }
        drawContent()
    }

    /** Soft, and only outside: under clear glass it would be seen as dirt */
    private fun ContentDrawScope.shadow(shape: Path, r: Float, look: Look) {
        val s = shade ?: return
        val reach = 24.dp.toPx()
        val key = listOf(size, r, look.dark, density)
        if (key != shaded) s.record(Density(density, fontScale), LayoutDirection.Ltr, IntSize((size.width + 2 * reach).toInt(), (size.height + 2 * reach).toInt())) {
            translate(reach, reach + 5.dp.toPx()) { drawPath(shape, Color.Black.copy(alpha = if (look.dark) 0.4f else 0.16f)) }
        }
        if (key != shaded) s.renderEffect = androidx.compose.ui.graphics.BlurEffect(8.dp.toPx(), 8.dp.toPx(), androidx.compose.ui.graphics.TileMode.Decal)
        shaded = key
        drawContext.canvas.save()
        drawContext.canvas.clipPath(shape, androidx.compose.ui.graphics.ClipOp.Difference)
        translate(-reach, -reach) { drawLayer(s) }
        drawContext.canvas.restore()
    }
}
