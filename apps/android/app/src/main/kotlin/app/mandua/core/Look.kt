package app.mandua.core

/** What some text of a note being edited is; in the order of `markdown::Look`. */
enum class What { Text, Heading1, Heading2, Heading3, Muted, Code, CodeBlock, Table, Syntax, Hidden }

data class Run(
    val begin: Int,
    val end: Int,
    val what: What,
    val bold: Boolean,
    val italic: Boolean,
    val strike: Boolean,
    val link: Boolean,
)

/** A symbol to draw in place of some text; kinds in the order of the core. */
data class Glyph(val kind: Kind, val begin: Int, val end: Int, val lead: Int, val done: Boolean) {
    enum class Kind { Bullet, Task, Quote, Rule }
}

/** Whole lines that a picture stands for. */
data class Inset(val kind: Kind, val begin: Int, val end: Int, val source: String) {
    /** In the order of the core. The source of a table is itself, as the core tells it. */
    enum class Kind { Diagram, Image, Table }

    val diagram
        get() = kind == Kind.Diagram
}

/** How a note looks while it is edited. */
class Look(val runs: List<Run>, val glyphs: List<Glyph>, val insets: List<Inset>) {
    companion object {
        val Plain = Look(emptyList(), emptyList(), emptyList())

        fun of(text: String): Look {
            val (runs, glyphs, insets, sources) = Bridge.look(text.encodeToByteArray())
            runs as IntArray
            glyphs as IntArray
            insets as IntArray
            sources as Array<*>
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
            )
        }
    }
}
