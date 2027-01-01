package app.mandua.ui

import app.mandua.core.Span
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** The parts of screens that can be wrong without one. */
class ScreensTest {
    @Test
    fun `places go back the way they came`() {
        val places = Places()
        assertFalse(places.canLeave)
        places.go(Place.Note)
        places.go(Place.Note)
        places.go(Place.Find)
        places.replace(Place.Note)
        assertEquals(Place.Note, places.here)
        places.back()
        assertEquals(Place.Home, places.here)
        places.back()
        assertEquals(Place.Home, places.here)
    }

    @Test
    fun `a note goes back to what is due if it was opened there`() {
        val places = Places()
        places.go(Place.Tasks)
        places.go(Place.Note)
        places.leaveNote()
        assertEquals(Place.Tasks, places.here)
        places.go(Place.Notes)
        assertEquals(Place.Notes, places.here)
        // From any of them, back to the first and then out.
        places.back()
        assertEquals(Place.Home, places.here)
        assertFalse(places.canLeave)
    }

    @Test
    fun `the first place may be the notes`() {
        val places = Places(first = Place.Notes)
        assertEquals(Place.Notes, places.here)
        places.go(Place.Home)
        places.back()
        assertEquals(Place.Notes, places.here)
    }

    @Test
    fun `places are kept, but not diagrams`() {
        val places = Places()
        places.go(Place.Settings)
        places.go(Place.Diagram(listOf("a"), 0))
        val again = Places(places.save())
        assertEquals(Place.Settings, again.here)
        assertTrue(again.canLeave)
    }

    @Test
    fun `a link being typed is noticed`() {
        assertEquals(4, linkBeingTyped("a [[na", 6))
        assertEquals(4, linkBeingTyped("a [[", 4))
        assertEquals(-1, linkBeingTyped("a [na", 5))
        assertEquals(-1, linkBeingTyped("a [[na]]", 8))
        assertEquals(-1, linkBeingTyped("[[a\nb", 5))
        assertEquals(-1, linkBeingTyped("", 0))
    }

    @Test
    fun `a finished link is not being typed`() {
        // The cursor at its beginning, in the middle, and before the brackets.
        assertEquals(-1, linkBeingTyped("[[Seeds]]", 2))
        assertEquals(-1, linkBeingTyped("[[Seeds]]", 4))
        assertEquals(2, linkBeingTyped("[[Seeds]]", 7))
        assertEquals(-1, linkBeingTyped("[[Seeds#Red|mine]]", 4))
        assertEquals(2, linkBeingTyped("[[]]", 2))
        // Another link further on closes only itself.
        assertEquals(2, linkBeingTyped("[[Se and [[House]]", 4))
        assertEquals(2, linkBeingTyped("[[Se\nds]]", 4))
    }

    @Test
    fun `matches are found whatever the case`() {
        assertEquals(listOf(0, 3), matches("Ab ab", "aB"))
        assertEquals(listOf(0, 2), matches("aaaa", "aa"))
        assertTrue(matches("a", "").isEmpty())
    }

    @Test
    fun `images go apart from the text around them`() {
        val image = Span("i", image = "i.png")
        val groups = apart(listOf(Span("a"), Span("b"), image, Span("c")))
        assertEquals(listOf(2, 1, 1), groups.map { it.size })
        assertEquals(1, apart(listOf(image, Span(" "))).size)
    }

    @Test
    fun `a note that goes away does not stop connecting`() {
        val places = Places()
        places.go(Place.Notes)
        places.go(Place.Note)
        places.go(Place.Setup)
        places.leaveNote()
        assertEquals(Place.Setup, places.here)
        places.leaveSetup()
        assertEquals(Place.Notes, places.here)
    }
}
