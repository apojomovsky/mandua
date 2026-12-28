package app.mandua.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Button
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExtendedFloatingActionButton
import androidx.compose.material3.MaterialTheme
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.Row as NoteRow
import app.mandua.core.SyncState
import app.mandua.core.tr
import kotlinx.coroutines.delay

/** What a dialog of the list of notes is about. */
private sealed interface Asking {
    data class NewNote(val folder: String) : Asking

    data class NewFolder(val folder: String) : Asking

    data class Rename(val row: NoteRow) : Asking

    data class Trash(val row: NoteRow) : Asking
}

/** The tree of notes. */
@Composable
fun NotesScreen(actions: Actions) {
    val model = actions.model
    val tree by model.tree.collectAsState()
    val sync by model.sync.collectAsState()
    val due by model.today.collectAsState()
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
    Box(Modifier.fillMaxSize().background(LocalColours.current.sidebar.shown)) {
        Column {
            Bar("Mandu'a", onBack = null) {
                SignButton(R.drawable.icon_search, tr("Find")) { actions.run(Command.QuickOpen) }
                SignButton(R.drawable.icon_add_folder, Command.NewFolder.title) {
                    asking = Asking.NewFolder("")
                }
                SignButton(R.drawable.icon_settings, Command.Settings.title) {
                    actions.run(Command.Settings)
                }
            }
            SyncRow(sync) { actions.run(Command.Sync) }
            if (sync.state == "failed" && !actions.reachesHome) {
                HomeBlocked(actions, Modifier.padding(horizontal = 20.dp))
            }
            if (sync.offersSetup) Offer(actions)
            if (tree.rows.isEmpty()) {
                Text(
                    tr("There are no notes yet."),
                    Modifier.fillMaxWidth().padding(32.dp),
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                )
            }
            LazyColumn(
                Modifier.weight(1f).testTag("notes"),
                list,
                // The button does not cover the last ones.
                contentPadding = PaddingValues(bottom = 96.dp),
            ) {
                item(TODAY) { TodayRow(due.count) { actions.run(Command.Today) } }
                items(tree.rows, { (if (it.folder) "/" else "") + it.path }) { row ->
                    TreeRow(
                        row,
                        open = row.path !in tree.collapsed,
                        marked = row.path == revealed,
                        actions,
                        Modifier.animateItem(),
                    ) {
                        asking = it
                    }
                }
            }
        }
        ExtendedFloatingActionButton(
            { asking = Asking.NewNote("") },
            Modifier.align(Alignment.BottomEnd).navigationBarsPadding().padding(20.dp),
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
                if (now.row.folder) tr("Move the folder \"{0}\" to the trash?", now.row.path)
                else tr("Move \"{0}\" to the trash?", now.row.path),
                Command.Trash.title,
                { asking = null },
            ) {
                model.trash(now.row.path, now.row.folder)
            }
    }
}

private const val TODAY = "//today"

/** Leads to what is due, and tells how much there is. */
@Composable
private fun TodayRow(count: Int, onClick: () -> Unit) {
    val colours = LocalColours.current
    Row(
        Modifier.fillMaxWidth()
            .clickable(onClick = onClick)
            .heightIn(min = 48.dp)
            .padding(horizontal = 16.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Sign(R.drawable.icon_calendar, Modifier.size(18.dp), colours.accent.shown)
        Text(
            Command.Today.title,
            Modifier.weight(1f).padding(start = 10.dp),
            style = MaterialTheme.typography.bodyLarge,
            color = colours.text.shown,
        )
        if (count > 0) {
            Text(
                count.toString(),
                Modifier.testTag("due"),
                style = MaterialTheme.typography.bodyMedium,
                color = colours.accent.shown,
            )
        }
    }
}

/** How the synchronization is; a tap does it now. */
@Composable
private fun SyncRow(sync: SyncState, onClick: () -> Unit) {
    val colours = LocalColours.current
    val dot =
        when {
            sync.state == "failed" -> colours.warning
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
    if (sync.state == "failed" && sync.error.isNotEmpty()) {
        Text(
            sync.error,
            Modifier.padding(horizontal = 20.dp).padding(bottom = 8.dp),
            style = MaterialTheme.typography.bodySmall,
            color = colours.warning.shown,
        )
    }
}

/** For who has notes on a server already, or wants them there. */
@Composable
private fun Offer(actions: Actions) {
    Column(
        Modifier.fillMaxWidth()
            .padding(horizontal = 16.dp, vertical = 8.dp)
            .clip(MaterialTheme.shapes.medium)
            .background(LocalColours.current.raised.shown)
            .padding(16.dp)
    ) {
        Text(
            tr("Your notes on every device"),
            style = MaterialTheme.typography.titleSmall,
            color = LocalColours.current.bright.shown,
        )
        Text(
            tr(
                "Connect to your own server. Until then they are only on this phone, and removing the app removes them."
            ),
            Modifier.padding(vertical = 6.dp),
            style = MaterialTheme.typography.bodyMedium,
        )
        Row {
            Button({ actions.run(Command.SetUpSync) }) { Text(tr("Connect to Server")) }
            TextButton({ actions.model.startFresh() }, Modifier.padding(start = 8.dp)) {
                Text(tr("Not Now"))
            }
        }
    }
}

@Composable
private fun TreeRow(
    row: NoteRow,
    open: Boolean,
    marked: Boolean,
    actions: Actions,
    modifier: Modifier,
    ask: (Asking) -> Unit,
) {
    val model = actions.model
    val colours = LocalColours.current
    var menu by rememberSaveable { mutableStateOf(false) }
    Box(modifier) {
        Row(
            Modifier.fillMaxWidth()
                .background(if (marked) colours.selection.shown else colours.sidebar.shown)
                .combinedClickable(
                    onLongClickLabel = tr("More"),
                    onLongClick = { menu = true },
                ) {
                    if (row.folder) model.fold(row.path) else actions.showNote(model.open(row.path))
                }
                .heightIn(min = 48.dp)
                .padding(start = (16 + 18 * row.depth).dp, end = 16.dp)
                .semantics {
                    if (row.folder) stateDescription = if (open) tr("Expanded") else tr("Collapsed")
                },
            verticalAlignment = Alignment.CenterVertically,
        ) {
            if (row.folder) {
                Sign(
                    if (open) R.drawable.icon_down else R.drawable.icon_right,
                    Modifier.size(18.dp),
                    colours.muted.shown,
                )
            } else {
                Sign(R.drawable.icon_note, Modifier.size(18.dp), colours.muted.shown)
            }
            Text(
                row.name,
                Modifier.padding(start = 10.dp),
                style = MaterialTheme.typography.bodyLarge,
                color = colours.text.shown,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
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
            } else {
                item(Command.Rename.title) { ask(Asking.Rename(row)) }
                item(Command.Duplicate.title) {
                    actions.showNote(model.duplicate(row.path))
                }
            }
            item(Command.Trash.title) { ask(Asking.Trash(row)) }
        }
    }
}
