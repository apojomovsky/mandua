package app.mandua.journeys

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.uiautomator.By
import androidx.test.uiautomator.BySelector
import androidx.test.uiautomator.UiObject2
import java.time.LocalDateTime
import java.util.regex.Pattern
import org.junit.FixMethodOrder
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.MethodSorters

/** Tasks that remind, with nobody looking at the app. `on_phone.sh` restarts the phone between. */
@RunWith(AndroidJUnit4::class)
@FixMethodOrder(MethodSorters.NAME_ASCENDING)
class RemindersTest : Phone() {
    // One of them begins with the app as the phone left it.
    override fun openApp() = Unit

    private fun due(minutes: Long): String {
        val at = LocalDateTime.now().plusMinutes(minutes)
        return "due:${at.toLocalDate()} at:%02d:%02d".format(at.hour, at.minute)
    }

    private fun told(what: BySelector): UiObject2 {
        device.openNotification()
        return see(what, seconds = 200)
    }

    /** The user allows them once there is something to remind of. */
    @Test
    fun a_remindsWithTheAppClosed() {
        open()
        newNote("Reminding")
        editor.text = "- [ ] Water ${due(1)}\n- [ ] Sow ${due(2)}"
        says("Sow")
        press("Back")
        see(By.textStartsWith("You have tasks with an hour"))
        picture("allowsReminders")
        tap("Allow Notifications")
        tap(button("Allow"))
        device.pressHome()
        told(By.text("Water"))
        told(By.text("Sow"))
        picture("reminds")
        // The newest one is open, with its buttons; the other one may still have its own.
        val row = By.res("com.android.systemui", "expandableNotificationRow")
        tap(button("Done").hasAncestor(row.hasDescendant(By.text("Sow"))))
        gone(By.text("Sow"))
        // Touching the other one leads to it.
        tap("Water")
        says("- [x] Sow")
        // It goes away once it is done in the app.
        editor.text = "- [ ] Weed ${due(1)}"
        says("Weed")
        device.pressHome()
        told(By.text("Weed"))
        device.pressBack()
        open()
        says("Weed")
        press("Back")
        place("TaskLists")
        see(By.checkable(true).desc("Weed")).click()
        see(By.checked(true).desc("Weed"))
        device.openNotification()
        gone(By.text("Weed"))
        device.pressBack()
        place("Notes")
        text("New Note")
    }

    @Test
    fun b_isSetBeforeRestarting() {
        open()
        newNote("Restarted")
        editor.text = "- [ ] Prune ${due(3)}"
        says("Prune")
        press("Back")
        device.pressHome()
        Thread.sleep(2000)
    }

    /** Nobody opened the app since. */
    @Test
    fun c_remindsAfterRestarting() {
        told(By.text("Prune"))
        tap(button("In an hour"))
        gone(By.text("Prune"))
        device.pressBack()
        open()
        tap("Restarted")
        says("- [ ] Prune")
    }

    // Android may write them in capitals.
    private fun button(name: String) = By.text(Pattern.compile(name, Pattern.CASE_INSENSITIVE))
}
