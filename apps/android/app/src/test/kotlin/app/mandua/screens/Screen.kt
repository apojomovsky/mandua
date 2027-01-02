package app.mandua.screens

import android.graphics.Bitmap
import android.os.Looper
import android.os.SystemClock
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import androidx.compose.ui.graphics.asAndroidBitmap
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.SemanticsNodeInteraction
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasTestTag
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isOn
import androidx.compose.ui.test.isSelected
import androidx.compose.ui.test.junit4.v2.createAndroidComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performImeAction
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.performTouchInput
import app.mandua.MainActivity
import app.mandua.editor.NoteEditor
import java.io.File
import java.time.Duration
import org.junit.Rule
import org.junit.runner.RunWith
import org.junit.runners.model.FrameworkMethod
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import org.robolectric.internal.bytecode.InstrumentationConfiguration

/** Leaves what the C++ library knows to the usual loader, as Java allows only one for it. */
class ScreenRunner(test: Class<*>) : RobolectricTestRunner(test) {
    override fun createClassLoaderConfig(method: FrameworkMethod): InstrumentationConfiguration =
        InstrumentationConfiguration.Builder(super.createClassLoaderConfig(method))
            .doNotAcquireClass("app.mandua.core.Bridge")
            .doNotAcquireClass("app.mandua.core.Bridge\$Listener")
            .doNotAcquireClass("app.mandua.core.CoreException")
            .build()
}

/**
 * The whole app with its real core on this computer, seen and touched as its user does. Each test
 * begins without notes. What needs Android itself, such as its keyboard, is in `journeys`.
 */
@RunWith(ScreenRunner::class)
@Config(sdk = [37], qualifiers = "w411dp-h891dp-xxhdpi")
@GraphicsMode(GraphicsMode.Mode.NATIVE)
abstract class Screen {
    @get:Rule val rule = createAndroidComposeRule<MainActivity>()

    protected val field = hasTestTag("name")
    protected val chosen = isOn() or isSelected()

    protected fun named(name: String) = hasContentDescription(name)

    protected fun tagged(tag: String) = hasTestTag(tag)

    protected fun startingWith(text: String) = hasText(text, substring = true)

    protected fun there(what: SemanticsMatcher) =
        rule.onAllNodes(what).fetchSemanticsNodes(atLeastOneRootRequired = false).isNotEmpty()

    /** Lets the app work, on its other threads too, until something holds. */
    protected fun until(what: String, holds: () -> Boolean) {
        val end = System.currentTimeMillis() + 10_000
        while (true) {
            rule.waitForIdle()
            if (holds()) return
            if (System.currentTimeMillis() > end) throw AssertionError("Never: $what. ${words()}")
            shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(20))
            rule.mainClock.advanceTimeBy(20)
            Thread.sleep(5)
        }
    }

    // What can be read, to understand a failure.
    private fun words() =
        "On the screen: " +
            rule
                .onAllNodes(SemanticsMatcher("anything") { true })
                .fetchSemanticsNodes(atLeastOneRootRequired = false)
                .flatMap { node -> node.config.filter { it.key.name in SAYING }.map { it.value } }
                .distinct()

    protected fun see(what: SemanticsMatcher): SemanticsNodeInteraction {
        until("there is ${what.description}") { there(what) }
        return rule.onAllNodes(what).onFirst()
    }

    protected fun text(text: String) = see(hasText(text))

    protected fun gone(what: SemanticsMatcher) =
        until("${what.description} goes away") { !there(what) }

    protected fun tap(what: SemanticsMatcher) {
        val node = see(what)
        // Where it can be reached, if it is in something that moves.
        runCatching { node.performScrollTo() }
        node.performClick()
    }

    protected fun tap(text: String) = tap(hasText(text))

    protected fun press(name: String) = tap(named(name))

    protected fun hold(text: String) {
        // The title of a note that is being left has the same text as its row.
        see(hasText(text) and SemanticsMatcher.keyIsDefined(SemanticsActions.OnLongClick))
            .performTouchInput {
                longClick()
            }
    }

    protected fun menuOf(name: String, item: String) {
        hold(name)
        tap(item)
    }

    protected fun write(what: SemanticsMatcher, text: String) =
        see(what).performTextReplacement(text)

    protected fun send(what: SemanticsMatcher) = see(what).performImeAction()

    protected fun place(name: String) = tap(tagged("place$name"))

    protected fun back() = rule.runOnUiThread {
        rule.activity.onBackPressedDispatcher.onBackPressed()
    }

    private fun find(view: View): NoteEditor? =
        when (view) {
            is NoteEditor -> view
            is ViewGroup ->
                (0 until view.childCount).firstNotNullOfOrNull { find(view.getChildAt(it)) }
            else -> null
        }

    /** The text of the note, which is a view of Android and not of Compose. */
    protected val editor: NoteEditor
        get() {
            until("a note is open") { find(rule.activity.window.decorView) != null }
            return find(rule.activity.window.decorView)!!
        }

    /** Types as a keyboard on the screen does. */
    protected fun type(text: String) {
        val editor = editor
        val keyboard = rule.runOnUiThread { editor.onCreateInputConnection(EditorInfo()) }!!
        for (letter in text) {
            rule.runOnUiThread { keyboard.commitText(letter.toString(), 1) }
            rule.waitForIdle()
        }
    }

    protected fun enter() = type("\n")

    protected fun says(text: String) =
        until("the note says <$text>, but <${editor.text}>") { text in editor.text.toString() }

    /** With its name from the beginning. */
    protected fun newNote(name: String) {
        place("Notes")
        tap("New Note")
        press("More")
        tap("Rename Note")
        write(field, name)
        tap("Rename")
        // In a wide window the one before is there, with the keyboard, until this one comes.
        until("the keyboard is for the note") {
            editor.isFocused && editor.text!!.startsWith("# ${name.substringAfterLast('/')}")
        }
    }

    /** Touches the note where some of its text is drawn, or a bit to the left of it. */
    protected fun touch(text: String, left: Int = 0) {
        val editor = editor
        rule.runOnUiThread {
            val at = editor.text!!.indexOf(text)
            val layout = editor.layout
            val line = layout.getLineForOffset(at)
            val x = editor.totalPaddingLeft + layout.getPrimaryHorizontal(at) - left
            val y =
                editor.totalPaddingTop + (layout.getLineTop(line) + layout.getLineBottom(line)) / 2f
            val now = SystemClock.uptimeMillis()
            for (what in listOf(MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP)) {
                val event = MotionEvent.obtain(now, now, what, x, y, 0)
                editor.dispatchTouchEvent(event)
                event.recycle()
            }
        }
    }

    /** Leaves a picture for a person to look at. */
    protected fun picture(name: String) {
        rule.waitForIdle()
        val folder = File(System.getProperty("mandua.pictures")!!).apply { mkdirs() }
        File(folder, "$name.png").outputStream().use {
            rule
                .onRoot()
                .captureToImage()
                .asAndroidBitmap()
                .compress(Bitmap.CompressFormat.PNG, 100, it)
        }
    }

    private companion object {
        val SAYING = setOf("Text", "ContentDescription", "EditableText")
    }
}
