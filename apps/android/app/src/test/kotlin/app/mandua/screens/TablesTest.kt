package app.mandua.screens

import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasText
import app.mandua.MainApplication
import java.io.File
import org.junit.Assert.assertTrue
import org.junit.Test

class TablesTest : Screen() {
    private val cell = tagged("cell")

    private fun at(row: Int, column: Int) = tagged("cell $row $column")

    private fun fill(text: String) {
        write(cell, text)
        until("the cell has it") { there(hasText(text)) }
    }

    @Test
    fun `a table is made, changed and undone`() {
        newNote("Trip")
        type("Plans")
        press("Table")
        text("3 columns, 1 row")
        fill("Day")
        send(cell)
        see(hasText("Name of column 2"))
        fill("Cost")
        tap("Column...")
        tap("Text to the Right")
        tap(at(0, 2))
        see(hasText("Name of column 3"))
        tap("Column...")
        tap("Delete Column")
        text("2 columns, 1 row")
        tap(at(1, 0))
        see(hasText("Day, row 1"))
        fill("Monday")
        send(cell)
        see(hasText("Cost, row 1"))
        fill("**12**")
        picture("tableForm")
        tap("Save Table")
        gone(cell)
        says("Plans\n\n| Day    |   Cost |\n| ------ | -----: |\n| Monday | **12** |")
        picture("tableSaved")

        // With the cursor in it, the same button opens it.
        rule.runOnUiThread { editor.setSelection(editor.text!!.indexOf("Monday")) }
        press("Table")
        see(hasText("Day, row 1"))
        fill("Sunday")
        tap("Row...")
        tap("Add Below")
        text("2 columns, 2 rows")
        press("Undo")
        text("2 columns, 1 row")
        // Leaving asks, and saving is one step.
        back()
        text("Save the changes to the table?")
        tap("Go Back")
        back()
        rule.onNode(hasText("Discard")).assertExists()
        tap("Discard")
        gone(cell)
        says("| Monday | **12** |")
        press("Undo")
        until("the table is undone") { "|" !in editor.text!! }
    }

    @Test
    fun `the form goes on after Android closes the app`() {
        newNote("Trip")
        press("Table")
        see(cell)
        fill("Day")
        rule.activityRule.scenario.recreate()
        see(hasContentDescription("Name of column 1"))
        text("Day")
        tap("Save Table")
        gone(cell)
        says("| Day |")
    }

    @Test
    fun `a table is not lost with its note`() {
        newNote("Trip")
        press("Table")
        see(cell)
        fill("Day")
        val note = File(rule.activity.filesDir, "notes/Trip.md")
        val model = (rule.activity.application as MainApplication).model
        assertTrue(note.delete())
        rule.runOnUiThread { model.resume() }
        until("the note closes") { model.note.value == null }
        text("Day")
        tap("Save Table")
        gone(cell)
        until("the note is back") { note.isFile }
        assertTrue(note.readText().startsWith("| Day |"))
    }
}
