package app.mandua.screens

import android.view.accessibility.AccessibilityNodeInfo
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.hasAnyDescendant
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isToggleable
import app.mandua.R
import java.time.LocalDate
import java.time.format.DateTimeFormatter
import java.util.Locale
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.robolectric.annotation.Config

class TasksTest : Screen() {
    private val today = LocalDate.now()

    private fun box(task: String) = isToggleable() and named(task)

    @Test
    fun `tasks are dated while they are written`() {
        newNote("Garden")
        press("Checklist")
        type("Water")
        tap("Tomorrow")
        says("- [ ] Water due:${today.plusDays(1)}")
        enter()
        type("Prune in 2 days every week")
        // What it will be, until the line is left.
        see(startingWith("\u2192"))
        picture("aDateIsTyped")
        enter()
        says("- [ ] Prune due:${today.plusDays(2)} every:week")
        type("Sow")
        tap("Date...")
        see(tagged("date"))
        tap(tagged(today.plusDays(1).toString()))
        picture("aDateIsAsked")
        // An hour may follow. It reminds then, and also before.
        tap("21:00")
        see(tagged("remind0") and chosen)
        tap("10 min")
        tap("1 day")
        tap(tagged("set"))
        gone(tagged("date"))
        says("- [ ] Sow due:${today.plusDays(1)} at:21:00 remind:0m,10m,1d")
        // The one that is there can be changed. Choosing a day leaves the rest in sight.
        press("Set Date")
        tap(tagged("sheetChoice0"))
        tap("10 min")
        tap("1 day")
        tap(tagged("otherTime"))
        tap("Type It")
        tap("Clock")
        tap("Cancel")
        see(tagged("remind0") and chosen)
        tap(tagged("set"))
        says("- [ ] Sow due:$today at:21:00")
    }

    @Test
    fun `tasks are done from today`() {
        newNote("Garden")
        type("- [ ] Sow due:$today at:21:00")
        press("Back")
        // The bar counts it.
        see(tagged("placeTaskLists") and hasText("1"))
        place("TaskLists")
        text("Sow")
        write(tagged("newTask"), "Buy seeds")
        send(tagged("newTask"))
        text("Buy seeds")
        tap(box("Sow"))
        see(box("Sow") and chosen)
        tap("Sow")
        says("- [x] Sow due:$today at:21:00")
        // Back to where it was opened, and then to the list.
        press("Back")
        see(tagged("tasks"))
        press("Undo")
        until("it is to be done again") { !there(box("Sow") and chosen) }
        place("Notes")
        text("Garden")
    }

    /** What a screen reader says, as nobody sees the colours and boxes. */
    @Test
    fun `what is seen is also said`() {
        val late = today.minusDays(3)
        newNote("Garden")
        rule.runOnUiThread {
            editor.append("- [x] Sow\n- [ ] Water due:$late\n- [ ] Prune due:$today")
        }
        // The note itself is read, and its boxes are ticked without touching a place.
        fun told() = AccessibilityNodeInfo().also(editor::onInitializeAccessibilityNodeInfo)
        fun name() = told().actionList.firstOrNull { it.id == R.id.tick }?.label
        rule.runOnUiThread {
            assertNull(told().contentDescription)
            assertEquals("Note", told().hintText)
            editor.setSelection(editor.text.indexOf("Prune"))
            assertEquals("Tick", name())
            assertTrue(editor.performAccessibilityAction(R.id.tick, null))
            assertTrue("- [x] Prune" in editor.text.toString())
            assertEquals("Untick", name())
            assertTrue(editor.performAccessibilityAction(R.id.tick, null))
            editor.setSelection(0)
            assertNull(name())
        }
        press("Preview")
        see(named("Done"))
        see(named("To do"))
        press("Edit")
        press("Back")
        place("TaskLists")
        tap(hasContentDescription("Overdue", substring = true))
        val name = late.format(DateTimeFormatter.ofPattern("EEEE d MMMM", Locale.ENGLISH))
        see(named(name))
    }

    /** Also what the core wrote for a screen that is open. */
    @Test
    fun `another language changes every text at once`() {
        fun speak(language: String) = rule.runOnUiThread { rule.activity.speak(language) }
        try {
            place("Home")
            press("Add")
            tap("New Task")
            write(field, "Fix the shelf")
            tap("Add")
            text("Today")
            speak("es")
            text("Hoy")
            gone(startingWith("Today"))
            press("Configuración")
            text("Solo manualmente")
            speak("en")
            text("Only when I say so")
            gone(hasText("Solo manualmente"))
        } finally {
            speak("en")
        }
    }

    /** Tasks need neither a note nor a date. */
    @Test
    fun `tasks have lists of their own`() {
        place("Home")
        see(tagged("home"))
        press("Add")
        tap("New Task")
        write(field, "Fix the shelf")
        tap("Add")
        text("Added to Inbox")
        press("Add")
        tap("New Note")
        write(field, "Trip")
        tap("Create")
        type("Lisbon")
        press("Back")
        // Going on with it is one touch.
        see(tagged("continue") and hasAnyDescendant(hasText("Trip")) or hasText("Trip"))
        // The day is told once, beside the tasks for it.
        text("Today")
        see(hasText(today.dayOfMonth.toString(), substring = true))
        picture("home")
        place("TaskLists")
        tap("Inbox")
        menuOf("Fix the shelf", "Move Task to List...")
        tap("New List...")
        write(field, "The house")
        tap("Create")
        gone(hasText("Fix the shelf"))
        tap("The house")
        text("Fix the shelf")
        write(tagged("newTask"), "Paint the door tomorrow")
        send(tagged("newTask"))
        text("Paint the door")
        picture("aList")
        menuOf("Paint the door", "Delete Task")
        gone(hasText("Paint the door"))
        tap("Undo")
        text("Paint the door")
        // Its file is not among the notes.
        place("Notes")
        text("Trip")
        assertFalse(there(hasText("The house")))
        // Back to the home first, and then out.
        back()
        see(tagged("home"))
    }

    /** On any phone, whatever month it is, the form shows that it can remind. */
    @Test
    @Config(qualifiers = "w411dp-h640dp-xxhdpi")
    fun `a small phone shows the reminders`() {
        newNote("Small")
        press("Checklist")
        type("Dig")
        tap("Date...")
        see(tagged("date"))
        see(tagged("remind0")).assertIsDisplayed()
        tap(tagged("otherTime"))
        tap(tagged("setTime"))
        see(tagged("remind0") and chosen)
        tap("1 hour")
        tap(tagged("set"))
        gone(tagged("date"))
        says("remind:0m,1h")
        // It is there again for the same task, with what was chosen.
        tap("Time and Reminders...")
        see(tagged("summary") and startingWith("2 reminders"))
        see(tagged("remind3") and chosen)
        assertFalse(there(tagged("sheetChoice0") and chosen))
        tap(tagged("addReminder"))
        write(tagged("count"), "45")
        tap("weeks")
        tap("minutes")
        tap(tagged("add"))
        gone(tagged("count"))
        text("45 min")
        tap(tagged("set"))
        says("remind:0m,45m,1h")
    }
}
