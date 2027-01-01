package org.shelf.phone.ui

import android.app.UiModeManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Build
import android.os.PowerManager
import android.provider.Settings
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontVariation
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import org.shelf.phone.Hub
import org.shelf.phone.R

/** How everything looks right now: light or dark, whether there may be glass, whether things may move */
@Immutable
class Look(val dark: Boolean, val glass: Boolean, val contrast: Boolean, val calm: Boolean) {
    private val base = if (dark) Tokens.dark else Tokens.light
    val colors = if (!contrast) base else Colors(base.accent, base.label.copy(alpha = 1f), base.secondaryContrast, base.secondaryContrast, base.secondary, base.separatorContrast, base.separatorContrast, base.page, base.group,
        base.control, base.on, base.pressed, base.red, base.glassTint)
    /** The accent as a text colour: Apple's blue on white has only 4.0:1 */
    val link: Color = if (dark) Color(0xFF4DA3FF) else Color(0xFF0060D0)
    /** The chosen tab on glass: a little further from what may be behind */
    val chosen: Color = if (dark) Color(0xFF7CBBFF) else Color(0xFF0054BC)
}

/** Not a static one: glass is drawn outside of composition and has to hear of a change */
val LocalLook = compositionLocalOf { Look(dark = false, glass = true, contrast = false, calm = false) }

@androidx.compose.ui.text.ExperimentalTextApi
private fun inter(w: FontWeight) = Font(R.font.inter, w, variationSettings = FontVariation.Settings(FontVariation.weight(w.weight), FontVariation.Setting("opsz", 24f)))

/** Inter, the free font Shelf uses where San Francisco isn't there (SIL Open Font License, assets/licences) */
@OptIn(androidx.compose.ui.text.ExperimentalTextApi::class)
private val family = FontFamily(inter(FontWeight.Normal), inter(FontWeight.Medium), inter(FontWeight.SemiBold), inter(FontWeight.Bold))

object Type {
    private fun style(size: Int, weight: FontWeight, tracking: Double) = TextStyle(fontFamily = family, fontSize = size.sp, fontWeight = weight, letterSpacing = tracking.sp, lineHeight = (size * 1.3).sp)
    val large = style(32, FontWeight.Bold, -0.6)
    val title = style(21, FontWeight.Bold, -0.35)
    val head = style(16, FontWeight.SemiBold, -0.2)
    val body = style(16, FontWeight.Normal, -0.2)
    val small = style(13, FontWeight.Normal, -0.05)
    val tab = style(11, FontWeight.SemiBold, 0.0)
    val code = style(44, FontWeight.SemiBold, 4.0)
}

private fun Context.mayMove() = Settings.Global.getFloat(contentResolver, Settings.Global.ANIMATOR_DURATION_SCALE, 1f) > 0f

@Composable
fun ShelfLook(hub: Hub, content: @Composable () -> Unit) {
    val context = LocalContext.current
    val power = remember { context.getSystemService(PowerManager::class.java) }
    val modes = remember { context.getSystemService(UiModeManager::class.java) }
    var saving by remember { mutableStateOf(power.isPowerSaveMode) }
    var still by remember { mutableStateOf(!context.mayMove()) }
    var strong by remember { mutableStateOf(Build.VERSION.SDK_INT >= 34 && modes.contrast >= 0.5f) }
    DisposableEffect(Unit) {
        val hears = object : BroadcastReceiver() {
            override fun onReceive(c: Context, i: Intent) { saving = power.isPowerSaveMode }
        }
        context.registerReceiver(hears, IntentFilter(PowerManager.ACTION_POWER_SAVE_MODE_CHANGED))
        val scale = object : android.database.ContentObserver(android.os.Handler(context.mainLooper)) {
            override fun onChange(self: Boolean) { still = !context.mayMove() }
        }
        context.contentResolver.registerContentObserver(Settings.Global.getUriFor(Settings.Global.ANIMATOR_DURATION_SCALE), false, scale)
        val contrast = if (Build.VERSION.SDK_INT >= 34) UiModeManager.ContrastChangeListener { strong = it >= 0.5f }.also { modes.addContrastChangeListener(context.mainExecutor, it) } else null
        onDispose {
            context.unregisterReceiver(hears)
            context.contentResolver.unregisterContentObserver(scale)
            if (Build.VERSION.SDK_INT >= 34 && contrast != null) modes.removeContrastChangeListener(contrast)
        }
    }
    val more = hub.settings.contrast || strong
    val dark = isSystemInDarkTheme()
    val look = remember(dark, saving, still, more) { Look(dark, glass = !saving && !more, contrast = more, calm = still) }
    CompositionLocalProvider(LocalLook provides look, content = content)
}
