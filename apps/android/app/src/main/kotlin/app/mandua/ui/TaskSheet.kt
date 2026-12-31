package app.mandua.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Checkbox
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.SheetValue
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTagsAsResourceId
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LifecycleEventEffect
import app.mandua.Command
import app.mandua.core.DueRow
import app.mandua.core.Notebook
import app.mandua.core.TaskFields
import app.mandua.core.TaskForm
import app.mandua.core.tr
import kotlinx.coroutines.launch

/**
 * Shows a task from below, with its note and its steps, to change them there. Each part is written
 * when the keyboard leaves it, and all of them on closing it.
 *
 * @param at its row.
 */
@OptIn(ExperimentalMaterial3Api::class, ExperimentalComposeUiApi::class)
@Composable
fun TaskSheet(actions: Actions, at: Int, row: DueRow, onDone: () -> Unit) {
    val scope = rememberCoroutineScope()
    val sheet =
        rememberBottomSheetState(
            SheetValue.Hidden,
            enabledValues = setOf(SheetValue.Hidden, SheetValue.Expanded),
        )
    var task by remember { mutableStateOf<TaskForm.Task?>(null) }
    var typed by remember { mutableStateOf<TaskFields?>(null) }
    var dating by remember { mutableStateOf(false) }

    // Whether all that was typed is written.
    suspend fun step(work: Notebook.() -> TaskForm): Boolean {
        val before = typed
        val form = actions.model.askTask(work) ?: return false
        val now = form.task
        if (now == null) {
            var told = tr("That task is not there any more")
            if (form.lost.isNotEmpty()) {
                actions.copy(form.lost)
                told = tr("That task is not there any more. What you wrote can be pasted")
            }
            actions.model.say(told)
            onDone()
            return false
        }
        task = now
        // What was typed meanwhile stays, and is written next.
        if (typed == before) typed = now.fields
        return now.question.isEmpty()
    }
    suspend fun write() = typed.let { it == null || step { writeForm(it) } }
    fun save() {
        val now = task ?: return
        if (typed != now.fields) scope.launch { write() }
    }

    LaunchedEffect(Unit) { step { openForm(at, row) } }
    // Another app may take its place, for good.
    LifecycleEventEffect(Lifecycle.Event.ON_PAUSE) { save() }

    ModalBottomSheet(
        onDismissRequest = {
            // It comes back if there is something to choose.
            scope.launch { if (write()) onDone() else if (task != null) sheet.show() }
        },
        sheetState = sheet,
        containerColor = LocalColours.current.raised.shown,
        contentColor = LocalColours.current.text.shown,
    ) {
        val now = task ?: return@ModalBottomSheet
        val fields = typed ?: return@ModalBottomSheet
        val free = now.question.isEmpty()
        Column(
            // A sheet is a window of its own.
            Modifier.semantics { testTagsAsResourceId = true }
                .imePadding()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 20.dp)
                .padding(bottom = 16.dp),
            Arrangement.spacedBy(8.dp),
        ) {
            if (!free) {
                Text(now.question, Modifier.testTag("question"))
                Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                    Button({ scope.launch { step { chooseText(mine = true) } } }) {
                        Text(tr("Keep Mine"))
                    }
                    TextButton({ scope.launch { step { chooseText(mine = false) } } }) {
                        Text(tr("Use the Other"))
                    }
                }
            }
            Part(fields.text, tr("Text of the task"), "taskText", free, ::save) {
                typed = fields.copy(text = it)
            }
            Part(fields.note, tr("Note"), "taskNote", free, ::save, lines = true) {
                typed = fields.copy(note = it)
            }
            for ((i, one) in now.steps.withIndex()) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Checkbox(
                        one.done,
                        { scope.launch { step { tickStep(fields, i) } } },
                        Modifier.semantics { contentDescription = one.text },
                        enabled = free,
                    )
                    Part(
                        fields.steps.getOrElse(i) { one.text },
                        tr("Step {0}", i + 1),
                        "step$i",
                        free,
                        ::save,
                        Modifier.weight(1f),
                    ) { text ->
                        typed =
                            fields.copy(
                                steps =
                                    fields.steps.mapIndexed { k, old -> if (k == i) text else old }
                            )
                    }
                    if (one.date.isNotEmpty()) {
                        Text(
                            one.date,
                            Modifier.padding(start = 8.dp),
                            style = MaterialTheme.typography.bodySmall,
                            color = LocalColours.current.muted.shown,
                        )
                    }
                }
            }
            Part(fields.add, tr("Add a step..."), "addStep", free, ::save, next = false) {
                typed = fields.copy(add = it)
            }
            if (now.more) {
                Text(
                    tr("There is more below it. Open its note to see it."),
                    style = MaterialTheme.typography.bodySmall,
                    color = LocalColours.current.muted.shown,
                )
            }
            Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) {
                TextButton(
                    { scope.launch { if (write()) dating = true } },
                    Modifier.testTag("taskDate"),
                    enabled = free,
                ) {
                    Text(now.`when`.ifEmpty { Command.SetDate.title })
                }
                TextButton(
                    {
                        scope.launch {
                            if (!write()) return@launch
                            val here = task ?: return@launch
                            onDone()
                            actions.showNote(
                                actions.model.openTask(
                                    row.copy(id = here.id, source = here.source, line = here.line)
                                )
                            )
                        }
                    },
                    enabled = free,
                ) {
                    Text(tr("Open Note"))
                }
            }
        }
        if (dating) {
            DateSheet(actions, now.date, { dating = false }) { due ->
                scope.launch { step { moveForm(due) } }
            }
        }
    }
}

/** A field of the task. */
@Composable
private fun Part(
    text: String,
    name: String,
    tag: String,
    enabled: Boolean,
    onLeave: () -> Unit,
    modifier: Modifier = Modifier,
    lines: Boolean = false,
    next: Boolean = true,
    onText: (String) -> Unit,
) {
    var focused by remember { mutableStateOf(false) }
    OutlinedTextField(
        text,
        onText,
        modifier.fillMaxWidth().testTag(tag).onFocusChanged {
            if (focused && !it.isFocused) onLeave()
            focused = it.isFocused
        },
        enabled = enabled,
        label = { Text(name) },
        singleLine = !lines,
        keyboardOptions =
            KeyboardOptions(
                capitalization = KeyboardCapitalization.Sentences,
                imeAction =
                    if (lines) ImeAction.Default else if (next) ImeAction.Next else ImeAction.Done,
            ),
        // The keyboard stays, for another step.
        keyboardActions = if (next) KeyboardActions() else KeyboardActions(onDone = { onLeave() }),
    )
}
