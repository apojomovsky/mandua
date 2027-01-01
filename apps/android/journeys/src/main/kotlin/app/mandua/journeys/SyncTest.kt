package app.mandua.journeys

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.uiautomator.By
import androidx.test.uiautomator.BySelector
import androidx.test.uiautomator.Direction
import androidx.test.uiautomator.Until
import java.util.regex.Pattern
import org.junit.Test
import org.junit.runner.RunWith

/**
 * A phone, a server and a computer. `on_phone.sh` runs these one by one, and does in between what
 * the computer does.
 */
@RunWith(AndroidJUnit4::class)
class SyncTest : Phone() {
    /** The computer already has a vault there. */
    @Test
    fun a_connects() {
        see(By.text("Your notes and tasks live with you"))
        picture("welcome")
        tap("I already use Mandu'a somewhere else...")
        see(By.res("Connection code")).text = "mandua://nothing"
        tap("Continue")
        // Android asks before it lets the app reach the server.
        tap(REFUSE)
        see(By.res("error"))
        tap("Allow Access")
        tap(ALLOW)
        gone(By.text("Allow Access"))
        see(By.res("Connection code")).text = argument("code")
        tap("Continue")
        see(By.res("Passphrase or recovery key")).text = "wrong"
        tap("Connect")
        see(By.res("error"))
        see(By.res("Passphrase or recovery key")).text = "correct horse battery"
        tap("Connect")
        see(By.text("Also when you are away from home?"))
        tap("How does this work?")
        see(By.textStartsWith("At home your devices find each other"))
        picture("away_page")
        press("Back")
        tap("Only at Home")
        tap("Close")
        tap("From the computer")
        says("Hello, phone")
        press("Preview")
        see(By.desc("A picture"))
        press("Edit")
        press("Back")
        see(By.textStartsWith("Up to date"))
        newNote("From the phone")
        type("Hello, computer")
        press("Back")
        see(By.textStartsWith("Changes to send"))
        see(By.textStartsWith("Up to date"))
    }

    /** As after an update of a connected app, or when Android takes the permission back. */
    @Test
    fun isBlocked() {
        see(By.text(Pattern.compile("Not connected|Changes to send")), 60)
        picture("home_blocked")
        tap("Allow Access")
        tap(ALLOW)
        see(By.textStartsWith("Up to date"), 30)
        gone(By.text("Allow Access"))
    }

    /** A change of the computer comes while the note is open. */
    @Test
    fun b_hears() {
        tap("From the phone")
        says("Hello, computer")
        device.executeShellCommand("touch $FOLDER/listening")
        until("the change comes", 30) { "Hello again" in editor.text }
    }

    /** The computer deletes the note while it is open, and the phone brings it back. */
    @Test
    fun b_restores() {
        tap("From the phone")
        says("Hello again")
        device.executeShellCommand("touch $FOLDER/reading")
        see(By.textContains("It is in the trash"), 30)
        picture("deleted_elsewhere")
        tap("Restore")
        see(By.text("From the phone"))
        gone(By.textContains("It is in the trash"))
        see(By.textStartsWith("Up to date"), 30)
    }

    /** Pulling a list down synchronizes. */
    @Test
    fun b_pulls() {
        for ((name, list) in listOf("Home" to "home", "Notes" to "notes", "TaskLists" to "tasks")) {
            place(name)
            see(By.res(list))
            // Slowly, as a quick one is over before it is seen.
            val area = see(By.res(list)).visibleBounds
            device.swipe(area.centerX(), area.top + 20, area.centerX(), area.bottom - 20, 60)
            see(By.res("pulling"))
            if (name == "Home") picture("pulling")
            gone(By.res("pulling"))
        }
        place("Home")
        see(By.textStartsWith("Up to date"))
    }

    /** The phone and the computer are there, and the phone gets another name. */
    @Test
    fun b_namesDevices() {
        press("Settings")
        see(By.scrollable(true)).scrollUntil(Direction.DOWN, Until.hasObject(By.text("Devices")))
        tap("Devices")
        see(By.text("Linux · In use lately"))
        picture("devices")
        tap("Android · This device")
        see(FIELD).text = "Pocket"
        tap("Rename")
        see(By.text("Pocket"))
        tap("Away from home")
        see(By.text("Now: Only at home."))
        picture("away")
        tap("Only at Home")
        see(By.text("Pocket"))
        press("Back")
        press("Back")
    }

    /** The phone makes a code, and another device leaves with a question. */
    @Test
    fun b_removesADevice() {
        press("Settings")
        see(By.scrollable(true)).scrollUntil(Direction.DOWN, Until.hasObject(By.text("Devices")))
        tap("Devices")
        see(By.text("Linux · In use lately"))
        tap("Add Another Device")
        see(By.res("code"), 20)
        picture("device_code")
        press("Back")
        // Nothing can be changed until the list is there.
        see(By.text("Up to date"))
        tap("Remove...")
        see(By.textContains("It stops receiving your notes"))
        picture("device_remove")
        tap("Cancel")
        tap("Remove...")
        tap("Remove")
        gone(By.text("Linux · In use lately"))
        press("Back")
        press("Back")
    }

    /** The server is not there, and Android ends the app before it is again. */
    @Test
    fun c_leavesWithoutNetwork() {
        newNote("Alone")
        type("Written alone")
        press("Back")
        // Once it failed, the state says what it means.
        val safe = By.textContains("Your notes are safe on this device.")
        until("it says what is wrong", 60) {
            tap("Changes to send")
            device.wait(Until.hasObject(safe), 2000)
        }
        picture("not_connected")
        device.pressBack()
        gone(safe)
        device.pressHome()
        Thread.sleep(1000)
        // Ends the process, but not what it left to do. Android does not while it looks for the
        // server.
        until("the app is gone") {
            device.executeShellCommand("am kill $APP")
            device.executeShellCommand("pidof $APP").isBlank()
        }
    }

    private companion object {
        val ALLOW: BySelector =
            By.res("com.android.permissioncontroller", "permission_allow_button")
        val REFUSE: BySelector =
            By.res("com.android.permissioncontroller", "permission_deny_button")
    }
}
