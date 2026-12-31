package app.mandua.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.pulltorefresh.PullToRefreshDefaults
import androidx.compose.material3.pulltorefresh.pullToRefresh
import androidx.compose.material3.pulltorefresh.rememberPullToRefreshState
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
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.tr
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first

/** What goes at the top of a screen; the home shows the logo before its name. */
@Composable
fun Bar(
    title: String,
    onBack: (() -> Unit)?,
    logo: Boolean = false,
    light: Boolean = false,
    actions: @Composable RowScope.() -> Unit = {},
) {
    Row(
        Modifier.fillMaxWidth().heightIn(min = 56.dp).padding(horizontal = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (onBack != null) SignButton(R.drawable.icon_back, tr("Back"), onClick = onBack)
        else if (logo)
            Image(
                painterResource(if (light) R.drawable.logo_light else R.drawable.logo_dark),
                null,
                Modifier.padding(start = 8.dp).size(width = 38.dp, height = 28.dp),
            )
        else Spacer(Modifier.width(12.dp))
        Text(
            title,
            Modifier.weight(1f).padding(horizontal = 4.dp).semantics { heading() },
            style = MaterialTheme.typography.titleMedium,
            color = MaterialTheme.colorScheme.onPrimaryContainer,
            maxLines = 1,
            overflow = TextOverflow.MiddleEllipsis,
        )
        actions()
    }
}

/** Pulling [content], a list, synchronizes; without another device it does nothing. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ColumnScope.Pulled(actions: Actions, content: @Composable () -> Unit) {
    val sync by actions.model.sync.collectAsState()
    var pulled by remember { mutableStateOf(false) }
    // The synchronizations that nobody asked for are not told here.
    LaunchedEffect(pulled) {
        if (!pulled) return@LaunchedEffect
        // It may begin a little later, and be over before anybody saw it.
        delay(700)
        actions.model.sync.first { it.state != "syncing" }
        pulled = false
    }
    val state = rememberPullToRefreshState()
    val colours = LocalColours.current
    Box(
        Modifier.weight(1f).fillMaxWidth().pullToRefresh(pulled, state, enabled = sync.connected) {
            pulled = true
            actions.run(Command.Sync)
        }
    ) {
        content()
        if (sync.connected) {
            PullToRefreshDefaults.Indicator(
                state,
                pulled,
                Modifier.align(Alignment.TopCenter).testTag(if (pulled) "pulling" else "pull"),
                containerColor = colours.raised.shown,
                color = colours.accent.shown,
            )
        }
    }
}

/** Asks for a name, all of it selected but the folder. */
@Composable
fun NameDialog(
    title: String,
    action: String,
    first: String = "",
    hint: String = "",
    onDismiss: () -> Unit,
    onName: (String) -> Unit,
) {
    var name by
        rememberSaveable(stateSaver = TextFieldValue.Saver) {
            mutableStateOf(
                TextFieldValue(first, TextRange(first.lastIndexOf('/') + 1, first.length))
            )
        }
    val focus = remember { FocusRequester() }
    val good = name.text.isNotBlank() && name.text != first
    fun done() {
        if (!good) return
        onDismiss()
        onName(name.text.trim())
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(title, style = MaterialTheme.typography.titleLarge) },
        text = {
            OutlinedTextField(
                name,
                { name = it },
                Modifier.fillMaxWidth().focusRequester(focus).testTag("name"),
                supportingText = if (hint.isEmpty()) null else ({ Text(hint) }),
                singleLine = true,
                keyboardOptions =
                    KeyboardOptions(
                        capitalization = KeyboardCapitalization.Sentences,
                        imeAction = ImeAction.Done,
                    ),
                keyboardActions = KeyboardActions(onDone = { done() }),
            )
            LaunchedEffect(Unit) { focus.requestFocus() }
        },
        confirmButton = { TextButton(::done, enabled = good) { Text(action) } },
        dismissButton = { TextButton(onDismiss) { Text(tr("Cancel")) } },
    )
}

@Composable
fun ConfirmDialog(question: String, action: String, onDismiss: () -> Unit, onYes: () -> Unit) {
    AlertDialog(
        onDismissRequest = onDismiss,
        text = { Text(question, style = MaterialTheme.typography.bodyLarge) },
        confirmButton = {
            TextButton({
                onDismiss()
                onYes()
            }) {
                Text(action)
            }
        },
        dismissButton = { TextButton(onDismiss) { Text(tr("Cancel")) } },
    )
}

@Composable fun Gap(height: Int) = Spacer(Modifier.height(height.dp))
