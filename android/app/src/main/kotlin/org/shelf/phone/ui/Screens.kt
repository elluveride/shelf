package org.shelf.phone.ui

import android.content.Intent
import android.net.Uri
import android.provider.Settings
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.delay
import org.shelf.phone.BuildConfig
import org.shelf.phone.Files
import org.shelf.phone.Hub
import org.shelf.phone.Pairer
import org.shelf.phone.Switch
import org.shelf.phone.amount
import org.shelf.phone.protocol.Schema

fun symbol(s: Switch): Pair<Symbol, Color> = when (s) {
    Switch.Notifications -> Symbol.Bell to Color(0xFFD9363E)
    Switch.Texts -> Symbol.Bubble to Color(0xFF2E9E44)
    Switch.Files -> Symbol.Send to Color(0xFF0A72E8)
    Switch.Clipboard -> Symbol.Clipboard to Color(0xFF8A5A2B)
    Switch.Pages -> Symbol.Globe to Color(0xFF0A72E8)
    Switch.Ring -> Symbol.Ring to Color(0xFF2E9E44)
    Switch.Media -> Symbol.Note to Color(0xFFD6336C)
    Switch.Calls -> Symbol.Phone to Color(0xFF2E9E44)
    Switch.Screen -> Symbol.Screen to Color(0xFF5E5CE6)
    Switch.Control -> Symbol.Touch to Color(0xFF6B6B70)
    Switch.Camera -> Symbol.Camera to Color(0xFF6B6B70)
    Switch.Focus -> Symbol.Moon to Color(0xFF5E5CE6)
}

/** A page that scrolls under the glass */
@Composable
fun Page(title: String, extra: Int = 110, content: @Composable ColumnScope.() -> Unit) =
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).statusBarsPadding().padding(horizontal = 16.dp), Arrangement.spacedBy(24.dp), Alignment.CenterHorizontally) {
        Text(title, Type.large, modifier = Modifier.widthIn(max = 560.dp).fillMaxWidth().padding(top = 20.dp, start = 4.dp).semantics { heading() })
        Column(Modifier.widthIn(max = 560.dp).fillMaxWidth(), Arrangement.spacedBy(24.dp), content = content)
        Spacer(Modifier.navigationBarsPadding().height(extra.dp))
    }

/** Shelf's own picture of a desktop: dunes at dusk, drawn here */
fun Modifier.dusk(): Modifier = drawBehind {
    drawRect(Brush.verticalGradient(listOf(Color(0xFF1B2A6B), Color(0xFF6A4BB5), Color(0xFFE56B8C), Color(0xFFFFB36B))))
    fun hill(top: Float, lean: Float, a: Color, b: Color) = drawPath(androidx.compose.ui.graphics.Path().apply {
        moveTo(0f, size.height * (top + lean))
        cubicTo(size.width * 0.3f, size.height * (top - 0.22f), size.width * 0.6f, size.height * (top + 0.25f), size.width, size.height * (top - lean))
        lineTo(size.width, size.height); lineTo(0f, size.height); close()
    }, Brush.verticalGradient(listOf(a, b), size.height * (top - 0.15f), size.height))
    hill(0.62f, 0.08f, Color(0xFF8C4FA8), Color(0xFF45256E))
    hill(0.78f, -0.07f, Color(0xFF4B2C7F), Color(0xFF1C1440))
}

@Composable
fun PcPicture(modifier: Modifier = Modifier) = Box(modifier.clip(RoundedCornerShape(14.dp)).dusk().drawBehind {
    val k = size.width / 200
    drawRect(Color.White.copy(alpha = 0.35f), size = Size(size.width, 7 * k))
    drawRoundRect(Color.White.copy(alpha = 0.92f), Offset(45 * k, 24 * k), Size(92 * k, 54 * k), CornerRadius(6 * k))
    for (i in 0..2) drawCircle(listOf(Color(0xFFFF5F57), Color(0xFFFEBC2E), Color(0xFF28C840))[i], 2 * k, Offset((52 + 7 * i) * k, 31 * k))
    drawRoundRect(Color.White.copy(alpha = 0.4f), Offset(58 * k, size.height - 19 * k), Size(84 * k, 14 * k), CornerRadius(5 * k))
    for (i in 0..4) drawRoundRect(listOf(Color(0xFF3D9BFF), Color(0xFF34C759), Color(0xFFFF9F0A), Color(0xFFFF375F), Color(0xFFBF5AF2))[i], Offset((63 + 15.5f * i) * k, size.height - 17 * k), Size(10 * k, 10 * k), CornerRadius(3 * k))
})

/** The whole app */
@Composable
fun App(hub: Hub, pairer: Pairer, want: MutableList<String>) {
    val look = LocalLook.current
    val behind = rememberBackdrop()
    val context = LocalContext.current
    var tab by rememberSaveable { mutableIntStateOf(0) }
    var asked by remember { mutableStateOf<Switch?>(null) }
    var unpair by remember { mutableStateOf(false) }
    var page by rememberSaveable { mutableStateOf("") }
    var word by remember { mutableStateOf<String?>(null) }
    LaunchedEffect(word) { if (word != null) { delay(2600); word = null } }
    LaunchedEffect(want.size) { if (want.isNotEmpty()) word = want.removeAt(0) }

    val access = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) { hub.refresh() }
    var then by remember { mutableStateOf<Switch?>(null) }
    val permissions = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        then?.let { s ->
            hub.refresh()
            if (!s.hasAccess(context)) s.accessPage(context)?.let { runCatching { access.launch(it) } }
            else if (!s.ready(context)) word = "Android didn't allow it. You can change that in Android's settings."
        }
        then = null
    }
    fun turn(s: Switch, yes: Boolean) { if (!yes || s.ready(context) && s.missing(context).isEmpty()) hub.set(s, yes) else asked = s }

    val view = androidx.compose.ui.platform.LocalView.current
    androidx.compose.runtime.SideEffect {           // white signs of the status bar over the evening sky
        (context as? android.app.Activity)?.window?.let { androidx.core.view.WindowCompat.getInsetsController(it, view).isAppearanceLightStatusBars = !look.dark && hub.settings.pc != null }
    }
    Box(Modifier.fillMaxSize().background(look.colors.page)) {
        Box(Modifier.fillMaxSize().backdrop(behind, look.colors.page)) {
            val place = if (hub.settings.pc == null) "pair" else page.ifEmpty { "tab$tab" }
            AnimatedContent(place, transitionSpec = { fadeIn(tween(Tokens.crossfadeMs.toInt())) togetherWith fadeOut(tween(Tokens.crossfadeMs.toInt())) }, label = "page") { p ->
                when (p) {
                    "pair" -> PairPage(pairer)
                    "apps" -> AppsPage(hub)
                    "licences" -> LicencesPage()
                    "tab0" -> HomePage(hub)
                    "tab1" -> FeaturesPage(hub, ::turn) { page = "apps" }
                    else -> AboutPage(hub, { unpair = true }) { page = "licences" }
                }
            }
        }
        // the page fades out under the clock
        if (hub.settings.pc != null) Box(Modifier.fillMaxWidth().background(Brush.verticalGradient(0f to look.colors.page, 0.6f to look.colors.page.copy(alpha = 0.85f), 1f to look.colors.page.copy(alpha = 0f)))) { Spacer(Modifier.statusBarsPadding().height(14.dp)) }
        if (hub.settings.pc == null) PairGlass(pairer, behind)
        else if (page.isNotEmpty()) {
            BackHandler { page = "" }
            GlassDisc(Symbol.Back, "Back", behind, Modifier.align(Alignment.BottomStart).navigationBarsPadding().padding(18.dp), size = 54) { page = "" }
        } else {
            if (tab == 0) HomeGlass(hub, behind, Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(bottom = 92.dp)) { word = it }
            GlassTabs(listOf(Tab("PC", Symbol.Pc), Tab("Features", Symbol.Switches), Tab("About", Symbol.Info)), tab, behind, Modifier.align(Alignment.BottomCenter)) { tab = it }
        }

        val s = asked
        val last = remember { mutableStateOf(Switch.Files) }
        if (s != null) last.value = s
        GlassSheet(s != null, last.value.title, behind, { asked = null }) {
            Text(last.value.why)
            if (last.value.access != null) Text(last.value.access!!.say)
            if (last.value.limits.isNotEmpty()) Text(last.value.limits, Type.small)
            if (last.value.access != null) Text("If Android says the setting is restricted: open Shelf's page in Android's settings, press ⋮ and “Allow restricted settings”. That is only needed when the app came as a file.", Type.small)
            SheetButtons(behind, "Continue", { asked = null }) {
                val it = last.value
                asked = null
                hub.set(it, true)
                val missing = it.missing(context)
                if (missing.isNotEmpty()) { then = it; permissions.launch(missing.toTypedArray()) } else it.accessPage(context)?.let { i -> runCatching { access.launch(i) } }
            }
        }
        GlassSheet(unpair, "Unpair ${hub.pcName}?", behind, { unpair = false }) {
            Text("Both forget each other, and the PC forgets everything it had from this phone. To connect again you need a new code.")
            SheetButtons(behind, "Unpair", { unpair = false }) { unpair = false; hub.forget() }
        }
        val q = hub.questions.firstOrNull()
        val lastQ = remember { mutableStateOf<org.shelf.phone.Question?>(null) }
        if (q != null) lastQ.value = q
        GlassSheet(q != null, lastQ.value?.title.orEmpty(), behind, { }) {
            Text(lastQ.value?.text.orEmpty(), lines = 6)
            SheetButtons(behind, lastQ.value?.yes.orEmpty(), { q?.decide?.invoke(false) }, lastQ.value?.no ?: "Cancel") { q?.decide?.invoke(true) }
        }
        if (hub.ring.ringing) GlassSheet(true, "${hub.pcName} is looking for this phone", behind, { }) { GlassButton("Stop", behind, Modifier.fillMaxWidth(), strong = true) { hub.ring.stop() } }
        GlassWord(word, behind, Modifier.align(Alignment.TopCenter).statusBarsPadding().padding(top = 8.dp, start = 16.dp, end = 16.dp))
    }
}

@Composable
fun SheetButtons(behind: Backdrop, yes: String, no: () -> Unit, noLabel: String = "Not now", go: () -> Unit) =
    Row(Modifier.fillMaxWidth().padding(top = 6.dp), Arrangement.spacedBy(12.dp)) {
        GlassButton(noLabel, behind, Modifier.weight(1f), press = no)
        GlassButton(yes, behind, Modifier.weight(1f), strong = true, press = go)
    }

// ---------------------------------------------------------------- not paired yet
@Composable
private fun PairPage(pairer: Pairer) {
    val look = LocalLook.current
    Box(Modifier.fillMaxSize()) {
        Box(Modifier.fillMaxWidth().height(430.dp).dusk())
        Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).statusBarsPadding(), horizontalAlignment = Alignment.CenterHorizontally) {
            Spacer(Modifier.height(64.dp))
            PcPicture(Modifier.size(250.dp, 156.dp).border(3.dp, Color(0xFF15151A), RoundedCornerShape(14.dp)))
            Spacer(Modifier.height(150.dp))
            Column(Modifier.fillMaxWidth().background(look.colors.page, RoundedCornerShape(topStart = 28.dp, topEnd = 28.dp)).padding(24.dp), Arrangement.spacedBy(14.dp)) {
                Text("Pair with your PC", Type.large, modifier = Modifier.semantics { heading() })
                Text("Open Phone on your PC and press “Pair a phone”. Both have to be in the same network. Nothing goes over the internet, and there is no account.")
                Text("You decide afterwards what the PC may see. At first that is nothing.", color = look.colors.secondary)
                Spacer(Modifier.navigationBarsPadding().height(150.dp))
            }
        }
    }
}

@Composable
private fun PairGlass(pairer: Pairer, behind: Backdrop) {
    val look = LocalLook.current
    val context = LocalContext.current
    var camera by remember { mutableStateOf(false) }
    var digits by remember { mutableStateOf(false) }
    var address by rememberSaveable { mutableStateOf("") }
    var noCamera by remember { mutableStateOf(false) }
    val may = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { if (it) camera = true else { noCamera = true; digits = true } }
    Box(Modifier.fillMaxSize()) {
        Column(Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(20.dp).widthIn(max = 420.dp).fillMaxWidth(), Arrangement.spacedBy(12.dp)) {
            GlassButton("Scan the code", behind, Modifier.fillMaxWidth(), Symbol.Scan, strong = true) { may.launch(android.Manifest.permission.CAMERA) }
            GlassButton("Compare six digits instead", behind, Modifier.fillMaxWidth()) { digits = true }
        }
        if (camera) {
            BackHandler { camera = false }
            val seen = rememberBackdrop()
            var foreign by remember { mutableStateOf(false) }
            val code = remember { CodeReader({ foreign = true }) { camera = false; pairer.scan(it) } }
            val analysis = remember { code.use() }
            CameraView(Modifier.fillMaxSize().backdrop(seen, Color.Black), more = listOf(analysis)) { camera = false; noCamera = true; digits = true }
            Box(Modifier.align(Alignment.Center).size(260.dp).border(3.dp, Color.White.copy(alpha = 0.9f), RoundedCornerShape(36.dp)))
            GlassWord(if (foreign) "This isn't a code from Shelf" else "Point the camera at the code on your PC", seen, Modifier.align(Alignment.TopCenter).statusBarsPadding().padding(16.dp))
            GlassDisc(Symbol.Close, "Close", seen, Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(28.dp), size = 60) { camera = false }
        }
        val step = pairer.step
        fun start() { digits = false; pairer.compare(address.trim()) }
        GlassSheet(digits, "Compare six digits", behind, { digits = false }) {
            if (noCamera) Text("There is no camera to scan with. This way works as well.")
            Text("Type the address that the PC shows under its code.")
            Box(Modifier.fillMaxWidth().imePadding().background(look.colors.group, RoundedCornerShape(14.dp)).border(1.dp, look.colors.separator, RoundedCornerShape(14.dp)).padding(16.dp)) {
                if (address.isEmpty()) Text("192.168.1.20", color = look.colors.secondary)
                BasicTextField(address, { address = it.take(15).filter { c -> c.isDigit() || c == '.' } }, Modifier.fillMaxWidth().semantics { contentDescription = "Address of the PC" }, textStyle = Type.body.copy(color = look.colors.label),
                    cursorBrush = SolidColor(look.colors.accent), singleLine = true, keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Decimal, imeAction = ImeAction.Go), keyboardActions = KeyboardActions(onGo = { start() }))
            }
            SheetButtons(behind, "Connect", { digits = false }) { start() }
        }
        GlassSheet(step != Pairer.Step.Idle && step != Pairer.Step.Done, when (step) {
            Pairer.Step.Compare -> "Does ${pairer.pcName} show the same?"
            Pairer.Step.Failed -> "Not paired"
            Pairer.Step.Waiting -> "Now confirm on ${pairer.pcName}"
            else -> "Connecting …"
        }, behind, { if (step == Pairer.Step.Failed) pairer.cancel() }) {
            when (step) {
                Pairer.Step.Compare -> {
                    Text(pairer.code.chunked(3).joinToString(" "), Type.code, modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp).semantics { contentDescription = pairer.code.toList().joinToString(" ") }, center = true)
                    Text("If the digits differ, somebody else may be in between.")
                    SheetButtons(behind, "They match", { pairer.answer(false) }, "No") { pairer.answer(true) }
                }
                Pairer.Step.Failed -> { Text(pairer.why); GlassButton("OK", behind, Modifier.fillMaxWidth(), strong = true) { pairer.cancel() } }
                else -> GlassButton("Cancel", behind, Modifier.fillMaxWidth()) { pairer.cancel() }
            }
        }
    }
}

// ---------------------------------------------------------------- paired
@Composable
private fun HomePage(hub: Hub) = Page(hub.pcName, 210) {
    val look = LocalLook.current
    Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(26.dp)).background(look.colors.group)) {
        PcPicture(Modifier.fillMaxWidth().height(190.dp))
        Row(Modifier.padding(18.dp), Arrangement.spacedBy(10.dp), Alignment.CenterVertically) {
            val on = hub.state == Hub.State.Connected
            Box(Modifier.size(11.dp).background(if (on) look.colors.on else look.colors.tertiary, RoundedCornerShape(50)))
            Column {
                Text(if (on) "Connected" else when (hub.trouble) { "busy" -> "The PC is busy"; "version" -> "Shelf on the PC has another version"; "off" -> "Phone is turned off on the PC"; else -> "Looking for the PC" }, Type.head)
                if (!on) Text(if (hub.trouble == "vpn") org.shelf.phone.VPN else if (hub.trouble == "silent") "It doesn't answer: same Wi-Fi? Firewall on the PC?" else "It has to be on and in the same network.", Type.small, look.colors.secondary)
            }
        }
    }
    hub.media.pc?.let { p ->
        Group("Playing on the PC") {
            Row(Modifier.padding(16.dp), Arrangement.spacedBy(14.dp), Alignment.CenterVertically) {
                val art = hub.media.art
                if (art != null) androidx.compose.foundation.Image(art.asImageBitmap(), null, Modifier.size(58.dp).clip(RoundedCornerShape(10.dp)))
                else Box(Modifier.size(58.dp).background(look.colors.control, RoundedCornerShape(10.dp)), Alignment.Center) { Icon(Symbol.Note, look.colors.secondary) }
                Column(Modifier.weight(1f)) { Text(p.title, Type.head, lines = 1); Text(p.artist, Type.small, look.colors.secondary, lines = 1) }
            }
        }
    }
    if (hub.files.transfers.isNotEmpty()) Group("Files") {
        hub.files.transfers.forEachIndexed { i, t ->
            if (i > 0) Rule()
            val context = LocalContext.current
            Item(t.what, when { t.over && t.end in setOf("Sent", "Received") -> "${t.end} · ${amount(t.size)}"; t.over -> t.end; t.done == 0L && !t.incoming -> "Waiting for the PC"; else -> "${amount(t.done)} of ${amount(t.size)}" },
                if (t.incoming) Symbol.Forward else Symbol.Send, if (t.incoming) Color(0xFF2E9E44) else null, press = if (t.end == "Received") ({ hub.safely("open") { context.startActivity(hub.files.opening(t)) } }) else null) {
                if (!t.over) Icon(Symbol.Close, look.colors.secondary, Modifier.clip(RoundedCornerShape(50)).semantics { contentDescription = "Stop" }.clickableQuiet { hub.files.stop(t.id) }.padding(12.dp), 20.dp)
            }
        }
    }
    if (Switch.entries.none { hub.settings[it] }) Group(null, "Nothing is shared yet. Choose under Features what the PC may see.") { Item("All features are off", symbol = Symbol.Switches) }
    Group("Good to know") {
        Item("Share from any app", "Press Share and choose Shelf: pictures and files go to the PC, links open there, texts land on its clipboard.", Symbol.Send)
        Rule()
        Item("A tile for the clipboard", "Edit Quick Settings and add “Clipboard to PC”.", Symbol.Clipboard, Color(0xFF8A5A2B))
    }
}

/** The things to do with the PC, floating over the page */
@Composable
private fun HomeGlass(hub: Hub, behind: Backdrop, modifier: Modifier, say: (String) -> Unit) {
    val context = LocalContext.current
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
        if (uris.isNotEmpty()) hub.later("send") { val ok = hub.files.send(Files.sources(context, uris)); hub.tell.main.post { say(if (ok) "Waiting for ${hub.pcName}" else "${hub.pcName} isn't connected, or takes no files") } }
    }
    val on = hub.state == Hub.State.Connected
    Row(modifier, Arrangement.spacedBy(22.dp)) {
        val p = hub.media.pc
        if (p != null) {
            GlassDisc(Symbol.Previous, "Previous", behind, size = 52, enabled = "previous" in p.can) { hub.media.ask("previous") }
            GlassDisc(if (p.playing) Symbol.Pause else Symbol.Play, if (p.playing) "Pause" else "Play", behind, size = 52) { hub.media.ask(if (p.playing) "pause" else "play") }
            GlassDisc(Symbol.Next, "Next", behind, size = 52, enabled = "next" in p.can) { hub.media.ask("next") }
        }
        val busy = hub.video.running
        if (p == null && hub.settings[Switch.Screen]) GlassDisc(Symbol.Screen, "Show this screen on the PC", behind, size = 52, enabled = on && !busy && "screen" in hub.pcCan) { if (hub.video.offer("screen")) say("Waiting for ${hub.pcName}") }
        if (p == null && hub.settings[Switch.Camera]) GlassDisc(Symbol.Scan, "Scan a document", behind, size = 52, enabled = on && "files" in hub.pcCan) { context.startActivity(Intent(context, org.shelf.phone.ScanActivity::class.java)) }
        GlassDisc(Symbol.Send, "Send files", behind, size = 52, enabled = on && "files" in hub.pcCan) { pick.launch(arrayOf("*/*")) }
        GlassDisc(Symbol.Clipboard, "Send the clipboard", behind, size = 52, enabled = on && hub.clip.offers) { say(hub.clip.send()) }
    }
}

@Composable
private fun FeaturesPage(hub: Hub, turn: (Switch, Boolean) -> Unit, apps: () -> Unit) = Page("Features") {
    val context = LocalContext.current
    hub.state                                       // permissions may have changed while the app was away
    @Composable fun rows(vararg list: Switch) = list.filter { it in hub.offered }.forEachIndexed { i, s ->
        if (i > 0) Rule()
        val (symbol, color) = symbol(s)
        // a PC that doesn't know of it: the switch would do nothing
        val no = s == Switch.Focus && hub.pcCan.isNotEmpty() && "focus" !in hub.pcCan
        val on = hub.settings[s] && !no
        SwitchRow(s.title, if (no) "Shelf on this PC can't do this yet" else if (on && !s.ready(context)) "Android hasn't allowed it yet. Turn it off and on again." else s.what, on, symbol, color, !no) { turn(s, it) }
        if (s == Switch.Notifications && on) { Rule(); Item("Apps", "Choose whose notifications stay here", press = apps) { Icon(Symbol.Forward, LocalLook.current.colors.secondary, size = 18.dp) } }
    }
    Group("What comes in", "RCS chats and one-time codes are hidden by Android, so the PC may not show everything.") { rows(Switch.Notifications, Switch.Texts, Switch.Calls) }
    Group("Between the two", "Android doesn't let apps read the clipboard in the background. What you copy here goes to the PC when you send it.") { rows(Switch.Files, Switch.Clipboard, Switch.Pages, Switch.Media, Switch.Focus, Switch.Ring) }
    if (Switch.Screen in hub.offered) Group("Screen and camera", "Android asks every time before the screen is shown, and ends it when the phone is locked.") { rows(Switch.Screen, Switch.Control, Switch.Camera) }
}

@Composable
private fun AppsPage(hub: Hub) = Page("Apps") {
    val context = LocalContext.current
    val apps = remember {
        context.packageManager.queryIntentActivities(Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER), 0).map { it.activityInfo.packageName to it.loadLabel(context.packageManager).toString() }
            .distinctBy { it.first }.filter { it.first != context.packageName }.sortedBy { it.second.lowercase() }
    }
    Group(null, "An app that is off keeps its notifications on the phone.") {
        apps.forEachIndexed { i, (id, name) -> if (i > 0) Rule(16); SwitchRow(name, null, id !in hub.settings.silent) { hub.settings.silent(id, !it) } }
    }
}

@Composable
private fun AboutPage(hub: Hub, unpair: () -> Unit, licences: () -> Unit) = Page("About") {
    val context = LocalContext.current
    val look = LocalLook.current
    Group("Looks", "Without glass, bars and buttons are solid, and lines and texts are stronger. Shelf does the same by itself while the phone saves power.") {
        SwitchRow("Increase contrast", "Less transparency", hub.settings.contrast) { hub.settings.contrast(it) }
    }
    Group("Connection") {
        Item(hub.pcName, hub.settings.pc?.addresses?.joinToString().orEmpty())
        Rule(16)
        Item("Battery use", "Samsung puts apps to sleep that aren't opened for a while. Add Shelf to “Never sleeping apps”.", press = { runCatching { context.startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:" + context.packageName))) } }) { Icon(Symbol.Forward, look.colors.secondary, size = 18.dp) }
        Rule(16)
        Item("Unpair", press = unpair)
    }
    Group("Shelf", "Free software under the GNU General Public License, version 3. Everything stays between this phone and your PC: no server, no account, no statistics.") {
        Item("Version", end = { Text(BuildConfig.VERSION_NAME + " · protocol " + Schema.version, color = look.colors.secondary) })
        Rule(16)
        Item("Licences", press = licences) { Icon(Symbol.Forward, look.colors.secondary, size = 18.dp) }
    }
}

@Composable
private fun LicencesPage() = Page("Licences") {
    val context = LocalContext.current
    val texts = remember { context.assets.list("licences")!!.sorted().map { it.removeSuffix(".txt") to context.assets.open("licences/$it").bufferedReader().readText() } }
    texts.forEach { (name, text) -> Group(name) { Text(text, Type.small, modifier = Modifier.padding(16.dp)) } }
}
