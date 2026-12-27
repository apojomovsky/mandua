package app.mandua.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.SheetValue
import androidx.compose.material3.Text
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTagsAsResourceId
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.DateForm
import app.mandua.core.Due
import app.mandua.core.Notebook
import app.mandua.core.tr
import kotlinx.coroutines.launch

/**
 * Asks from below when a task is due. A tap on a row answers; one on a day or an hour only chooses
 * it, as the other may follow.
 *
 * @param before the date that there is.
 * @param onDue called with the new one, which may be none.
 */
@OptIn(ExperimentalMaterial3Api::class, ExperimentalComposeUiApi::class)
@Composable
fun DateSheet(actions: Actions, before: Due, onDismiss: () -> Unit, onDue: (Due) -> Unit) {
    val scope = rememberCoroutineScope()
    val sheet =
        rememberBottomSheetState(
            SheetValue.Hidden,
            enabledValues = setOf(SheetValue.Hidden, SheetValue.Expanded),
        )
    var form by remember { mutableStateOf<DateForm?>(null) }
    var query by remember { mutableStateOf("") }
    var time by remember { mutableStateOf(before.time) }
    LaunchedEffect(before) { form = actions.model.askDate { openDateForm(before) } }

    fun step(answer: Boolean = false, retime: Boolean = false, work: Notebook.() -> DateForm) {
        scope.launch {
            val now = actions.model.askDate(work) ?: return@launch
            form = now
            if (retime) time = now.time
            if (!answer) return@launch
            val due = now.answer ?: return@launch
            onDismiss()
            onDue(due)
        }
    }
    val done = KeyboardActions(onDone = { step(answer = true) { typeTime(time) } })
    val keys = KeyboardOptions(imeAction = ImeAction.Done)

    ModalBottomSheet(
        onDismiss,
        sheetState = sheet,
        containerColor = LocalColours.current.raised.shown,
        contentColor = LocalColours.current.text.shown,
    ) {
        val now = form ?: return@ModalBottomSheet
        // A sheet is a window of its own.
        Column(
            Modifier.weight(1f, fill = false)
                .semantics { testTagsAsResourceId = true }
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 20.dp)
        ) {
            OutlinedTextField(
                query,
                {
                    query = it
                    step { queryDate(it) }
                },
                Modifier.fillMaxWidth().testTag("date"),
                placeholder = { Text(tr("fri 9pm, in 3 days, 14 jan")) },
                singleLine = true,
                keyboardOptions = keys,
                keyboardActions = done,
            )
            for ((i, choice) in now.choices.withIndex()) {
                Choice(choice, i == now.selected) { step(answer = true) { chooseDate(i) } }
            }
            if (now.choices.isEmpty()) {
                Text(
                    tr("No such date"),
                    Modifier.padding(vertical = 14.dp),
                    color = LocalColours.current.muted.shown,
                )
            }
            if (query.isEmpty()) {
                Calendar(now, { months -> step { turnMonth(months) } }) { day ->
                    step { pickDay(day) }
                }
            }
            Row(
                Modifier.fillMaxWidth().padding(top = 8.dp),
                horizontalArrangement = Arrangement.SpaceBetween,
            ) {
                for (usual in now.times) {
                    FilterChip(
                        usual.chosen,
                        { step(retime = true) { toggleTime(usual.time) } },
                        { Text(usual.time) },
                    )
                }
            }
            OutlinedTextField(
                time,
                {
                    time = it
                    step { typeTime(it) }
                },
                Modifier.fillMaxWidth().testTag("time"),
                label = { Text(tr("Time")) },
                isError = !now.timeIsValid,
                singleLine = true,
                keyboardOptions = keys,
                keyboardActions = done,
            )
            if (now.reminders.isNotEmpty()) {
                Text(
                    tr("Remind"),
                    Modifier.padding(top = 12.dp),
                    style = MaterialTheme.typography.labelLarge,
                )
                FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    for ((i, one) in now.reminders.withIndex()) {
                        FilterChip(
                            one.chosen,
                            { step { chooseReminder(i) } },
                            { Text(one.label) },
                            Modifier.testTag("remind$i"),
                        )
                    }
                }
            }
        }
        // Always in sight.
        Row(
            Modifier.semantics { testTagsAsResourceId = true }
                .padding(horizontal = 20.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                now.summary,
                Modifier.weight(1f).testTag("summary"),
                style = MaterialTheme.typography.titleSmall,
            )
            Button(
                { step(answer = true) { typeTime(time) } },
                Modifier.padding(start = 12.dp).testTag("set"),
                enabled = now.answer != null,
            ) {
                Text(Command.SetDate.title.removeSuffix("..."))
            }
        }
    }
}

@Composable
private fun Choice(choice: DateForm.Choice, chosen: Boolean, onClick: () -> Unit) {
    val colours = LocalColours.current
    Row(
        Modifier.fillMaxWidth()
            .clip(MaterialTheme.shapes.small)
            .background(if (chosen) colours.selection.shown else colours.raised.shown)
            .clickable(onClick = onClick)
            .semantics { selected = chosen }
            .heightIn(min = 48.dp)
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(choice.label, Modifier.weight(1f), style = MaterialTheme.typography.bodyLarge)
        Text(
            choice.detail,
            style = MaterialTheme.typography.bodyMedium,
            color = colours.muted.shown,
        )
    }
}

@Composable
private fun Calendar(form: DateForm, onMonths: (Int) -> Unit, onDay: (String) -> Unit) {
    val colours = LocalColours.current
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        SignButton(R.drawable.icon_back, tr("Previous month")) { onMonths(-1) }
        Text(
            form.month,
            Modifier.weight(1f),
            style = MaterialTheme.typography.titleSmall,
            textAlign = TextAlign.Center,
        )
        SignButton(R.drawable.icon_right, tr("Next month")) { onMonths(1) }
    }
    Row {
        for (name in form.weekdays) {
            Text(
                name,
                Modifier.weight(1f),
                style = MaterialTheme.typography.labelMedium,
                color = colours.muted.shown,
                textAlign = TextAlign.Center,
            )
        }
    }
    for (week in form.days.chunked(7)) {
        Row {
            for (cell in week) {
                Box(Modifier.weight(1f), contentAlignment = Alignment.Center) {
                    Box(
                        Modifier.size(44.dp)
                            .clip(CircleShape)
                            .background(
                                if (cell.chosen) MaterialTheme.colorScheme.primary
                                else colours.raised.shown
                            )
                            .clickable { onDay(cell.day) }
                            .testTag(cell.day)
                            .semantics { selected = cell.chosen },
                        contentAlignment = Alignment.Center,
                    ) {
                        Text(
                            cell.number.toString(),
                            color =
                                when {
                                    cell.chosen -> MaterialTheme.colorScheme.onPrimary
                                    cell.today -> colours.accent.shown
                                    cell.within -> colours.text.shown
                                    else -> colours.muted.shown
                                },
                            fontWeight = if (cell.today) FontWeight.Bold else null,
                        )
                    }
                }
            }
        }
    }
}
