package app.mandua.screens

import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isToggleable
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.test.pinch
import java.io.File
import org.junit.Assert.assertFalse
import org.junit.Test

class NotesTest : Screen() {
    @Test
    fun `lists continue and boxes are ticked`() {
        newNote("Shopping")
        press("Checklist")
        type("bread")
        enter()
        type("milk")
        says("- [ ] bread\n- [ ] milk")
        enter()
        enter()
        type("done")
        // A blank line is left, so "done" is not part of the list.
        says("- [ ] milk\n\ndone")
        touch("bread", left = 20)
        says("- [x] bread\n- [ ] milk")
    }

    @Test
    fun `formats change the text and can be undone`() {
        newNote("Formats")
        press("Bold")
        type("strong")
        says("**strong**")
        press("Undo")
        until("it is undone") { "**strong**" !in editor.text!! }
        press("More")
        tap("Redo")
        says("**strong**")
        press("Preview")
        text("strong")
        assertFalse(there(hasText("**strong**")))
        press("Edit")
        says("**strong**")
    }

    @Test
    fun `links lead to notes and back`() {
        newNote("Origin")
        type("[[Destination]]")
        says("[[Destination]]")
        // It did not exist.
        tap("Open Destination")
        text("Destination")
        says("# Destination")
        back()
        text("Origin")
        press("Preview")
        tap("Destination")
        gone(hasText("Origin"))
    }

    @Test
    fun `a link is completed`() {
        newNote("Completed")
        press("Back")
        newNote("Beginning")
        type("[[compl")
        tap("Completed")
        says("[[Completed]]")
    }

    @Test
    fun `notes are found by what they say`() {
        newNote("Birds")
        type("The toucan eats fruit")
        press("Back")
        press("Find")
        write(tagged("query"), "toucan")
        text("In the text")
        tap("Birds")
        says("toucan")
        press("More")
        tap("Quick Open")
        write(tagged("query"), "Fish")
        tap("Create \"Fish\"")
        says("# Fish")
    }

    @Test
    fun `words are found in the note`() {
        newNote("Words")
        type("one two one")
        press("More")
        tap("Find in Note")
        write(tagged("find"), "ONE")
        text("1 of 2")
        press("Next")
        text("2 of 2")
        press("Close")
        says("one two one")
    }

    @Test
    fun `notes are renamed, duplicated and trashed`() {
        newNote("Draft")
        type("kept")
        press("Back")
        menuOf("Draft", "Rename Note")
        write(field, "final/Report")
        tap("Rename")
        text("final")
        menuOf("Report", "Duplicate Note")
        says("kept")
        press("Back")
        menuOf("final", "Move to Trash")
        // The same words, now of the question.
        tap("Move to Trash")
        gone(hasText("final"))
        gone(hasText("Report"))
        tap("Undo")
        text("final")
        text("Report")
    }

    @Test
    fun `what was deleted is read and restored`() {
        for (name in listOf("Boiler", "Receipt")) {
            newNote(name)
            type("about $name")
            press("Back")
            // Without a question, as the message brings it back.
            menuOf(name, "Move to Trash")
            gone(hasText(name))
        }
        press("Trash")
        text("Today")
        tap("Boiler")
        see(startingWith("about Boiler"))
        tap("Restore")
        gone(hasText("Boiler"))
        tap("Receipt")
        tap("Erase...")
        tap("Cancel")
        tap("Erase...")
        tap("Erase")
        see(startingWith("The trash is empty"))
        press("Back")
        text("Boiler")
    }

    @Test
    fun `a diagram is drawn in the note and on its own`() {
        newNote("Drawing")
        for (line in listOf("```mermaid", "flowchart TD", "Start --> End", "```", "", "after")) {
            type(line)
            enter()
        }
        press("More")
        tap("Show Diagrams")
        see(named("Diagram"))
        press("Back")
        press("Preview")
        press("Diagram")
        see(tagged("diagram")).performTouchInput {
            pinch(center, center + Offset(-60f, 0f), center, center + Offset(60f, 0f))
        }
        picture("aDiagramLarger")
        press("Back")
        see(tagged("reader"))
        press("Edit")
        says("after")
    }

    @Test
    fun `everything in a note is readable`() {
        newNote("Everything")
        rule.runOnUiThread { editor.append(EVERYTHING) }
        picture("everythingEdited")
        press("Preview")
        text("Second place")
        text("Header")
        text("Cell with bold")
        text("quoted words")
        text("print(\"hello\")")
        see(named("Diagram"))
        picture("everythingRead")
        press("Edit")
        says("| Header")
    }

    @Test
    fun `settings stay`() {
        press("Settings")
        tap("Light")
        tap("Green")
        press("Back")
        picture("light")
        val kept = File(rule.activity.filesDir, "notes/.mandua/settings")
        until("they are in their file") { "theme=light" in kept.readText() }
        rule.activityRule.scenario.recreate()
        press("Settings")
        see(isToggleable()).assertIsOn()
        tap("About Mandu'a")
        see(startingWith("Mandu'a 0."))
        tap("Licences")
        see(startingWith("MIT License"))
    }

    private companion object {
        val EVERYTHING =
            """
            # Everything
            A line with **bold**, *italic*, `code`, ~~gone~~ and [[a link]].

            1. First place
            2. Second place

            > quoted words

            ```python
            print("hello")
            ```

            | Header | Other |
            | --- | --- |
            | Cell with **bold** | 1 |

            ```mermaid
            flowchart LR
              Phone --> Server
            ```

            The end.
            """
                .trimIndent()
    }
}
