package app.mandua.editor

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.Typeface
import android.text.Layout
import android.text.SpannableStringBuilder
import android.text.Spanned
import android.text.StaticLayout
import android.text.TextPaint
import android.text.style.ForegroundColorSpan
import android.text.style.StrikethroughSpan
import android.text.style.StyleSpan
import android.text.style.TypefaceSpan
import android.text.style.UnderlineSpan
import androidx.core.graphics.withTranslation
import app.mandua.core.Block
import app.mandua.core.Bridge
import kotlin.math.ceil

/**
 * A table of a note, laid out once and drawn as text, so that a long one takes little memory.
 *
 * @property size height of its text, in pixels.
 * @param room the widest it can be.
 */
class TableDrawing(private val table: Block, private val style: Style, size: Float, room: Int) {
    private class Cell(val text: StaticLayout, val x: Int, val y: Int)

    private val side = (10 * style.density).toInt()
    private val above = (6 * style.density).toInt()
    private val line = style.density.toInt().coerceAtLeast(1)
    private val paint =
        TextPaint(Paint.ANTI_ALIAS_FLAG).also {
            it.textSize = size
            it.typeface = style.body
            it.color = style.text
        }
    // Where the lines between cells are, from the left and from the top.
    private val across = mutableListOf(0)
    private val down = mutableListOf(0)
    private val cells: List<List<Cell>>

    init {
        val count = table.children.firstOrNull()?.children?.size ?: 0
        val texts =
            table.children.map { row -> row.children.take(count).map { written(it, row.header) } }
        val least = DoubleArray(count)
        val most = DoubleArray(count)
        for (row in texts) {
            row.forEachIndexed { i, text ->
                most[i] = maxOf(most[i], wide(text, 0, text.length))
                var begin = 0
                while (begin < text.length) {
                    val end = text.indexOf(' ', begin).let { if (it < 0) text.length else it }
                    least[i] = maxOf(least[i], wide(text, begin, end))
                    begin = end + 1
                }
            }
        }
        val free = room - count * (2 * side + line) - line
        val columns = Bridge.columns(least, most, free.coerceAtLeast(count * side).toDouble())
        for (column in columns) across += across.last() + line + 2 * side + ceil(column).toInt()
        cells = texts.mapIndexed { r, row ->
            val top = down.last() + line + above
            val made = row.mapIndexed { i, text ->
                val width = across[i + 1] - across[i] - line - 2 * side
                val laid =
                    StaticLayout.Builder.obtain(text, 0, text.length, paint, width.coerceAtLeast(1))
                        .setAlignment(sideOf(table.children[r].children[i]))
                        .setIncludePad(false)
                        .setLineSpacing(0f, 1.15f)
                        .build()
                Cell(laid, across[i] + line + side, top)
            }
            val tall = made.maxOfOrNull { it.text.height } ?: 0
            down += top + maxOf(tall, paint.fontMetricsInt.run { descent - ascent }) + above
            made
        }
    }

    val width
        get() = across.last() + line

    val height
        get() = down.last() + line

    private fun wide(text: CharSequence, begin: Int, end: Int) =
        ceil(Layout.getDesiredWidth(text, begin, end, paint)).toDouble()

    private fun sideOf(cell: Block) =
        when (cell.side) {
            "right" -> Layout.Alignment.ALIGN_OPPOSITE
            "centre" -> Layout.Alignment.ALIGN_CENTER
            else -> Layout.Alignment.ALIGN_NORMAL
        }

    private fun written(cell: Block, header: Boolean): CharSequence {
        val text = SpannableStringBuilder()
        for (span in cell.spans) {
            val begin = text.length
            text.append(span.text)
            if (span.lineBreak) text.append("\n")
            fun look(what: Any) =
                text.setSpan(what, begin, text.length, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
            val bold = header || span.bold
            if (span.code) look(TypefaceSpan(style.mono))
            if (bold || span.italic) {
                look(
                    StyleSpan(
                        (if (bold) Typeface.BOLD else 0) or
                            (if (span.italic) Typeface.ITALIC else 0)
                    )
                )
            }
            if (span.strike) look(StrikethroughSpan())
            if (span.missing) look(UnderlineSpan())
            val colour =
                when {
                    span.missing -> style.muted
                    !span.link.isNullOrEmpty() -> style.link
                    span.code -> style.code
                    span.strike -> style.muted
                    bold -> style.bright
                    else -> style.text
                }
            look(ForegroundColorSpan(colour))
        }
        return text
    }

    fun draw(canvas: Canvas, x: Float, y: Float) {
        val right = width.toFloat()
        val bottom = height.toFloat()
        canvas.withTranslation(x, y) {
            val brush = Paint()
            val seen = Rect()
            val some = getClipBounds(seen)
            for ((r, row) in cells.withIndex()) {
                // Of a long table, only the rows on the screen.
                if (some && (down[r + 1] < seen.top || down[r] > seen.bottom)) continue
                if (table.children[r].header) {
                    brush.color = style.raised
                    drawRect(0f, down[r].toFloat(), right, down[r + 1].toFloat(), brush)
                }
                for (cell in row) {
                    withTranslation(cell.x.toFloat(), cell.y.toFloat()) { cell.text.draw(this) }
                }
            }
            brush.color = style.muted
            brush.alpha = 90
            for (at in across) drawRect(at.toFloat(), 0f, (at + line).toFloat(), bottom, brush)
            for (at in down) drawRect(0f, at.toFloat(), right, (at + line).toFloat(), brush)
        }
    }

    /** @return where the text of the cell nearest to a point begins, from that of the table. */
    fun placeAt(x: Float, y: Float): Int {
        val row = (down.indexOfLast { it <= y }).coerceIn(0, cells.lastIndex)
        val column = (across.indexOfLast { it <= x }).coerceAtLeast(0)
        val all = table.children[row].children
        return all[column.coerceAtMost(all.lastIndex)].begin ?: 0
    }
}
