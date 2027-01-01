package org.shelf.phone

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import org.shelf.phone.ui.*

/** --es ground white|black|stripes|photo|text|red|blue */
class GlassActivity : ComponentActivity() {
    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        enableEdgeToEdge()
        val ground = intent.getStringExtra("ground") ?: "stripes"
        setContent {
            ShelfLook(hub) {
                val behind = rememberBackdrop()
                var tab by remember { mutableIntStateOf(0) }
                Box(Modifier.fillMaxSize()) {
                    Column(Modifier.fillMaxSize().backdrop(behind, Color.White).verticalScroll(rememberScrollState())) {
                        for (i in 0..7) Box(Modifier.fillMaxWidth().height(420.dp).then(when (ground) {
                            "white" -> Modifier.background(Color.White)
                            "black" -> Modifier.background(Color.Black)
                            "red" -> Modifier.background(Color(0xFFE02020))
                            "blue" -> Modifier.background(Color(0xFF0A40E0))
                            "photo" -> Modifier.dusk()
                            "text" -> Modifier.background(Color.White)
                            else -> Modifier.background(Color.White).drawBehind { for (x in 0..20) drawRect(if (x % 4 == 0) Color(0xFFFF7A00) else Color.Black, Offset(x * 40.dp.toPx(), 0f), Size(20.dp.toPx(), size.height)); drawRect(Color(0xFF00A060), Offset(0f, 200.dp.toPx()), Size(size.width, 24.dp.toPx())) }
                        })) { if (ground == "text") Text("The quick brown fox jumps over the lazy dog. ".repeat(20), color = Color.Black) }
                    }
                    Column(Modifier.align(Alignment.TopCenter).statusBarsPadding().padding(20.dp), Arrangement.spacedBy(20.dp)) {
                        Row(horizontalArrangement = Arrangement.spacedBy(16.dp)) { GlassDisc(Symbol.Send, "Send", behind) { }; GlassDisc(Symbol.Play, "Play", behind, size = 64) { } }
                        GlassButton("A button of glass", behind, Modifier.fillMaxWidth()) { }
                        GlassButton("One that stands out", behind, Modifier.fillMaxWidth(), strong = true) { }
                        Column(Modifier.fillMaxWidth().glass(behind, radius = 34.dp).padding(24.dp)) { Text("A sheet", Type.title); Text("With a few sentences on it, which have to be readable whatever lies behind, in the light and in the dark.") }
                    }
                    GlassTabs(listOf(Tab("PC", Symbol.Pc), Tab("Features", Symbol.Switches), Tab("About", Symbol.Info)), tab, behind, Modifier.align(Alignment.BottomCenter)) { tab = it }
                }
            }
        }
    }
}
