package org.shelf.phone.protocol

import java.io.ByteArrayOutputStream

/** Finding a sheet of paper in a picture, and putting pages into a PDF. Plain arithmetic, so that it can be tested on a PC. */
object Scan {
    /**
     * The corners of the biggest bright thing: top left, top right, bottom right, bottom left, each from 0 to 1. Null if there is none that looks like
     * a page. `grey` is a small picture, a few hundred pixels wide.
     */
    fun corners(grey: ByteArray, width: Int, height: Int): List<Pair<Float, Float>>? {
        if (width < 8 || height < 8 || grey.size < width * height) return null
        // Otsu: the brightness that parts the picture best into paper and table
        val many = IntArray(256)
        for (i in 0 until width * height) many[grey[i].toInt() and 255]++
        val all = width * height
        val sum = many.indices.sumOf { it.toLong() * many[it] }
        var dark = 0; var darkSum = 0L; var best = -1.0; var cut = 128
        for (t in 0..255) {
            dark += many[t]
            darkSum += t.toLong() * many[t]
            if (dark == 0 || dark == all) continue
            val a = darkSum.toDouble() / dark
            val b = (sum - darkSum).toDouble() / (all - dark)
            val apart = dark.toDouble() * (all - dark) * (a - b) * (a - b)
            if (apart > best) { best = apart; cut = t }
        }
        // the biggest bright patch that hangs together
        val seen = IntArray(all)
        val stack = IntArray(all)
        var patch = 0; var biggest = 0; var size = 0
        for (start in 0 until all) {
            if (seen[start] != 0 || (grey[start].toInt() and 255) <= cut) continue
            patch++
            var n = 0; var top = 0
            stack[top++] = start
            seen[start] = patch
            while (top > 0) {
                val i = stack[--top]
                n++
                val x = i % width
                for (j in intArrayOf(if (x > 0) i - 1 else -1, if (x < width - 1) i + 1 else -1, i - width, i + width))
                    if (j in 0 until all && seen[j] == 0 && (grey[j].toInt() and 255) > cut) { seen[j] = patch; stack[top++] = j }
            }
            if (n > size) { size = n; biggest = patch }
        }
        // a dark photo or a code on the page belongs to it: from the first to the last pixel of each line
        size = (0 until height).sumOf { y ->
            var from = -1; var to = -2
            for (i in y * width until (y + 1) * width) if (seen[i] == biggest) { if (from < 0) from = i; to = i }
            if (from < 0) 0 else to - from + 1
        }
        if (biggest == 0 || size < all / 10 || size > all * 97 / 100) return null
        // its corners reach furthest along the diagonals
        val corner = IntArray(4) { -1 }
        fun reach(k: Int, i: Int): Int { val x = i % width; val y = i / width; return when (k) { 0 -> -x - y; 1 -> x - y; 2 -> x + y; else -> y - x } }
        for (i in 0 until all) if (seen[i] == biggest) for (k in 0..3) if (corner[k] < 0 || reach(k, i) > reach(k, corner[k])) corner[k] = i
        val out = corner.map { it % width / (width - 1f) to it / width / (height - 1f) }
        // a page fills most of the four-sided shape between its corners; a lamp or a cup doesn't
        var area = 0f
        for (k in 0..3) { val (x, y) = out[k]; val (u, v) = out[(k + 1) % 4]; area += x * v - u * y }
        area = kotlin.math.abs(area) / 2 * all
        return out.takeIf { size > area * 0.85f && size < area * 1.15f }
    }

    class Page(val jpeg: ByteArray, val width: Int, val height: Int)

    /** One JPEG on each page, 595 points wide or high at the most: A4's width */
    fun pdf(pages: List<Page>): ByteArray {
        val out = ByteArrayOutputStream()
        val places = ArrayList<Int>()
        fun text(s: String) = out.write(s.toByteArray(Charsets.ISO_8859_1))
        fun thing(s: String, data: ByteArray? = null) {
            places += out.size()
            text("${places.size} 0 obj\n$s\n")
            if (data != null) { text("stream\n"); out.write(data); text("\nendstream\n") }
            text("endobj\n")
        }
        text("%PDF-1.4\n%\u00e2\u00e3\u00cf\u00d3\n")
        thing("<< /Type /Catalog /Pages 2 0 R >>")
        thing("<< /Type /Pages /Count ${pages.size} /Kids [${pages.indices.joinToString(" ") { "${3 + 3 * it} 0 R" }}] >>")
        pages.forEachIndexed { i, p ->
            val n = 3 + 3 * i
            val w = if (p.width <= p.height) 595 else 842
            val h = w * p.height / p.width
            thing("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 $w $h] /Resources << /XObject << /I ${n + 1} 0 R >> >> /Contents ${n + 2} 0 R >>")
            thing("<< /Type /XObject /Subtype /Image /Width ${p.width} /Height ${p.height} /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /DCTDecode /Length ${p.jpeg.size} >>", p.jpeg)
            val draw = "q $w 0 0 $h 0 0 cm /I Do Q".toByteArray()
            thing("<< /Length ${draw.size} >>", draw)
        }
        val table = out.size()
        text("xref\n0 ${places.size + 1}\n0000000000 65535 f \n" + places.joinToString("") { "%010d 00000 n \n".format(it) } + "trailer\n<< /Size ${places.size + 1} /Root 1 0 R >>\nstartxref\n$table\n%%EOF\n")
        return out.toByteArray()
    }
}
