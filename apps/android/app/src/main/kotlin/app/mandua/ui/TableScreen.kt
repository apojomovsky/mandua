package app.mandua.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.Span
import app.mandua.core.TableForm
import app.mandua.core.tr

private const val NARROWEST = 88
private const val WIDEST = 220
private const val HIGH = 48

/** Edits a table: the grid chooses a cell, which is written in the field above the keyboard. */
@Composable
fun TableScreen(actions: Actions, form: TableForm) {
    val tables = actions.tables
    var asking by remember { mutableStateOf(false) }
    fun leave() {
        if (form.changed) asking = true else tables.discard()
    }
    BackHandler { leave() }
    Column(Modifier.fillMaxSize().background(LocalColours.current.surface.shown)) {
        Bar(Command.Table.title.removeSuffix("..."), ::leave) {
            SignButton(R.drawable.icon_undo, Command.Undo.title) { tables.act("undo") }
            TextButton(tables::finish) { Text(tr("Save Table")) }
        }
        if (form.hadMore) {
            Text(
                tr("Some rows had text beyond the last column. It is in new columns."),
                Modifier.padding(horizontal = 20.dp, vertical = 8.dp),
                style = MaterialTheme.typography.bodyMedium,
                color = LocalColours.current.warning.shown,
            )
        }
        Box(Modifier.weight(1f).fillMaxWidth()) { Grid(form, tables::goTo) }
        HorizontalDivider()
        Field(form, tables)
        Row(
            Modifier.fillMaxWidth().padding(horizontal = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            RowMenu(form, tables)
            ColumnMenu(form, tables)
            Text(
                form.size,
                Modifier.weight(1f).padding(end = 12.dp),
                style = MaterialTheme.typography.bodySmall,
                color = LocalColours.current.muted.shown,
                textAlign = TextAlign.End,
            )
        }
    }
    if (asking) {
        fun answer(action: () -> Unit): () -> Unit = {
            asking = false
            action()
        }
        AlertDialog(
            { asking = false },
            { TextButton(answer(tables::finish)) { Text(tr("Save Table")) } },
            dismissButton = {
                TextButton(answer {}) { Text(tr("Go Back")) }
                TextButton(answer(tables::discard)) { Text(tr("Discard")) }
            },
            text = {
                Text(
                    tr("Save the changes to the table?"),
                    style = MaterialTheme.typography.bodyLarge,
                )
            },
        )
    }
}

@Composable
private fun Field(form: TableForm, tables: Tables) {
    var value by
        remember(tables.turn) {
            mutableStateOf(TextFieldValue(form.cell, TextRange(form.cell.length)))
        }
    val focus = remember { FocusRequester() }
    LaunchedEffect(Unit) { focus.requestFocus() }
    OutlinedTextField(
        value,
        {
            if (!tables.busy) {
                val changed = it.text != value.text
                value = it
                if (changed) tables.write(it.text)
            }
        },
        Modifier.fillMaxWidth()
            .padding(start = 16.dp, end = 16.dp, top = 8.dp)
            .focusRequester(focus)
            .testTag("cell"),
        label = { Text(form.name) },
        singleLine = true,
        keyboardOptions =
            KeyboardOptions(
                capitalization = KeyboardCapitalization.Sentences,
                imeAction = ImeAction.Next,
            ),
        keyboardActions = KeyboardActions(onNext = { tables.act("next") }),
    )
}

/** The names stay in sight above the rows, and all of it moves sideways. */
@Composable
private fun Grid(form: TableForm, onCell: (Int, Int) -> Unit) {
    val widths =
        form.names.indices.map { column ->
            val longest = form.rows.maxOf { row -> row[column].sumOf { it.text.length } }
            (maxOf(longest, form.names[column].length) * 9 + 24).coerceIn(NARROWEST, WIDEST)
        }
    val sideways = rememberScrollState()
    val down = rememberLazyListState()
    val density = LocalDensity.current
    LaunchedEffect(form.row, form.column, form.names.size) {
        val left = with(density) { widths.take(form.column).sum().dp.roundToPx() }
        val right = left + with(density) { widths[form.column].dp.roundToPx() }
        if (left < sideways.value) sideways.animateScrollTo(left)
        else if (right > sideways.value + sideways.viewportSize)
            sideways.animateScrollTo(right - sideways.viewportSize)
    }
    LaunchedEffect(form.row, form.rows.size) {
        if (form.row == 0) return@LaunchedEffect
        val layout = down.layoutInfo
        val seen =
            layout.visibleItemsInfo.filter {
                it.offset >= 0 && it.offset + it.size <= layout.viewportEndOffset
            }
        if (seen.none { it.index == form.row - 1 }) down.animateScrollToItem(form.row - 1)
    }
    Column(
        Modifier.fillMaxSize().horizontalScroll(sideways).width(widths.sum().dp).testTag("grid")
    ) {
        Cells(form, 0, widths, onCell)
        LazyColumn(Modifier.weight(1f), down) {
            items(form.rows.size - 1) { Cells(form, it + 1, widths, onCell) }
        }
    }
}

@Composable
private fun Cells(form: TableForm, row: Int, widths: List<Int>, onCell: (Int, Int) -> Unit) {
    val colours = LocalColours.current
    Row(Modifier.height(HIGH.dp)) {
        for ((column, width) in widths.withIndex()) {
            val here = row == form.row && column == form.column
            val spans = form.rows[row][column]
            val name =
                if (row == 0) tr("Name of column {0}", column + 1)
                else tr("{0}, row {1}", form.names[column], row)
            // The name of a column that has none is its number.
            val unnamed = row == 0 && spans.isEmpty()
            Box(
                Modifier.width(width.dp)
                    .height(HIGH.dp)
                    .background(if (row == 0) colours.raised.shown else colours.surface.shown)
                    .border(
                        if (here) 2.dp else 0.5.dp,
                        if (here) colours.accent.shown else colours.border.shown,
                    )
                    .clickable { onCell(row, column) }
                    .semantics {
                        contentDescription = name
                        selected = here
                    }
                    .testTag("cell $row $column")
                    .padding(horizontal = 10.dp),
                contentAlignment = Alignment.CenterStart,
            ) {
                Text(
                    if (unnamed) buildAnnotatedString { append(form.names[column]) }
                    else looks(spans, row == 0),
                    Modifier.fillMaxWidth(),
                    style = MaterialTheme.typography.bodyMedium,
                    color = if (unnamed) colours.muted.shown else colours.text.shown,
                    textAlign =
                        when (form.sides[column]) {
                            1 -> TextAlign.Center
                            2 -> TextAlign.End
                            else -> TextAlign.Start
                        },
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
    }
}

@Composable
private fun looks(spans: List<Span>, header: Boolean) = buildAnnotatedString {
    val colours = LocalColours.current
    val fonts = LocalFonts.current
    for (span in spans) {
        val look =
            SpanStyle(
                when {
                    span.link != null -> colours.link.shown
                    span.code -> colours.code.shown
                    header -> colours.bright.shown
                    else -> colours.text.shown
                },
                fontWeight = if (header || span.bold) FontWeight.Bold else null,
                fontStyle = if (span.italic) FontStyle.Italic else null,
                fontFamily = if (span.code) fonts.code else null,
                textDecoration = if (span.strike) TextDecoration.LineThrough else null,
            )
        withStyle(look) { append(if (span.lineBreak) span.text + " " else span.text) }
    }
}

/** What can be chosen from a button: its name, whether it can be done now, and what it does. */
private data class Choice(val name: String, val there: Boolean, val onClick: () -> Unit)

@Composable
private fun Menu(name: String, choices: List<Choice>) {
    var open by remember { mutableStateOf(false) }
    Box {
        TextButton({ open = true }) { Text(name) }
        DropdownMenu(open, { open = false }) {
            for (choice in choices) {
                DropdownMenuItem(
                    { Text(choice.name) },
                    {
                        open = false
                        choice.onClick()
                    },
                    enabled = choice.there,
                )
            }
        }
    }
}

@Composable
private fun RowMenu(form: TableForm, tables: Tables) =
    Menu(
        tr("Row..."),
        listOf(
            Choice(tr("Add Above"), form.row > 0) { tables.act("addRow", -1) },
            Choice(tr("Add Below"), true) { tables.act("addRow", 1) },
            Choice(tr("Move Up"), form.row > 1) { tables.act("moveRow", -1) },
            Choice(tr("Move Down"), form.row > 0 && form.row + 1 < form.rows.size) {
                tables.act("moveRow", 1)
            },
            Choice(tr("Delete Row"), form.row > 0) { tables.act("deleteRow") },
        ),
    )

@Composable
private fun ColumnMenu(form: TableForm, tables: Tables) {
    val side = form.sides[form.column]
    fun marked(name: String, which: Int) = if (side == which) "$name \u2713" else name
    Menu(
        tr("Column..."),
        listOf(
            Choice(tr("Add to the Left"), true) { tables.act("addColumn", -1) },
            Choice(tr("Add to the Right"), true) { tables.act("addColumn", 1) },
            Choice(tr("Move Left"), form.column > 0) { tables.act("moveColumn", -1) },
            Choice(tr("Move Right"), form.column + 1 < form.names.size) {
                tables.act("moveColumn", 1)
            },
            Choice(marked(tr("Text to the Left"), 0), true) { tables.act("side", -1) },
            Choice(marked(tr("Text in the Centre"), 1), true) { tables.act("side", 0) },
            Choice(marked(tr("Text to the Right"), 2), true) { tables.act("side", 1) },
            Choice(tr("Delete Column"), form.names.size > 1) { tables.act("deleteColumn") },
        ),
    )
}
