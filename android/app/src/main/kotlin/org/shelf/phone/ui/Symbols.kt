package org.shelf.phone.ui

import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.Spacer
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp

/** Shelf's own symbols, drawn for this app on a 24 by 24 grid: lines, and after "|" what is filled */
enum class Symbol(data: String) {
    Pc("M4.5 4h15a1.5 1.5 0 0 1 1.5 1.5v9a1.5 1.5 0 0 1 -1.5 1.5h-15a1.5 1.5 0 0 1 -1.5 -1.5v-9a1.5 1.5 0 0 1 1.5 -1.5zM12 16v4M8 20h8"),
    Switches("M8 4.5h8a3.5 3.5 0 0 1 0 7h-8a3.5 3.5 0 0 1 0 -7zM8 13.5h8a3.5 3.5 0 0 1 0 7h-8a3.5 3.5 0 0 1 0 -7z|M16 6.2a1.8 1.8 0 1 1 0 3.6a1.8 1.8 0 1 1 0 -3.6zM8 15.2a1.8 1.8 0 1 1 0 3.6a1.8 1.8 0 1 1 0 -3.6z"),
    Info("M12 3.5a8.5 8.5 0 1 1 0 17a8.5 8.5 0 1 1 0 -17zM12 11v5.5|M12 6.9a1.15 1.15 0 1 1 0 2.3a1.15 1.15 0 1 1 0 -2.3z"),
    Bell("M6 16.5v-6a6 6 0 0 1 12 0v6l1.5 1.5h-15zM10 20.5a2.2 2.2 0 0 0 4 0"),
    Bubble("M7 4.5h10a4 4 0 0 1 4 4v4.5a4 4 0 0 1 -4 4h-5l-4.5 3.5v-3.5h-0.5a4 4 0 0 1 -4 -4v-4.5a4 4 0 0 1 4 -4zM8 9.2h8M8 12.6h5"),
    Send("M12 15v-11M7.8 8l4.2 -4.2l4.2 4.2M5 13v4.5a2.5 2.5 0 0 0 2.5 2.5h9a2.5 2.5 0 0 0 2.5 -2.5v-4.5"),
    Clipboard("M8.5 5h-1.5a2 2 0 0 0 -2 2v11.5a2 2 0 0 0 2 2h10a2 2 0 0 0 2 -2v-11.5a2 2 0 0 0 -2 -2h-1.5M9.5 3.5h5a1 1 0 0 1 1 1v1.5a1 1 0 0 1 -1 1h-5a1 1 0 0 1 -1 -1v-1.5a1 1 0 0 1 1 -1zM8.5 11.5h7M8.5 15.5h4.5"),
    Globe("M12 3.5a8.5 8.5 0 1 1 0 17a8.5 8.5 0 1 1 0 -17zM3.5 12h17M12 3.5c-5 5 -5 12 0 17c5 -5 5 -12 0 -17z"),
    Ring("M9 14.5v-4a3 3 0 0 1 6 0v4l1 1h-8zM5.3 6.5a8 8 0 0 0 0 11M18.7 6.5a8 8 0 0 1 0 11M11 18h2"),
    Note("M9 17.5v-11.5l10 -2v11.5M9 17.5a2.5 2.2 0 1 1 -5 0a2.5 2.2 0 1 1 5 0zM19 15.5a2.5 2.2 0 1 1 -5 0a2.5 2.2 0 1 1 5 0z"),
    Phone("M7.8 4l2.2 4.3l-2 1.9c1 2.5 3.300 4.800 5.800 5.800l1.9 -2l4.3 2.2v2.8c0 0.800 -0.700 1.500 -1.500 1.500c-8.300 0 -15 -6.700 -15 -15c0 -0.800 0.700 -1.500 1.500 -1.500z"),
    Screen("M8.500 3h7a2 2 0 0 1 2 2v14a2 2 0 0 1 -2 2h-7a2 2 0 0 1 -2 -2v-14a2 2 0 0 1 2 -2zM10.800 18.200h2.400"),
    Touch("M10 13.500v-7a1.700 1.700 0 0 1 3.400 0v4.700l4 0.900a2 2 0 0 1 1.600 2.200l-0.600 4.200a2.300 2.300 0 0 1 -2.300 2h-4.300a2.300 2.300 0 0 1 -1.800 -0.900l-3.700 -4.800a1.500 1.500 0 0 1 2.200 -2zM7.200 8a4.600 4.600 0 1 1 9 0"),
    Camera("M5 7.500h2.500l1.500 -2.500h6l1.500 2.500h2.500a2 2 0 0 1 2 2v8a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-8a2 2 0 0 1 2 -2zM12 9.800a3.500 3.500 0 1 1 0 7a3.500 3.500 0 1 1 0 -7z"),
    Moon("M19.500 14.500a8 8 0 0 1 -10 -10a8 8 0 1 0 10 10z"),
    Scan("M4 8.500v-2.500a2 2 0 0 1 2 -2h2.500M15.500 4h2.500a2 2 0 0 1 2 2v2.500M20 15.500v2.500a2 2 0 0 1 -2 2h-2.500M8.500 20h-2.500a2 2 0 0 1 -2 -2v-2.500M4.500 12h15"),
    Play("|M8 5.200c0 -0.900 1 -1.500 1.800 -1l10 6.800c0.700 0.500 0.700 1.500 0 2l-10 6.800c-0.800 0.500 -1.800 -0.100 -1.800 -1z"),
    Pause("|M7.500 4.500h1.800a1.200 1.200 0 0 1 1.200 1.200v12.600a1.200 1.200 0 0 1 -1.200 1.200h-1.800a1.200 1.200 0 0 1 -1.200 -1.200v-12.600a1.200 1.200 0 0 1 1.200 -1.200zM14.700 4.500h1.800a1.200 1.200 0 0 1 1.200 1.200v12.600a1.200 1.200 0 0 1 -1.200 1.200h-1.800a1.200 1.200 0 0 1 -1.200 -1.200v-12.600a1.200 1.200 0 0 1 1.200 -1.200z"),
    Next("|M3.500 7c0 -0.800 0.800 -1.300 1.500 -0.900l7 4.700v-3.800c0 -0.800 0.800 -1.300 1.500 -0.900l7.500 5c0.600 0.400 0.600 1.400 0 1.800l-7.500 5c-0.700 0.400 -1.500 -0.100 -1.500 -0.900v-3.800l-7 4.700c-0.700 0.400 -1.500 -0.100 -1.500 -0.900z"),
    Previous("|M20.500 7c0 -0.800 -0.800 -1.300 -1.500 -0.900l-7 4.700v-3.800c0 -0.800 -0.800 -1.300 -1.500 -0.900l-7.500 5c-0.600 0.400 -0.600 1.400 0 1.800l7.500 5c0.700 0.400 1.500 -0.100 1.500 -0.900v-3.800l7 4.700c0.700 0.400 1.500 -0.100 1.500 -0.900z"),
    Close("M6.500 6.500l11 11M17.500 6.500l-11 11"),
    Back("M14.500 5l-7 7l7 7"),
    Forward("M9.500 6l6 6l-6 6"),
    Check("M5 12.500l4.500 4.500l9.500 -10"),
    Link("M10 14l4 -4M11.500 7.500l1.500 -1.500a3.900 3.900 0 0 1 5.500 5.500l-1.500 1.500M12.500 16.500l-1.500 1.500a3.900 3.900 0 0 1 -5.500 -5.500l1.500 -1.500");

    val lines by lazy { data.substringBefore('|').takeIf { it.isNotEmpty() }?.let { PathParser().parsePathString(it).toPath() } }
    val fills by lazy { data.substringAfter('|', "").takeIf { it.isNotEmpty() }?.let { PathParser().parsePathString(it).toPath() } }
}

@Composable
fun Icon(symbol: Symbol, color: Color, modifier: Modifier = Modifier, size: Dp = 24.dp, weight: Float = 1.8f) {
    val stroke = remember(weight) { Stroke(weight, cap = StrokeCap.Round, join = StrokeJoin.Round) }
    Spacer(modifier.size(size).drawBehind {
        scale(this.size.width / 24f, pivot = androidx.compose.ui.geometry.Offset.Zero) {
            symbol.lines?.let { drawPath(it, color, style = stroke) }
            symbol.fills?.let { drawPath(it, color) }
        }
    })
}
