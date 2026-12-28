package app.mandua.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.Checkbox
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.DueRow
import app.mandua.core.tr

/** What is due in all notes, to act on it. */
@Composable
fun TodayScreen(actions: Actions) {
    val model = actions.model
    val due by model.today.collectAsState()
    var moving by remember { mutableStateOf<Pair<Int, DueRow>?>(null) }
    var text by rememberSaveable { mutableStateOf("") }
    LaunchedEffect(Unit) { model.passTime() }
    Column(Modifier.fillMaxSize()) {
        Bar(Command.Today.title, actions::back) {
            SignButton(R.drawable.icon_undo, Command.Undo.title) { model.undoTask() }
        }
        LazyColumn(Modifier.weight(1f).testTag("tasks")) {
            itemsIndexed(due.rows) { i, row ->
                when (row.kind) {
                    "task" ->
                        TaskRow(
                            row,
                            onTick = { model.tick(i, row) },
                            onMove = { moving = i to row },
                            onOpen = { actions.showNote(model.openTask(row)) },
                        )
                    "fold" -> Fold(row) { model.foldTasks() }
                    "heading" ->
                        Text(
                            row.title,
                            Modifier.padding(start = 20.dp, top = 16.dp, bottom = 4.dp).semantics {
                                heading()
                            },
                            style = MaterialTheme.typography.labelLarge,
                            color =
                                if (i == 0 && due.rows.getOrNull(1)?.overdue == true)
                                    LocalColours.current.warning.shown
                                else MaterialTheme.colorScheme.primary,
                        )
                    else ->
                        Text(
                            row.title,
                            Modifier.padding(horizontal = 20.dp, vertical = 12.dp),
                            color = LocalColours.current.muted.shown,
                        )
                }
            }
        }
        OutlinedTextField(
            text,
            { text = it },
            Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp).testTag("newTask"),
            placeholder = { Text(tr("Add a task")) },
            singleLine = true,
            keyboardOptions =
                KeyboardOptions(
                    capitalization = KeyboardCapitalization.Sentences,
                    imeAction = ImeAction.Done,
                ),
            // The keyboard stays, for another one.
            keyboardActions =
                KeyboardActions(
                    onDone = {
                        if (text.isNotBlank()) model.addTask(text)
                        text = ""
                    }
                ),
        )
    }
    moving?.let { (i, row) ->
        DateSheet(actions, row.date, { moving = null }) { model.move(i, row, it) }
    }
}

@Composable
private fun TaskRow(row: DueRow, onTick: () -> Unit, onMove: () -> Unit, onOpen: () -> Unit) {
    val colours = LocalColours.current
    Row(
        Modifier.fillMaxWidth().heightIn(min = 52.dp).padding(horizontal = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Checkbox(row.done, { onTick() }, Modifier.semantics { contentDescription = row.title })
        Column(Modifier.weight(1f).clickable(onClick = onOpen).padding(vertical = 6.dp)) {
            Text(
                row.title,
                style = MaterialTheme.typography.bodyLarge,
                color = if (row.done) colours.muted.shown else colours.text.shown,
                textDecoration = if (row.done) TextDecoration.LineThrough else null,
                maxLines = 3,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                row.note,
                style = MaterialTheme.typography.bodySmall,
                color = colours.muted.shown,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        if (row.`when`.isEmpty()) {
            SignButton(
                R.drawable.icon_calendar,
                Command.SetDate.title.removeSuffix("..."),
                onClick = onMove,
            )
        } else {
            TextButton(onMove) {
                Text(
                    row.`when`,
                    color = if (row.overdue) colours.overdue.shown else colours.muted.shown,
                )
            }
        }
    }
}

/** Shows or hides the next days. */
@Composable
private fun Fold(row: DueRow, onClick: () -> Unit) {
    val colours = LocalColours.current
    Row(
        Modifier.fillMaxWidth()
            .clickable(onClick = onClick)
            .heightIn(min = 52.dp)
            .padding(horizontal = 20.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Sign(
            if (row.open) R.drawable.icon_down else R.drawable.icon_right,
            Modifier.size(18.dp),
            colours.muted.shown,
        )
        Text(row.title, Modifier.weight(1f).padding(start = 10.dp))
        Text(row.`when`, color = colours.muted.shown)
    }
}
