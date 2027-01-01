package org.shelf.phone

import android.content.res.Configuration
import android.os.Bundle
import android.graphics.Color
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.mutableStateListOf
import org.shelf.phone.ui.App
import org.shelf.phone.ui.ShelfLook

class MainActivity : ComponentActivity() {
    private val words = mutableStateListOf<String>()
    private lateinit var pairer: Pairer

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        edges()
        pairer = Pairer(hub)
        setContent { ShelfLook(hub) { App(hub, pairer, words) } }
    }

    override fun onConfigurationChanged(c: Configuration) { super.onConfigurationChanged(c); edges() }
    override fun onResume() { super.onResume(); hub.visible = true }
    override fun onPause() { hub.visible = false; super.onPause() }
    override fun onWindowFocusChanged(has: Boolean) { super.onWindowFocusChanged(has); if (has) hub.clip.look() }
    override fun onDestroy() { if (isFinishing) pairer.cancel(); super.onDestroy() }
}

/** Our own glass reaches under the bars of the system, which would otherwise lay a veil of their own there */
fun ComponentActivity.edges() {
    val style = if (resources.configuration.isNightModeActive) SystemBarStyle.dark(Color.TRANSPARENT) else SystemBarStyle.light(Color.TRANSPARENT, Color.TRANSPARENT)
    enableEdgeToEdge(style, style)
}
