package app.mandua.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.LanguageSettings
import app.mandua.Model
import app.mandua.R
import app.mandua.core.About
import app.mandua.core.CoreException
import app.mandua.core.Language
import app.mandua.core.PdfFormat
import app.mandua.core.SavedCopy
import app.mandua.core.Settings
import app.mandua.core.TrashPeriod
import app.mandua.core.tr
import app.mandua.languageName
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

private val Accents = listOf("coral", "violet", "blue", "green", "orange")

@Composable
fun SettingsScreen(actions: Actions) {
    val model = actions.model
    val settings by model.settings.collectAsState()
    val sync by model.sync.collectAsState()
    Column(Modifier.fillMaxSize()) {
        Bar(Command.Settings.title, actions::back)
        Column(Modifier.verticalScroll(rememberScrollState())) {
            Heading(tr("Appearance"))
            Text(
                tr("Theme"),
                Modifier.padding(start = 20.dp, end = 20.dp, top = 12.dp),
                style = MaterialTheme.typography.bodyLarge,
            )
            FlowRow(Modifier.padding(horizontal = 20.dp)) {
                for ((theme, name) in
                    listOf(
                        "system" to tr("System"),
                        "light" to tr("Light"),
                        "dark" to tr("Dark"),
                    )) {
                    FilterChip(
                        settings.theme == theme,
                        { model.set { copy(theme = theme) } },
                        { Text(name) },
                        // Both rows have one called the same.
                        Modifier.padding(end = 8.dp).testTag("theme-$theme"),
                    )
                }
            }
            Text(
                tr("Accent colour"),
                Modifier.padding(start = 20.dp, end = 20.dp, top = 12.dp),
                style = MaterialTheme.typography.bodyLarge,
            )
            FlowRow(Modifier.padding(horizontal = 20.dp)) {
                for (accent in Accents) {
                    FilterChip(
                        settings.accent == accent,
                        { model.set { copy(accent = accent) } },
                        { Text(tr(accent).replaceFirstChar(Char::uppercase)) },
                        Modifier.padding(end = 8.dp),
                    )
                }
            }
            Text(
                tr("Language"),
                Modifier.padding(start = 20.dp, end = 20.dp, top = 12.dp),
                style = MaterialTheme.typography.bodyLarge,
            )
            FlowRow(Modifier.padding(horizontal = 20.dp)) {
                for (language in LanguageSettings) {
                    FilterChip(
                        settings.language == language,
                        { actions.speak(language) },
                        { Text(languageName(language)) },
                        Modifier.padding(end = 8.dp).testTag("language-$language"),
                    )
                }
            }
            Heading(tr("Notes"))
            Switched(
                tr("Live preview"),
                tr("Hide Markdown symbols away from the cursor"),
                settings.livePreview,
            ) {
                actions.run(Command.LivePreview)
            }
            Switched(tr("Formatting bar"), "", settings.formatBar) {
                actions.run(Command.FormatBar)
            }
            Switched(tr("Backlinks"), tr("Notes that link to the open one"), settings.backlinks) {
                actions.run(Command.Backlinks)
            }
            Switched(tr("Open on Home"), "", settings.startHome) { on ->
                model.set { copy(startHome = on) }
            }
            Chosen(Command.TrashView.title, tr("What was deleted, to restore or erase it")) {
                actions.run(Command.TrashView)
            }
            TrashSetting(model)
            Chosen(Command.SaveCopy.title.removeSuffix("..."), tr("All your notes in one file")) {
                actions.run(Command.SaveCopy)
            }
            Chosen(
                Command.BringBackCopy.title.removeSuffix("..."),
                tr("Adds its notes and replaces none"),
            ) {
                actions.run(Command.BringBackCopy)
            }
            Heading(tr("Reminders"))
            Switched(
                tr("Remind of tasks"),
                tr("On this phone, when they are due"),
                settings.reminders,
            ) { on ->
                model.set { copy(reminders = on) }
            }
            if (settings.reminders && !actions.notifies) {
                Chosen(
                    tr("Allow Notifications"),
                    tr("Android blocks those of Mandu'a, so nothing reminds"),
                    actions::allowNotifications,
                )
            } else if (settings.reminders && !actions.exact) {
                Chosen(
                    tr("On the Minute"),
                    tr(
                        "Android may delay reminders while the phone sleeps, unless you allow alarms"
                    ),
                    actions::allowExact,
                )
            }
            PdfSettings(model)
            Heading(tr("Synchronization"))
            Switched(
                tr("Automatic"),
                tr("While the app is open, and every now and then when it is not"),
                settings.autoSync,
            ) { on ->
                model.set { copy(autoSync = on) }
            }
            if (!sync.connected) {
                Chosen(
                    Command.ConnectComputer.title.removeSuffix("..."),
                    tr("With nothing else, on the same Wi-Fi"),
                ) {
                    actions.run(Command.ConnectComputer)
                }
            }
            Chosen(
                if (sync.connected) tr("Change Always-On Device")
                else tr("Connect an Always-On Device"),
                if (sync.connected) sync.told else tr("For the same notes on every device"),
            ) {
                actions.run(Command.SetUpSync)
            }
            if (sync.connected) {
                Chosen(tr("Devices"), tr("Those that share your notes")) {
                    actions.run(Command.Devices)
                }
                Chosen(tr("Add Another Device"), tr("Show the code that connects it")) {
                    actions.run(Command.AddDevice)
                }
            }
            Heading("Mandu'a")
            Chosen(Command.About.title, "") { actions.run(Command.About) }
            Gap(32)
        }
    }
    actions.copied?.let { CopyDialog(it, actions) }
}

/** The copy is ready: asks where to. */
@Composable
private fun CopyDialog(copied: SavedCopy, actions: Actions) {
    fun close() {
        actions.copied = null
    }
    AlertDialog(
        onDismissRequest = ::close,
        title = { Text(copied.told) },
        text = {
            Text(
                tr(
                    "Whoever opens this file can read your notes. Keep it somewhere other than this device."
                )
            )
        },
        confirmButton = {
            TextButton({
                close()
                actions.store(copied.file)
            }) {
                Text(tr("Save"))
            }
        },
        dismissButton = {
            TextButton({
                close()
                actions.share(copied.file)
            }) {
                Text(tr("Share"))
            }
        },
    )
}

private fun papers() =
    listOf(
        "a4" to "A4",
        "a5" to "A5",
        "letter" to tr("Letter"),
        "legal" to tr("Legal"),
        "phone" to tr("Phone"),
    )

private val Margins = listOf(12.0, 15.0, 18.0, 22.0, 25.0, 30.0)
private val TextSizes = listOf(9.0, 10.0, 10.5, 11.0, 12.0, 14.0)

private fun written(number: Double) = number.toString().removeSuffix(".0")

/** How long the trash keeps things. */
@Composable
private fun TrashSetting(model: Model) {
    var period by remember { mutableStateOf<TrashPeriod?>(null) }
    var asking by remember { mutableStateOf(false) }
    LaunchedEffect(Language.changes) { period = model.trashPeriod() }
    val now = period ?: return
    val other = -1
    Choices(
        tr("Erase from the trash"),
        now.choices.map { it.days to it.name } + (other to tr("Other...")),
        now.days,
    ) {
        if (it == other) asking = true else model.keepTrash(it) { kept -> period = kept }
    }
    Text(
        now.notice.ifEmpty { now.about },
        Modifier.padding(horizontal = 20.dp),
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
    if (asking) {
        NameDialog(
            tr("After how many days?"),
            tr("Choose"),
            hint = tr("From {0} to {1} days", 7, 3650),
            onDismiss = { asking = false },
        ) { typed ->
            // Whatever makes no sense is told by the core.
            model.keepTrash(typed.toIntOrNull() ?: 1) { period = it }
        }
    }
}

@Composable
private fun PdfSettings(model: Model) {
    var format by remember { mutableStateOf<PdfFormat?>(null) }
    var problem by remember { mutableStateOf("") }
    LaunchedEffect(Unit) {
        try {
            format = model.pdfFormat()
        } catch (error: CoreException) {
            problem = error.message.orEmpty()
        }
    }
    Heading(tr("PDF files: custom format"))
    if (problem.isNotEmpty()) {
        Text(problem, Modifier.padding(horizontal = 20.dp), MaterialTheme.colorScheme.error)
    }
    val now = format ?: return
    fun change(what: PdfFormat.() -> PdfFormat) = model.setPdf(what) { format = it }
    Choices(tr("Paper"), papers(), now.paper) { chosen -> change { copy(paper = chosen) } }
    // One that was written by hand is there too.
    fun numbers(usual: List<Double>, one: Double) =
        (usual + one).distinct().sorted().map { it to written(it) }
    Choices(tr("Margin (mm)"), numbers(Margins, now.margin), now.margin) { chosen ->
        change { copy(margin = chosen) }
    }
    Choices(tr("Text size"), numbers(TextSizes, now.textSize), now.textSize) { chosen ->
        change { copy(textSize = chosen) }
    }
    Switched(tr("Page numbers"), "", now.pageNumbers) { chosen ->
        change { copy(pageNumbers = chosen) }
    }
    Switched(tr("Table of contents"), "", now.contents) { chosen ->
        change { copy(contents = chosen) }
    }
}

@Composable
private fun <T> Choices(
    name: String,
    choices: List<Pair<T, String>>,
    now: T,
    onChoose: (T) -> Unit,
) {
    Text(
        name,
        Modifier.padding(start = 20.dp, end = 20.dp, top = 12.dp),
        style = MaterialTheme.typography.bodyLarge,
    )
    FlowRow(Modifier.padding(horizontal = 20.dp)) {
        for ((choice, title) in choices) {
            FilterChip(
                now == choice,
                { onChoose(choice) },
                { Text(title) },
                Modifier.padding(end = 8.dp),
            )
        }
    }
}

@Composable
private fun Heading(text: String) =
    Text(
        text,
        Modifier.padding(start = 20.dp, top = 20.dp, bottom = 4.dp).semantics { heading() },
        style = MaterialTheme.typography.labelLarge,
        color = MaterialTheme.colorScheme.primary,
    )

@Composable
fun Names(name: String, details: String, modifier: Modifier) =
    Column(modifier) {
        Text(name, style = MaterialTheme.typography.bodyLarge)
        if (details.isNotEmpty()) {
            Text(
                details,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }

@Composable
private fun Switched(name: String, details: String, value: Boolean, onChange: (Boolean) -> Unit) {
    Row(
        Modifier.fillMaxWidth()
            .toggleable(value, role = Role.Switch, onValueChange = onChange)
            .heightIn(min = 56.dp)
            .padding(horizontal = 20.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Names(name, details, Modifier.weight(1f).padding(end = 16.dp))
        Switch(value, null)
    }
}

@Composable
fun Chosen(name: String, details: String, onClick: () -> Unit) {
    Row(
        Modifier.fillMaxWidth()
            .clickable(onClick = onClick)
            .heightIn(min = 56.dp)
            .padding(horizontal = 20.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Names(name, details, Modifier.weight(1f))
    }
}

@Composable
fun AboutScreen(actions: Actions) {
    val about by produceState<About?>(null) { value = actions.model.about() }
    val light = actions.model.settings.collectAsState().value.light
    Column(Modifier.fillMaxSize()) {
        Bar(Command.About.title, actions::back)
        Column(Modifier.verticalScroll(rememberScrollState()).padding(horizontal = 24.dp)) {
            Image(
                painterResource(if (light) R.drawable.logo_light else R.drawable.logo_dark),
                null,
                Modifier.width(120.dp).padding(vertical = 16.dp),
            )
            val told = about ?: return@Column
            Text("Mandu'a ${told.version}", style = MaterialTheme.typography.titleLarge)
            Text(
                tr("Your notes, on your devices, encrypted end to end.") +
                    "\nCommit ${told.commit}",
                Modifier.padding(vertical = 8.dp),
                style = MaterialTheme.typography.bodyMedium,
            )
            Text(tr("Author") + ": " + told.author, style = MaterialTheme.typography.bodyMedium)
            Text(
                buildAnnotatedString {
                    append(told.made.substringBefore(told.heart))
                    withStyle(SpanStyle(color = Color(0xFF000000 or told.heartColour.toLong()))) {
                        // The second one keeps Android from drawing a picture instead.
                        append(told.heart + "\uFE0E")
                    }
                    append(told.made.substringAfter(told.heart))
                },
                Modifier.clickable { actions.openAddress(told.address) }.padding(vertical = 8.dp),
                color = MaterialTheme.colorScheme.primary,
                style = MaterialTheme.typography.bodyMedium,
            )
            TextButton({ actions.places.go(Place.Licences) }) { Text(tr("Licences")) }
            Text(tr("Made with"), style = MaterialTheme.typography.labelLarge)
            Text(
                (told.libraries + tr("Jetpack Compose, AndroidX and Kotlin")).joinToString("\n"),
                Modifier.padding(vertical = 8.dp),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}

/** Those of everything that is inside of the app. */
@Composable
fun LicencesScreen(actions: Actions) {
    val assets = LocalContext.current.assets
    val lines by
        produceState(emptyList<String>()) {
            value =
                withContext(Dispatchers.IO) {
                    assets.open("licences.txt").bufferedReader().use { it.readLines() }
                }
        }
    Column(Modifier.fillMaxSize()) {
        Bar(tr("Licences"), actions::back)
        LazyColumn(Modifier.padding(horizontal = 24.dp)) {
            items(lines) { Text(it, style = MaterialTheme.typography.bodySmall) }
        }
    }
}
