package app.mandua.editor

import app.mandua.core.DateWords
import app.mandua.core.Glyph
import app.mandua.core.Inset
import app.mandua.core.Look
import app.mandua.core.What

/** Where a decoration goes. @property lines whether it is about whole lines. */
internal data class Placed(
    val decoration: Decoration,
    val begin: Int,
    val end: Int,
    val lines: Boolean = false,
)

/** Whether a picture is shown in place of its lines, or below them, or not at all. */
internal enum class Showing {
    Instead,
    Below,
    Not,
}

/**
 * Works out what goes where on a text. It has nothing of Android but the decorations, so that it
 * can be tested on a computer.
 *
 * @property cursor selected text, or null without the keyboard.
 */
internal class Plan(
    private val text: CharSequence,
    private val look: Look,
    private val cursor: IntRange?,
    private val live: Boolean,
    /** Words that will become a date. */
    private val typed: IntRange? = null,
) {
    // Lines with the cursor show their source.
    private val from = cursor?.let { lineStart(it.first) } ?: -1
    private val to = cursor?.let { lineEnd(it.last) } ?: -1

    fun lineStart(at: Int): Int {
        var start = at.coerceIn(0, text.length)
        while (start > 0 && text[start - 1] != '\n') --start
        return start
    }

    fun lineEnd(at: Int): Int {
        var end = at.coerceIn(0, text.length)
        while (end < text.length && text[end] != '\n') ++end
        return end
    }

    private fun edited(begin: Int, end: Int) = cursor != null && begin <= to && end >= from

    fun hides(begin: Int, end: Int) = live && !edited(begin, end)

    /** Whether a symbol is drawn: its source shows with the cursor inside. */
    fun draws(glyph: Glyph): Boolean {
        if (!live) return false
        if (cursor == null) return true
        if (glyph.kind == Glyph.Kind.Rule) return !edited(glyph.begin, glyph.end)
        val begin = minOf(glyph.lead, glyph.begin)
        return cursor.last <= begin || cursor.first >= glyph.end
    }

    /** Whether a label is drawn: its words show with the cursor inside. */
    fun draws(date: DateWords) =
        live && (cursor == null || cursor.last <= date.begin || cursor.first >= date.end)

    /** @param drawn whether there is a picture. */
    fun shows(inset: Inset, drawn: Boolean): Showing =
        when {
            !live -> Showing.Not
            cursor != null &&
                cursor.first <= inset.end &&
                cursor.last >= inset.begin &&
                !(cursor.first <= inset.begin &&
                    cursor.last >= inset.end &&
                    cursor.first < cursor.last) -> Showing.Below
            drawn -> Showing.Instead
            else -> Showing.Not
        }

    /**
     * @param style colours and fonts.
     * @param width room for pictures and lines.
     * @param picture the picture of an inset, if it was drawn.
     */
    fun place(style: Style, width: Int, picture: (Inset) -> Picture?): List<Placed> {
        val placed = mutableListOf<Placed>()
        val covered = mutableListOf<IntRange>()
        for (inset in if (live) look.insets else emptyList()) {
            val shown = picture(inset)
            when (shows(inset, shown?.there == true && shown.problem.isEmpty())) {
                Showing.Not ->
                    if (shown != null && shown.problem.isNotEmpty()) {
                        placed += below(style, width, inset, shown)
                    }
                Showing.Below -> if (shown != null) placed += below(style, width, inset, shown)
                Showing.Instead -> {
                    covered += inset.begin until inset.end
                    val end = lineEnd(inset.begin)
                    placed +=
                        Placed(
                            PictureLine(style, shown!!, width, inset.diagram),
                            inset.begin,
                            end,
                        )
                    var line = end + 1
                    while (line <= inset.end) {
                        val last = lineEnd(line)
                        if (last > line) placed += Placed(HiddenText(), line, last)
                        placed += Placed(NoLine(), line, last, lines = true)
                        line = last + 1
                    }
                }
            }
        }
        fun covered(begin: Int, end: Int) = covered.any { begin <= it.last && end > it.first }
        val symbols = mutableListOf<IntRange>()
        for (glyph in look.glyphs) {
            if (!draws(glyph) || covered(glyph.begin, glyph.end)) continue
            val begin = if (glyph.kind == Glyph.Kind.Task) glyph.lead else glyph.begin
            symbols += begin until glyph.end
            placed += Placed(Symbol(style, glyph.kind, glyph.done, width), begin, glyph.end)
        }
        for (date in look.dates) {
            if (!draws(date) || covered(date.begin, date.end)) continue
            symbols += date.begin until date.end
            placed += Placed(DateLabel(style, date.label, date.state), date.begin, date.end)
        }
        symbols.sortBy { it.first }
        if (typed != null) placed += Placed(DateToBe(style), typed.first, typed.last + 1)
        var code = -1
        var codeEnd = -1
        for (run in look.runs) {
            if (covered(run.begin, run.end)) continue
            if (run.what == What.Hidden && hides(run.begin, run.end)) {
                for (part in outside(run.begin until run.end, symbols)) {
                    placed += Placed(HiddenText(), part.first, part.last + 1)
                }
                continue
            }
            // As plain source, headings are as large as the text.
            val what =
                if (!live && run.what in What.Heading1..What.Heading3) What.Text else run.what
            // Not on symbols: Android would draw them once for each look within.
            for (part in outside(run.begin until run.end, symbols)) {
                placed +=
                    Placed(
                        TextLook(
                            style,
                            what,
                            run.bold,
                            run.italic,
                            run.strike,
                            run.link,
                            run.missing,
                            run.ink,
                        ),
                        part.first,
                        part.last + 1,
                    )
            }
            if (run.what == What.CodeBlock) {
                val end = if (text[run.end - 1] == '\n') run.end - 1 else run.end
                // One background for all of a block, whatever the colours in it.
                if (code >= 0 && codeEnd == run.begin) {
                    placed[code] = placed[code].copy(end = maxOf(end, placed[code].begin))
                } else {
                    code = placed.size
                    placed += Placed(CodeLines(style), lineStart(run.begin), end, lines = true)
                }
                codeEnd = run.end
            }
        }
        return placed
    }

    // What is left of a range without others, which are in order.
    private fun outside(range: IntRange, others: List<IntRange>): List<IntRange> {
        val left = mutableListOf<IntRange>()
        var begin = range.first
        for (other in others) {
            if (other.last < begin || other.first > range.last) continue
            if (other.first > begin) left += begin until other.first
            begin = other.last + 1
        }
        if (begin <= range.last) left += begin..range.last
        return left
    }

    private fun below(style: Style, width: Int, inset: Inset, picture: Picture) =
        Placed(
            PictureBelow(style, picture, width, inset.diagram),
            lineStart(inset.end),
            inset.end,
            lines = true,
        )
}
