package app.mandua.journeys

import android.content.Intent
import android.util.Log
import android.view.KeyEvent
import androidx.test.platform.app.InstrumentationRegistry
import androidx.test.uiautomator.By
import androidx.test.uiautomator.BySelector
import androidx.test.uiautomator.StaleObjectException
import androidx.test.uiautomator.UiDevice
import androidx.test.uiautomator.UiObject2
import androidx.test.uiautomator.Until
import java.util.regex.Pattern
import org.junit.Before
import org.junit.Rule
import org.junit.rules.TestWatcher
import org.junit.runner.Description

/** The app through the eyes and fingers of its user. */
open class Phone {
    protected val instrumentation = InstrumentationRegistry.getInstrumentation()
    protected val device: UiDevice = UiDevice.getInstance(instrumentation)

    /** Pictures of the end of each journey, for a person to look at. */
    @get:Rule
    val pictures =
        object : TestWatcher() {
            override fun finished(description: Description) = picture(description.methodName)

            // Pictures of the setup are black, as it does not let itself be captured.
            override fun failed(e: Throwable, description: Description) {
                val texts =
                    device.findObjects(By.pkg(Pattern.compile(".*"))).mapNotNull {
                        runCatching { it.text ?: it.contentDescription }.getOrNull()
                    }
                Log.e("Journey", "On the screen: ${texts.filter { it.isNotBlank() }.distinct()}")
            }
        }

    protected fun picture(name: String) {
        device.executeShellCommand("screencap -p $FOLDER/pictures/$name.png")
    }

    protected fun argument(name: String): String =
        requireNotNull(InstrumentationRegistry.getArguments().getString(name)) { "No $name" }

    @Before
    open fun openApp() {
        close()
        open()
    }

    protected fun close() {
        device.executeShellCommand("am force-stop $APP")
    }

    protected fun open() {
        val context = instrumentation.context
        val intent =
            Intent(Intent.ACTION_MAIN)
                .setClassName(APP, "app.mandua.MainActivity")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        context.startActivity(intent)
        see(By.pkg(APP))
    }

    protected fun see(what: BySelector, seconds: Int = 15): UiObject2 =
        device.wait(Until.findObject(what), seconds * 1000L)
            ?: throw AssertionError("There is no $what on the screen")

    protected fun text(text: String) = see(By.text(text))

    protected fun gone(what: BySelector) {
        if (!device.wait(Until.gone(what), 15_000)) throw AssertionError("$what is still there")
    }

    protected fun tap(what: BySelector) = touch(what) { click() }

    protected fun hold(what: BySelector) = touch(what) { longClick() }

    private fun touch(what: BySelector, how: UiObject2.() -> Unit) {
        // It may move between seeing and touching it.
        repeat(3) {
            try {
                return see(what).how()
            } catch (_: StaleObjectException) {
                device.waitForIdle()
            }
        }
        see(what).how()
    }

    protected fun tap(text: String) = tap(By.text(text))

    protected fun press(name: String) = tap(By.desc(name))

    /** Types with the keys of a keyboard. */
    protected fun type(text: String) = instrumentation.sendStringSync(text)

    protected fun enter() {
        device.pressKeyCode(KeyEvent.KEYCODE_ENTER)
    }

    protected val editor
        get() = see(By.hint("Note"))

    protected fun until(what: String, seconds: Int = 15, holds: () -> Boolean) {
        val end = System.currentTimeMillis() + seconds * 1000
        while (System.currentTimeMillis() < end) {
            try {
                if (holds()) return
            } catch (_: StaleObjectException) {
                // It was replaced by another one.
            }
            Thread.sleep(50)
        }
        throw AssertionError("Never: $what")
    }

    protected fun says(text: String) {
        editor
        val end = System.currentTimeMillis() + 15_000
        var last: String? = null
        while (System.currentTimeMillis() < end) {
            try {
                last = device.findObject(By.hint("Note"))?.text
                if (last != null && text in last) return
            } catch (_: StaleObjectException) {
                // It was replaced by another one.
            }
            Thread.sleep(50)
        }
        throw AssertionError("The note should say <$text>, and says <$last>")
    }

    /** To one of `Home`, `Notes` and `TaskLists`. */
    protected fun place(name: String) = tap(By.res("place$name"))

    /** With its name from the beginning, as *Find* makes them. */
    protected fun newNote(name: String) {
        place("Notes")
        press("Find")
        see(FIELD).text = name
        tap("Create \"$name\"")
        until("the keyboard is for the note") { editor.isFocused }
    }

    companion object {
        const val APP = "io.github.apojomovsky.mandua"
        const val FOLDER = "/data/local/tmp/mandua"
        val FIELD: BySelector = By.clazz("android.widget.EditText")
    }
}
