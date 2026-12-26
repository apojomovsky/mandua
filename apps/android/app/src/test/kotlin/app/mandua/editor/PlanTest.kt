package app.mandua.editor

import app.mandua.RealCore
import app.mandua.core.Glyph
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
        return Look.of(text).runs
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
    fun `lines have their ends`() {
        val plan = plan("ab\n\ncd", null)
        assertEquals(listOf(0, 0, 0, 3, 4, 4, 4), (0..6).map(plan::lineStart))
        assertEquals(listOf(2, 2, 2, 3, 6, 6, 6), (0..6).map(plan::lineEnd))
    }
}
