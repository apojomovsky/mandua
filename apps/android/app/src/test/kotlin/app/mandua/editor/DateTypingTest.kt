package app.mandua.editor

import app.mandua.RealCore
import app.mandua.core.Notebook
import java.time.LocalDate
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test

/** Which words become a date while they are typed. */
class DateTypingTest : RealCore() {
    private val tomorrow = LocalDate.now().plusDays(1).toString()

    private fun typed(text: String, test: (DateTyping, Notebook) -> Unit) =
        notebook().use {
            val typing = DateTyping(it::typedDate)
            typing.type(text.length)
            test(typing, it)
        }

    @Test
    fun `words at the end of a task are a date`() {
        val text = "- [ ] Rent tomorrow 9pm"
        typed(text) { typing, _ ->
            val date = typing.pending(text)!!
            assertEquals("tomorrow 9pm", text.substring(date.begin, date.end))
            assertEquals("Tomorrow, 21:00", date.label)
            assertEquals("due:$tomorrow at:21:00", date.edit.text)
        }
        typed("Rent tomorrow") { typing, _ -> assertNull(typing.pending("Rent tomorrow")) }
    }

    @Test
    fun `what was there or pasted is left alone`() =
        notebook().use {
            val typing = DateTyping(it::typedDate)
            assertNull(typing.pending("- [ ] Rent tomorrow"))
            // Typed before the words, which were there.
            typing.type(8)
            assertNull(typing.pending("- [ ] Rent tomorrow"))
        }

    @Test
    fun `the place follows other changes`() {
        typed("- [ ] Rent tomorrow") { typing, _ ->
            typing.follow(0, 0, 4)
            assertNotNull(typing.pending("abc\n- [ ] Rent tomorrow"))
            typing.follow(0, 4, 0)
            assertNotNull(typing.pending("- [ ] Rent tomorrow"))
        }
    }

    @Test
    fun `words that were brought back stay`() {
        val text = "- [ ] Rent tomorrow"
        typed(text) { typing, _ ->
            typing.convert(text, typing.pending(text)!!)
            assertNull(typing.pending(text))
            typing.undo(text)
            typing.type(text.length)
            assertNull(typing.pending(text))
            // Others do not.
            typing.type(text.length)
            assertNotNull(typing.pending("- [ ] Mend tomorrow"))
        }
    }
}
