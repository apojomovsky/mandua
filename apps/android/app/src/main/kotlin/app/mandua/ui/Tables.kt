package app.mandua.ui

import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.mandua.Model
import app.mandua.core.TableForm
import app.mandua.core.TableStep
import app.mandua.editor.NoteEditor
import java.io.File
import java.io.IOException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/**
 * The form that edits a table. It does not belong to the screen of the note, which goes away if the
 * note is deleted somewhere else. What Android keeps when it closes the app is what was done, and
 * [draft] the note where it began.
 */
@Stable
class Tables(
    private val model: Model,
    private val scope: CoroutineScope,
    private val draft: File,
) {
    @Serializable private data class Work(val note: String, val at: Int, val steps: List<TableStep>)

    private var work: Work? = null

    // One thing after the other, as they were asked for.
    private val order = Mutex()

    /** What to show, or null while no table is being edited. */
    var form by mutableStateOf<TableForm?>(null)
        private set

    /** Changes when the text of the cell is to be read again, and not while typing. */
    var turn by mutableIntStateOf(0)
        private set

    /** Whether something other than typing is on its way. */
    var busy = false
        private set

    /** Set while the text of the note is on the screen. */
    var editor: (() -> NoteEditor?)? = null

    /** Edits the table at a place of the open note, or a new one if there is none. */
    fun open(text: String, at: Int) {
        if (form != null || busy) return
        busy = true
        scope.launch {
            // What was written until now does not depend on this.
            val saved = model.saveAll()
            val note = model.note.value?.id
            if (saved && note != null && keep(text)) begin(Work(note, at, emptyList()), text)
            busy = false
        }
    }

    private suspend fun keep(text: String): Boolean =
        withContext(Dispatchers.IO) {
            try {
                draft.writeText(text)
                true
            } catch (_: IOException) {
                false
            }
        }

    private suspend fun begin(new: Work, text: String) {
        val now = model.askTable { openTable(text, new.at, new.steps) } ?: return
        work = new
        form = now
        ++turn
    }

    /** @return what [restore] takes, or null if no table is being edited. */
    fun save(): String? = work?.let { Json.encodeToString(it) }

    /** Goes on after Android closed the app. */
    fun restore(saved: String) {
        busy = true
        scope.launch {
            val text = withContext(Dispatchers.IO) { runCatching { draft.readText() }.getOrNull() }
            if (text != null) begin(Json.decodeFromString<Work>(saved), text)
            busy = false
        }
    }

    /** The current cell says something else. */
    fun write(text: String) {
        // It would go to another cell.
        if (!busy) step(TableStep("write", text))
    }

    /** Does something other than typing. */
    fun act(kind: String, by: Int = 0) = act(TableStep(kind, by = by))

    fun goTo(row: Int, column: Int) = act(TableStep("go", row = row, column = column))

    private fun act(step: TableStep) {
        if (busy) return
        busy = true
        step(step)
    }

    private fun step(step: TableStep) {
        val now = work ?: return
        // All that is typed in a cell is one step.
        val typing = step.kind == "write" && now.steps.lastOrNull()?.kind == "write"
        work = now.copy(steps = (if (typing) now.steps.dropLast(1) else now.steps) + step)
        scope.launch {
            order.withLock {
                val next = model.askTable { stepTable(listOf(step)) }
                if (next != null && work != null) form = next
                if (step.kind != "write") {
                    busy = false
                    ++turn
                }
            }
        }
    }

    /** Leaves the note as it is. */
    fun discard() {
        work = null
        form = null
        scope.launch(Dispatchers.IO) { draft.delete() }
    }

    /** Writes the table in its note. */
    fun finish() {
        if (busy) return
        busy = true
        scope.launch {
            // After what was typed last.
            order.withLock { if (store()) discard() }
            busy = false
        }
    }

    private suspend fun store(): Boolean {
        val note = work?.note ?: return false
        while (true) {
            val view = editor?.invoke()?.takeIf { model.note.value?.id == note }
            if (view == null) return model.putTable(note)
            val text = view.contents
            val cursor = view.selectionEnd.coerceAtLeast(0)
            val written = model.askTable { writeTable(text, cursor) } ?: return false
            // Another device may have changed it right now.
            if (editor?.invoke() !== view || view.contents != text) continue
            written.edit?.let(view::change)
            if (written.notice.isNotEmpty()) model.say(written.notice)
            return true
        }
    }
}
