package org.shelf.phone

import android.content.ClipData
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Environment
import android.os.ParcelFileDescriptor
import android.os.StatFs
import android.provider.MediaStore
import android.provider.OpenableColumns
import android.system.Os
import android.system.OsConstants
import android.webkit.MimeTypeMap
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.shelf.phone.protocol.FilesIn
import org.shelf.phone.protocol.FilesOut
import org.shelf.phone.protocol.Message
import org.shelf.phone.protocol.Names
import org.shelf.phone.protocol.Offer
import org.shelf.phone.protocol.Schema
import org.shelf.phone.protocol.Sink
import org.shelf.phone.protocol.Source
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.IOException
import java.io.InputStream

/** A transfer as the app shows it */
class Transfer(val id: Int, val incoming: Boolean, val what: String, val size: Long) {
    var done by mutableStateOf(0L)
    /** "" while it runs, otherwise how it ended */
    var end by mutableStateOf("")
    var opens: Uri? = null
    val over get() = end.isNotEmpty()
}

fun amount(bytes: Long): String = when {
    bytes < 1000 -> "$bytes bytes"
    bytes < 1000_000 -> "${bytes / 1000} KB"
    bytes < 1000_000_000 -> "%.1f MB".format(bytes / 1e6)
    else -> "%.2f GB".format(bytes / 1e9)
}

fun Offer.what() = if (files.size == 1) files[0].name else "${files.size} files"

/** AirDrop's counterpart. The rules are in protocol/Files.kt; this is Android's side: questions, notifications, Downloads. */
class Files(hub: Hub) : Feature(hub, Switch.Files) {
    private val into = FilesIn { id -> Download(id) }
    val out = FilesOut()
    val transfers = mutableStateListOf<Transfer>()
    private var shown = 0L
    private var broke = 0

    override fun words() = listOf("files")

    init {
        out.ended = { id, end ->
            val say = when (end) {
                FilesOut.End.Done -> "Sent"
                FilesOut.End.Declined -> "Declined on the PC"
                FilesOut.End.Timeout -> "Nobody answered on the PC"
                FilesOut.End.Stopped -> "Stopped"
                FilesOut.End.Space -> "The PC has no room for it"
                FilesOut.End.Changed -> "The file has changed or is gone"
                else -> "It didn't arrive whole"
            }
            finish(id, say)
        }
    }

    private fun transfer(id: Int) = transfers.firstOrNull { it.id == id && !it.over }

    private fun finish(id: Int, say: String, opens: Uri? = null) = hub.tell.main.post {
        val t = transfer(id) ?: return@post
        t.opens = opens
        if (say == "Sent" || say == "Received") t.done = t.size
        t.end = say
        val n = hub.tell.builder("files").setContentTitle(t.what).setContentText(say).setAutoCancel(true)
        if (t.incoming) n.setContentIntent(hub.tell.press("open/$id") { hub.app.startActivity(opening(t)) }.takeIf { opens == null } ?: android.app.PendingIntent.getActivity(app, id, opening(t), android.app.PendingIntent.FLAG_IMMUTABLE))
        hub.tell.show("$id", Tell.FILE, n.build())
    }

    /** One file opens with the app Android has for it, several show Downloads. Only when somebody presses on it. */
    fun opening(t: Transfer): Intent = (t.opens?.let { Intent(Intent.ACTION_VIEW).setDataAndType(it, app.contentResolver.getType(it)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION) }
        ?: Intent(android.app.DownloadManager.ACTION_VIEW_DOWNLOADS)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)

    private fun progress() {
        val now = System.nanoTime()
        if (now - shown < 300_000_000) return
        shown = now
        hub.tell.main.post {
            for (t in transfers) if (!t.over) {
                val done = (if (t.incoming) synchronized(into) { into.progress(t.id)?.third } else out.progress(t.id)?.first) ?: continue
                t.done = done
                hub.tell.show("${t.id}", Tell.FILE, hub.tell.builder("files").setContentTitle(t.what).setContentText("${amount(done)} of ${amount(t.size)}").setOnlyAlertOnce(true)
                    .setProgress(1000, if (t.size == 0L) 0 else (done * 1000 / t.size).toInt(), false).addAction(hub.tell.button("stop/${t.id}", "Stop") { stop(t.id) }).build())
            }
        }
    }

    fun stop(id: Int) {
        if (id % 2 == 0) hub.say(out.stop(id)) else { synchronized(into) { into.stop(id, "stopped") }.forEach(hub::say); finish(id, "Stopped") }
        hub.nudge()
    }

    override fun hear(m: Message): Boolean {
        if (!m.name.startsWith("file.")) return false
        val id = m.int("id")
        if (!on && m.name == "file.offer") { hub.say("file.stop", "id" to id, "why" to "declined"); return true }
        out.hear(m).forEach(hub::say)
        hub.nudge()
        receive(id) { into.hear(m) }
        when (m.name) {
            "file.offer" -> synchronized(into) { into.waiting.firstOrNull { it.id == id } }?.let(::ask)
            "file.stop" -> if (id % 2 == 1) { hub.tell.settle("offer/$id"); finish(id, if (m.text("why") == "changed") "The file has changed on the PC" else "Stopped on the PC") }
            "file.got" -> progress()
        }
        return true
    }

    /** A piece of a file, straight from the line's thread: what it can't take slows the PC down, not the memory */
    fun piece(payload: ByteArray) {
        receive(org.shelf.phone.protocol.FileHead.of(payload).offer) { into.piece(payload) }
        progress()
    }

    private fun receive(id: Int, run: () -> List<Message>) {
        val answers = synchronized(into) {
            try { run() } catch (_: IOException) { finish(id, "No room for it on this phone"); into.stop(id, "space") }
        }
        answers.forEach(hub::say)
        for (a in answers) {
            if (a.name == "file.stop" && a.text("why") == "broken") finish(id, "It didn't arrive whole")
            val t = if (a.name == "file.got") transfer(id) else null
            if (t != null && synchronized(into) { into.progress(id) } == null) finish(id, "Received", last.takeIf { one })
        }
    }

    private var last: Uri? = null
    private var one = false

    private fun ask(o: Offer) {
        if (StatFs(Environment.getExternalStorageDirectory().path).availableBytes < o.size + 50_000_000) {
            synchronized(into) { into.stop(o.id, "space") }.forEach(hub::say)
            return
        }
        hub.tell.ask("offer/${o.id}", "${hub.pcName} wants to send ${if (o.files.size == 1) "a file" else "${o.files.size} files"}", "${o.files.take(5).joinToString { it.name }}${if (o.files.size > 5) " …" else ""} (${amount(o.size)})",
            "Accept", "Decline", Schema.limit("fileAskSeconds").toLong()) { yes ->
            if (yes == true) hub.tell.main.post { transfers.add(0, Transfer(o.id, true, o.what(), o.size)); while (transfers.size > 30) transfers.removeAt(30) }
            hub.later("files") { receive(o.id) { if (yes == null) into.waiting.firstOrNull { it.id == o.id }?.let { into.stop(o.id, "timeout") } ?: emptyList() else into.decide(o.id, yes) } }
        }
    }

    override fun arrived() { broke++; out.resumes.forEach(hub::say) }

    /** Ten minutes to come back; then what isn't whole is deleted */
    override fun left() {
        out.pause()
        out.asking.forEach { out.stop(it, FilesOut.End.Stopped) }
        synchronized(into) { into.waiting }.forEach { hub.tell.settle("offer/${it.id}") }
        val mine = ++broke
        hub.after(Schema.limit("fileKeepSeconds").toLong(), "files") {
            if (broke != mine) return@after
            synchronized(into) { into.going.onEach { into.stop(it, "stopped") } }.forEach { finish(it, "The connection was lost") }
            transfers.filter { !it.over && !it.incoming }.forEach { out.stop(it.id, FilesOut.End.Stopped) }
        }
    }

    override fun forgotten() {
        broke++
        synchronized(into) { (into.going + into.waiting.map { it.id }).onEach { into.stop(it, "stopped") } }.forEach { hub.tell.settle("offer/$it") }
        transfers.filter { !it.over && !it.incoming }.forEach { out.stop(it.id, FilesOut.End.Stopped) }
        hub.tell.main.post(transfers::clear)
    }

    /** False when there is no PC that takes files */
    fun send(files: List<Source>, scan: Boolean = false): Boolean {
        if (files.isEmpty() || hub.state != Hub.State.Connected || "files" !in hub.pcCan) return false
        for (some in files.chunked(100)) {
            val (id, offer) = out.offer(some, scan)
            hub.tell.main.post { transfers.add(0, Transfer(id, false, if (some.size == 1) some[0].name else "${some.size} files", some.sumOf { it.size })) }
            hub.say(offer)
            hub.after(Schema.limit("fileAskSeconds") + 10L, "files") { if (id in out.asking) hub.say(out.stop(id, FilesOut.End.Timeout)) }
        }
        return true
    }

    /** Into Downloads/Shelf. Android keeps it hidden until it is whole, and gives a second name if there is one already. */
    private inner class Download(val id: Int) : Sink {
        private var uri: Uri? = null
        private var file: ParcelFileDescriptor? = null
        private var to: FileOutputStream? = null
        private val db get() = app.contentResolver

        override fun begin(offer: Offer, file: Int) {
            val name = offer.files[file].name
            // the kind comes from the name, not from what the PC says it is
            val type = MimeTypeMap.getSingleton().getMimeTypeFromExtension(name.substringAfterLast('.', "").lowercase()) ?: "application/octet-stream"
            val made = db.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, ContentValues().apply {
                put(MediaStore.MediaColumns.DISPLAY_NAME, name); put(MediaStore.MediaColumns.MIME_TYPE, type)
                put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/Shelf"); put(MediaStore.MediaColumns.IS_PENDING, 1)
            }) ?: throw IOException("no place")
            uri = made
            this.file = db.openFileDescriptor(made, "w") ?: throw IOException("no file")
            to = FileOutputStream(this.file!!.fileDescriptor)
            one = offer.files.size == 1
        }
        override fun write(data: ByteArray, from: Int, size: Int) = to!!.write(data, from, size)
        override fun keep() {
            file?.close()
            db.update(uri!!, ContentValues().apply { put(MediaStore.MediaColumns.IS_PENDING, 0) }, null, null)
            last = uri
            uri = null
        }
        override fun drop() {
            runCatching { file?.close() }
            uri?.let { db.delete(it, null, null) }
            uri = null
        }
    }

    companion object {
        /** What was shared with us. It is opened at once: the right to read it ends with the sharing. Runs on a thread that may wait. */
        fun sources(c: Context, uris: List<Uri>): List<Source> = uris.mapNotNull { uri ->
            // never our own private files, whatever address another app gives us
            if (uri.scheme != "content" || uri.authority.orEmpty().startsWith(c.packageName)) return@mapNotNull null
            runCatching { Shared.of(c, uri) }.getOrNull()
        }

        fun uris(i: Intent): List<Uri> {
            val clip: ClipData? = i.clipData
            val listed = if (clip != null) (0 until clip.itemCount).mapNotNull { clip.getItemAt(it).uri } else emptyList()
            return listed.ifEmpty { listOfNotNull(i.getParcelableExtra(Intent.EXTRA_STREAM, Uri::class.java)) }.distinct()
        }
    }
}

/** A file another app lets us read, held open until it is sent */
class Shared private constructor(override val name: String, override val type: String, private val file: ParcelFileDescriptor) : Source {
    private val was = Os.fstat(file.fileDescriptor)
    override val size: Long = was.st_size

    override fun open(): InputStream {
        Os.lseek(file.fileDescriptor, 0, OsConstants.SEEK_SET)
        return object : FileInputStream(file.fileDescriptor) { override fun close() = Unit }.buffered(65536)
    }
    override fun same(): Boolean = Os.fstat(file.fileDescriptor).let { it.st_size == was.st_size && it.st_mtime == was.st_mtime }
    protected fun finalize() { runCatching { file.close() } }

    companion object {
        fun of(c: Context, uri: Uri): Shared {
            val db = c.contentResolver
            var name = db.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { if (it.moveToFirst()) it.getString(0) else null } ?: uri.lastPathSegment ?: "file"
            val type = db.getType(uri).orEmpty()
            if ('.' !in name) MimeTypeMap.getSingleton().getExtensionFromMimeType(type)?.let { name += ".$it" }
            var file = db.openFileDescriptor(uri, "r") ?: throw IOException("nothing there")
            val stat = Os.fstat(file.fileDescriptor)
            if (!OsConstants.S_ISREG(stat.st_mode)) {       // it comes through a pipe, from a cloud for example: it needs a copy to have a size
                val copy = File.createTempFile("share", null, c.cacheDir)
                ParcelFileDescriptor.AutoCloseInputStream(file).use { from -> copy.outputStream().use { from.copyTo(it) } }
                file = ParcelFileDescriptor.open(copy, ParcelFileDescriptor.MODE_READ_ONLY)
                copy.delete()                               // it stays as long as it is open
            }
            return Shared(Names.file(name), type.take(128), file)
        }

        fun of(name: String, type: String, copy: File): Shared = Shared(name, type, ParcelFileDescriptor.open(copy, ParcelFileDescriptor.MODE_READ_ONLY)).also { copy.delete() }
    }
}
