package app.mandua.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.Language
import app.mandua.core.TrashPeriod
import app.mandua.core.TrashedRow
import app.mandua.core.TrashedText
import app.mandua.core.tr
import app.mandua.core.trn

/** What was deleted, the latest first. A tap reads it; holding marks several. */
@Composable
fun TrashScreen(actions: Actions) {
    val model = actions.model
    val rows by model.trash.collectAsState()
    var query by rememberSaveable { mutableStateOf("") }
    var marked by remember { mutableStateOf(emptySet<String>()) }
    // What erasing is asked about.
    var erasing by remember { mutableStateOf<List<String>?>(null) }
    val period by produceState<TrashPeriod?>(null, Language.changes) { value = model.trashPeriod() }
    LaunchedEffect(query) { model.beginTrash(query) }
    DisposableEffect(model) { onDispose { model.endTrash() } }
    val shown = rows.orEmpty()
    val things = shown.filter { it.kind != "heading" }.map { it.id }
    val chosen = things.filter { it in marked }
    BackHandler(chosen.isNotEmpty()) { marked = emptySet() }
    Column(Modifier.fillMaxSize()) {
        Bar(
            if (chosen.isEmpty()) Command.TrashView.title else tr("{0} selected", chosen.size),
            { if (chosen.isEmpty()) actions.back() else marked = emptySet() },
        ) {
            if (chosen.isEmpty() && query.isEmpty() && things.isNotEmpty()) {
                TextButton({ erasing = things }) { Text(tr("Empty...")) }
            }
        }
        if (things.isNotEmpty() || query.isNotEmpty()) {
            OutlinedTextField(
                query,
                { query = it },
                Modifier.fillMaxWidth().padding(horizontal = 20.dp).testTag("query"),
                placeholder = { Text(tr("Search the trash")) },
                singleLine = true,
            )
        }
        LazyColumn(Modifier.weight(1f).testTag("trash")) {
            items(shown, { it.id.ifEmpty { "/" + it.title } }) { row ->
                if (row.kind == "heading") {
                    Text(
                        row.title,
                        Modifier.padding(start = 20.dp, top = 16.dp, bottom = 4.dp),
                        style = MaterialTheme.typography.labelLarge,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                } else {
                    fun mark() {
                        marked = if (row.id in marked) marked - row.id else marked + row.id
                    }
                    ThingRow(row, row.id in marked, ::mark) {
                        if (chosen.isEmpty()) actions.places.go(Place.Trashed(row.id)) else mark()
                    }
                }
            }
            if (rows != null && things.isEmpty()) {
                item {
                    Text(
                        if (query.isEmpty()) {
                            tr("The trash is empty") +
                                "\n\n" +
                                tr("Notes, folders and lists that you delete wait here.")
                        } else {
                            tr("No matches")
                        },
                        Modifier.fillMaxWidth().padding(32.dp),
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        textAlign = TextAlign.Center,
                    )
                }
            }
        }
        if (chosen.isEmpty()) {
            Text(
                period?.about.orEmpty() + " " + tr("This is the trash of this phone only."),
                Modifier.padding(horizontal = 20.dp, vertical = 12.dp),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        } else {
            Choices({ erasing = chosen }) {
                model.restore(chosen) { actions.revealed = it }
                marked = emptySet()
            }
        }
    }
    erasing?.let { ids ->
        ConfirmErasing(ids.size, { erasing = null }) {
            model.erase(ids)
            marked = emptySet()
        }
    }
}

@Composable
private fun ThingRow(row: TrashedRow, marked: Boolean, onMark: () -> Unit, onClick: () -> Unit) {
    val colours = LocalColours.current
    Row(
        Modifier.fillMaxWidth()
            .background(if (marked) colours.selection.shown else colours.surface.shown)
            .combinedClickable(
                onLongClickLabel = tr("Select"),
                onLongClick = onMark,
                onClick = onClick,
            )
            .heightIn(min = 56.dp)
            .padding(horizontal = 20.dp, vertical = 6.dp)
            .semantics { selected = marked },
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Sign(
            if (marked) R.drawable.icon_check
            else
                when (row.kind) {
                    "folder" -> R.drawable.icon_folder
                    "list" -> R.drawable.icon_check_box
                    "picture" -> R.drawable.icon_picture
                    else -> R.drawable.icon_note
                },
            Modifier.size(20.dp),
            colours.muted.shown,
        )
        Column(Modifier.weight(1f).padding(horizontal = 14.dp)) {
            Text(
                row.title,
                style = MaterialTheme.typography.bodyLarge,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            if (row.place.isNotEmpty()) {
                Text(
                    row.place,
                    style = MaterialTheme.typography.bodySmall,
                    color = colours.muted.shown,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
        Text(
            row.`when`,
            style = MaterialTheme.typography.bodySmall,
            color = colours.muted.shown,
        )
    }
}

/** One thing of the trash, to be read before deciding. @param id its deletion. */
@Composable
fun TrashedScreen(actions: Actions, id: String) {
    val model = actions.model
    val thing by
        produceState<TrashedText?>(null, id, Language.changes) { value = model.trashed(id) }
    var erasing by remember { mutableStateOf(false) }
    val read = thing
    Column(Modifier.fillMaxSize()) {
        Bar(read?.title.orEmpty(), actions::back)
        if (read != null) {
            Text(
                read.about,
                Modifier.padding(horizontal = 20.dp).padding(bottom = 8.dp),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            ReadOnly(actions, read.text, Modifier.weight(1f))
            Choices({ erasing = true }) {
                actions.back()
                model.restore(listOf(id)) { actions.revealed = it }
            }
        }
    }
    if (erasing) {
        ConfirmErasing(1, { erasing = false }) {
            actions.back()
            model.erase(listOf(id))
        }
    }
}

@Composable
private fun Choices(onErase: () -> Unit, onRestore: () -> Unit) =
    Row(
        Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 12.dp),
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        OutlinedButton(onErase, Modifier.weight(1f)) { Text(tr("Erase...")) }
        Button(onRestore, Modifier.weight(1f)) { Text(tr("Restore")) }
    }

@Composable
private fun ConfirmErasing(count: Int, onDismiss: () -> Unit, onYes: () -> Unit) =
    ConfirmDialog(
        trn(count, "Erase {0} thing for good?", "Erase {0} things for good?") +
            "\n\n" +
            tr("It cannot be restored on this phone. Other devices keep their own trash."),
        tr("Erase"),
        onDismiss,
        onYes,
    )
