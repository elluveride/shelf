package org.shelf.phone.protocol

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.util.Random

class ScanTest {
    private val w = 240
    private val h = 320

    /** A page between four corners, on a table with some noise */
    private fun picture(c: List<Pair<Int, Int>>?, lamp: Boolean = false): ByteArray {
        val r = Random(1)
        return ByteArray(w * h) { i ->
            val x = i % w; val y = i / w
            val inside = c != null && c.indices.all { k -> val (a, b) = c[k]; val (u, v) = c[(k + 1) % 4]; (u - a) * (y - b) - (v - b) * (x - a) >= 0 }
            val light = lamp && (x - 20) * (x - 20) + (y - 300) * (y - 300) < 150
            ((if (inside || light) 215 else 70) + r.nextInt(20)).toByte()
        }
    }

    @Test fun findsATiltedPage() {
        val page = listOf(40 to 50, 200 to 30, 215 to 280, 25 to 260)
        val found = Scan.corners(picture(page, lamp = true), w, h)
        assertNotNull(found)
        page.zip(found!!).forEach { (want, got) ->
            assertEquals(want.first / 239f, got.first, 0.02f)
            assertEquals(want.second / 319f, got.second, 0.02f)
        }
    }

    @Test fun aPageWithADarkPhotoOnIt() {
        val p = picture(listOf(40 to 50, 200 to 50, 200 to 280, 40 to 280))
        for (y in 80..240) for (x in 60..180) p[y * w + x] = 40
        val found = Scan.corners(p, w, h)!!
        assertEquals(40 / 239f, found[0].first, 0.02f)
        assertEquals(280 / 319f, found[2].second, 0.02f)
    }

    @Test fun findsNothingWhereNothingIs() {
        assertNull(Scan.corners(picture(null), w, h))
        assertNull(Scan.corners(ByteArray(w * h) { 200.toByte() }, w, h))
        assertNull(Scan.corners(ByteArray(3), w, h))
    }

    @Test fun pdfPointsToItsThings() {
        val pdf = Scan.pdf(listOf(Scan.Page(ByteArray(1000) { it.toByte() }, 600, 800), Scan.Page(ByteArray(10), 800, 600)))
        val text = String(pdf, Charsets.ISO_8859_1)
        val table = text.substringAfterLast("startxref\n").substringBefore("\n").toInt()
        assertTrue(text.startsWith("%PDF-1.4") && text.substring(table).startsWith("xref\n0 9\n"))
        val places = text.substring(table).lines().drop(3).take(8).map { it.substring(0, 10).toInt() }
        places.forEachIndexed { i, at -> assertTrue(text.startsWith("${i + 1} 0 obj", at)) }
    }
}
