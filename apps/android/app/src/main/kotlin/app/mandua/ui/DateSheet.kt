package app.mandua.ui

import android.text.format.DateFormat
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
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.FilterChipDefaults
import androidx.compose.material3.LocalMinimumInteractiveComponentSize
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.RadioButton
import androidx.compose.material3.SheetValue
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TimeInput
import androidx.compose.material3.TimePicker
import androidx.compose.material3.rememberBottomSheetState
import androidx.compose.material3.rememberTimePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTagsAsResourceId
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.DateForm
import app.mandua.core.Due
import app.mandua.core.Notebook
import app.mandua.core.tr
import java.time.LocalTime
import java.util.Locale
import kotlinx.coroutines.launch

/**
 * Asks from below when a task is due, at what time and when to remind of it. Everything only
 * chooses, and stays in sight, until the button sets it.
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
    var clock by remember { mutableStateOf(false) }
    var adding by remember { mutableStateOf(false) }
    LaunchedEffect(before) { form = actions.model.askDate { openDateForm(before) } }

    fun step(work: Notebook.() -> DateForm) {
        scope.launch { form = actions.model.askDate(work) ?: return@launch }
    }
    fun accept() {
        val due = form?.answer ?: return
        onDismiss()
        onDue(due)
    }

    val time = form?.answer?.time.orEmpty()
    // The hours and the reminders.
    val rest: @Composable (DateForm) -> Unit = { now ->
        if (now.reminders.isNotEmpty()) {
            Label(tr("Time"))
            Chips {
                for (usual in now.times) {
                    Chip(usual.chosen, usual.time, usual.time) { step { toggleTime(usual.time) } }
                }
                // Any other one, which says itself once it is chosen.
                val other = time.isNotEmpty() && now.times.none { it.chosen }
                Chip(other, if (other) time else tr("Other..."), "otherTime") { clock = true }
                if (other) {
                    SignButton(R.drawable.icon_close, tr("No time")) {
                        step { toggleTime(time) }
                    }
                }
            }
            Label(tr("Remind"))
            Chips {
                for ((i, one) in now.reminders.withIndex()) {
                    Chip(one.chosen, one.label, "remind$i") { step { toggleReminder(i) } }
                }
                Chip(false, tr("Add..."), "addReminder") { adding = true }
            }
            Silent(actions)
        }
    }

    // Below a long calendar nobody would find them. Only a phone on its side lacks the room.
    val pinned = LocalWindowInfo.current.containerDpSize.height >= 480.dp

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
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                keyboardActions = KeyboardActions(onDone = { accept() }),
            )
            if (query.isEmpty()) {
                Chips {
                    for ((i, choice) in now.choices.withIndex()) {
                        Chip(i == now.selected, choice.label, "sheetChoice$i") {
                            step { chooseDate(i) }
                        }
                    }
                }
                Calendar(now, { months -> step { turnMonth(months) } }) { day ->
                    step { pickDay(day) }
                }
            } else {
                for ((i, choice) in now.choices.withIndex()) {
                    Choice(choice, i == now.selected) { step { chooseDate(i) } }
                }
                if (now.choices.isEmpty()) {
                    Text(
                        tr("No such date"),
                        Modifier.padding(vertical = 14.dp),
                        color = LocalColours.current.muted.shown,
                    )
                }
            }
            if (!pinned) rest(now)
        }
        if (clock) {
            Clock(time, { clock = false }) {
                clock = false
                // The one of the field for dates would win otherwise.
                step { if (it == time) typeTime(it) else toggleTime(it) }
            }
        }
        if (adding) {
            AnyReminder(now, { adding = false }) { count, unit ->
                adding = false
                step { addReminder(count, unit) }
            }
        }
        // Always in sight.
        if (pinned) {
            Column(Modifier.semantics { testTagsAsResourceId = true }.padding(horizontal = 20.dp)) {
                rest(now)
            }
        }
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
                { accept() },
                Modifier.padding(start = 12.dp).testTag("set"),
                enabled = now.answer != null,
            ) {
                Text(Command.SetDate.title.removeSuffix("..."))
            }
        }
    }
}

@Composable
private fun Label(text: String) {
    Text(
        text,
        Modifier.padding(top = 8.dp),
        style = MaterialTheme.typography.labelLarge,
        color = LocalColours.current.muted.shown,
    )
}

@Composable
private fun Chip(chosen: Boolean, label: String, tag: String, onClick: () -> Unit) {
    FilterChip(
        chosen,
        onClick,
        { Text(label) },
        Modifier.testTag(tag),
        border =
            FilterChipDefaults.filterChipBorder(
                enabled = true,
                selected = chosen,
                borderColor = LocalColours.current.muted.shown.copy(alpha = 0.5f),
            ),
    )
}

@Composable
private fun Chips(content: @Composable () -> Unit) {
    // They wrap, and with the usual room for a finger they would take that of the calendar.
    CompositionLocalProvider(LocalMinimumInteractiveComponentSize provides 40.dp) {
        FlowRow(
            Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            itemVerticalAlignment = Alignment.CenterVertically,
        ) {
            content()
        }
    }
}

/** Says that reminders would not be seen, and leads to what changes that. */
@Composable
private fun Silent(actions: Actions) {
    val settings by actions.model.settings.collectAsState()
    val text =
        when {
            !settings.reminders -> tr("Reminders are off on this phone")
            !actions.notifies -> tr("Android blocks notifications, so nothing reminds")
            else -> return
        }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(
            text,
            Modifier.weight(1f),
            style = MaterialTheme.typography.bodyMedium,
            color = LocalColours.current.muted.shown,
        )
        TextButton(
            {
                if (settings.reminders) actions.allowNotifications()
                else actions.model.change(settings.copy(reminders = true))
            },
            Modifier.testTag("allow"),
        ) {
            Text(if (settings.reminders) tr("Allow") else tr("Turn On"))
        }
    }
}

/** A reminder of any length: how many of what. */
@OptIn(ExperimentalComposeUiApi::class)
@Composable
private fun AnyReminder(form: DateForm, onDismiss: () -> Unit, onAdd: (String, Int) -> Unit) {
    var count by remember { mutableStateOf(if (form.units.size > 2) "15" else "1") }
    var unit by remember { mutableIntStateOf(0) }
    val valid = (count.toIntOrNull() ?: 0) > 0
    AlertDialog(
        onDismiss,
        modifier = Modifier.semantics { testTagsAsResourceId = true },
        title = { Text(tr("Add a reminder")) },
        text = {
            Column {
                OutlinedTextField(
                    count,
                    { typed -> count = typed.filter { it in '0'..'9' }.take(3) },
                    Modifier.fillMaxWidth().testTag("count"),
                    label = { Text(tr("How many")) },
                    singleLine = true,
                    keyboardOptions =
                        KeyboardOptions(
                            keyboardType = KeyboardType.Number,
                            imeAction = ImeAction.Done,
                        ),
                    keyboardActions = KeyboardActions(onDone = { if (valid) onAdd(count, unit) }),
                )
                Column(Modifier.padding(top = 8.dp).selectableGroup()) {
                    for ((i, name) in form.units.withIndex()) {
                        Row(
                            Modifier.fillMaxWidth()
                                .selectable(i == unit, role = Role.RadioButton) { unit = i }
                                .heightIn(min = 48.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            RadioButton(i == unit, null)
                            Text(name, Modifier.padding(start = 12.dp))
                            if (i == unit) {
                                Text(
                                    " " + form.hint,
                                    color = LocalColours.current.muted.shown,
                                )
                            }
                        }
                    }
                }
            }
        },
        dismissButton = { TextButton(onDismiss) { Text(tr("Cancel")) } },
        confirmButton = {
            TextButton({ onAdd(count, unit) }, Modifier.testTag("add"), enabled = valid) {
                Text(tr("Add"))
            }
        },
    )
}

/** A clock to touch, or fields to type in, for any time. */
@OptIn(ExperimentalMaterial3Api::class, ExperimentalComposeUiApi::class)
@Composable
private fun Clock(time: String, onDismiss: () -> Unit, onTime: (String) -> Unit) {
    val at = remember {
        runCatching { LocalTime.parse(time) }
            .getOrElse { LocalTime.now().plusHours(1).withMinute(0) }
    }
    // Follows the phone in showing 24 hours, or 12 and a half of the day.
    val state =
        rememberTimePickerState(at.hour, at.minute, DateFormat.is24HourFormat(LocalContext.current))
    var typing by remember { mutableStateOf(false) }
    AlertDialog(
        onDismiss,
        modifier = Modifier.semantics { testTagsAsResourceId = true },
        text = {
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                if (typing) TimeInput(state) else TimePicker(state)
            }
        },
        dismissButton = {
            Row {
                TextButton({ typing = !typing }) {
                    Text(if (typing) tr("Clock") else tr("Type It"))
                }
                TextButton(onDismiss) { Text(tr("Cancel")) }
            }
        },
        confirmButton = {
            TextButton(
                { onTime("%02d:%02d".format(Locale.ROOT, state.hour, state.minute)) },
                Modifier.testTag("setTime"),
            ) {
                Text(tr("Set Time"))
            }
        },
    )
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
    // The last week is often of the next month only.
    for (week in form.days.chunked(7).filter { week -> week.any { it.within } }) {
        Row {
            for (cell in week) {
                Box(Modifier.weight(1f), contentAlignment = Alignment.Center) {
                    Box(
                        Modifier.size(40.dp)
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
                            Modifier.clearAndSetSemantics { contentDescription = cell.name },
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
