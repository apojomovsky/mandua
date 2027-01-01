package app.mandua.ui

import android.view.KeyEvent
import androidx.activity.compose.BackHandler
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
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExtendedFloatingActionButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.SheetValue
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.Model
import app.mandua.R
import app.mandua.core.Row as NoteRow
import app.mandua.core.SyncState
import app.mandua.core.Tree
import app.mandua.core.Trouble
import app.mandua.core.tr
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

/** What a dialog of the list of notes is about. */
private sealed interface Asking {
    data class NewNote(val folder: String) : Asking

    data class NewFolder(val folder: String) : Asking

    data class Rename(val row: NoteRow) : Asking

    data class Trash(val row: NoteRow) : Asking
}

/** The tree of notes. @param open the one that is shown beside it, if any. */
@Composable
fun NotesScreen(actions: Actions, open: String? = null) {
    val model = actions.model
    val tree by model.tree.collectAsState()
    val sync by model.sync.collectAsState()
    var asking by remember { mutableStateOf<Asking?>(null) }
    val list = rememberLazyListState()
    val revealed = actions.revealed
    LaunchedEffect(revealed, tree) {
        val at = tree.rows.indexOfFirst { it.path == revealed }
        if (at < 0) return@LaunchedEffect
        list.scrollToItem((at - 2).coerceAtLeast(0))
        delay(1500)
        actions.revealed = null
    }
    var marked by rememberSaveable { mutableStateOf(emptyList<String>()) }
    // Nothing is moved without being seen.
    val chosen = tree.rows.filter { !it.folder && it.path in marked }.map { it.path }
    LaunchedEffect(chosen) { marked = chosen }
    fun mark(id: String) {
        marked = if (id in chosen) chosen - id else chosen + id
    }
    BackHandler(chosen.isNotEmpty()) { marked = emptyList() }
    val sort = remember { mutableStateOf(tree.sort) }
    LaunchedEffect(tree.sort) {
        // Otherwise it would follow the note that was on top.
        if (tree.sort != sort.value) list.scrollToItem(0)
        sort.value = tree.sort
    }
    Box(Modifier.fillMaxSize().background(LocalColours.current.sidebar.shown)) {
        Column {
            if (chosen.isNotEmpty()) {
                Bar(tr("{0} selected", chosen.size), { marked = emptyList() })
            } else
                Bar(Command.Notes.title, onBack = null) {
                    // Otherwise it is over all.
                    if (!LocalWide.current)
                        SignButton(R.drawable.icon_search, tr("Find")) {
                            actions.run(Command.QuickOpen)
                        }
                    SortButton(tree) { model.sort(it) }
                    SignButton(R.drawable.icon_add_folder, Command.NewFolder.title) {
                        asking = Asking.NewFolder("")
                    }
                    SignButton(R.drawable.icon_trash, Command.TrashView.title) {
                        actions.run(Command.TrashView)
                    }
                    if (!LocalWide.current)
                        SignButton(R.drawable.icon_settings, Command.Settings.title) {
                            actions.run(Command.Settings)
                        }
                }
            SyncPlace(actions, sync)
            if (sync.state == "failed" && !actions.reachesHome) {
                HomeBlocked(actions, Modifier.padding(horizontal = 20.dp))
            }
            if (tree.rows.isEmpty()) {
                Text(
                    tr("There are no notes yet."),
                    Modifier.fillMaxWidth().padding(32.dp),
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                )
            }
            Pulled(actions) {
                LazyColumn(
                    Modifier.fillMaxSize().testTag("notes"),
                    list,
                    // The button does not cover the last ones.
                    contentPadding = PaddingValues(bottom = 96.dp),
                ) {
                    items(tree.rows, { (if (it.folder) "/" else "") + it.path }) { row ->
                        TreeRow(
                            row,
                            open = row.path !in tree.collapsed,
                            marked = row.path in chosen,
                            revealed = row.path == revealed || !row.folder && row.path == open,
                            choosing = chosen.isNotEmpty(),
                            actions,
                            Modifier.animateItem(),
                            { mark(row.path) },
                        ) {
                            asking = it
                        }
                    }
                }
            }
            if (chosen.isNotEmpty()) {
                Row(
                    Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 12.dp),
                    horizontalArrangement = Arrangement.spacedBy(12.dp),
                ) {
                    OutlinedButton({ model.trashNotes(chosen) }, Modifier.weight(1f)) {
                        Text(Command.Trash.title, textAlign = TextAlign.Center)
                    }
                    Button({ model.askFolder(chosen) }, Modifier.weight(1f)) {
                        Text(Command.MoveToFolder.title, textAlign = TextAlign.Center)
                    }
                }
            }
        }
        if (chosen.isEmpty())
            ExtendedFloatingActionButton(
                { asking = Asking.NewNote("") },
                Modifier.align(Alignment.BottomEnd).padding(20.dp),
                containerColor = MaterialTheme.colorScheme.primary,
                contentColor = MaterialTheme.colorScheme.onPrimary,
            ) {
                Sign(R.drawable.icon_add)
                Text(Command.NewNote.title, Modifier.padding(start = 8.dp))
            }
    }
    when (val now = asking) {
        null -> Unit
        is Asking.NewNote ->
            NameDialog(
                Command.NewNote.title,
                tr("Create"),
                now.folder,
                tr("A / makes folders, as in work/Plan"),
                { asking = null },
            ) {
                actions.showNote(model.create(it))
            }
        is Asking.NewFolder ->
            NameDialog(
                Command.NewFolder.title,
                tr("Create"),
                now.folder,
                onDismiss = { asking = null },
            ) {
                model.createFolder(it)
            }
        is Asking.Rename ->
            NameDialog(
                if (now.row.folder) tr("Rename Folder") else Command.Rename.title,
                tr("Rename"),
                now.row.path,
                tr("Another folder before the / moves it"),
                { asking = null },
            ) {
                model.rename(now.row.path, now.row.folder, it)
            }
        is Asking.Trash ->
            ConfirmDialog(
                tr("Move the folder \"{0}\" to the trash?", now.row.path),
                Command.Trash.title,
                { asking = null },
            ) {
                model.trash(now.row.path, folder = true)
            }
    }
}

/** Asks for the folder where notes go, once [Model.askFolder] looked for them. */
@Composable
fun FolderDialog(model: Model) {
    val (ids, folders) = model.folders.collectAsState().value ?: return
    var naming by rememberSaveable(ids) { mutableStateOf(false) }
    if (naming) {
        return NameDialog(
            Command.NewFolder.title,
            tr("Move"),
            onDismiss = model::leaveFolders,
        ) {
            model.moveNotes(ids, it)
        }
    }
    AlertDialog(
        onDismissRequest = model::leaveFolders,
        title = {
            Text(
                Command.MoveToFolder.title.removeSuffix("..."),
                style = MaterialTheme.typography.titleLarge,
            )
        },
        text = {
            LazyColumn {
                items(folders) { folder ->
                    Text(
                        folder.label,
                        Modifier.fillMaxWidth()
                            .clickable {
                                model.leaveFolders()
                                model.moveNotes(ids, folder.path)
                            }
                            .padding(vertical = 14.dp),
                        style = MaterialTheme.typography.bodyLarge,
                    )
                }
            }
        },
        confirmButton = { TextButton({ naming = true }) { Text(Command.NewFolder.title) } },
        dismissButton = { TextButton(model::leaveFolders) { Text(tr("Cancel")) } },
    )
}

/** Shows the orders, with the present one marked. */
@Composable
private fun SortButton(tree: Tree, onChoose: (String) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        SignButton(R.drawable.icon_sort, Command.SortNotes.title.removeSuffix("...")) {
            open = true
        }
        DropdownMenu(open, { open = false }) {
            for (order in tree.orders) {
                val chosen = order.key == tree.sort
                DropdownMenuItem(
                    { Text(order.title) },
                    {
                        open = false
                        onChoose(order.key)
                    },
                    Modifier.semantics { selected = chosen },
                    trailingIcon = { if (chosen) Sign(R.drawable.icon_check) },
                )
            }
        }
    }
}

/** How the synchronization is. A tap does it now, or tells what is wrong. */
@Composable
fun SyncPlace(actions: Actions, sync: SyncState) {
    val shown = remember { mutableStateOf<Trouble?>(null) }
    val scope = rememberCoroutineScope()
    SyncRow(sync) {
        scope.launch {
            val trouble = if (sync.trouble) actions.model.syncTrouble() else null
            // Also if it was settled meanwhile.
            if (trouble == null) actions.run(Command.Sync)
            shown.value = trouble
        }
    }
    shown.value?.let { TroubleSheet(actions, it) { shown.value = null } }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun TroubleSheet(actions: Actions, trouble: Trouble, onDismiss: () -> Unit) {
    val colours = LocalColours.current
    ModalBottomSheet(
        onDismiss,
        sheetState =
            rememberBottomSheetState(
                SheetValue.Hidden,
                enabledValues = setOf(SheetValue.Hidden, SheetValue.Expanded),
            ),
        containerColor = colours.raised.shown,
        contentColor = colours.text.shown,
    ) {
        Column(
            // A sheet is a window of its own.
            Modifier.fillMaxWidth()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 24.dp)
                .padding(bottom = 24.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            Text(
                trouble.title,
                style = MaterialTheme.typography.titleLarge,
                color = colours.warning.shown,
            )
            for (file in trouble.files) {
                Column {
                    if (file.name.isNotEmpty()) {
                        Text(file.name, style = MaterialTheme.typography.titleSmall)
                    }
                    Text(file.reason, style = MaterialTheme.typography.bodyMedium)
                }
            }
            for (part in trouble.text) Text(part, style = MaterialTheme.typography.bodyMedium)
            if (trouble.last.isNotEmpty()) {
                Text(
                    trouble.last,
                    style = MaterialTheme.typography.bodySmall,
                    color = colours.muted.shown,
                )
            }
            Button({
                onDismiss()
                actions.run(if (trouble.connect) Command.SetUpSync else Command.Sync)
            }) {
                Text(trouble.button)
            }
        }
    }
}

/** The line that says it. */
@Composable
fun SyncRow(sync: SyncState, onClick: () -> Unit) {
    val colours = LocalColours.current
    val dot =
        when {
            sync.trouble -> colours.warning
            sync.good -> colours.good
            else -> colours.muted
        }
    val text = listOf(sync.label, sync.progress).filter(String::isNotEmpty).joinToString("  ")
    Row(
        Modifier.fillMaxWidth()
            .clickable(onClickLabel = Command.Sync.title, onClick = onClick)
            .heightIn(min = 48.dp)
            .padding(horizontal = 20.dp)
            .testTag("sync"),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(8.dp).clip(CircleShape).background(dot.shown))
        Text(
            text,
            Modifier.padding(start = 10.dp),
            style = MaterialTheme.typography.bodySmall,
            color = colours.muted.shown,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
private fun TreeRow(
    row: NoteRow,
    open: Boolean,
    marked: Boolean,
    revealed: Boolean,
    choosing: Boolean,
    actions: Actions,
    modifier: Modifier,
    onMark: () -> Unit,
    ask: (Asking) -> Unit,
) {
    val model = actions.model
    val colours = LocalColours.current
    var menu by rememberSaveable { mutableStateOf(false) }
    Box(modifier) {
        Row(
            Modifier.fillMaxWidth()
                .background(
                    if (marked || revealed) colours.selection.shown else colours.sidebar.shown
                )
                .rowKeys(
                    actions,
                    buildMap {
                        if (!row.folder) {
                            put(KeyEvent.KEYCODE_SPACE, onMark)
                            put(KeyEvent.KEYCODE_M) { model.askFolder(listOf(row.path)) }
                        }
                    },
                ) {
                    when (it) {
                        Command.Rename -> ask(Asking.Rename(row))
                        Command.Trash ->
                            if (row.folder) ask(Asking.Trash(row))
                            else model.trash(row.path, folder = false)
                        else -> return@rowKeys false
                    }
                    true
                }
                .combinedClickable(
                    onLongClickLabel = if (choosing) tr("Select") else tr("More"),
                    onLongClick = {
                        if (!choosing) menu = true else if (!row.folder) onMark()
                    },
                ) {
                    if (row.folder) model.fold(row.path)
                    else if (choosing) onMark() else actions.openFromList(row.path)
                }
                .heightIn(min = 48.dp)
                .padding(start = (16 + 18 * row.depth).dp, end = 16.dp)
                .semantics {
                    if (choosing && !row.folder) selected = marked
                    if (row.folder) stateDescription = if (open) tr("Expanded") else tr("Collapsed")
                },
            verticalAlignment = Alignment.CenterVertically,
        ) {
            if (row.folder) {
                Sign(
                    if (open) R.drawable.icon_folder_open else R.drawable.icon_folder,
                    Modifier.size(18.dp),
                    colours.muted.shown,
                )
            } else {
                Sign(
                    if (marked) R.drawable.icon_check else R.drawable.icon_note,
                    Modifier.size(18.dp),
                    colours.muted.shown,
                )
            }
            Text(
                row.name,
                Modifier.weight(1f).padding(start = 10.dp),
                style = MaterialTheme.typography.bodyLarge,
                color = colours.text.shown,
                maxLines = 1,
                overflow = TextOverflow.MiddleEllipsis,
            )
            if (row.versions.isNotEmpty()) {
                Text(
                    row.versions,
                    Modifier.padding(start = 8.dp),
                    style = MaterialTheme.typography.labelMedium,
                    color = colours.warning.shown,
                )
            } else if (row.age.isNotEmpty()) {
                Text(
                    row.age,
                    Modifier.padding(start = 8.dp),
                    style = MaterialTheme.typography.labelMedium,
                    color = colours.muted.shown,
                )
            }
        }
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
            if (row.folder) {
                item(tr("New Note Here")) { ask(Asking.NewNote("${row.path}/")) }
                item(tr("New Folder Here")) { ask(Asking.NewFolder("${row.path}/")) }
                item(tr("Rename Folder")) { ask(Asking.Rename(row)) }
                item(Command.CollapseAll.title) { actions.run(Command.CollapseAll) }
            } else {
                item(tr("Select"), onMark)
                item(Command.Rename.title) { ask(Asking.Rename(row)) }
                item(Command.MoveToFolder.title) { model.askFolder(listOf(row.path)) }
                item(Command.Duplicate.title) {
                    actions.showNote(model.duplicate(row.path))
                }
            }
            item(Command.Trash.title) {
                // One note is back with one tap, so nothing is asked.
                if (row.folder) ask(Asking.Trash(row)) else model.trash(row.path, folder = false)
            }
        }
    }
}
