package app.mandua.screens

import android.content.Intent
import android.content.pm.ShortcutManager
import android.text.style.CharacterStyle
import android.view.inputmethod.InputMethodManager
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isEnabled
import androidx.compose.ui.test.isToggleable
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.test.pinch
import androidx.core.view.drawToBitmap
import androidx.test.platform.app.InstrumentationRegistry
import app.mandua.editor.NoteEditor
import app.mandua.editor.TextLook
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.robolectric.Shadows.shadowOf

class NotesTest : Screen() {
    private val root
        get() = File(rule.activity.filesDir, "notes")

    @Test
    fun `a new note is written at once and named later`() {
        place("Notes")
        tap("New Note")
        until("the keyboard is for the note") { editor.isFocused }
        assertFalse(there(field))
        picture("blankPage")
        type("Shopping\nbread")
        text("Shopping")
        says("Shopping\nbread")
        picture("namedByItsText")
        press("Back")
        text("Shopping")
        assertTrue(File(root, "Shopping.md").exists())
        // One where nothing was written is not there.
        tap("New Note")
        until("the page is blank") { editor.text!!.isEmpty() }
        press("Back")
        see(tagged("notes"))
        menuOf("Shopping", "Rename Note")
        write(field, "work/Food")
        tap("Rename")
        menuOf("work", "New Note Here")
        until("the page is blank") { editor.text!!.isEmpty() }
        type("Plan")
        press("More")
        tap("Duplicate Note")
        until("it has a name") { File(root, "work/Plan copy.md").exists() }
        assertTrue(File(root, "work/Plan.md").exists())
    }

    @Test
    fun `holding the icon offers a note and a task`() {
        newNote("Before")
        type("unsaved")
        val offered =
            rule.activity.getSystemService(ShortcutManager::class.java).dynamicShortcuts.sortedBy {
                it.rank
            }
        assertEquals(listOf("New Note", "New Task"), offered.map { it.shortLabel })
        fun choose(which: Int) = rule.runOnUiThread {
            InstrumentationRegistry.getInstrumentation()
                .callActivityOnNewIntent(rule.activity, Intent(offered[which].intent))
        }
        choose(0)
        until("the page is blank") { editor.text!!.isEmpty() && editor.isFocused }
        until("the other is saved") { "unsaved" in File(root, "Before.md").readText() }
        type("After")
        choose(1)
        write(field, "Pay rent")
        tap("Add")
        until("there is a task") { File(root, "Tasks.md").exists() }
        says("After")
    }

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
        until("bold is marked") { there(named("Bold") and chosen) }
        assertFalse(there(named("Italic") and chosen))
        picture("formats")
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
        until("the link is told apart") {
            editor.text!!.getSpans(0, editor.length(), CharacterStyle::class.java).any {
                it is TextLook && it.missing
            }
        }
        picture("aLinkToNoNote")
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
    fun `the list is put in another order`() {
        newNote("Apple")
        press("Back")
        newNote("Banana")
        press("Back")
        fun top(name: String) =
            rule.onAllNodes(hasText(name)).onFirst().fetchSemanticsNode().positionInRoot.y
        until("they are listed") { there(hasText("Apple")) && there(hasText("Banana")) }
        assertTrue(top("Apple") < top("Banana"))
        press("Sort Notes")
        until("the present one is marked") { there(hasText("Name, A to Z") and chosen) }
        tap("Name, Z to A")
        until("they are the other way") { top("Banana") < top("Apple") }
        press("Sort Notes")
        tap("Last changed, newest first")
        text("Now")
    }

    @Test
    fun `several notes are chosen and go together`() {
        val root = File(rule.activity.filesDir, "notes")
        for (name in listOf("Apple", "Banana", "Cherry", "work/2026/Plan")) {
            newNote(name)
            press("Back")
        }
        fun choose() {
            menuOf("Apple", "Select")
            tap("Banana")
            tap("Cherry")
            text("3 selected")
        }
        choose()
        picture("severalNotes")
        // One is taken out, and back leaves none.
        tap("Banana")
        text("2 selected")
        press("Back")
        gone(hasText("2 selected"))
        choose()
        tap("Move to Folder...")
        tap("work/2026")
        text("3 notes are in work/2026 now")
        gone(hasText("3 selected"))
        assertTrue(File(root, "work/2026/Banana.md").exists())
        tap("Undo")
        until("they are back") { File(root, "Banana.md").exists() }
        assertFalse(File(root, "work/2026/Apple.md").exists())
        choose()
        tap("Move to Trash")
        text("3 notes moved to the trash")
        assertFalse(File(root, "Cherry.md").exists())
        tap("Undo")
        until("they are back") {
            listOf("Apple", "Banana", "Cherry").all { File(root, "$it.md").exists() }
        }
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
    fun `a finished link is opened and not completed again`() {
        newNote("Seeds")
        press("Back")
        newNote("Garden")
        type("[[Seeds]] here")
        touch("eds")
        see(hasText("Open Seeds"))
        assertFalse(there(hasText("Seeds")))
        touch("]]")
        see(hasText("Open Seeds"))
        says("[[Seeds]] here")
    }

    @Test
    fun `the note on the screen is the one that goes to the trash`() {
        newNote("Seeds")
        press("Back")
        newNote("Garden")
        type("[[Seeds]]")
        tap("Open Seeds")
        says("# Seeds")
        press("More")
        tap("Move to Trash")
        text("Moved to the trash: Seeds")
        gone(hasText("Seeds"))
        text("Garden")
    }

    @Test
    fun `a note that was renamed goes to the trash with its new name`() {
        newNote("Ideas")
        press("More")
        tap("Rename Note")
        write(field, "Plans")
        tap("Rename")
        text("Now it is Plans")
        press("More")
        tap("Move to Trash")
        text("Moved to the trash: Plans")
        gone(hasText("Plans"))
    }

    @Test
    fun `leaving a note leaves its keyboard`() {
        newNote("Quiet")
        type("x")
        press("Preview")
        until("the text has not the focus") { rule.activity.currentFocus !is NoteEditor }
        press("Edit")
        touch("x")
        until("the text has the focus") { editor.isFocused }
        press("Back")
        until("the keyboard was asked to go") {
            !shadowOf(rule.activity.getSystemService(InputMethodManager::class.java))
                .isSoftInputVisible
        }
    }

    @Test
    fun `what is opened after leaving a note stays open`() {
        newNote("Many")
        // So that reading the list again takes long.
        for (i in 1..4000) File(rule.activity.filesDir, "notes/n$i.md").writeText("x")
        press("Back")
        press("Find")
        write(tagged("query"), "Fish")
        text("Create \"Fish\"")
        val end = System.currentTimeMillis() + 3_000
        until("enough time passes") {
            assertTrue("It was closed", there(tagged("query")))
            System.currentTimeMillis() > end
        }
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
        // Which one it is can be seen, though the keyboard is elsewhere.
        fun drawn() = editor.drawToBitmap()
        val first = drawn()
        press("Next")
        text("2 of 2")
        assertFalse(first.sameAs(drawn()))
        press("Close")
        says("one two one")
    }

    @Test
    fun `matches are replaced one by one or all at once`() {
        newNote("Words")
        type("Uno río, el RÍO y (río)")
        press("More")
        tap("Replace in Note")
        write(tagged("find"), "río")
        write(tagged("replacement"), "a$1")
        text("1 of 3")
        picture("replacing")
        tap("Replace")
        says("Uno a$1, el RÍO y (río)")
        text("1 of 2")
        tap("Replace All")
        says("Uno a$1, el a$1 y (a$1)")
        text("No matches")
        press("Undo")
        says("Uno a$1, el RÍO y (río)")
        press("Undo")
        says("Uno río, el RÍO y (río)")
    }

    @Test
    fun `a note goes to a folder and back`() {
        newNote("archive/2026/Old")
        press("Back")
        newNote("Draft")
        type("kept")
        press("Back")
        menuOf("Draft", "Move to Folder...")
        tap("archive/2026")
        text("1 note is in archive/2026 now")
        tap("Undo")
        text("Now it is Draft")
        menuOf("Draft", "Move to Folder...")
        tap("New Folder")
        write(field, "far/away")
        tap("Move")
        text("1 note is in far/away now")
        text("away")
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
    fun `a note with two versions says so until one is kept`() {
        newNote("Plan")
        type("theirs")
        press("Back")
        newNote("Plan-conflict")
        type("mine")
        press("Back")
        until("both are marked") {
            rule.onAllNodes(hasText("2 versions")).fetchSemanticsNodes().size == 2
        }
        tap("Plan")
        text("This note has two versions. It was changed in two places at once.")
        says("theirs")
        tap("See the Other One")
        says("mine")
        tap("Keep This One...")
        text("Keep this version?")
        tap("Keep This Version")
        gone(startingWith("two versions"))
        says("mine")
        press("Back")
        gone(hasText("Plan-conflict"))
        gone(hasText("2 versions"))
        text("Plan")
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
        // With one finger too.
        repeat(8) { if (there(named("Zoom Out") and isEnabled())) press("Zoom Out") }
        see(named("Zoom Out")).assertIsNotEnabled()
        press("Zoom In")
        see(named("Zoom Out")).assertIsEnabled()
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

    /** One that is chosen while the one before is still being kept does not undo it. */
    @Test
    fun `settings chosen at once all stay`() {
        press("Settings")
        val taps =
            listOf("Light", "Green").map {
                see(hasText(it)).fetchSemanticsNode().config[SemanticsActions.OnClick].action!!
            }
        rule.runOnUiThread { taps.forEach { it() } }
        val kept = File(rule.activity.filesDir, "notes/.mandua/settings")
        until("both are kept") {
            kept.exists() && "accent=green" in kept.readText() && "theme=light" in kept.readText()
        }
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
