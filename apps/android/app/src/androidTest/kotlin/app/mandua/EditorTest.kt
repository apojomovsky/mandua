package app.mandua

import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.SystemClock
import android.view.KeyEvent
import android.view.MotionEvent
import android.widget.FrameLayout
import android.widget.ScrollView
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import app.mandua.core.Block
import app.mandua.core.Ink
import app.mandua.core.Inset
import app.mandua.core.TextEdit
import app.mandua.editor.CodeLines
import app.mandua.editor.EditorHost
import app.mandua.editor.NoteEditor
import app.mandua.editor.Picture
import app.mandua.editor.Style
import app.mandua.editor.TableDrawing
import app.mandua.editor.TextLook
import app.mandua.ui.FontFiles
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/** The text field of the app, by itself, with the real core. */
@RunWith(AndroidJUnit4::class)
class EditorTest : EditorHost {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private lateinit var scenario: ActivityScenario<MainActivity>
    private lateinit var editor: NoteEditor
    private val edits = mutableListOf<String>()
    private var problem = ""
    private lateinit var style: Style

    override fun onEdit(text: String) {
        edits += text
    }

    override fun onCursor() = Unit

    // The same one each time, as the app does.
    private val pictures = mutableMapOf<String, Picture>()

    override fun picture(inset: Inset, width: Int) =
        pictures.getOrPut(inset.source) {
            if (inset.kind == Inset.Kind.Table) {
                Picture(
                    null,
                    table = TableDrawing(Block.of(inset.source), style, editor.textSize, width),
                )
            } else {
                Picture(Bitmap.createBitmap(300, HEIGHT, Bitmap.Config.ARGB_8888), problem)
            }
        }

    override fun onDiagram(source: String) = Unit

    override fun newLine(text: String, cursor: Int): TextEdit? {
        val context = instrumentation.targetContext.applicationContext
        return (context as MainApplication).model.newLine(text, cursor)
    }

    override fun eraseMark(text: String, cursor: Int) =
        (instrumentation.targetContext.applicationContext as MainApplication)
            .model
            .eraseMark(text, cursor)

    override fun typedDate(text: String, at: Int) =
        (instrumentation.targetContext.applicationContext as MainApplication)
            .model
            .typedDate(text, at)

    override fun tick(text: String, at: Int) =
        (instrumentation.targetContext.applicationContext as MainApplication).model.tickAt(text, at)

    private var asked = 0

    override fun onDate() {
        ++asked
    }

    @Before
    fun openEditor() {
        scenario = ActivityScenario.launch(MainActivity::class.java)
        scenario.onActivity {
            editor = NoteEditor(it, this)
            val scroller = ScrollView(it)
            scroller.addView(editor)
            // Something else that can have the focus.
            val under = FrameLayout(it)
            under.isFocusableInTouchMode = true
            under.addView(scroller)
            // As the text is white.
            under.setBackgroundColor(0xFF shl 24)
            it.setContentView(under)
            val black = 0xFF shl 24
            style =
                Style(
                    -1,
                    -1,
                    -1,
                    -1,
                    -1,
                    -1,
                    -1,
                    -1,
                    emptyMap(),
                    black,
                    black,
                    0x55555555,
                    FontFiles.family(it.assets, "Inter"),
                    FontFiles.family(it.assets, "JetBrainsMono"),
                    it.resources.displayMetrics.density,
                )
            editor.apply(
                style,
                live = true,
            )
        }
        settle()
        // Before that, keys go nowhere, and a phone that has just started takes a while.
        val end = SystemClock.uptimeMillis() + 15_000
        while (!editor.hasWindowFocus() && SystemClock.uptimeMillis() < end) settle()
        assertTrue("The editor cannot get keys", editor.hasWindowFocus())
    }

    @After fun close() = scenario.close()

    private fun settle() = repeat(3) { instrumentation.waitForIdleSync() }

    private fun on(work: () -> Unit) {
        instrumentation.runOnMainSync(work)
        settle()
    }

    private fun load(text: String, cursor: Int? = null) {
        on {
            editor.load(text, cursor ?: 0, readOnly = false)
            if (cursor != null) editor.requestFocus() else editor.clearFocus()
            editor.setSelection(cursor ?: 0)
        }
        edits.clear()
    }

    private fun press(key: Int) {
        instrumentation.sendKeyDownUpSync(key)
        settle()
    }

    private fun x(at: Int) = editor.layout.getPrimaryHorizontal(at)

    private fun lineHeight(at: Int): Int {
        val line = editor.layout.getLineForOffset(at)
        return editor.layout.getLineBottom(line) - editor.layout.getLineTop(line)
    }

    @Test
    fun symbolsTakeNoRoomAwayFromTheCursor() {
        load("a **b**\nother", cursor = 9)
        assertEquals(x(2), x(4), 0.5f)
        on { editor.setSelection(0) }
        assertTrue(x(4) > x(2) + 5)
        assertEquals("a **b**\nother", editor.contents)
    }

    @Test
    fun aSymbolIsDrawnOnce() {
        load("- [x] a\n- b\n> c")
        // As wide as it is, and not once for each part of its source.
        assertTrue(x(6) - x(0) < editor.textSize * 1.5)
        assertTrue(x(10) - x(8) < editor.textSize)
        assertTrue(x(14) - x(12) < editor.textSize)
    }

    @Test
    fun aProgramHasOneBackgroundAndManyColours() {
        val text = "a\n\n```py\nif 1:\n  'b'\n```\nc"
        load(text)
        val shown = editor.text!!
        val block = shown.getSpans(0, shown.length, CodeLines::class.java).single()
        assertEquals(text.indexOf("```py"), shown.getSpanStart(block))
        // With the marks of both ends.
        assertEquals(text.lastIndexOf("```") + 3, shown.getSpanEnd(block))
        val ink = { at: Int -> shown.getSpans(at, at + 1, TextLook::class.java).single().ink }
        assertEquals(Ink.Keyword, ink(text.indexOf("if")))
        assertEquals(Ink.Number, ink(text.indexOf("1")))
        assertEquals(Ink.Text, ink(text.indexOf("'b'")))
        assertEquals(Ink.Plain, ink(text.indexOf(":")))
    }

    @Test
    fun headingsAreLarger() {
        load("# a\nb")
        assertTrue(lineHeight(2) > lineHeight(4) * 1.2)
    }

    @Test
    fun aPictureIsInPlaceOfItsLines() {
        load(DIAGRAM)
        assertTrue(lineHeight(DIAGRAM.indexOf("```")) in HEIGHT..HEIGHT + 60)
        assertEquals(0, lineHeight(DIAGRAM.indexOf("flowchart")))
        assertEquals(0, lineHeight(DIAGRAM.lastIndexOf("```")))
        assertTrue(lineHeight(DIAGRAM.indexOf("after")) in 10..HEIGHT / 2)
    }

    @Test
    fun itsLinesShowWithTheCursorAndThePictureGoesBelow() {
        val inside = DIAGRAM.indexOf("flowchart")
        load(DIAGRAM, cursor = inside)
        assertTrue(lineHeight(DIAGRAM.indexOf("```")) in 10..HEIGHT / 2)
        assertTrue(lineHeight(inside) in 10..HEIGHT / 2)
        assertTrue(lineHeight(DIAGRAM.lastIndexOf("```")) > HEIGHT)
        on { editor.setSelection(0) }
        assertEquals(0, lineHeight(inside))
    }

    /** How many dots of the screen are not as the editor would be if it were all drawn now. */
    private fun outOfPlace(): Int {
        SystemClock.sleep(300)
        val screen =
            instrumentation.uiAutomation.takeScreenshot().copy(Bitmap.Config.ARGB_8888, false)
        val scroller = editor.parent as ScrollView
        val place = IntArray(2)
        lateinit var fresh: Bitmap
        on {
            scroller.getLocationOnScreen(place)
            val root = editor.rootView
            fresh = Bitmap.createBitmap(root.width, root.height, Bitmap.Config.ARGB_8888)
            root.draw(Canvas(fresh))
        }
        var different = 0
        var written = 0
        // Not at the edges, where the system has its own.
        for (y in place[1] + editor.paddingTop + 80 until place[1] + scroller.height * 3 / 4) {
            for (x in place[0] + 40 until place[0] + scroller.width - 40) {
                val had = screen.getPixel(x, y)
                val wanted = fresh.getPixel(x, y)
                if ((wanted and 0xFF) > 128) ++written
                if (kotlin.math.abs((had and 0xFF) - (wanted and 0xFF)) > 128) ++different
            }
        }
        assertTrue("Nothing is written", written > 1000)
        return different
    }

    @Test
    fun whatFollowsAPictureMovesWithIt() {
        val lines = "flowchart LR\n  A --> B\n  B --> C\n  B --> D"
        // Android keeps what it drew in pieces of some hundreds of letters.
        val words = "after it there is more to read than fits in a line\n\n".repeat(12)
        val text = "- [x] one\n- [ ] two\n\n```mermaid\n$lines\n```\n\n${words}last"
        load(text, cursor = text.length)
        on { editor.isCursorVisible = false }
        val seen = mutableListOf(outOfPlace())
        for (at in listOf("mermaid", "last", "B --> D", "one", "flowchart", "after")) {
            on { editor.setSelection(text.indexOf(at)) }
            seen += outOfPlace()
        }
        assertTrue("Dots out of place: $seen", seen.all { it < 100 })
    }

    private fun tap(x: Float, y: Float) {
        val place = IntArray(2)
        on { editor.getLocationOnScreen(place) }
        val now = SystemClock.uptimeMillis()
        for ((action, at) in
            listOf(MotionEvent.ACTION_DOWN to now, MotionEvent.ACTION_UP to now + 50)) {
            instrumentation.sendPointerSync(
                MotionEvent.obtain(now, at, action, place[0] + x, place[1] + y, 0)
            )
        }
        settle()
    }

    @Test
    fun aTapOnACellWritesInIt() {
        load(TABLE)
        val first = TABLE.indexOf("| Day")
        assertTrue(lineHeight(first) > editor.textSize * 3)
        assertEquals(0, lineHeight(TABLE.indexOf("| Mon")))
        // The last cell is empty.
        val line = editor.layout.getLineForOffset(first)
        val drawn = picture(app.mandua.core.Look.of(TABLE).insets.single(), editor.width).table!!
        tap(drawn.width - 20f, editor.layout.getLineBottom(line) - 30f)
        assertTrue(editor.isFocused)
        press(KeyEvent.KEYCODE_7)
        assertEquals(TABLE.replace("| [[Ana]] |  |", "| [[Ana]] | 7 |"), editor.contents)
        // The cursor is inside, so the lines show with the table below.
        assertTrue(lineHeight(editor.contents.indexOf("| Day")) in 10..200)
    }

    @Test
    fun aDateIsALabelThatCanBeTapped() {
        // Away from the top, which the system has.
        val text = "a\n\n\n\n- [ ] Rent due:2020-01-01 at:21:00\nother"
        load(text, cursor = text.length)
        val begin = text.indexOf("due")
        val end = text.indexOf("\nother")
        val wide = x(end) - x(begin)
        assertTrue(wide > editor.textSize * 3)
        tap(editor.paddingLeft + x(begin) + wide / 2, editor.yOf(begin) + editor.textSize * 0.7f)
        assertEquals(1, asked)
        assertEquals(end, editor.selectionStart)
        // With the cursor in its words they show.
        on { editor.setSelection(begin + 2) }
        assertTrue(x(end) - x(begin) > wide || editor.layout.getLineForOffset(end) > 0)
        assertEquals(text, editor.contents)
    }

    /** The cursor is often far away, such as at the end of a list that was just written. */
    @Test
    fun tickingStaysInPlace() {
        val list = (1..200).joinToString("\n") { "- [ ] item $it" }
        for (repeats in listOf(false, true)) {
            val text =
                if (repeats) list.replace("item 8\n", "item 8 due:2026-01-01 every:day\n") else list
            load(text, text.length)
            val scroller = editor.parent as ScrollView
            on { scroller.scrollTo(0, 0) }
            SystemClock.sleep(300)
            assertEquals(0, scroller.scrollY)
            val at = text.indexOf("- [ ] item 8")
            tap(x(at) + editor.paddingLeft + 5, editor.yOf(at) + lineHeight(at) / 2f)
            SystemClock.sleep(500)
            settle()
            assertEquals(1, edits.size)
            assertEquals("The page moved", 0, scroller.scrollY)
            // Writing goes on where the cursor is, and that has to be seen.
            press(KeyEvent.KEYCODE_X)
            SystemClock.sleep(300)
            assertTrue("The cursor is out of sight", scroller.scrollY > 0)
        }
    }

    private fun type(text: String) {
        instrumentation.sendStringSync(text)
        settle()
    }

    @Test
    fun typedWordsBecomeADateAndComeBackForGood() {
        val tomorrow = java.time.LocalDate.now().plusDays(1)
        load("- [ ] Rent", cursor = 10)
        type(" tomorrow")
        assertEquals("- [ ] Rent tomorrow", editor.contents)
        assertEquals("tomorrow", editor.contents.substring(editor.typed!!.begin))
        press(KeyEvent.KEYCODE_ENTER)
        assertEquals("- [ ] Rent due:$tomorrow\n- [ ] ", editor.contents)
        assertEquals(editor.contents.length, editor.selectionStart)
        on { editor.undo() }
        assertEquals("- [ ] Rent tomorrow\n- [ ] ", editor.contents)
        on { editor.setSelection(3) }
        on { editor.setSelection(editor.contents.length) }
        assertEquals("- [ ] Rent tomorrow\n- [ ] ", editor.contents)
    }

    @Test
    fun leavingTheTextFinishesADate() {
        val today = java.time.LocalDate.now()
        load("- [ ] Rent\n- [ ] b tomorrow", cursor = 10)
        type(" today")
        on { editor.clearFocus() }
        assertEquals("- [ ] Rent due:$today\n- [ ] b tomorrow", editor.contents)
    }

    @Test
    fun whatIsWrongIsToldBelow() {
        problem = "It is wrong"
        load(DIAGRAM)
        assertTrue(lineHeight(DIAGRAM.indexOf("flowchart")) > 10)
        assertTrue(lineHeight(DIAGRAM.lastIndexOf("```")) > HEIGHT)
    }

    @Test
    fun typingInALongNoteKeepsTheRestAsItWas() {
        val text = "**x** some words\n".repeat(2000)
        load(text, cursor = 0)
        val end = text.length - 17
        assertEquals(x(end), x(end + 2), 0.5f)
        press(KeyEvent.KEYCODE_A)
        assertEquals(x(end + 1), x(end + 3), 0.5f)
        assertEquals("a$text", edits.last())
    }

    @Test
    fun listsGoOnAndEnd() {
        load("- a", cursor = 3)
        press(KeyEvent.KEYCODE_ENTER)
        assertEquals("- a\n- ", editor.contents)
        assertEquals(6, editor.selectionStart)
        press(KeyEvent.KEYCODE_ENTER)
        // After a blank line, so what comes next is not part of the list.
        assertEquals("- a\n\n", editor.contents)
        assertEquals(5, editor.selectionStart)
    }

    @Test
    fun erasingWhereAnItemBeginsTakesItsMarkAway() {
        for (cursor in listOf(6, 4)) {
            load("- a\n- b", cursor)
            press(KeyEvent.KEYCODE_DEL)
            assertEquals("- a\nb", editor.contents)
            assertEquals(4, editor.selectionStart)
            on { repeat(2) { editor.undo() } }
            assertEquals("- a\n- b", editor.contents)
        }
        load("- a\n- b", cursor = 7)
        press(KeyEvent.KEYCODE_DEL)
        assertEquals("- a\n- ", editor.contents)
    }

    @Test
    fun whatTheEditorAddsIsUndoneToo() {
        load("- a", cursor = 3)
        press(KeyEvent.KEYCODE_ENTER)
        press(KeyEvent.KEYCODE_B)
        on { repeat(4) { editor.undo() } }
        assertEquals("- a", editor.contents)
        on { repeat(4) { editor.redo() } }
        assertEquals("- a\n- b", editor.contents)
    }

    @Test
    fun loadingCannotBeUndone() {
        load("before", cursor = 0)
        press(KeyEvent.KEYCODE_A)
        load("after", cursor = 0)
        on { editor.undo() }
        assertEquals("after", editor.contents)
    }

    @Test
    fun deletingBesideAPictureOnlyGoesIn() {
        val after = DIAGRAM.indexOf("after")
        load(DIAGRAM, cursor = after)
        press(KeyEvent.KEYCODE_DEL)
        assertEquals(DIAGRAM, editor.contents)
        assertEquals(after - 1, editor.selectionStart)
        // Now that its lines show, it is as any other text.
        press(KeyEvent.KEYCODE_DEL)
        assertEquals(DIAGRAM.length - 1, editor.contents.length)
    }

    private companion object {
        const val HEIGHT = 400
        const val TABLE = "a\n\n| Day | Who | Cost |\n|---|---|--:|\n| Mon | [[Ana]] |  |\n\nafter"
        const val DIAGRAM = "before\n\n```mermaid\nflowchart LR\n```\nafter\n"
    }
}
