package org.shelf.phone

import android.content.Intent
import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import org.shelf.phone.protocol.Names
import org.shelf.phone.ui.GlassButton
import org.shelf.phone.ui.GlassSheet
import org.shelf.phone.ui.ShelfLook
import org.shelf.phone.ui.Symbol
import org.shelf.phone.ui.Text
import org.shelf.phone.ui.rememberBackdrop

/** The tile in Quick Settings: a window in front for a moment, so that Android lets us read the clipboard. Not open to other apps. */
class ClipActivity : ComponentActivity() {
    private var done = false
    override fun onWindowFocusChanged(has: Boolean) {
        super.onWindowFocusChanged(has)
        if (!has || done) return
        done = true
        Toast.makeText(this, hub.clip.send(), Toast.LENGTH_SHORT).show()
        finish()
    }
}

/** Android's share sheet leads here. Any app may start this, so nothing is sent without a press. */
class ShareActivity : ComponentActivity() {
    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        enableEdgeToEdge()
        val uris = Files.uris(intent)
        val text = intent.getCharSequenceExtra(Intent.EXTRA_TEXT)?.toString().orEmpty()
        val url = Regex("https?://[^ \\n\\t]+").find(text)?.value?.takeIf(Names::isPage)
        val title = intent.getStringExtra(Intent.EXTRA_SUBJECT).orEmpty()
        if (uris.isEmpty() && text.isEmpty()) return finish()
        setContent {
            ShelfLook(hub) {
                val behind = rememberBackdrop()
                var open by remember { mutableStateOf(false) }
                LaunchedEffect(Unit) { open = true }
                GlassSheet(open, "Send to ${hub.pcName}", behind, ::finish) {
                    if (hub.settings.pc == null) Text("This phone isn't paired yet. Open Shelf to do that.")
                    else if (hub.state != Hub.State.Connected) Text("The PC isn't connected right now.")
                    Text(if (uris.isNotEmpty()) (if (uris.size == 1) "One file" else "${uris.size} files") else (url ?: text), lines = 4)
                    val ok = hub.state == Hub.State.Connected
                    if (uris.isNotEmpty()) GlassButton("Send", behind, Modifier.fillMaxWidth(), Symbol.Send, strong = true, enabled = ok && "files" in hub.pcCan) {
                        hub.later("share") { val sent = hub.files.send(Files.sources(this@ShareActivity, uris)); hub.tell.main.post { say(if (sent) "Waiting for ${hub.pcName}" else "It couldn't be read or sent"); finish() } }
                    } else {
                        if (url != null) GlassButton("Open there", behind, Modifier.fillMaxWidth(), Symbol.Globe, strong = true, enabled = ok && "pages" in hub.pcCan) { say(hub.pages.send(url, title)); finish() }
                        GlassButton("Put on its clipboard", behind, Modifier.fillMaxWidth(), Symbol.Clipboard, strong = url == null, enabled = ok && "clipboard" in hub.pcCan) { say(hub.clip.say(text)); finish() }
                    }
                    GlassButton("Cancel", behind, Modifier.fillMaxWidth()) { finish() }
                }
            }
        }
    }

    private fun say(text: String) = Toast.makeText(this, text, Toast.LENGTH_SHORT).show()
}
