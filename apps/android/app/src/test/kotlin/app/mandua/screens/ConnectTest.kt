package app.mandua.screens

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import androidx.compose.ui.test.hasText
import androidx.core.net.toUri
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.robolectric.Shadows.shadowOf

/** Connecting to a computer that is beside the phone. */
class ConnectTest : Screen() {
    // Of a computer that does not exist.
    private val link =
        "https://apojomovsky.github.io/mandua/connect#18004-0G015-K6CSK-6CSK6-CSK6C-SK6CS-K6CSK-76WVK-EDSH4"

    private fun viewing(address: String) =
        Intent(Intent.ACTION_VIEW, address.toUri()).addCategory(Intent.CATEGORY_BROWSABLE)

    private fun scan(address: String) = rule.runOnUiThread {
        InstrumentationRegistry.getInstrumentation()
            .callActivityOnNewIntent(rule.activity, viewing(address))
    }

    @Test
    fun `a code can be typed, and leads to a question`() {
        tap("Connect to My Computer")
        text("Connect to your computer")
        picture("computerCode")
        write(tagged("Code"), "12345")
        tap("Continue")
        see(tagged("error"))
        write(tagged("Code"), link.substringAfter('#').lowercase())
        tap("Continue")
        text("Is this your computer?")
        see(startingWith("10.0.2.2"))
        picture("computerQuestion")
        tap("Back")
        text("Connect to your computer")
        back()
        text("Start Here")
    }

    @Test
    fun `the camera leads to the same question, and to nothing else`() {
        scan(link)
        text("Is this your computer?")
        // It was not asked for anything yet.
        assertTrue(there(hasText("Yes, Connect")))
        back()
        text("Start Here")
        scan(link.dropLast(1))
        text("Connect to your computer")
        see(tagged("error"))
    }

    @Test
    fun `a phone with notes asks before they go to the computer`() {
        shadowOf(rule.activity.application)
            .grantPermissions(Manifest.permission.ACCESS_LOCAL_NETWORK)
        newNote("Diary")
        type("Private")
        scan(link)
        tap("Yes, Connect")
        text("Send the notes of this phone too?")
        assertTrue(there(hasText("Send My Notes")))
        picture("computerSend")
        tap("Back")
        text("Is this your computer?")
    }

    @Test
    fun `only the links of the codes open the app`() {
        val packages = rule.activity.packageManager
        fun opens(address: String) =
            packages
                .queryIntentActivities(viewing(address), PackageManager.MATCH_DEFAULT_ONLY)
                .any { it.activityInfo.packageName == rule.activity.packageName }
        assertTrue(opens(link))
        assertFalse(opens("https://apojomovsky.github.io/mandua/"))
        assertFalse(opens("http://example.org/mandua/connect"))
    }
}
