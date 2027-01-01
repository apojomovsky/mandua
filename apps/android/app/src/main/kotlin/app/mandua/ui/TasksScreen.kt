package app.mandua.ui

import android.view.KeyEvent
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.input.TextFieldLineLimits
import androidx.compose.foundation.text.input.clearText
import androidx.compose.foundation.text.input.rememberTextFieldState
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Checkbox
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.FilterChip
import androidx.compose.material3.FloatingActionButton
import androidx.compose.material3.Icon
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
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.InputMode
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalInputModeManager
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.Board
import app.mandua.core.DueRow
import app.mandua.core.Scope
import app.mandua.core.TaskEntry
import app.mandua.core.tr

/** What a dialog about tasks asks. */
private sealed interface Wanted {
    data class Date(val at: Int, val task: DueRow) : Wanted

    data class Open(val at: Int, val task: DueRow) : Wanted

    data class List(val at: Int, val task: DueRow) : Wanted

    data object NewList : Wanted

    data class Rename(val list: TaskEntry) : Wanted
}

/** The tasks, by when they are due or by list. */
@Composable
fun TasksScreen(actions: Actions) {
    val model = actions.model
    val board by model.tasks.collectAsState()
    var wanted by remember { mutableStateOf<Wanted?>(null) }
    val text = rememberTextFieldState()
    val shown = board.scope.kind != "home"
    // Only when it begins, as another place may be about to be shown.
    LaunchedEffect(Unit) {
        if (shown) model.readTasks() else model.showTasks(Scope("today"))
    }
    if (!shown) return
    val wide = LocalWide.current
    Beside({ Lists(board) { model.showTasks(it) } }) {
        Bar(if (wide) board.title else Command.TaskLists.title, onBack = null) {
            SignButton(R.drawable.icon_undo, Command.Undo.title) { model.undoTask() }
            ListMenu(actions, board.entries.find { it.scope == board.scope }) { wanted = it }
        }
        if (!wide) Lists(board) { model.showTasks(it) }
        Pulled(actions) {
            val begin = board.rows.indexOfFirst { it.kind == "task" }
            ArrowsBegin(actions, begin >= 0)
            LazyColumn(Modifier.fillMaxSize().testTag("tasks")) {
                itemsIndexed(board.rows) { i, row ->
                    BoardRow(actions, i, row, first = i == begin) { wanted = it }
                }
            }
        }
        OutlinedTextField(
            text,
            Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp).testTag("newTask"),
            placeholder = { Text(tr("Add a task")) },
            lineLimits = TextFieldLineLimits.SingleLine,
            keyboardOptions =
                KeyboardOptions(
                    capitalization = KeyboardCapitalization.Sentences,
                    imeAction = ImeAction.Done,
                ),
            // The keyboard stays, for another one.
            onKeyboardAction = {
                if (text.text.isNotBlank()) model.addTask(text.text.toString())
                text.clearText()
            },
        )
    }
    Dialogs(actions, wanted) { wanted = null }
}

/** After coming with a key, the arrows are on the first task. */
@Composable
private fun ArrowsBegin(actions: Actions, tasks: Boolean) {
    val input = LocalInputModeManager.current
    LaunchedEffect(Unit) {
        val came = actions.byKey
        actions.byKey = false
        if (!tasks || !came) return@LaunchedEffect
        input.requestInputMode(InputMode.Keyboard)
        // The list has to be there first.
        withFrameNanos {}
        actions.firstRow.requestFocus()
    }
}

/** The day, what is to be done in it, and the last notes. */
@Composable
fun HomeScreen(actions: Actions) {
    val model = actions.model
    val board by model.tasks.collectAsState()
    val sync by model.sync.collectAsState()
    var wanted by remember { mutableStateOf<Wanted?>(null) }
    var menu by remember { mutableStateOf(false) }
    val shown = board.scope.kind == "home"
    // Only when it begins, as another place may be about to be shown.
    LaunchedEffect(Unit) {
        if (shown) model.readTasks() else model.showTasks(Scope("home"))
    }
    if (!shown) return
    Box(Modifier.fillMaxSize()) {
        Column {
            val light = model.settings.collectAsState().value.light
            if (!LocalWide.current) {
                Bar("Mandu'a", onBack = null, logo = true, light = light) {
                    SignButton(R.drawable.icon_search, tr("Find")) {
                        actions.run(Command.QuickOpen)
                    }
                    SignButton(R.drawable.icon_settings, Command.Settings.title) {
                        actions.run(Command.Settings)
                    }
                }
            }
            SyncPlace(actions, sync)
            if (sync.state == "failed" && !actions.reachesHome) {
                HomeBlocked(actions, Modifier.padding(horizontal = 20.dp))
            }
            Pulled(actions) {
                LazyColumn(
                    Modifier.fillMaxSize().testTag("home"),
                    // The button does not cover the last ones.
                    contentPadding = PaddingValues(bottom = 96.dp),
                ) {
                    if (board.welcome) {
                        item { Welcome(actions) }
                    } else {
                        itemsIndexed(board.rows) { i, row ->
                            BoardRow(actions, i, row) { wanted = it }
                        }
                    }
                }
            }
        }
        Box(Modifier.align(Alignment.BottomEnd).padding(20.dp)) {
            FloatingActionButton(
                { menu = true },
                Modifier.testTag("add"),
                containerColor = MaterialTheme.colorScheme.primary,
                contentColor = MaterialTheme.colorScheme.onPrimary,
            ) {
                Icon(painterResource(R.drawable.icon_add), tr("Add"))
            }
            DropdownMenu(menu, { menu = false }) {
                for (command in listOf(Command.NewTask, Command.NewNote)) {
                    DropdownMenuItem(
                        { Text(command.title.removeSuffix("...")) },
                        {
                            menu = false
                            actions.run(command)
                        },
                    )
                }
            }
        }
    }
    Dialogs(actions, wanted) { wanted = null }
}

/** What there is to choose, from *Today* to the notes with tasks. */
@Composable
private fun Lists(board: Board, onChoose: (Scope) -> Unit) {
    val colours = LocalColours.current
    val state = rememberLazyListState()
    val here = board.entries.indexOfFirst { it.scope == board.scope }
    LaunchedEffect(here) { if (here >= 0) state.animateScrollToItem((here - 1).coerceAtLeast(0)) }
    if (LocalWide.current) {
        LazyColumn(Modifier.fillMaxSize().selectableGroup().testTag("lists"), state) {
            items(board.entries) { ListRow(it, it.scope == board.scope) { onChoose(it.scope) } }
        }
        return
    }
    LazyRow(
        Modifier.fillMaxWidth().testTag("lists"),
        state,
        contentPadding = PaddingValues(horizontal = 16.dp),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        items(board.entries) { entry ->
            FilterChip(
                entry.scope == board.scope,
                { onChoose(entry.scope) },
                { Text(entry.name) },
                // One of a note is not a list.
                leadingIcon =
                    if (entry.scope.kind != "note" || entry.list) null
                    else ({ Sign(R.drawable.icon_note, Modifier.size(16.dp), colours.link.shown) }),
                trailingIcon =
                    if (entry.count == 0) null
                    else ({ Text(entry.count.toString(), color = colours.muted.shown) }),
            )
        }
    }
}

/** One of [Lists], beside the tasks. */
@Composable
private fun ListRow(entry: TaskEntry, chosen: Boolean, onClick: () -> Unit) {
    val colours = LocalColours.current
    Row(
        Modifier.fillMaxWidth()
            .background(if (chosen) colours.selection.shown else colours.sidebar.shown)
            .selectable(chosen, role = Role.Tab, onClick = onClick)
            .heightIn(min = 48.dp)
            .padding(horizontal = 20.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        // One of a note is not a list.
        if (entry.scope.kind == "note" && !entry.list)
            Sign(
                R.drawable.icon_note,
                Modifier.padding(end = 8.dp).size(16.dp),
                colours.link.shown,
            )
        Text(
            entry.name,
            Modifier.weight(1f),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        if (entry.count > 0) Text(entry.count.toString(), color = colours.muted.shown)
    }
}

@Composable
private fun ListMenu(actions: Actions, here: TaskEntry?, ask: (Wanted) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        SignButton(R.drawable.icon_more, tr("More")) { open = true }
        DropdownMenu(open, { open = false }) {
            @Composable
            fun item(name: String, onClick: () -> Unit) =
                DropdownMenuItem(
                    { Text(name) },
                    {
                        open = false
                        onClick()
                    },
                )
            item(Command.NewList.title) { ask(Wanted.NewList) }
            // The Inbox may not be there yet.
            if (here != null && here.scope.kind == "note" && (here.own || here.count > 0)) {
                item(tr("Open as a Note")) { actions.showNote(actions.model.open(here.scope.id)) }
            }
            if (here?.own == true) {
                item(tr("Rename...")) { ask(Wanted.Rename(here)) }
                item(Command.Trash.title) { actions.model.trash(here.scope.id, folder = false) }
            }
        }
    }
}

@Composable
private fun Dialogs(actions: Actions, wanted: Wanted?, onDone: () -> Unit) {
    val model = actions.model
    val board by model.tasks.collectAsState()
    when (wanted) {
        null -> Unit
        is Wanted.Date ->
            DateSheet(actions, wanted.task.date, onDone) { model.move(wanted.at, wanted.task, it) }
        is Wanted.Open -> TaskSheet(actions, wanted.at, wanted.task, onDone)
        is Wanted.List ->
            ListDialog(
                board.entries.filter { it.list && it.scope.id != wanted.task.id }.map { it.name },
                onDone,
            ) {
                model.file(wanted.at, wanted.task, it)
            }
        is Wanted.NewList ->
            NameDialog(
                Command.NewList.title.removeSuffix("..."),
                tr("Create"),
                onDismiss = onDone,
            ) {
                model.createList(it)
            }
        is Wanted.Rename ->
            NameDialog(
                tr("Rename"),
                tr("Rename"),
                wanted.list.name,
                onDismiss = onDone,
            ) {
                model.renameList(wanted.list.scope.id, it)
            }
    }
}

/** Asks for a list, or the name of a new one. */
@Composable
private fun ListDialog(names: List<String>, onDismiss: () -> Unit, onChoose: (String) -> Unit) {
    var naming by rememberSaveable { mutableStateOf(false) }
    if (naming) {
        return NameDialog(
            Command.NewList.title.removeSuffix("..."),
            tr("Create"),
            onDismiss = onDismiss,
            onName = onChoose,
        )
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = {
            Text(
                Command.FileTask.title.removeSuffix("..."),
                style = MaterialTheme.typography.titleLarge,
            )
        },
        text = {
            LazyColumn {
                items(names) { name ->
                    Text(
                        name,
                        Modifier.fillMaxWidth()
                            .clickable {
                                onDismiss()
                                onChoose(name)
                            }
                            .padding(vertical = 14.dp),
                        style = MaterialTheme.typography.bodyLarge,
                    )
                }
            }
        },
        confirmButton = {
            TextButton({ naming = true }) { Text(Command.NewList.title) }
        },
        dismissButton = { TextButton(onDismiss) { Text(tr("Cancel")) } },
    )
}

@Composable
private fun BoardRow(
    actions: Actions,
    at: Int,
    row: DueRow,
    first: Boolean = false,
    ask: (Wanted) -> Unit,
) {
    val model = actions.model
    val colours = LocalColours.current
    when (row.kind) {
        "task" ->
            TaskRow(
                row,
                onTick = { model.tick(at, row) },
                onMove = { ask(Wanted.Date(at, row)) },
                onFile = { ask(Wanted.List(at, row)) },
                onDelete = { model.deleteTask(at, row) },
                onOpen = { ask(Wanted.Open(at, row)) },
                onNote = { actions.showNote(model.openTask(row)) },
                actions,
                first = first,
            )
        "fold" -> Fold(row) { model.foldTasks() }
        "continue" -> Continue(row) { actions.showNote(model.open(row.id)) }
        "note" -> RecentNote(row) { actions.showNote(model.open(row.id)) }
        "more" ->
            Text(
                row.title,
                Modifier.fillMaxWidth()
                    .clickable { actions.run(Command.TaskLists) }
                    .padding(start = 56.dp, top = 14.dp, bottom = 14.dp),
                color = colours.link.shown,
            )
        "heading" ->
            Row(
                Modifier.padding(start = 20.dp, top = 16.dp, end = 20.dp, bottom = 4.dp),
                Arrangement.spacedBy(10.dp),
            ) {
                Text(
                    row.title,
                    Modifier.alignByBaseline().semantics { heading() },
                    style = MaterialTheme.typography.titleSmall,
                    color = if (row.overdue) colours.overdue.shown else colours.bright.shown,
                )
                if (row.`when`.isNotEmpty()) {
                    Text(
                        row.`when`,
                        Modifier.alignByBaseline(),
                        style = MaterialTheme.typography.bodyMedium,
                        color = colours.muted.shown,
                    )
                }
            }
        else ->
            Text(
                row.title,
                Modifier.padding(horizontal = 20.dp, vertical = 12.dp),
                color = colours.muted.shown,
            )
    }
}

/** The note to go on with. */
@Composable
private fun Continue(row: DueRow, onClick: () -> Unit) {
    val colours = LocalColours.current
    Row(
        Modifier.padding(horizontal = 16.dp, vertical = 4.dp)
            .fillMaxWidth()
            .clip(MaterialTheme.shapes.medium)
            .background(colours.raised.shown)
            .clickable(onClick = onClick)
            .testTag("continue")
            .padding(16.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            Text(
                if (row.note.isEmpty()) tr("Continue:").removeSuffix(":")
                else tr("Continue:").removeSuffix(":") + "  ·  " + row.note,
                style = MaterialTheme.typography.bodySmall,
                color = colours.muted.shown,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                row.title,
                style = MaterialTheme.typography.titleMedium,
                color = colours.bright.shown,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        Sign(R.drawable.icon_right, Modifier.size(20.dp), colours.muted.shown)
    }
}

/** A note that changed lately. */
@Composable
private fun RecentNote(row: DueRow, onClick: () -> Unit) {
    val colours = LocalColours.current
    Row(
        Modifier.fillMaxWidth()
            .clickable(onClick = onClick)
            .heightIn(min = 48.dp)
            .padding(horizontal = 20.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Sign(R.drawable.icon_note, Modifier.size(20.dp), colours.muted.shown)
        Row(
            Modifier.weight(1f).padding(horizontal = 16.dp),
            Arrangement.spacedBy(10.dp),
            Alignment.CenterVertically,
        ) {
            Text(
                row.title,
                Modifier.weight(1f, fill = false),
                style = MaterialTheme.typography.bodyLarge,
                maxLines = 1,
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
        Text(
            row.`when`,
            style = MaterialTheme.typography.bodySmall,
            color = colours.muted.shown,
        )
    }
}

@Composable
private fun TaskRow(
    row: DueRow,
    onTick: () -> Unit,
    onMove: () -> Unit,
    onFile: () -> Unit,
    onDelete: () -> Unit,
    onOpen: () -> Unit,
    onNote: () -> Unit,
    actions: Actions,
    first: Boolean,
) {
    val colours = LocalColours.current
    var menu by remember { mutableStateOf(false) }
    // Beside large text it would take the room of the task.
    val below = LocalDensity.current.fontScale >= 1.5f
    val date: @Composable () -> Unit = {
        TextButton(
            onMove,
            contentPadding =
                if (below) PaddingValues(vertical = 8.dp)
                else ButtonDefaults.TextButtonContentPadding,
        ) {
            // Its text may say so already.
            val late = row.overdue && !row.`when`.startsWith(tr("Overdue {0}", "").trim())
            val said = if (late) tr("Overdue {0}", row.`when`) else row.`when`
            Text(
                row.`when`,
                Modifier.semantics { contentDescription = said },
                color = if (row.overdue) colours.overdue.shown else colours.muted.shown,
            )
        }
    }
    Row(
        Modifier.fillMaxWidth().heightIn(min = 52.dp).padding(horizontal = 8.dp),
        verticalAlignment = if (below) Alignment.Top else Alignment.CenterVertically,
    ) {
        Checkbox(row.done, { onTick() }, Modifier.semantics { contentDescription = row.title })
        Column(
            Modifier.weight(1f)
                .then(if (first) Modifier.focusRequester(actions.firstRow) else Modifier)
                .rowKeys(
                    actions,
                    buildMap {
                        put(KeyEvent.KEYCODE_SPACE, onTick)
                        put(KeyEvent.KEYCODE_FORWARD_DEL, onDelete)
                        put(KeyEvent.KEYCODE_ENTER, onNote)
                        if (row.files) put(KeyEvent.KEYCODE_M, onFile)
                    },
                ) {
                    when (it) {
                        Command.SetDate -> onMove()
                        Command.Undo -> actions.model.undoTask()
                        else -> return@rowKeys false
                    }
                    true
                }
                .combinedClickable(
                    onLongClickLabel = tr("More"),
                    onLongClick = { menu = true },
                    onClick = onOpen,
                )
                .padding(vertical = 6.dp)
        ) {
            Text(
                row.title,
                style = MaterialTheme.typography.bodyLarge,
                color = if (row.done) colours.muted.shown else colours.text.shown,
                textDecoration = if (row.done) TextDecoration.LineThrough else null,
                maxLines = 3,
                overflow = TextOverflow.Ellipsis,
            )
            if (row.note.isNotEmpty() || row.steps.isNotEmpty()) {
                Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    if (row.steps.isNotEmpty()) {
                        Text(
                            row.steps,
                            style = MaterialTheme.typography.bodySmall,
                            color = colours.muted.shown,
                        )
                    }
                    Text(
                        row.note,
                        style = MaterialTheme.typography.bodySmall,
                        color = if (row.linked) colours.link.shown else colours.muted.shown,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
            if (below && row.`when`.isNotEmpty()) date()
            DropdownMenu(menu, { menu = false }) {
                @Composable
                fun item(name: String, onClick: () -> Unit) =
                    DropdownMenuItem(
                        { Text(name) },
                        {
                            menu = false
                            onClick()
                        },
                    )
                item(tr("Open in Its Note"), onNote)
                item(Command.SetDate.title, onMove)
                if (row.files) item(Command.FileTask.title, onFile)
                item(Command.DeleteTask.title, onDelete)
            }
        }
        if (row.`when`.isEmpty()) {
            SignButton(
                R.drawable.icon_calendar,
                Command.SetDate.title.removeSuffix("..."),
                tint = colours.muted.shown,
                onClick = onMove,
            )
        } else if (!below) {
            date()
        }
    }
}

/** Shows or hides the next days. */
@Composable
private fun Fold(row: DueRow, onClick: () -> Unit) {
    val colours = LocalColours.current
    val state = if (row.open) tr("Expanded") else tr("Collapsed")
    Row(
        Modifier.fillMaxWidth()
            .clickable(onClick = onClick)
            .semantics { stateDescription = state }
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
