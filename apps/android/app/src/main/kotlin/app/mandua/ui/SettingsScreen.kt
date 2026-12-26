package app.mandua.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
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
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.About
import app.mandua.core.Settings
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

private val Accents = listOf("violet", "blue", "green", "orange")

@Composable
fun SettingsScreen(actions: Actions) {
    val model = actions.model
    val settings by model.settings.collectAsState()
    val sync by model.sync.collectAsState()
    fun change(now: Settings) = model.change(now)
    Column(Modifier.fillMaxSize()) {
        Bar(Command.Settings.title, actions::back)
        Column(Modifier.verticalScroll(rememberScrollState())) {
            Heading("Appearance")
            Switched("Light theme", "", settings.light) { actions.run(Command.Theme) }
            Row(Modifier.padding(horizontal = 20.dp)) {
                for (accent in Accents) {
                    FilterChip(
                        settings.accent == accent,
                        { change(settings.copy(accent = accent)) },
                        { Text(accent.replaceFirstChar(Char::uppercase)) },
                        Modifier.padding(end = 8.dp),
                    )
                }
            }
            Heading("Notes")
            Switched("Live preview", "Hide Markdown symbols away from the cursor", settings.livePreview) {
                actions.run(Command.LivePreview)
            }
            Switched("Formatting bar", "", settings.formatBar) { actions.run(Command.FormatBar) }
            Switched("Backlinks", "Notes that link to the open one", settings.backlinks) {
                actions.run(Command.Backlinks)
            }
            Heading("Synchronization")
            Switched(
                "Automatic",
                "While the app is open, and every now and then when it is not",
                settings.autoSync,
            ) {
                change(settings.copy(autoSync = it))
            }
            Chosen(
                if (sync.connected) "Change Server" else "Connect to Server",
                if (sync.connected) sync.told else "For the same notes on every device",
            ) {
                actions.run(Command.SetUpSync)
            }
            if (sync.connected) {
                Chosen("Add Another Device", "Show the code that connects it") {
                    actions.run(Command.AddDevice)
                }
            }
            Heading("Mandu'a")
            Chosen(Command.About.title, "") { actions.run(Command.About) }
            Gap(32)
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
private fun Names(name: String, details: String, modifier: Modifier) =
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
private fun Chosen(name: String, details: String, onClick: () -> Unit) {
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
                "Your notes, on your devices, encrypted end to end.\nCommit ${told.commit}",
                Modifier.padding(vertical = 8.dp),
                style = MaterialTheme.typography.bodyMedium,
            )
            TextButton({ actions.places.go(Place.Licences) }) { Text("Licences") }
            Text("Made with", style = MaterialTheme.typography.labelLarge)
            Text(
                (told.libraries + "Jetpack Compose, AndroidX and Kotlin").joinToString("\n"),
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
        Bar("Licences", actions::back)
        LazyColumn(Modifier.padding(horizontal = 24.dp)) {
            items(lines) { Text(it, style = MaterialTheme.typography.bodySmall) }
        }
    }
}
