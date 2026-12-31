package app.mandua.editor

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface
import android.text.TextPaint
import android.text.style.CharacterStyle
import android.text.style.LineBackgroundSpan
import android.text.style.LineHeightSpan
import android.text.style.MetricAffectingSpan
import android.text.style.ReplacementSpan
import android.text.style.UpdateLayout
import app.mandua.core.DateWords
import app.mandua.core.Glyph
import app.mandua.core.Ink
import app.mandua.core.What

/** Height of lines beside that of their text. Pictures take only their own. */
internal const val LINES = 1.25f

/** Colours and fonts of the editor. */
data class Style(
    val text: Int,
    val bright: Int,
    val muted: Int,
    val accent: Int,
    val link: Int,
    val date: Int,
    val overdue: Int,
    val code: Int,
    val inks: Map<Ink, Int>,
    val raised: Int,
    val surface: Int,
    val selection: Int,
    val body: Typeface,
    val mono: Typeface,
    val density: Float,
)

/**
 * Every span that the editor puts on a text, told apart by what it does. Those about the height of
 * lines have to say that they are an `UpdateLayout`, or nothing moves.
 */
internal sealed interface Decoration

/** How a run of text looks. */
internal data class TextLook(
    val style: Style,
    val what: What,
    val bold: Boolean,
    val italic: Boolean,
    val strike: Boolean,
    val link: Boolean,
    val missing: Boolean,
    val ink: Ink,
) : MetricAffectingSpan(), Decoration {
    private val typeface: Typeface = run {
        val family =
            if (what == What.Code || what == What.CodeBlock || what == What.Table) style.mono
            else style.body
        val heading = what in What.Heading1..What.Heading3
        Typeface.create(family, if (bold || heading) 700 else 400, italic)
    }

    override fun updateMeasureState(paint: TextPaint) {
        paint.typeface = typeface
        paint.textSize *=
            when (what) {
                What.Heading1 -> 1.4f
                What.Heading2 -> 1.25f
                What.Heading3 -> 1.1f
                What.Code,
                What.CodeBlock,
                What.Table -> 0.92f
                else -> 1f
            }
    }

    override fun updateDrawState(paint: TextPaint) {
        updateMeasureState(paint)
        paint.color =
            when {
                missing -> style.muted
                link -> style.link
                what in What.Heading1..What.Heading3 || bold -> style.bright
                what == What.CodeBlock -> style.inks[ink] ?: style.code
                what == What.Code -> style.code
                what == What.Text || what == What.Table -> style.text
                else -> style.muted
            }
        if (missing) paint.isUnderlineText = true
        if (strike) paint.isStrikeThruText = true
    }
}

/** Takes text out of sight; it takes no room. */
internal class HiddenText : ReplacementSpan(), Decoration {
    override fun getSize(
        paint: Paint,
        text: CharSequence,
        start: Int,
        end: Int,
        metrics: Paint.FontMetricsInt?,
    ): Int = 0

    override fun draw(
        canvas: Canvas,
        text: CharSequence,
        start: Int,
        end: Int,
        x: Float,
        top: Int,
        y: Int,
        bottom: Int,
        paint: Paint,
    ) = Unit

    override fun equals(other: Any?) = other is HiddenText

    override fun hashCode() = 1
}

/** Draws a symbol in place of its source. */
internal data class Symbol(
    val style: Style,
    val kind: Glyph.Kind,
    val done: Boolean,
    /** Room there is, for a line from side to side. */
    val width: Int,
) : ReplacementSpan(), Decoration {
    /** Size of a box to tick. */
    fun box(paint: Paint) = paint.textSize * 1.05f

    override fun getSize(
        paint: Paint,
        text: CharSequence,
        start: Int,
        end: Int,
        metrics: Paint.FontMetricsInt?,
    ): Int {
        if (metrics != null) paint.getFontMetricsInt(metrics)
        return when (kind) {
            Glyph.Kind.Bullet -> paint.measureText("\u2022").toInt()
            Glyph.Kind.Task -> box(paint).toInt()
            Glyph.Kind.Quote -> (3 * style.density).toInt()
            Glyph.Kind.Rule -> width
        }
    }

    override fun draw(
        canvas: Canvas,
        text: CharSequence,
        start: Int,
        end: Int,
        x: Float,
        top: Int,
        y: Int,
        bottom: Int,
        paint: Paint,
    ) {
        val brush = Paint(Paint.ANTI_ALIAS_FLAG)
        val middle = y + (paint.ascent() + paint.descent()) / 2
        val thin = 1.5f * style.density
        when (kind) {
            Glyph.Kind.Bullet -> {
                brush.color = style.accent
                val radius = paint.textSize * 0.16f
                canvas.drawCircle(x + paint.measureText("\u2022") / 2, middle, radius, brush)
            }
            Glyph.Kind.Quote -> {
                brush.color = style.accent
                canvas.drawRect(x, top.toFloat(), x + 3 * style.density, bottom.toFloat(), brush)
            }
            Glyph.Kind.Rule -> {
                brush.color = style.muted
                canvas.drawRect(x, middle, x + width, middle + style.density, brush)
            }
            Glyph.Kind.Task -> {
                val side = box(paint) - 2 * thin
                val area = RectF(x + thin, middle - side / 2, x + thin + side, middle + side / 2)
                val corner = side * 0.2f
                brush.strokeWidth = thin
                brush.style = if (done) Paint.Style.FILL_AND_STROKE else Paint.Style.STROKE
                brush.color = if (done) style.accent else style.muted
                canvas.drawRoundRect(area, corner, corner, brush)
                if (done) {
                    brush.color = style.surface
                    brush.style = Paint.Style.STROKE
                    brush.strokeWidth = thin * 1.3f
                    val a = area.left + side * 0.24f
                    val b = area.left + side * 0.43f
                    val c = area.left + side * 0.77f
                    canvas.drawLine(a, middle, b, middle + side * 0.2f, brush)
                    canvas.drawLine(b, middle + side * 0.2f, c, middle - side * 0.2f, brush)
                }
            }
        }
    }
}

/** Draws the date of a task as a label, in place of its words. */
internal data class DateLabel(
    val style: Style,
    val label: String,
    val state: DateWords.State,
) : ReplacementSpan(), Decoration {
    private fun brush(paint: Paint): TextPaint {
        val brush = TextPaint(Paint.ANTI_ALIAS_FLAG)
        brush.typeface = style.body
        brush.textSize = paint.textSize * 0.86f
        brush.color =
            when (state) {
                DateWords.State.Overdue -> style.overdue
                DateWords.State.Today -> style.date
                else -> style.muted
            }
        return brush
    }

    private val pad = 7 * style.density

    override fun getSize(
        paint: Paint,
        text: CharSequence,
        start: Int,
        end: Int,
        metrics: Paint.FontMetricsInt?,
    ): Int {
        if (metrics != null) paint.getFontMetricsInt(metrics)
        return (brush(paint).measureText(label) + 2 * pad).toInt()
    }

    override fun draw(
        canvas: Canvas,
        text: CharSequence,
        start: Int,
        end: Int,
        x: Float,
        top: Int,
        y: Int,
        bottom: Int,
        paint: Paint,
    ) {
        val brush = brush(paint)
        val around = Paint(Paint.ANTI_ALIAS_FLAG)
        around.color = style.raised
        val wide = brush.measureText(label) + 2 * pad
        val area =
            RectF(
                x,
                y + brush.ascent() - style.density,
                x + wide,
                y + brush.descent() + style.density,
            )
        val corner = 6 * style.density
        canvas.drawRoundRect(area, corner, corner, around)
        canvas.drawText(label, x + pad, y.toFloat(), brush)
    }
}

/** Words that were just typed and will become a date. */
internal data class DateToBe(val style: Style) : CharacterStyle(), Decoration {
    override fun updateDrawState(paint: TextPaint) {
        paint.color = style.accent
        paint.isUnderlineText = true
    }
}

/** Background of the lines of a block of code. */
internal data class CodeLines(val style: Style) : LineBackgroundSpan, Decoration {
    override fun drawBackground(
        canvas: Canvas,
        paint: Paint,
        left: Int,
        right: Int,
        top: Int,
        baseline: Int,
        bottom: Int,
        text: CharSequence,
        start: Int,
        end: Int,
        line: Int,
    ) {
        val before = paint.color
        paint.color = style.raised
        // Not all of it if a picture follows below.
        val low = minOf(bottom.toFloat(), baseline + paint.descent() + paint.textSize * 0.5f)
        canvas.drawRect(left.toFloat(), top.toFloat(), right.toFloat(), low, paint)
        paint.color = before
    }
}

/** A picture, or why there is none. @property scale pixels of the screen for each one. */
class Picture(
    val bitmap: Bitmap?,
    val problem: String = "",
    val scale: Float = 1f,
    /** What is drawn instead of a bitmap. */
    val table: TableDrawing? = null,
) {
    val there
        get() = bitmap != null || table != null

    val width
        get() = table?.width ?: ((bitmap?.width ?: 0) * scale).toInt()

    val height
        get() = table?.height ?: ((bitmap?.height ?: 0) * scale).toInt()
}

/** The first line of a picture, which has all of it. The text of the line is not seen. */
internal data class PictureLine(
    val style: Style,
    val picture: Picture,
    val width: Int,
    val centred: Boolean,
) : ReplacementSpan(), LineHeightSpan, Decoration {
    val pad = (6 * style.density).toInt()

    override fun getSize(
        paint: Paint,
        text: CharSequence,
        start: Int,
        end: Int,
        metrics: Paint.FontMetricsInt?,
    ): Int = width

    override fun chooseHeight(
        text: CharSequence,
        start: Int,
        end: Int,
        above: Int,
        height: Int,
        metrics: Paint.FontMetricsInt,
    ) {
        metrics.ascent = -((picture.height + 2 * pad) / LINES).toInt()
        metrics.top = metrics.ascent
        metrics.descent = 0
        metrics.bottom = 0
    }

    override fun draw(
        canvas: Canvas,
        text: CharSequence,
        start: Int,
        end: Int,
        x: Float,
        top: Int,
        y: Int,
        bottom: Int,
        paint: Paint,
    ) = drawPicture(canvas, picture, x, (top + pad).toFloat(), width, centred, dim = null)
}

/** A line that takes no room, as it belongs to a picture. */
internal class NoLine : LineHeightSpan, UpdateLayout, Decoration {
    override fun chooseHeight(
        text: CharSequence,
        start: Int,
        end: Int,
        above: Int,
        height: Int,
        metrics: Paint.FontMetricsInt,
    ) {
        metrics.ascent = 0
        metrics.top = 0
        metrics.descent = 0
        metrics.bottom = 0
    }

    override fun equals(other: Any?) = other is NoLine

    override fun hashCode() = 2
}

/** Room below the last line of what is being edited, with its picture. */
internal data class PictureBelow(
    val style: Style,
    val picture: Picture,
    val width: Int,
    val centred: Boolean,
) : LineHeightSpan, LineBackgroundSpan, UpdateLayout, Decoration {
    val pad = (6 * style.density).toInt()
    private val words = if (picture.problem.isEmpty()) 0 else (20 * style.density).toInt()
    val room = (if (picture.height > 0) picture.height + 2 * pad else 0) + words

    // A long line may be wrapped, and only the end of it has the picture.
    private fun last(text: CharSequence, end: Int) = end >= text.length || text[end - 1] == '\n'

    override fun chooseHeight(
        text: CharSequence,
        start: Int,
        end: Int,
        above: Int,
        height: Int,
        metrics: Paint.FontMetricsInt,
    ) {
        if (!last(text, end)) return
        metrics.descent += (room / LINES).toInt()
        metrics.bottom += (room / LINES).toInt()
    }

    override fun drawBackground(
        canvas: Canvas,
        paint: Paint,
        left: Int,
        right: Int,
        top: Int,
        baseline: Int,
        bottom: Int,
        text: CharSequence,
        start: Int,
        end: Int,
        line: Int,
    ) {
        if (!last(text, end)) return
        val problem = picture.problem.isNotEmpty()
        drawPicture(
            canvas,
            picture,
            left.toFloat(),
            (bottom - room + pad).toFloat(),
            width,
            centred,
            dim = if (problem) style.surface else null,
        )
        if (!problem) return
        val brush = TextPaint(Paint.ANTI_ALIAS_FLAG)
        brush.typeface = style.body
        brush.textSize = 12 * style.density
        brush.color = style.muted
        val shown =
            android.text.TextUtils.ellipsize(
                picture.problem,
                brush,
                width.toFloat(),
                android.text.TextUtils.TruncateAt.END,
            )
        canvas.drawText(
            shown.toString(),
            left.toFloat(),
            bottom - words + 14 * style.density,
            brush,
        )
    }
}

private fun drawPicture(
    canvas: Canvas,
    picture: Picture,
    x: Float,
    y: Float,
    room: Int,
    centred: Boolean,
    dim: Int?,
) {
    if (picture.table != null) return picture.table.draw(canvas, x, y)
    val bitmap = picture.bitmap ?: return
    val left = if (centred) x + (room - picture.width) / 2f else x
    val area = RectF(left, y, left + picture.width, y + picture.height)
    canvas.drawBitmap(bitmap, null, area, Paint(Paint.FILTER_BITMAP_FLAG))
    if (dim != null) {
        val brush = Paint()
        brush.color = dim
        brush.alpha = 160
        canvas.drawRect(area, brush)
    }
}
