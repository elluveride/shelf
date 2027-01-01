package org.shelf.phone.ui

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.snap
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicText
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.CompositingStrategy
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.paneTitle
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.launch
import kotlin.math.abs
import kotlin.math.roundToInt

@Composable
fun Text(text: String, style: TextStyle = Type.body, color: Color = LocalLook.current.colors.label, modifier: Modifier = Modifier, lines: Int = Int.MAX_VALUE, center: Boolean = false) =
    BasicText(text, modifier, style.copy(color = color, textAlign = if (center) TextAlign.Center else TextAlign.Start), maxLines = lines, overflow = TextOverflow.Ellipsis)

/** True inside a sheet: glass doesn't lie on glass, so the buttons there are plain fills that give way in the same manner */
val LocalOnGlass = compositionLocalOf { false }

/** A button of glass. `strong` is the one that stands out: tinted in the accent. */
@Composable
fun GlassButton(label: String, behind: Backdrop, modifier: Modifier = Modifier, symbol: Symbol? = null, strong: Boolean = false, enabled: Boolean = true, press: () -> Unit) {
    val look = LocalLook.current
    val p = rememberPress()
    val ink = if (strong) Color.White else look.colors.label
    val blue = Color(0xFF0066E0)
    val ground = if (!LocalOnGlass.current) Modifier.glass(behind, press = p, tint = if (strong) blue else null)
        else Modifier.background(if (strong) blue else look.colors.label.copy(alpha = if (look.dark) 0.16f else 0.09f), RoundedCornerShape(50)).then(if (look.contrast) Modifier.border(1.dp, look.colors.separator, RoundedCornerShape(50)) else Modifier)
    Row(modifier.pressable(p).then(ground).clip(RoundedCornerShape(50))
        .clickable(remember { MutableInteractionSource() }, null, enabled, role = Role.Button, onClick = press).heightIn(min = 50.dp).padding(horizontal = 22.dp, vertical = 12.dp).graphicsLayer { alpha = if (enabled) 1f else 0.45f; compositingStrategy = CompositingStrategy.ModulateAlpha },
        Arrangement.Center, Alignment.CenterVertically) {
        if (symbol != null) { Icon(symbol, ink, size = 20.dp); Spacer(Modifier.width(8.dp)) }
        Text(label, Type.head, ink, lines = 1)
    }
}

/** A round one with a symbol; `label` is its name for those who don't see it, or stands below */
@Composable
fun GlassDisc(symbol: Symbol, label: String, behind: Backdrop, modifier: Modifier = Modifier, size: Int = 48, below: Boolean = false, enabled: Boolean = true, press: () -> Unit) {
    val p = rememberPress()
    val ink = LocalLook.current.colors.label
    Column(modifier.graphicsLayer { alpha = if (enabled) 1f else 0.45f; compositingStrategy = CompositingStrategy.ModulateAlpha }, horizontalAlignment = Alignment.CenterHorizontally) {
        Box(Modifier.pressable(p).glass(behind, press = p).size(size.dp).clip(RoundedCornerShape(50)).clickable(remember { MutableInteractionSource() }, null, enabled, label, Role.Button, press)
            .semantics { contentDescription = label }, Alignment.Center) { Icon(symbol, ink, size = (size * 0.46f).dp) }
        if (below) Text(label, Type.small, modifier = Modifier.padding(top = 7.dp).clearAndSetSemantics { }, lines = 2, center = true)
    }
}

class Tab(val name: String, val symbol: Symbol)

/**
 * The tab bar: a capsule of glass, and in it a drop that runs to the chosen tab. Under the finger the drop turns into a clear lens that is bigger than
 * the bar, bends what is below it, follows the finger and stretches with its speed.
 */
@Composable
fun GlassTabs(tabs: List<Tab>, chosen: Int, behind: Backdrop, modifier: Modifier = Modifier, choose: (Int) -> Unit) {
    val look = LocalLook.current
    val scope = rememberCoroutineScope()
    val bar = rememberBackdrop()
    val at = remember { Animatable(chosen.toFloat()) }
    val held = remember { Animatable(0f) }
    var pressed by remember { mutableStateOf(false) }
    var dragged by remember { mutableStateOf(false) }
    val now by rememberUpdatedState(chosen)
    val pick by rememberUpdatedState(choose)
    LaunchedEffect(chosen, dragged) { if (!dragged) { if (look.calm) at.snapTo(chosen.toFloat()) else at.animateTo(chosen.toFloat(), Springs.momentum) } }
    // on its way it is a lens as well, otherwise it would cover the names it passes
    val up by remember { derivedStateOf { pressed || dragged || abs(at.value - now) > 0.06f } }
    LaunchedEffect(up, look.calm) { if (look.calm) held.snapTo(0f) else held.animateTo(if (up) 1f else 0f, if (up) Springs.grow else Springs.calm) }
    val lens = held.value > 0.02f && look.glass
    BoxWithConstraints(modifier.navigationBarsPadding().padding(bottom = 12.dp).widthIn(max = 360.dp).height(64.dp)) {
        val cell = (maxWidth - 8.dp) / tabs.size
        val cellPx = with(LocalDensity.current) { cell.toPx() }
        Box(Modifier.fillMaxSize().backdrop(bar).glass(behind)) { Row(Modifier.fillMaxSize().padding(4.dp)) { tabs.forEachIndexed { i, t -> TabFace(t, i == chosen, Modifier.width(cell).fillMaxHeight()) } } }
        // the drop: tinted while it rests, a clear lens while it is held
        Box(Modifier.padding(4.dp).offset { IntOffset((at.value * cellPx).roundToInt(), 0) }.width(cell).fillMaxHeight().graphicsLayer {
            val fast = if (look.calm) 0f else (at.velocity / 14f).coerceIn(-0.28f, 0.28f)
            scaleX = 1f + held.value * 0.16f + abs(fast)
            scaleY = 1f + held.value * 0.26f - abs(fast) * 0.5f
        }.then(if (lens) Modifier.glass(behind, bar, clear = 1f) else Modifier.background(if (look.dark) Color.Black.copy(alpha = 0.34f) else Color.White.copy(alpha = 0.78f), RoundedCornerShape(50))))
        // while the drop rests, the chosen name is drawn once more above it, so that its tint doesn't dull it
        if (!lens) Row(Modifier.fillMaxSize().padding(4.dp).clearAndSetSemantics { }) { tabs.forEachIndexed { i, t -> if (i == chosen) TabFace(t, true, Modifier.offset(x = cell * i).width(cell).fillMaxHeight()) } }
        Row(Modifier.fillMaxSize().padding(4.dp).pointerInput(tabs.size, cellPx) {
            var x = 0f
            detectHorizontalDragGestures(
                onDragStart = { x = it.x; dragged = true },
                onDragEnd = { pick((x / cellPx).toInt().coerceIn(tabs.indices)); dragged = false },
                onDragCancel = { dragged = false },
            ) { change, _ -> x = change.position.x; if (!look.calm) scope.launch { at.animateTo((x / cellPx - 0.5f).coerceIn(-0.1f, tabs.size - 0.9f), Springs.calm) } }
        }) {
            tabs.forEachIndexed { i, t ->
                val touch = remember { MutableInteractionSource() }
                val down by touch.collectIsPressedAsState()
                LaunchedEffect(down) { if (i == chosen) pressed = down else if (!down) pressed = false }
                Box(Modifier.width(cell).fillMaxHeight().clickable(touch, null, role = Role.Tab) { pick(i) }.semantics { contentDescription = t.name; selected = i == chosen })
            }
        }
    }
}

@Composable
private fun TabFace(t: Tab, chosen: Boolean, modifier: Modifier) {
    val look = LocalLook.current
    val ink = if (chosen) look.chosen else look.colors.label
    Column(modifier.clearAndSetSemantics { }, Arrangement.Center, Alignment.CenterHorizontally) {
        Icon(t.symbol, ink, size = 24.dp, weight = if (chosen) 2.1f else 1.7f)
        Text(t.name, Type.tab, ink, Modifier.padding(top = 2.dp), lines = 1)
    }
}

/** A sheet of glass that comes up from the bottom over a dimmed page */
@Composable
fun GlassSheet(open: Boolean, title: String, behind: Backdrop, close: () -> Unit, content: @Composable ColumnScope.() -> Unit) {
    val look = LocalLook.current
    val up = remember { Animatable(0f) }
    LaunchedEffect(open) { up.animateTo(if (open) 1f else 0f, if (look.calm) tween(Tokens.crossfadeMs.roundToInt()) else if (open) Springs.grow else Springs.calm) }
    if (!open && up.value <= 0.01f) return
    Box(Modifier.fillMaxSize().graphicsLayer { alpha = up.value.coerceIn(0f, 1f) }.background(Color.Black.copy(alpha = if (look.dark) 0.45f else 0.22f)).clickable(remember { MutableInteractionSource() }, null, onClickLabel = "Close", onClick = close))
    Box(Modifier.fillMaxSize(), Alignment.BottomCenter) {
        Column(Modifier.navigationBarsPadding().padding(10.dp).widthIn(max = 520.dp).fillMaxWidth().graphicsLayer {
            if (look.calm) alpha = up.value else translationY = (1f - up.value) * (size.height + 60.dp.toPx())
        }.glass(behind, radius = 34.dp).clickable(remember { MutableInteractionSource() }, null, enabled = false) { }.padding(24.dp).semantics { paneTitle = title }, Arrangement.spacedBy(14.dp)) {
            Text(title, Type.title, modifier = Modifier.semantics { heading() })
            CompositionLocalProvider(LocalOnGlass provides true) { content() }
        }
    }
}

/** Solid ground for rows */
@Composable
fun Group(title: String? = null, note: String? = null, modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) {
    val look = LocalLook.current
    Column(modifier.fillMaxWidth()) {
        if (title != null) Text(title, Type.head, look.colors.secondary, Modifier.padding(start = 18.dp, bottom = 8.dp).semantics { heading() })
        Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(22.dp)).background(look.colors.group), content = content)
        if (note != null) Text(note, Type.small, look.colors.secondary, Modifier.padding(start = 18.dp, end = 18.dp, top = 8.dp))
    }
}

@Composable
fun Rule(start: Int = 62) = Box(Modifier.padding(start = start.dp).fillMaxWidth().height(1.dp).background(LocalLook.current.colors.separator))

@Composable
fun Item(title: String, sub: String? = null, symbol: Symbol? = null, tile: Color? = null, press: (() -> Unit)? = null, modifier: Modifier = Modifier, end: @Composable () -> Unit = {}) {
    val look = LocalLook.current
    val touch = remember { MutableInteractionSource() }
    val down by touch.collectIsPressedAsState()
    Row(modifier.fillMaxWidth().background(if (down) look.colors.pressed else Color.Transparent).then(if (press != null) Modifier.clickable(touch, null, role = Role.Button, onClick = press) else Modifier)
        .heightIn(min = 56.dp).padding(horizontal = 16.dp, vertical = 10.dp), verticalAlignment = Alignment.CenterVertically) {
        if (symbol != null) { SymbolTile(symbol, tile ?: look.colors.accent); Spacer(Modifier.width(14.dp)) }
        Column(Modifier.weight(1f)) {
            Text(title)
            if (sub != null) Text(sub, Type.small, look.colors.secondary)
        }
        Spacer(Modifier.width(10.dp))
        end()
    }
}

@Composable
fun SymbolTile(symbol: Symbol, color: Color) = Box(Modifier.size(32.dp).background(color, RoundedCornerShape(9.dp)), Alignment.Center) { Icon(symbol, Color.White, size = 20.dp) }

@Composable
fun SwitchRow(title: String, sub: String?, on: Boolean, symbol: Symbol? = null, tile: Color? = null, enabled: Boolean = true, change: (Boolean) -> Unit) {
    val look = LocalLook.current
    val at by animateFloatAsState(if (on) 1f else 0f, if (look.calm) snap() else Springs.calm, label = title)
    Item(title, sub, symbol, tile, modifier = Modifier.alpha(if (enabled) 1f else 0.5f).toggleable(on, enabled = enabled, role = Role.Switch, onValueChange = change)) {
        Box(Modifier.size(54.dp, 30.dp).clip(RoundedCornerShape(50)).background(look.colors.control).background(look.colors.on.copy(alpha = at)).padding(2.5.dp)) {
            Box(Modifier.graphicsLayer { translationX = at * 17.dp.toPx() }.size(32.dp, 25.dp).background(Color.White, RoundedCornerShape(50)))
        }
    }
}

/** A short word at the top that goes by itself */
@Composable
fun GlassWord(text: String?, behind: Backdrop, modifier: Modifier = Modifier) {
    val look = LocalLook.current
    val last = remember { arrayOf("") }
    if (text != null) last[0] = text
    val there by animateFloatAsState(if (text != null) 1f else 0f, if (look.calm) tween(Tokens.crossfadeMs.roundToInt()) else Springs.momentum, label = "word")
    if (there > 0.01f) Box(modifier.graphicsLayer { if (look.calm) alpha = there else translationY = (there - 1f) * 140.dp.toPx() }.glass(behind).padding(horizontal = 22.dp, vertical = 13.dp)
        .semantics { liveRegion = LiveRegionMode.Polite; contentDescription = last[0] }) { Text(last[0], Type.head, modifier = Modifier.clearAndSetSemantics { }, center = true) }
}

@Composable
fun Modifier.clickableQuiet(run: () -> Unit): Modifier = clickable(remember { MutableInteractionSource() }, null, role = Role.Button, onClick = run)
