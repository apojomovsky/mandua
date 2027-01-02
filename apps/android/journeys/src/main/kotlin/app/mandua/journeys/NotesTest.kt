package app.mandua.journeys

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.uiautomator.By
import androidx.test.uiautomator.Direction
import androidx.test.uiautomator.UiObject2
import androidx.test.uiautomator.Until
import java.util.regex.Pattern
import org.junit.Test
import org.junit.runner.RunWith

/**
 * What needs a whole phone, and nothing else: the rest is in the tests of screens of the app, which
 * are quicker. Each uses notes of its own, as they all stay.
 */
@RunWith(AndroidJUnit4::class)
class NotesTest : Phone() {
    private val ANDROID = Pattern.compile("android|com\\.android\\..*")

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
    fun aNoteIsBegunWithOneTapAndNeverLost() {
        place("Notes")
        tap("New Note")
        until("the keyboard is for the note") { editor.isFocused }
        type("Bought today")
        says("Bought today")
        // Without leaving the page: nothing tells the app that it ends.
        Thread.sleep(3000)
        close()
        // Otherwise Android may take the new one for the one that it is ending.
        gone(By.pkg(APP))
        open()
        place("Notes")
        tap("Bought today")
        says("Bought today")
        press("Back")
        // The same that holding the icon does.
        device.executeShellCommand(
            "am start -a app.mandua.NEW_NOTE -n $APP/app.mandua.MainActivity"
        )
        until("the page is blank") { editor.isFocused && "today" !in editor.text.orEmpty() }
        type("Sold")
        device.pressHome()
        Thread.sleep(1500)
        close()
        open()
        place("Notes")
        text("Sold")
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

    /** A link to a heading far below, in the source and in the formatted note. */
    @Test
    fun aLinkGoesToItsHeading() {
        newNote("Long")
        val lines = (1..60).joinToString("\n\n") { "Line $it" }
        editor.text = "[go down](#the-place)\n\n$lines\n\n## The place\n\n$lines"
        press("Preview")
        see(By.text("Line 1"))
        tap("go down")
        see(By.text("The place"))
        picture("link_to_heading")
        press("Edit")
        press("Back")
    }

    @Test
    fun turningThePhoneKeepsWhatWasTyped() {
        newNote("Turning")
        type("across")
        try {
            device.setOrientationLeft()
            until("the note moved beside the list") {
                editor.visibleBounds.left > device.displayWidth / 5
            }
            until("the keyboard is still for the note") { editor.isFocused }
            type(" and back")
            says("across and back")
        } finally {
            device.setOrientationNatural()
        }
        says("across and back")
    }

    private companion object {
        const val KEYBOARD = "com.android.inputmethod.latin"
    }
}
