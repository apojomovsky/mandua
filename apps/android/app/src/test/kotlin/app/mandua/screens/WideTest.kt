package app.mandua.screens

import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasText
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config

/** A tablet on its side, where there is room for a list beside what is open. */
@Config(qualifiers = "w1280dp-h800dp-land-xhdpi")
class WideTest : Screen() {
    private fun listed(note: String) = hasText(note) and hasAnyAncestor(tagged("notes"))

    @Test
    fun `the list stays beside the note`() {
        newNote("Garden")
        type("Sow")
        see(tagged("notes"))
        newNote("House")
        type("Paint")
        picture("wideNote")
        tap(listed("Garden"))
        says("Sow")
        see(tagged("notes"))
        tap(listed("House"))
        says("Paint")
        // Going back does not go through those that were seen.
        press("Toggle Sidebar")
        gone(tagged("notes"))
        press("Toggle Sidebar")
        see(tagged("notes"))
        press("Back")
        text("No note is open")
        picture("wideNotes")
    }

    @Test
    fun `the open note is still there after the tasks`() {
        newNote("Garden")
        type("Sow")
        place("TaskLists")
        place("Notes")
        says("Sow")
        press("Back")
        text("No note is open")
    }

    @Test
    fun `turning the tablet keeps what is being written`() {
        newNote("Garden")
        type("Sow and water")
        rule.runOnUiThread { editor.setSelection(3) }
        val before = editor
        assertTrue(rule.runOnUiThread<Boolean> { editor.isFocused })
        RuntimeEnvironment.setQualifiers("+w800dp-h1280dp-port")
        gone(tagged("notes"))
        says("Sow and water")
        assertTrue(before === editor)
        // Whoever goes on typing does not have to touch it again.
        assertTrue(rule.runOnUiThread<Boolean> { editor.isFocused })
        assertEquals(3, rule.runOnUiThread<Int> { editor.selectionStart })
        RuntimeEnvironment.setQualifiers("+w1280dp-h800dp-land")
        see(tagged("notes"))
        says("Sow and water")
        assertEquals(3, rule.runOnUiThread<Int> { editor.selectionStart })
        assertTrue(rule.runOnUiThread<Boolean> { editor.isFocused })
    }

    @Test
    fun `the lists stay beside the tasks`() {
        place("TaskLists")
        write(tagged("newTask"), "Pay rent")
        send(tagged("newTask"))
        see(tagged("lists"))
        tap(hasText("Inbox") and hasAnyAncestor(tagged("lists")))
        tap(hasText("Today") and hasAnyAncestor(tagged("lists")))
        text("Pay rent")
        picture("wideTasks")
        place("Home")
        text("Pay rent")
        assertFalse(there(tagged("lists")))
        picture("wideHome")
    }
}
