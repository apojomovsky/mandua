package app.mandua.journeys

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.uiautomator.By
import androidx.test.uiautomator.Direction
import androidx.test.uiautomator.UiObject2
import androidx.test.uiautomator.Until
import java.time.LocalDate
import java.util.regex.Pattern
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/** One phone alone. Each uses notes of its own, as they all stay. */
@RunWith(AndroidJUnit4::class)
class NotesTest : Phone() {
    private val ANDROID = Pattern.compile("android|com\\.android\\..*")

    private fun menuOf(name: String, item: String) {
        hold(By.text(name))
        tap(item)
    }

    @Test
    fun aNoteIsWrittenAndIsThereLater() {
        newNote("diary/Monday")
        type("It rained")
        says("It rained")
        press("Back")
        text("diary")
        tap("Monday")
        says("It rained")
        // Also if Android ends the app right after leaving it.
        editor.click()
        type("more")
        device.pressHome()
        Thread.sleep(1500)
        close()
        open()
        tap("Monday")
        says("more")
    }

    @Test
    fun listsContinueAndBoxesAreTicked() {
        newNote("Shopping")
        press("Checklist")
        type("bread")
        enter()
        type("milk")
        says("- [ ] bread\n- [ ] milk")
        enter()
        enter()
        type("done")
        says("- [ ] milk\ndone")
        // Down the side with the boxes, until the first one.
        val area = editor.visibleBounds
        var y = area.top
        while (y < area.bottom && "[x]" !in editor.text) {
            y += 25
            device.click(area.left + 75, y)
        }
        says("- [x] bread\n- [ ] milk")
    }

    @Test
    fun tasksAreDatedAndDoneFromToday() {
        val today = LocalDate.now()
        newNote("Garden")
        press("Checklist")
        type("Water")
        tap("Tomorrow")
        says("- [ ] Water due:${today.plusDays(1)}")
        enter()
        type("Prune in 2 days every week")
        // What it will be, until the line is left.
        see(By.textStartsWith("\u2192"))
        picture("aDateIsTyped")
        enter()
        says("- [ ] Prune due:${today.plusDays(2)} every:week")
        type("Sow")
        tap("Date...")
        see(By.res("date"))
        picture("aDateIsAsked")
        tap(By.res(today.plusDays(1).toString()))
        // An hour may follow.
        tap("21:00")
        // It reminds then, and also before.
        see(By.res("remind0").checked(true))
        tap("10 min")
        tap("1 day")
        see(By.res("remind0").checked(true))
        picture("anHourIsChosen")
        tap(By.res("set"))
        gone(By.res("date"))
        says("- [ ] Sow due:${today.plusDays(1)} at:21:00 remind:0m,10m,1d")
        // The one that is there can be changed.
        val last = see(By.desc("Checklist")).visibleBounds
        device.swipe(last.centerX(), last.centerY(), last.left / 3, last.centerY(), 20)
        press("Set Date")
        tap(By.res("sheetChoice0"))
        // Choosing a day leaves the rest in sight.
        tap("10 min")
        tap("1 day")
        tap(By.res("otherTime"))
        tap("Type It")
        picture("anyHour")
        tap("Clock")
        picture("aClock")
        tap("Cancel")
        see(By.res("remind0").checked(true))
        tap(By.res("set"))
        says("- [ ] Sow due:$today at:21:00")
        press("Back")

        // The bar counts it.
        see(By.res("due"))
        place("TaskLists")
        text("Sow")
        see(By.res("newTask")).text = "Buy seeds"
        see(By.res("newTask")).click()
        enter()
        text("Buy seeds")
        see(By.checkable(true).desc("Sow")).click()
        see(By.checked(true).desc("Sow"))
        picture("today")
        tap("Sow")
        says("- [x] Sow due:$today at:21:00")
        // Back to where it was opened, and then to the list.
        press("Back")
        see(By.res("tasks"))
        press("Undo")
        see(By.checked(false).desc("Sow"))
        place("Notes")
        text("Garden")
    }

    /** Tasks need neither a note nor a date. */
    @Test
    fun tasksHaveListsOfTheirOwn() {
        place("Home")
        see(By.res("home"))
        press("Add")
        tap("New Task")
        see(FIELD).text = "Fix the shelf"
        tap("Add")
        text("Added to Inbox")
        press("Add")
        tap("New Note")
        see(FIELD).text = "Trip"
        tap("Create")
        until("the keyboard is for the note") { editor.isFocused }
        type("Lisbon")
        Thread.sleep(1200)
        press("Back")
        // Going on with it is one touch.
        see(By.res("continue").hasDescendant(By.text("Trip")))
        picture("home")
        place("TaskLists")
        tap("Inbox")
        text("Fix the shelf")
        hold(By.text("Fix the shelf"))
        picture("aTaskHeld")
        tap("Move Task to List...")
        tap("New List...")
        see(FIELD).text = "The house"
        tap("Create")
        gone(By.text("Fix the shelf"))
        tap("The house")
        text("Fix the shelf")
        see(By.res("newTask")).text = "Paint the door tomorrow"
        see(By.res("newTask")).click()
        enter()
        text("Paint the door")
        picture("aList")
        // Its file is not among the notes.
        place("Notes")
        text("Trip")
        assertFalse(device.hasObject(By.text("The house")))
        picture("notes")
        // Back to the home first, and then out.
        device.pressBack()
        see(By.res("home"))
    }

    /** On any phone, whatever month it is, the form shows that it can remind. */
    @Test
    fun aSmallPhoneShowsTheReminders() {
        device.executeShellCommand("wm size 1080x1700")
        try {
            newNote("Small")
            press("Checklist")
            type("Dig")
            tap("Date...")
            see(By.res("date"))
            see(By.res("remind0"))
            picture("aSmallPhone")
            tap(By.res("otherTime"))
            see(By.res("setTime")).click()
            see(By.res("remind0").checked(true))
            tap("1 hour")
            tap(By.res("set"))
            gone(By.res("date"))
            says("remind:0m,1h")
            // It is there again for the same task, with what was chosen.
            tap("Time and Reminders...")
            // On its own day, so that setting it does not move the task.
            see(By.res("summary").textContains("2 reminders"))
            see(By.res("sheetChoice0").checked(false))
            see(By.res("remind3").checked(true))
            tap(By.res("addReminder"))
            see(By.res("count")).text = "45"
            picture("anyReminder")
            tap("weeks")
            tap("minutes")
            tap(By.res("add"))
            gone(By.res("count"))
            see(By.text("45 min"))
            picture("aReminderMore")
            tap(By.res("set"))
            says("remind:0m,45m,1h")
        } finally {
            device.executeShellCommand("wm size reset")
        }
    }

    @Test
    fun formatsChangeTheTextAndCanBeUndone() {
        newNote("Formats")
        press("Bold")
        type("strong")
        says("**strong**")
        press("Undo")
        until("it is undone") { "**strong**" !in editor.text }
        press("More")
        tap("Redo")
        says("**strong**")
        press("Preview")
        text("strong")
        assertFalse(device.hasObject(By.text("**strong**")))
        press("Edit")
        says("**strong**")
    }

    @Test
    fun aNoteIsSharedAsPdf() {
        newNote("For Ana")
        type("The plan")
        press("More")
        tap("Export to PDF")
        text("For Ana.pdf")
        text("1 page")
        picture("exported")
        tap("Phone")
        see(By.checked(true).hasDescendant(By.text("Phone")))
        picture("exportedForPhone")
        tap("Share")
        // Android's own list of apps, which shows what is sent.
        see(By.textContains("For Ana.pdf").pkg(ANDROID))
        picture("shared")
        device.pressBack()
        says("The plan")

        press("More")
        tap("Export to PDF")
        tap("Save")
        // Its own dialog for files.
        see(By.textContains("For Ana").clazz("android.widget.EditText"))
        see(By.text(Pattern.compile("SAVE", Pattern.CASE_INSENSITIVE))).click()
        text("Saved")
    }

    private fun setting(name: String): UiObject2 {
        repeat(6) {
            device.findObject(By.text(name))?.let {
                return it
            }
            see(By.scrollable(true)).scroll(Direction.DOWN, 0.5f)
        }
        return see(By.text(name))
    }

    @Test
    fun aCopyBringsNotesBack() {
        newNote("Kept safe")
        type("Of great value")
        // The first one may be for the keyboard.
        device.pressBack()
        if (!device.wait(Until.hasObject(By.desc("Settings")), 3_000)) device.pressBack()
        press("Settings")
        setting("Save a Copy").click()
        see(By.textStartsWith("Whoever opens this file"))
        picture("copied")
        tap("Save")
        see(By.textContains("Notes 2").clazz("android.widget.EditText"))
        see(By.text(Pattern.compile("SAVE", Pattern.CASE_INSENSITIVE))).click()
        text("Saved")
        setting("Bring Back a Copy").click()
        // The dialog of Android, which lists what was saved last.
        see(By.textStartsWith("Notes 2")).click()
        text("Everything in the copy was here already")
        picture("broughtBack")
    }

    @Test
    fun linksLeadToNotesAndBack() {
        newNote("Origin")
        type("[[Destination]]")
        says("[[Destination]]")
        // It did not exist.
        tap("Open Destination")
        text("Destination")
        says("# Destination")
        device.pressBack()
        // The first one is for the keyboard, if it is there.
        if (!device.hasObject(By.text("Origin"))) device.pressBack()
        text("Origin")
        press("Preview")
        tap("Destination")
        gone(By.text("Origin"))
    }

    @Test
    fun aLinkIsCompleted() {
        newNote("Completed")
        press("Back")
        newNote("Beginning")
        type("[[compl")
        tap("Completed")
        says("[[Completed]]")
    }

    @Test
    fun notesAreFoundByWhatTheySay() {
        newNote("Birds")
        type("The toucan eats fruit")
        press("Back")
        press("Find")
        see(By.res("query")).text = "toucan"
        text("In the text")
        tap("Birds")
        says("toucan")
        press("More")
        tap("Quick Open")
        see(By.res("query")).text = "Fish"
        tap("Create \"Fish\"")
        says("# Fish")
    }

    /** Which reaches the note in other ways than keys do, and corrects words. */
    @Test
    fun theKeyboardOnTheScreenWrites() {
        fun keyboard(shown: Int) =
            device.executeShellCommand("settings put secure show_ime_with_hard_keyboard $shown")
        keyboard(1)
        try {
            newNote("Touched")
            // It comes by itself.
            fun touch(keys: String) = keys.forEach { tap(By.pkg(KEYBOARD).desc(it.toString())) }
            touch("Hello")
            tap(By.pkg(KEYBOARD).desc("Space"))
            touch("you")
            says("Hello you")
            press("Bold")
            says("Hello **you**")
            press("Checklist")
            says("- [ ] Hello **you**")
            tap(By.pkg(KEYBOARD).desc("Delete"))
            says("- [ ] Hello **yo**")
            picture("touched")
        } finally {
            keyboard(0)
        }
    }

    @Test
    fun wordsAreFoundInTheNote() {
        newNote("Words")
        type("one two one")
        press("More")
        tap("Find in Note")
        see(By.res("find")).text = "ONE"
        text("1 of 2")
        press("Next")
        text("2 of 2")
        press("Close")
        says("one two one")
    }

    @Test
    fun notesAreRenamedDuplicatedAndTrashed() {
        newNote("Draft")
        type("kept")
        press("Back")
        menuOf("Draft", "Rename Note")
        see(FIELD).text = "final/Report"
        tap("Rename")
        text("final")
        menuOf("Report", "Duplicate Note")
        says("kept")
        press("Back")
        menuOf("final", "Move to Trash")
        // The same words, now of the question.
        tap("Move to Trash")
        gone(By.text("final"))
        gone(By.text("Report"))
        tap("Undo")
        text("final")
        text("Report")
    }

    @Test
    fun whatWasDeletedIsReadAndRestored() {
        for (name in listOf("Boiler", "Receipt")) {
            newNote(name)
            type("about $name")
            press("Back")
            // Without a question, as the message brings it back.
            menuOf(name, "Move to Trash")
            gone(By.text(name))
        }
        press("Trash")
        text("Today")
        picture("trash")
        tap("Boiler")
        see(By.textContains("about Boiler"))
        picture("trashed")
        tap("Restore")
        gone(By.text("Boiler"))
        tap("Receipt")
        tap("Erase...")
        tap("Cancel")
        tap("Erase...")
        tap("Erase")
        see(By.textStartsWith("The trash is empty"))
        press("Back")
        text("Boiler")
    }

    @Test
    fun aDiagramIsDrawnInTheNoteAndOnItsOwn() {
        newNote("Drawing")
        for (line in listOf("```mermaid", "flowchart TD", "Start --> End", "```", "")) {
            type(line)
            enter()
        }
        type("after")
        says("Start --> End\n```\n\nafter")
        Thread.sleep(1500)
        picture("aDiagramBesideItsNote")
        press("More")
        tap("Show Diagrams")
        see(By.desc("Diagram"))
        press("Back")
        press("Preview")
        tap(By.desc("Diagram"))
        see(By.res("diagram")).pinchOpen(0.8f)
        picture("aDiagramLarger")
        press("Back")
        see(By.res("reader"))
        press("Edit")
        says("after")
    }

    @Test
    fun everythingInANoteIsReadable() {
        newNote("Everything")
        editor.text = EVERYTHING
        Thread.sleep(1500)
        picture("everythingEdited")
        press("Preview")
        text("Second place")
        text("Header")
        text("Cell with bold")
        text("quoted words")
        see(By.desc("Diagram"))
        press("Edit")
        editor.click()
        Thread.sleep(500)
        picture("everythingWithTheKeyboard")
        says("| Header")
    }

    /** `on_phone.sh` left a picture among the downloads. */
    @Test
    fun aFileIsInserted() {
        newNote("With a picture")
        press("More")
        tap("Insert File")
        // Android opens this on the recent files, which it does not always list.
        press("Show roots")
        tap("Downloads")
        tap(By.textStartsWith("A picture"))
        says("![")
        press("Preview")
        see(By.clazz("android.widget.ImageView").descStartsWith("A"))
    }

    @Test
    fun settingsStay() {
        press("Settings")
        tap("Light theme")
        tap("Green")
        press("Back")
        picture("light")
        close()
        open()
        press("Settings")
        assertTrue(see(By.checkable(true)).isChecked)
        picture("lightSettings")
        tap("Light theme")
        tap("Violet")
        while (!device.hasObject(By.text("About Mandu'a"))) {
            see(By.scrollable(true)).scroll(Direction.DOWN, 0.8f)
        }
        picture("pdfSettings")
        tap("About Mandu'a")
        see(By.textStartsWith("Mandu'a 0."))
        tap("Licences")
        see(By.textContains("MIT License"))
    }

    @Test
    fun turningThePhoneKeepsWhatWasTyped() {
        newNote("Turning")
        type("across")
        try {
            device.setOrientationLeft()
            says("across")
            type(" and back")
            says("across and back")
        } finally {
            device.setOrientationNatural()
        }
        says("across and back")
    }

    private companion object {
        const val KEYBOARD = "com.android.inputmethod.latin"

        val EVERYTHING =
            """
            # Everything
            A line with **bold**, *italic*, `code`, ~~gone~~ and [[a link]].

            ## Lists
            - A point that is long enough to need more than a single line of the phone
              - Within it
            - [x] Done
            - [ ] To do

            1. First place
            2. Second place

            > quoted words

            ```python
            print("hello")
            ```

            | Header | Other |
            | --- | --- |
            | Cell with **bold** | 1 |

            ---

            ```mermaid
            flowchart LR
              Phone --> Server[Server 日本] --> Computer
            ```

            The end.
            """
                .trimIndent()
    }
}
