package org.shelf.phone.protocol

import java.io.DataInputStream
import java.io.InputStream
import java.nio.ByteBuffer

/** Four bytes length, one byte kind, the rest (docs/phone.md, Protocol) */
class Frame(val kind: Int, val payload: ByteArray) {
    companion object {
        const val JSON = 1
        const val VIDEO = 2
        const val FILE = 3

        fun of(payload: ByteArray, kind: Int): ByteArray = ByteBuffer.allocate(5 + payload.size).putInt(payload.size + 1).put(kind.toByte()).put(payload).array()

        /** The next frame; EOFException when the line is closed, Bad for a length that can't be */
        fun read(from: DataInputStream, limit: Int): Frame {
            val size = from.readInt()
            if (size < 2 || size > limit) throw Bad("length")
            val kind = from.readUnsignedByte()
            return Frame(kind, ByteArray(size - 1).also(from::readFully))
        }

        fun read(from: InputStream, limit: Int) = read(DataInputStream(from), limit)
    }
}

/** What stands in front of a piece of a file */
class FileHead(val offer: Int, val file: Int, val at: Long) {
    companion object {
        const val SIZE = 14

        fun frame(offer: Int, file: Int, at: Long, data: ByteArray, size: Int): ByteArray =
            ByteBuffer.allocate(5 + SIZE + size).putInt(1 + SIZE + size).put(Frame.FILE.toByte()).putInt(offer).putShort(file.toShort()).putLong(at).put(data, 0, size).array()

        fun of(payload: ByteArray): FileHead {
            if (payload.size - SIZE !in 1..Schema.limit("fileChunk")) throw Bad("piece")
            val b = ByteBuffer.wrap(payload)
            return FileHead(b.getInt(), b.getShort().toInt() and 0xffff, b.getLong())
        }
    }
}

/** What stands in front of a piece of a picture of the screen or the camera */
class VideoHead(val video: Int, val picture: Long, val flags: Int, val ms: Long) {
    companion object {
        const val SIZE = 13
        const val KEY = 1
        const val CONFIG = 2
        const val LAST = 4

        fun frame(video: Int, picture: Long, flags: Int, ms: Long, data: ByteArray, from: Int, size: Int): ByteArray =
            ByteBuffer.allocate(5 + SIZE + size).putInt(1 + SIZE + size).put(Frame.VIDEO.toByte()).putInt(video).putInt(picture.toInt()).put(flags.toByte()).putInt(ms.toInt()).put(data, from, size).array()

        fun of(payload: ByteArray): VideoHead {
            if (payload.size - SIZE !in 1..Schema.limit("videoChunk")) throw Bad("piece")
            val b = ByteBuffer.wrap(payload)
            val head = VideoHead(b.getInt(), b.getInt().toLong() and 0xffffffffL, b.get().toInt() and 0xff, b.getInt().toLong() and 0xffffffffL)
            if (head.flags > 7) throw Bad("flags")
            return head
        }

        /** A whole picture in pieces */
        fun frames(video: Int, picture: Long, flags: Int, ms: Long, data: ByteArray): List<ByteArray> {
            val most = Schema.limit("videoChunk")
            return (data.indices step most).map { at ->
                val size = minOf(most, data.size - at)
                frame(video, picture, flags or (if (at + size == data.size) LAST else 0), ms, data, at, size)
            }
        }
    }
}

/** How many messages a side may say: a reserve that fills again */
class Patience(private val perSecond: Int = Schema.limit("perSecond"), private val burst: Int = Schema.limit("burst"), private val now: () -> Long = { System.nanoTime() }) {
    private var left = burst.toDouble()
    private var last = now()

    fun one(): Boolean {
        val t = now()
        left = minOf(burst.toDouble(), left + (t - last) / 1e9 * perSecond) - 1
        last = t
        return left >= 0
    }
}
