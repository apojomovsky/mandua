package app.mandua.screens

import android.os.SystemClock
import android.view.KeyEvent
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isFocused
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Test
import org.robolectric.annotation.Config

/** With a keyboard connected to a tablet. */
@Config(qualifiers = "w1280dp-h800dp-land-xhdpi")
class KeysTest : Screen() {
    private fun key(code: Int, meta: Int = 0) {
        rule.waitForIdle()
        rule.runOnUiThread {
            val now = SystemClock.uptimeMillis()
            for (action in listOf(KeyEvent.ACTION_DOWN, KeyEvent.ACTION_UP)) {
                rule.activity.dispatchKeyEvent(KeyEvent(now, now, action, code, 0, meta))
            }
        }
        rule.waitForIdle()
    }

    private fun ctrl(code: Int, more: Int = 0) = key(code, CTRL or more)

    private fun tasks() =
        // The hidden folders come and go while the app works, which a walk does not stand.
        File(rule.activity.filesDir, "notes")
            .listFiles { file -> !file.name.startsWith(".") }
            .orEmpty()
            .asSequence()
            .flatMap { it.walk() }
            .filter { it.extension == "md" }
            .joinToString("") { it.readText() }

    @Test
    fun `the keys of the desktop work in the list and in a note`() {
        ctrl(KeyEvent.KEYCODE_N)
        write(field, "Garden")
        tap("Create")
        until("the keyboard is for the note") { editor.isFocused }
        type("Sow")
        rule.runOnUiThread { editor.setSelection(editor.length() - 3, editor.length()) }
        ctrl(KeyEvent.KEYCODE_T)
        key(KeyEvent.KEYCODE_B)
        says("**Sow**")
        ctrl(KeyEvent.KEYCODE_Z)
        until("it is as before") { "*" !in editor.text.toString() }
        see(tagged("notes"))
        ctrl(KeyEvent.KEYCODE_B)
        gone(tagged("notes"))
        ctrl(KeyEvent.KEYCODE_B)
        see(tagged("notes"))
        key(KeyEvent.KEYCODE_F2)
        see(field)
        tap("Cancel")
        ctrl(KeyEvent.KEYCODE_P)
        gone(tagged("editor"))
        ctrl(KeyEvent.KEYCODE_P)
        says("Sow")
        key(KeyEvent.KEYCODE_MOVE_HOME, ALT)
        see(tagged("home"))
    }

    @Test
    fun `tab moves an item, and is left alone elsewhere`() {
        newNote("Garden")
        type("- one\ntwo")
        key(KeyEvent.KEYCODE_TAB)
        until("it moved: <${editor.text}>") { "\n- one\n- two" !in editor.text.toString() }
        key(KeyEvent.KEYCODE_TAB, SHIFT)
        says("- one\n- two")
    }

    @Test
    fun `tasks are moved through, ticked and dated with keys`() {
        key(KeyEvent.KEYCODE_N, ALT)
        write(field, "Pay rent today")
        tap("Add")
        until("there is a task") { "Pay rent" in tasks() }
        ctrl(KeyEvent.KEYCODE_G)
        see(isFocused() and hasText("Pay rent"))
        key(KeyEvent.KEYCODE_SPACE)
        until("it is ticked") { "- [x]" in tasks() }
        ctrl(KeyEvent.KEYCODE_Z)
        until("it is not") { "- [ ]" in tasks() }
        ctrl(KeyEvent.KEYCODE_E)
        text("Tomorrow")
    }

    @Test
    fun `a key that is for nobody stays with the text`() {
        newNote("Garden")
        assertFalse(
            rule.runOnUiThread<Boolean> {
                rule.activity.dispatchKeyEvent(KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_F9))
            }
        )
        assertEquals(1, rule.onAllNodes(tagged("editor")).fetchSemanticsNodes().size)
    }

    private companion object {
        const val CTRL = KeyEvent.META_CTRL_ON or KeyEvent.META_CTRL_LEFT_ON
        const val ALT = KeyEvent.META_ALT_ON or KeyEvent.META_ALT_LEFT_ON
        const val SHIFT = KeyEvent.META_SHIFT_ON or KeyEvent.META_SHIFT_LEFT_ON
    }
}
