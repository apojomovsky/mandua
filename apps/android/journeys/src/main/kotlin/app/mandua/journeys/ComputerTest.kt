package app.mandua.journeys

import android.content.Intent
import android.net.Uri
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.uiautomator.By
import org.junit.Test
import org.junit.runner.RunWith

/** A phone and a computer, with nothing else. `on_phone.sh` types the number there. */
@RunWith(AndroidJUnit4::class)
class ComputerTest : Phone() {
    @Test
    fun connects() {
        newNote("From the phone")
        type("Hello, computer")
        press("Back")
        // As the camera does when its link is touched.
        instrumentation.context.startActivity(
            Intent(Intent.ACTION_VIEW, Uri.parse(argument("link")))
                .setPackage(APP)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        )
        see(By.text("Is this your computer?"))
        tap("Yes, Connect")
        see(By.text("Send the notes of this phone too?"))
        tap("Send My Notes")
        val number = see(By.res("number")).text
        see(By.textStartsWith("Waiting for the number"))
        device.executeShellCommand("cp /dev/null $FOLDER/number-$number")
        see(By.text("You are connected"), 30)
        tap("Close")
        tap("From the computer")
        says("Hello, phone")
        press("Back")
        see(By.textStartsWith("Up to date"), 30)
    }
}
