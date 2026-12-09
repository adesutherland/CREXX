// cREXX License (MIT)
package org.crexx.mobile

import android.graphics.Paint
import android.graphics.Typeface
import androidx.compose.foundation.Canvas
import androidx.compose.runtime.Composable
import androidx.compose.runtime.Stable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.graphics.drawscope.drawIntoCanvas
import kotlin.math.ceil
import kotlin.math.max
import kotlin.math.min
import org.crexx.mobile.MobileVmBridge.Companion.ATTR_BOLD
import org.crexx.mobile.MobileVmBridge.Companion.ATTR_DIM
import org.crexx.mobile.MobileVmBridge.Companion.ATTR_HIDDEN
import org.crexx.mobile.MobileVmBridge.Companion.ATTR_ITALIC
import org.crexx.mobile.MobileVmBridge.Companion.ATTR_STRIKE
import org.crexx.mobile.MobileVmBridge.Companion.ATTR_UNDERLINE
import org.crexx.mobile.MobileVmBridge.Companion.ATTR_WIDE
import org.crexx.mobile.MobileVmBridge.Companion.ATTR_WIDE_TRAILER

/** Converts the core's 0xRRGGBBAA to Android's 0xAARRGGBB. */
fun rgbaToArgb(rgba: Int): Int = (rgba ushr 8) or (rgba shl 24)

/**
 * Monospace cell geometry for one font size. Cell width is the advance of a
 * monospace glyph, so ASCII runs drawn as one string stay on the grid.
 */
@Stable
class CellMetrics(textSizePx: Float) {
    /** Regular / bold paints shared by measurement and drawing. */
    val regular: Paint = newPaint(Typeface.MONOSPACE, textSizePx)
    val bold: Paint = newPaint(Typeface.create(Typeface.MONOSPACE, Typeface.BOLD), textSizePx)
    val cellWidth: Float = regular.measureText("M")
    val cellHeight: Float
    val baseline: Float

    init {
        val fm = regular.fontMetrics
        cellHeight = ceil(fm.descent - fm.ascent + max(0f, fm.leading))
        baseline = -fm.ascent + ((cellHeight - (fm.descent - fm.ascent)) / 2f)
    }

    fun columnsFor(widthPx: Float): Int = max(1, (widthPx / cellWidth).toInt())
    fun rowsFor(heightPx: Float): Int = max(1, (heightPx / cellHeight).toInt())

    private companion object {
        fun newPaint(face: Typeface, size: Float) = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            typeface = face
            textSize = size
            isSubpixelText = true
            isLinearText = true
        }
    }
}

/**
 * The drawable terminal state: a row-major snapshot (4 ints per cell:
 * codepoint, fg RGBA, bg RGBA, attrs) plus cursor/theme info. Owned and
 * refreshed by [TerminalViewModel] on the UI thread.
 */
class ConsoleFrame {
    var cells: IntArray = IntArray(0)
    var cols: Int = 0
    var rows: Int = 0
    var cursorCol: Int = 0
    var cursorRow: Int = 0
    var cursorVisible: Boolean = false
    var defaultFg: Int = 0xD0D0D0FF.toInt()
    var defaultBg: Int = 0x101014FF
}

/**
 * Compose Canvas renderer for the ANSI cell grid. [frameVersion] must change
 * whenever [frame] is refreshed (it is read here to trigger a redraw).
 */
@Composable
fun AnsiConsoleView(
    frame: ConsoleFrame,
    frameVersion: Int,
    metrics: CellMetrics,
    modifier: Modifier = Modifier,
) {
    val renderer = AnsiRenderer
    Canvas(modifier.clipToBounds()) {
        @Suppress("UNUSED_EXPRESSION") frameVersion
        renderer.draw(this, frame, metrics)
    }
}

/** Stateless drawing routines (scratch objects reused on the UI thread). */
private object AnsiRenderer {
    private val fill = Paint().apply { isAntiAlias = false; style = Paint.Style.FILL }
    private val run = StringBuilder(256)

    fun draw(scope: DrawScope, frame: ConsoleFrame, m: CellMetrics) {
        scope.drawIntoCanvas { composeCanvas ->
            val c = composeCanvas.nativeCanvas
            fill.color = rgbaToArgb(frame.defaultBg)
            c.drawRect(0f, 0f, scope.size.width, scope.size.height, fill)
            val cols = frame.cols
            val rows = frame.rows
            val cells = frame.cells
            if (cols <= 0 || rows <= 0 || cells.size < cols * rows * 4) return@drawIntoCanvas
            val cw = m.cellWidth
            val ch = m.cellHeight

            for (r in 0 until rows) {
                val top = r * ch
                val base = r * cols * 4
                // 1. Backgrounds: merge runs of equal colour; skip the default.
                var start = 0
                while (start < cols) {
                    val bg = cells[base + start * 4 + 2]
                    var end = start + 1
                    while (end < cols && cells[base + end * 4 + 2] == bg) end++
                    if (bg != frame.defaultBg) {
                        fill.color = rgbaToArgb(bg)
                        c.drawRect(start * cw, top, end * cw, top + ch, fill)
                    }
                    start = end
                }
                // 2. Glyphs: batch printable-ASCII runs of identical style; draw
                // other glyphs individually centred on their 1- or 2-cell span.
                run.setLength(0)
                var runCol = 0
                var runFg = 0
                var runAttrs = 0
                fun flush() {
                    if (run.isNotEmpty()) {
                        drawRun(c, m, run, runCol * cw, top, runFg, runAttrs, cw)
                        run.setLength(0)
                    }
                }
                for (col in 0 until cols) {
                    val i = base + col * 4
                    val attrs = cells[i + 3]
                    if (attrs and ATTR_WIDE_TRAILER != 0) continue
                    val cp = cells[i]
                    val fg = cells[i + 1]
                    val span = if (attrs and ATTR_WIDE != 0) 2 else 1
                    val styleAttrs = attrs and (ATTR_BOLD or ATTR_DIM or ATTR_ITALIC or ATTR_UNDERLINE or ATTR_STRIKE)
                    if (cp in 0x21..0x7E && span == 1 && attrs and ATTR_HIDDEN == 0) {
                        if (run.isNotEmpty() && (fg != runFg || styleAttrs != runAttrs || runCol + run.length != col)) flush()
                        if (run.isEmpty()) { runCol = col; runFg = fg; runAttrs = styleAttrs }
                        run.append(cp.toChar())
                        continue
                    }
                    flush()
                    val x = col * cw
                    if (attrs and ATTR_HIDDEN == 0 && cp > 0x20) {
                        drawGlyph(c, m, cp, x, top, span * cw, fg, cells[i + 2], styleAttrs)
                    }
                    if (styleAttrs and (ATTR_UNDERLINE or ATTR_STRIKE) != 0) {
                        decorate(c, m, x, top, span * cw, fg, styleAttrs)
                    }
                }
                flush()
            }

            // 3. Cursor: inverted block, glyph redrawn in the background colour.
            if (frame.cursorVisible && frame.cursorCol in 0 until cols && frame.cursorRow in 0 until rows) {
                val i = (frame.cursorRow * cols + frame.cursorCol) * 4
                val fg = cells[i + 1]
                val bg = cells[i + 2]
                val span = if (cells[i + 3] and ATTR_WIDE != 0) 2 else 1
                val x = frame.cursorCol * cw
                val y = frame.cursorRow * ch
                fill.color = rgbaToArgb(fg)
                c.drawRect(x, y, x + span * cw, y + ch, fill)
                val cp = cells[i]
                if (cp > 0x20) drawGlyph(c, m, cp, x, y, span * cw, bg, fg, cells[i + 3] and ATTR_BOLD)
            }
        }
    }

    private fun paintFor(m: CellMetrics, fg: Int, attrs: Int): Paint {
        val p = if (attrs and ATTR_BOLD != 0) m.bold else m.regular
        var argb = rgbaToArgb(fg)
        if (attrs and ATTR_DIM != 0) {
            argb = (argb and 0x00FFFFFF) or (((argb ushr 24) * 6 / 10) shl 24)
        }
        p.color = argb
        p.textSkewX = if (attrs and ATTR_ITALIC != 0) -0.22f else 0f
        p.textScaleX = 1f
        return p
    }

    private fun drawRun(
        c: android.graphics.Canvas, m: CellMetrics, text: CharSequence,
        x: Float, top: Float, fg: Int, attrs: Int, cw: Float,
    ) {
        val p = paintFor(m, fg, attrs)
        c.drawText(text, 0, text.length, x, top + m.baseline, p)
        if (attrs and (ATTR_UNDERLINE or ATTR_STRIKE) != 0) decorate(c, m, x, top, text.length * cw, fg, attrs)
    }

    private fun decorate(c: android.graphics.Canvas, m: CellMetrics, x: Float, top: Float, w: Float, fg: Int, attrs: Int) {
        val stroke = max(1f, m.cellHeight / 16f)
        fill.color = paintFor(m, fg, attrs and ATTR_DIM).color
        if (attrs and ATTR_UNDERLINE != 0) {
            val y = top + min(m.cellHeight - stroke, m.baseline + stroke * 1.5f)
            c.drawRect(x, y, x + w, y + stroke, fill)
        }
        if (attrs and ATTR_STRIKE != 0) {
            val y = top + m.cellHeight * 0.52f
            c.drawRect(x, y, x + w, y + stroke, fill)
        }
    }

    private val glyphChars = CharArray(2)

    /** Draws one non-ASCII cell (box/block elements geometrically). */
    private fun drawGlyph(
        c: android.graphics.Canvas, m: CellMetrics, cp: Int,
        x: Float, top: Float, w: Float, fg: Int, bg: Int, attrs: Int,
    ) {
        if (drawBlockElement(c, m, cp, x, top, w, fg)) return
        if (drawBoxDrawing(c, m, cp, x, top, w, fg)) return
        val n = Character.toChars(cp, glyphChars, 0)
        val p = paintFor(m, fg, attrs)
        val measured = p.measureText(glyphChars, 0, n)
        if (measured > w && measured > 0f) p.textScaleX = w / measured
        val drawnWidth = min(measured, w)
        c.drawText(glyphChars, 0, n, x + (w - drawnWidth) / 2f, top + m.baseline, p)
        p.textScaleX = 1f
    }

    /** U+2580..U+2593 halves/full/shades as exact cell rectangles. */
    private fun drawBlockElement(
        c: android.graphics.Canvas, m: CellMetrics, cp: Int, x: Float, top: Float, w: Float, fg: Int,
    ): Boolean {
        val h = m.cellHeight
        val argb = rgbaToArgb(fg)
        fill.color = argb
        when (cp) {
            0x2580 -> c.drawRect(x, top, x + w, top + h / 2f, fill)
            0x2584 -> c.drawRect(x, top + h / 2f, x + w, top + h, fill)
            0x2588 -> c.drawRect(x, top, x + w, top + h, fill)
            0x258C -> c.drawRect(x, top, x + w / 2f, top + h, fill)
            0x2590 -> c.drawRect(x + w / 2f, top, x + w, top + h, fill)
            0x2591, 0x2592, 0x2593 -> {
                val alpha = when (cp) { 0x2591 -> 64; 0x2592 -> 128; else -> 192 }
                fill.color = (argb and 0x00FFFFFF) or (alpha shl 24)
                c.drawRect(x, top, x + w, top + h, fill)
            }
            else -> return false
        }
        return true
    }

    /** Arms (left, right, up, down): 0 none, 1 light, 2 double. */
    private fun boxArms(cp: Int): Int = when (cp) {
        0x2500 -> arms(1, 1, 0, 0); 0x2502 -> arms(0, 0, 1, 1)
        0x250C -> arms(0, 1, 0, 1); 0x2510 -> arms(1, 0, 0, 1)
        0x2514 -> arms(0, 1, 1, 0); 0x2518 -> arms(1, 0, 1, 0)
        0x251C -> arms(0, 1, 1, 1); 0x2524 -> arms(1, 0, 1, 1)
        0x252C -> arms(1, 1, 0, 1); 0x2534 -> arms(1, 1, 1, 0)
        0x253C -> arms(1, 1, 1, 1)
        0x2550 -> arms(2, 2, 0, 0); 0x2551 -> arms(0, 0, 2, 2)
        0x2554 -> arms(0, 2, 0, 2); 0x2557 -> arms(2, 0, 0, 2)
        0x255A -> arms(0, 2, 2, 0); 0x255D -> arms(2, 0, 2, 0)
        0x2560 -> arms(0, 2, 2, 2); 0x2563 -> arms(2, 0, 2, 2)
        0x2566 -> arms(2, 2, 0, 2); 0x2569 -> arms(2, 2, 2, 0)
        0x256C -> arms(2, 2, 2, 2)
        else -> 0
    }

    private fun arms(l: Int, r: Int, u: Int, d: Int) = l or (r shl 2) or (u shl 4) or (d shl 6) or 0x100

    /**
     * Light and double box-drawing glyphs drawn edge to edge so frames join
     * seamlessly regardless of the font's line height.
     */
    private fun drawBoxDrawing(
        c: android.graphics.Canvas, m: CellMetrics, cp: Int, x: Float, top: Float, w: Float, fg: Int,
    ): Boolean {
        val a = boxArms(cp)
        if (a == 0) return false
        val h = m.cellHeight
        val l = a and 3; val r = (a shr 2) and 3; val u = (a shr 4) and 3; val d = (a shr 6) and 3
        val s = max(1f, ceil(min(w, h) / 10f))   // stroke
        val g = max(s * 1.25f, w / 6f)               // half-gap between double lines
        val cx = x + w / 2f
        val cy = top + h / 2f
        fill.color = rgbaToArgb(fg)
        fun hLine(x0: Float, x1: Float, y: Float) = c.drawRect(min(x0, x1), y - s / 2f, max(x0, x1), y + s / 2f, fill)
        fun vLine(y0: Float, y1: Float, xx: Float) = c.drawRect(xx - s / 2f, min(y0, y1), xx + s / 2f, max(y0, y1), fill)
        // Light arms run from the centre (overlapping by half a stroke) to the edge.
        if (l == 1) hLine(x, cx + s / 2f, cy)
        if (r == 1) hLine(cx - s / 2f, x + w, cy)
        if (u == 1) vLine(top, cy + s / 2f, cx)
        if (d == 1) vLine(cy - s / 2f, top + h, cx)
        // Double arms: each of the two parallel lines stops at the inner line
        // of a perpendicular double arm on its side, otherwise at the outer one.
        for (side in intArrayOf(-1, 1)) {
            val perpendicularV = if (side < 0) u == 2 else d == 2
            val perpendicularH = if (side < 0) l == 2 else r == 2
            val y = cy + side * g
            val xx = cx + side * g
            if (r == 2) hLine(if (perpendicularV) cx + g - s / 2f else cx - g - s / 2f, x + w, y)
            if (l == 2) hLine(x, if (perpendicularV) cx - g + s / 2f else cx + g + s / 2f, y)
            if (d == 2) vLine(if (perpendicularH) cy + g - s / 2f else cy - g - s / 2f, top + h, xx)
            if (u == 2) vLine(top, if (perpendicularH) cy - g + s / 2f else cy + g + s / 2f, xx)
        }
        return true
    }
}
