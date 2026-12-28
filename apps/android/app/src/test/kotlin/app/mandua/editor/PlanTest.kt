package app.mandua.editor

import app.mandua.RealCore
import app.mandua.core.Block
import app.mandua.core.DateWords
import app.mandua.core.Glyph
import app.mandua.core.Inset
import app.mandua.core.Look
import app.mandua.core.What
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** What is hidden, drawn and shown for each place of the cursor. */
class PlanTest : RealCore() {
    private fun plan(text: String, cursor: IntRange?, live: Boolean = true) =
        Plan(text, Look.of(text), cursor, live)

    // The source of what is out of sight.
    private fun hidden(text: String, cursor: IntRange?, live: Boolean = true): List<String> {
        val plan = plan(text, cursor, live)
        return Look.of(text)
            .runs
            .filter { it.what == What.Hidden && plan.hides(it.begin, it.end) }
            .map { text.substring(it.begin, it.end) }
    }

    @Test
    fun `symbols hide away from the cursor`() {
        val text = "**a**\n*b*"
        assertEquals(listOf("**", "**", "*", "*"), hidden(text, null))
        assertEquals(listOf("*", "*"), hidden(text, 0..0))
        assertEquals(listOf("**", "**"), hidden(text, text.length..text.length))
        assertTrue(hidden(text, null, live = false).isEmpty())
    }

    @Test
    fun `a box stays while its text is edited`() {
        val text = "- [ ] a"
        val box = Look.of(text).glyphs.single { it.kind == Glyph.Kind.Task }
        assertTrue(plan(text, 7..7).draws(box))
        assertTrue(plan(text, null).draws(box))
        assertFalse(plan(text, 3..3).draws(box))
        assertFalse(plan(text, null, live = false).draws(box))
    }

    @Test
    fun `a date is a label unless the cursor is in its words`() {
        val text = "- [ ] a due:2020-01-01\nb"
        val date = Look.of(text).dates.single()
        assertEquals("due:2020-01-01", text.substring(date.begin, date.end))
        assertEquals(DateWords.State.Overdue, date.state)
        assertTrue(plan(text, null).draws(date))
        assertTrue(plan(text, date.end..date.end).draws(date))
        assertTrue(plan(text, date.begin..date.begin).draws(date))
        assertFalse(plan(text, date.begin + 1..date.begin + 1).draws(date))
        assertFalse(plan(text, null, live = false).draws(date))
    }

    @Test
    fun `a diagram is in place of its lines, or below them`() {
        val text = "a\n```mermaid\nflowchart LR\n```\nb"
        val inset = Look.of(text).insets.single()
        assertEquals("flowchart LR", inset.source.trim())
        assertEquals(Showing.Instead, plan(text, null).shows(inset, drawn = true))
        assertEquals(Showing.Instead, plan(text, 0..0).shows(inset, drawn = true))
        assertEquals(Showing.Not, plan(text, 0..0).shows(inset, drawn = false))
        assertEquals(Showing.Below, plan(text, 5..5).shows(inset, drawn = true))
        // All of it selected, with more, is only passing by.
        assertEquals(Showing.Instead, plan(text, 0..text.length).shows(inset, drawn = true))
        assertEquals(Showing.Not, plan(text, null, live = false).shows(inset, drawn = true))
    }

    @Test
    fun `a table is in place of its lines, with the place of each cell`() {
        val text = "a\n\n| x | y |\n|---|--:|\n| 1 | |\n"
        val inset = Look.of(text).insets.single()
        assertEquals(Inset.Kind.Table, inset.kind)
        assertEquals(Showing.Instead, plan(text, 0..0).shows(inset, drawn = true))
        assertEquals(Showing.Below, plan(text, 5..5).shows(inset, drawn = true))
        val table = Block.of(inset.source)
        val cells = table.children.flatMap { it.children }
        assertEquals(
            listOf("x", "y", "1", ""),
            cells.map { it.spans.firstOrNull()?.text.orEmpty() },
        )
        assertEquals(text.indexOf("y"), inset.begin + cells[1].begin!!)
        assertEquals("right", cells[1].side)
    }

    @Test
    fun `lines have their ends`() {
        val plan = plan("ab\n\ncd", null)
        assertEquals(listOf(0, 0, 0, 3, 4, 4, 4), (0..6).map(plan::lineStart))
        assertEquals(listOf(2, 2, 2, 3, 6, 6, 6), (0..6).map(plan::lineEnd))
    }
}
