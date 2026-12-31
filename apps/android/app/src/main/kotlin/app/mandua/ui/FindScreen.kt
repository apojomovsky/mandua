package app.mandua.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextField
import androidx.compose.material3.TextFieldDefaults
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
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import app.mandua.R
import app.mandua.core.Found
import app.mandua.core.Marked
import app.mandua.core.tr

/** Finds a note by its name or what it says, or creates it. */
@Composable
fun FindScreen(actions: Actions) {
    val model = actions.model
    val found by model.found.collectAsState()
    var query by rememberSaveable { mutableStateOf("") }
    val focus = remember { FocusRequester() }
    val name = query.trim()
    val creates = name.isNotEmpty() && !found.exists
    LaunchedEffect(Unit) {
        model.find(query, fresh = true)
        focus.requestFocus()
    }
    fun open(note: Found) {
        actions.showNote(model.open(note.id, note.at), instead = true)
    }
    fun create() {
        actions.showNote(model.create(name), instead = true)
    }
    Column(Modifier.fillMaxSize()) {
        Row(
            Modifier.fillMaxWidth().padding(horizontal = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            SignButton(R.drawable.icon_back, tr("Back")) { actions.places.back() }
            TextField(
                query,
                {
                    query = it
                    model.find(it)
                },
                Modifier.weight(1f).focusRequester(focus).testTag("query"),
                placeholder = { Text(tr("Find or create a note")) },
                singleLine = true,
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Go),
                keyboardActions =
                    KeyboardActions(
                        onGo = {
                            val best = found.notes.firstOrNull()
                            if (best != null) open(best) else if (creates) create()
                        }
                    ),
                colors =
                    TextFieldDefaults.colors(
                        focusedContainerColor = Color.Transparent,
                        unfocusedContainerColor = Color.Transparent,
                        focusedIndicatorColor = Color.Transparent,
                        unfocusedIndicatorColor = Color.Transparent,
                    ),
            )
            if (query.isNotEmpty()) {
                SignButton(R.drawable.icon_close, tr("Clear")) {
                    query = ""
                    model.find("")
                }
            }
        }
        val (texts, names) = found.notes.partition { it.byText }
        LazyColumn(Modifier.weight(1f).testTag("found")) {
            if (name.isEmpty() && names.isNotEmpty()) item { Heading(tr("Recent")) }
            items(names, { "n/" + it.id }) { note -> FoundRow(note) { open(note) } }
            if (texts.isNotEmpty()) item { Heading(tr("In the text")) }
            items(texts, { "t/" + it.id }) { note -> FoundRow(note) { open(note) } }
            if (creates) {
                item {
                    Row(
                        Modifier.fillMaxWidth()
                            .clickable { create() }
                            .heightIn(min = 52.dp)
                            .padding(horizontal = 20.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Sign(R.drawable.icon_add, tint = MaterialTheme.colorScheme.primary)
                        Text(tr("Create \"{0}\"", name), Modifier.padding(start = 12.dp))
                    }
                }
            }
        }
    }
}

@Composable
private fun Heading(text: String) =
    Text(
        text,
        Modifier.padding(horizontal = 20.dp, vertical = 8.dp),
        style = MaterialTheme.typography.labelMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )

@Composable
private fun marked(marked: Marked): AnnotatedString {
    val style = SpanStyle(MaterialTheme.colorScheme.primary, fontWeight = FontWeight.SemiBold)
    return AnnotatedString(
        marked.text,
        marked.marks.map { (begin, end) -> AnnotatedString.Range(style, begin, end) },
    )
}

@Composable
private fun FoundRow(note: Found, onClick: () -> Unit) {
    val muted = MaterialTheme.colorScheme.onSurfaceVariant
    Column(
        Modifier.fillMaxWidth()
            .clickable(onClick = onClick)
            .heightIn(min = 52.dp)
            .padding(horizontal = 20.dp, vertical = 8.dp)
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                marked(note.name),
                Modifier.weight(1f, fill = false),
                style = MaterialTheme.typography.bodyLarge,
                maxLines = 1,
                overflow = TextOverflow.MiddleEllipsis,
            )
            Text(
                marked(note.folder),
                Modifier.padding(start = 10.dp),
                style = MaterialTheme.typography.bodySmall,
                color = muted,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        if (note.byText) {
            Text(
                marked(note.line),
                style = MaterialTheme.typography.bodySmall,
                color = muted,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}
