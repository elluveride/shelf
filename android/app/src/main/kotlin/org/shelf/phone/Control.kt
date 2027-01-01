package org.shelf.phone

import android.accessibilityservice.AccessibilityService
import android.accessibilityservice.GestureDescription
import android.accessibilityservice.GestureDescription.StrokeDescription
import android.accessibilityservice.InputMethod
import android.graphics.Path
import android.view.KeyEvent
import android.view.WindowManager
import android.view.accessibility.AccessibilityEvent
import android.view.inputmethod.EditorInfo
import org.shelf.phone.protocol.Message

/** Touching and typing from the PC: its own switch, Android's own switch, and only while the PC shows the screen */
class Control(hub: Hub, private val video: Video) : Feature(hub, Switch.Control) {
    override fun words() = if (ControlService.now != null && hub.settings[Switch.Screen]) listOf("screen.control") else emptyList()

    override fun hear(m: Message): Boolean {
        if (!m.name.startsWith("input.")) return false
        val service = ControlService.now
        if (!on || service == null || !video.running || video.wanted?.what != "screen" || video.wanted?.id != m.int("id")) return true
        hub.tell.main.post {
            when (m.name) {
                "input.stroke" -> service.stroke(m.int("stroke"), m.list("points").map { Triple((it["x"] as Long) / 65535f, (it["y"] as Long) / 65535f, it["at"] as Long) }, m.yes("last"))
                "input.key" -> service.performGlobalAction(when (m.text("what")) {
                    "back" -> AccessibilityService.GLOBAL_ACTION_BACK
                    "home" -> AccessibilityService.GLOBAL_ACTION_HOME
                    "recents" -> AccessibilityService.GLOBAL_ACTION_RECENTS
                    else -> AccessibilityService.GLOBAL_ACTION_NOTIFICATIONS
                })
                "input.text" -> service.type(m.text("text"))
            }
        }
        return true
    }
}

/** Android's accessibility service. It looks at nothing by itself: it asks for no events, and it only moves when Control tells it to. */
class ControlService : AccessibilityService() {
    override fun onServiceConnected() { now = this; hub.refresh() }
    override fun onUnbind(i: android.content.Intent?): Boolean { now = null; hub.refresh(); return false }
    override fun onAccessibilityEvent(e: AccessibilityEvent?) = Unit
    override fun onInterrupt() = Unit

    private class Part(val stroke: Int, val points: List<Triple<Float, Float, Long>>, val last: Boolean)
    private val parts = ArrayDeque<Part>()
    private var stroke: StrokeDescription? = null
    private var which = 0
    private var end = 0f to 0f
    private var at = 0L
    private var busy = false

    /** A finger comes in parts while it moves; each goes on where the one before ended */
    fun stroke(n: Int, points: List<Triple<Float, Float, Long>>, last: Boolean) {
        if (points.isEmpty() && !last) return
        if (parts.size > 60) parts.clear()
        parts += Part(n, points, last)
        next()
    }

    private fun next() {
        if (busy) return
        val p = parts.removeFirstOrNull() ?: return
        val b = getSystemService(WindowManager::class.java).maximumWindowMetrics.bounds
        val before = stroke.takeIf { which == p.stroke }
        if (before == null && p.points.isEmpty()) return next()
        val points = p.points.map { (x, y, t) -> Triple((x * b.width()).coerceIn(0f, b.width() - 1f), (y * b.height()).coerceIn(0f, b.height() - 1f), t) }
        val path = Path()
        if (before == null) { path.moveTo(points[0].first, points[0].second); at = points[0].third } else path.moveTo(end.first, end.second)
        points.forEach { path.lineTo(it.first, it.second) }
        val until = points.lastOrNull()?.third ?: at
        val time = (until - at).coerceIn(if (p.last && before == null) 40 else 8, 2000)
        points.lastOrNull()?.let { end = it.first to it.second }
        at = until
        which = p.stroke
        val s = before?.continueStroke(path, 0, time, !p.last) ?: StrokeDescription(path, 0, time, !p.last)
        stroke = s.takeIf { !p.last }
        busy = true
        val sent = dispatchGesture(GestureDescription.Builder().addStroke(s).build(), object : GestureResultCallback() {
            override fun onCompleted(g: GestureDescription?) { busy = false; next() }
            override fun onCancelled(g: GestureDescription?) { busy = false; stroke = null; next() }      // somebody touched the phone itself: that counts more
        }, null)
        if (!sent) { busy = false; stroke = null }
    }

    /** The picture is over: no finger stays down */
    fun letGo() = hub.tell.main.post { if (stroke != null) { parts.clear(); stroke(which, emptyList(), true) } }

    fun type(text: String) {
        val line: InputMethod.AccessibilityInputConnection = inputMethod?.currentInputConnection ?: return
        val about = inputMethod?.currentInputEditorInfo ?: return
        var plain = StringBuilder()
        fun flush() { if (plain.isNotEmpty()) { line.commitText(plain.toString(), 1, null); plain = StringBuilder() } }
        for (c in text) when (c) {
            '\b' -> { flush(); back(line) }
            '\n' -> {
                val action = about.imeOptions and EditorInfo.IME_MASK_ACTION
                if (about.imeOptions and EditorInfo.IME_FLAG_NO_ENTER_ACTION != 0 || action == EditorInfo.IME_ACTION_NONE || action == EditorInfo.IME_ACTION_UNSPECIFIED) plain.append(c)
                else { flush(); line.performEditorAction(action) }
            }
            else -> plain.append(c)
        }
        flush()
    }

    /** Takes away the selection or the character before it. Not with a key: keys go another way and would overtake or miss what is typed after them. */
    private fun back(line: InputMethod.AccessibilityInputConnection) {
        val near = line.getSurroundingText(2, 0, 0)
        when {
            near == null -> { line.sendKeyEvent(KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL)); line.sendKeyEvent(KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_DEL)) }
            near.selectionStart != near.selectionEnd -> line.commitText("", 1, null)
            else -> line.deleteSurroundingText(if (near.selectionStart >= 2 && near.text[near.selectionStart - 1].isLowSurrogate()) 2 else 1, 0)
        }
    }

    companion object { @Volatile var now: ControlService? = null }
}
