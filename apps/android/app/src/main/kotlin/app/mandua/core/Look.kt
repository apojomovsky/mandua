package app.mandua.core

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

/** What some text of a note being edited is; in the order of `markdown::Look`. */
enum class What {
    Text,
    Heading1,
    Heading2,
    Heading3,
    Muted,
    Code,
    CodeBlock,
    Table,
    Syntax,
    Hidden,
}

/** What a piece of a program is; in the order of `markdown::Ink`. */
@Serializable
enum class Ink {
    @SerialName("plain") Plain,
    @SerialName("keyword") Keyword,
    @SerialName("string") Text,
    @SerialName("number") Number,
    @SerialName("comment") Comment,
}

data class Run(
    val begin: Int,
    val end: Int,
    val what: What,
    val bold: Boolean,
    val italic: Boolean,
    val strike: Boolean,
    val link: Boolean,
    val ink: Ink = Ink.Plain,
    /** Whether it is of a wiki link that leads to no note. */
    val missing: Boolean = false,
)

/** A symbol to draw in place of some text; kinds in the order of the core. */
data class Glyph(val kind: Kind, val begin: Int, val end: Int, val lead: Int, val done: Boolean) {
    enum class Kind {
        Bullet,
        Task,
        Quote,
        Rule,
    }
}

/** Whole lines that a picture stands for. */
data class Inset(val kind: Kind, val begin: Int, val end: Int, val source: String) {
    /** In the order of the core. The source of a table is itself, as the core tells it. */
    enum class Kind {
        Diagram,
        Image,
        Table,
    }

    val diagram
        get() = kind == Kind.Diagram
}

/** The words for the date of a task, and what to show in their place. */
data class DateWords(val begin: Int, val end: Int, val state: State, val label: String) {
    /** In the order of the bridge. */
    enum class State {
        Later,
        Today,
        Overdue,
        Done,
    }
}

/** How a note looks while it is edited. */
class Look(
    val runs: List<Run>,
    val glyphs: List<Glyph>,
    val insets: List<Inset>,
    val dates: List<DateWords> = emptyList(),
) {
    companion object {
        val Plain = Look(emptyList(), emptyList(), emptyList())

        /** @param missing targets of its wiki links that lead to no note. */
        fun of(text: String, missing: Set<String> = emptySet()): Look {
            val told =
                Bridge.look(
                    text.encodeToByteArray(),
                    missing.joinToString("\n").encodeToByteArray(),
                )
            val runs = told[0] as IntArray
            val glyphs = told[1] as IntArray
            val insets = told[2] as IntArray
            val sources = told[3] as Array<*>
            val dates = told[4] as IntArray
            val labels = told[5] as Array<*>
            return Look(
                List(runs.size / 3) {
                    val style = runs[3 * it + 2]
                    Run(
                        runs[3 * it],
                        runs[3 * it + 1],
                        What.entries[style and 15],
                        bold = style and 16 != 0,
                        italic = style and 32 != 0,
                        strike = style and 64 != 0,
                        link = style and 128 != 0,
                        ink = Ink.entries[style shr 8 and 255],
                        missing = style and (1 shl 16) != 0,
                    )
                },
                List(glyphs.size / 5) {
                    Glyph(
                        Glyph.Kind.entries[glyphs[5 * it]],
                        glyphs[5 * it + 1],
                        glyphs[5 * it + 2],
                        glyphs[5 * it + 3],
                        glyphs[5 * it + 4] == 1,
                    )
                },
                List(insets.size / 3) {
                    Inset(
                        Inset.Kind.entries[insets[3 * it]],
                        insets[3 * it + 1],
                        insets[3 * it + 2],
                        (sources[it] as ByteArray).decodeToString(),
                    )
                },
                List(dates.size / 3) {
                    DateWords(
                        dates[3 * it],
                        dates[3 * it + 1],
                        DateWords.State.entries[dates[3 * it + 2]],
                        (labels[it] as ByteArray).decodeToString(),
                    )
                },
            )
        }
    }
}
