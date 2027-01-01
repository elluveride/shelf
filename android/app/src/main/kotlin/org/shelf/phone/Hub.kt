package org.shelf.phone

import android.app.Application
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.BatteryManager
import android.os.Build
import android.provider.Settings.Global
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.content.ContextCompat
import org.shelf.phone.protocol.Bad
import org.shelf.phone.protocol.Message
import org.shelf.phone.protocol.Names
import org.shelf.phone.protocol.Schema
import org.shelf.phone.protocol.Side
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit

class PhoneApp : Application() {
    lateinit var hub: Hub
        private set

    override fun onCreate() {
        super.onCreate()
        hub = Hub(this)
        hub.begin()
    }
}

val Context.hub: Hub get() = (applicationContext as PhoneApp).hub

/** One thing the app does. Its functions are called on the line's thread or on Hub.work; what takes time goes to Hub.work. */
abstract class Feature(protected val hub: Hub, val switch: Switch) {
    val app: Context get() = hub.app
    /** Turned on, and Android allows it */
    val on: Boolean get() = hub.settings[switch] && switch.ready(app)
    /** What the PC may ask for right now: words of `can` in protocol.json */
    open fun words(): List<String> = emptyList()
    /** The switch or a permission has changed */
    open fun changed() {}
    open fun arrived() {}
    open fun left() {}
    /** Unpaired: nothing of the old PC may reach the next one */
    open fun forgotten() {}
    /** True when the message was this feature's */
    open fun hear(m: Message): Boolean = false
}

/** Something to be asked or offered in the app, if it is open: the same as the notification */
class Question(val id: String, val title: String, val text: String, val yes: String, val no: String, val decide: (Boolean) -> Unit)

/** The middle of the app: knows the PC, the connection and the features, and brings messages from one to the other */
class Hub(val app: Context) {
    enum class State { Off, Searching, Connected }

    val settings = Settings(app)
    val work = Executors.newSingleThreadScheduledExecutor { Thread(it, "work") }!!
    val tell = Tell(this)
    val files = Files(this)
    val notes = Notes(this)
    val media = Media(this)
    val ring = Ring(this)
    val clip = Clip(this)
    val pages = Pages(this)
    val video = Video(this)
    val features: List<Feature> = listOf(notes, Texts(this), files, clip, pages, ring, media) + More.features(this, video)
    /** Switches that do something in this version */
    val offered: Set<Switch> get() = features.mapTo(HashSet()) { it.switch }
    private val line = Line(this)

    var state by mutableStateOf(State.Off)
        private set
    /** Why it isn't connected, in the PC's word */
    var trouble by mutableStateOf("")
    /** What the PC can do right now */
    var pcCan by mutableStateOf(emptySet<String>())
        private set
    val questions = mutableStateListOf<Question>()
    /** In the app as well as in a notification: several of them are folded into one, and a press on that only opens the app */
    fun question(id: String, title: String, text: String, yes: String, decide: (Boolean) -> Unit) = tell.main.post {
        questions.removeAll { it.id == id }
        questions += Question(id, title, text, yes, "No") { answer -> questions.removeAll { it.id == id }; safely("answer") { decide(answer) } }
    }
    fun unask(id: String) { tell.hide(id, Tell.OTHER); tell.main.post { questions.removeAll { it.id == id } } }
    /** The app is open and in front */
    var visible = false
        set(yes) { field = yes; if (yes) { connect(); line.wake(); refresh() } }

    val name: String get() = Names.line(Global.getString(app.contentResolver, Global.DEVICE_NAME) ?: Build.MODEL).ifEmpty { "Android" }
    val pcName: String get() = settings.pc?.name ?: "PC"
    val network get() = line.network

    private var battery = -1
    private var charging = false

    /** Anything may go wrong in a feature; the connection and the others go on. Says what kind of fault it was, never with whose words. */
    fun safely(what: String, run: () -> Unit) {
        try { run() } catch (e: Exception) { Log.w("Shelf", "$what: ${e.javaClass.simpleName}") }
    }
    fun later(what: String, run: () -> Unit) { work.execute { safely(what, run) } }
    fun after(seconds: Long, what: String, run: () -> Unit): ScheduledFuture<*> = work.schedule({ safely(what, run) }, seconds, TimeUnit.SECONDS)

    fun begin() {
        tell.channels()
        ContextCompat.registerReceiver(app, object : BroadcastReceiver() {
            override fun onReceive(c: Context, i: Intent) {
                val level = i.getIntExtra(BatteryManager.EXTRA_LEVEL, 0) * 100 / maxOf(1, i.getIntExtra(BatteryManager.EXTRA_SCALE, 100))
                val plugged = i.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0
                if (level == battery && plugged == charging) return
                battery = level
                charging = plugged
                tellState()
            }
        }, IntentFilter(Intent.ACTION_BATTERY_CHANGED), ContextCompat.RECEIVER_NOT_EXPORTED)
        features.forEach { safely("start") { it.changed() } }
    }

    /** Called when the app comes to the front, after a restart of the phone, and after an update: only then does Android let a service begin */
    fun connect() {
        if (settings.pc == null || serving) return
        if (state == State.Off) state = State.Searching
        safely("service") { ContextCompat.startForegroundService(app, Intent(app, LinkService::class.java)) }
    }

    @Volatile private var serving = false
    fun serve() { serving = true; line.start() }
    fun wake() = line.wake()
    fun pause() { serving = false; line.stop(); state = State.Off }
    fun nudge() = line.nudge()
    fun picture(frames: List<ByteArray>) = line.picture(frames)
    fun dropPictures() = line.dropPictures()

    /** The line's first words with the PC it knows */
    fun met(w: Wire, hello: Message) {
        val pc = settings.pc ?: return
        // the address that works comes first, and only addresses of a home network are ever remembered
        val addresses = (listOf(w.address) + hello.words("addresses").filter(org.shelf.phone.protocol.Link::isPrivate)).distinct().take(4)
        val name = Names.line(hello.text("name")).ifEmpty { pc.name }
        if (addresses != pc.addresses || name != pc.name) settings.remember(Pc(name, pc.hash, addresses, pc.port))
    }

    fun paired(pc: Pc, wire: Wire) {
        settings.remember(pc)
        line.take(wire)
        connect()
    }

    fun arrived() {
        state = State.Connected
        trouble = ""
        tell.line()
        tellState(now = true)
        features.forEach { safely("arrived") { it.arrived() } }
    }

    fun left() {
        pcCan = emptySet()
        state = if (settings.pc != null) State.Searching else State.Off
        tell.line()
        features.forEach { safely("left") { it.left() } }
    }

    fun forget(tell: Boolean = true) {
        if (tell) say("unpair")
        work.schedule({
            line.stop()
            settings.forget()
            this@Hub.tell.settleAll()
            features.forEach { safely("forgotten") { it.forgotten() } }
            Keys.renew()
            state = State.Off
            app.stopService(Intent(app, LinkService::class.java))
        }, if (tell) 300 else 0, TimeUnit.MILLISECONDS)
    }

    private fun words() = features.filter { it.on }.flatMap { it.words() }.distinct()
    private var said: List<Any> = emptyList()

    fun tellState(now: Boolean = false) {
        if (state != State.Connected || battery < 0) return
        val can = words()
        synchronized(this) {
            val news = listOf(battery, charging, can)
            if (!now && news == said) return
            said = news
        }
        say("state", "battery" to battery, "charging" to charging, "system" to "android", "release" to Build.VERSION.RELEASE, "can" to can)
    }

    /** A switch was pressed or a permission may have changed */
    fun refresh() = later("refresh") {
        features.forEach { safely("changed") { it.changed() } }
        tellState()
    }

    fun set(s: Switch, yes: Boolean) { settings[s] = yes; refresh() }

    /** Throws Bad for what the PC must not say: then the line ends */
    fun hear(m: Message) {
        when (m.name) {
            "ping" -> say("pong")
            "state" -> pcCan = m.words("can").toSet()
            "unpair" -> forget(tell = false)
            "bye" -> { trouble = m.text("why"); if (trouble == "not-paired") forget(tell = false) }
            else -> for (f in features) {
                val mine = try { f.hear(m) } catch (e: Bad) { throw e } catch (e: Exception) { Log.w("Shelf", "${m.name}: ${e.javaClass.simpleName}"); true }
                if (mine) break
            }
        }
    }

    fun say(name: String, vararg fields: Pair<String, Any?>): Boolean = say(Message(name, mapOf(*fields)))
    fun say(m: Message): Boolean = line.send(Schema.frame(Side.Phone, m.name, m.fields), m.name in Schema.acks)
    fun done(re: Int, why: String? = null) = say("done", "re" to re, "ok" to (why == null), "why" to why)
}
