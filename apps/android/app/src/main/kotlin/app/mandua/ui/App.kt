package app.mandua.ui

import androidx.activity.compose.BackHandler
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.SnackbarResult
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTagsAsResourceId
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.core.tr
import kotlinx.coroutines.delay

/** Asks to allow notifications once there is something to remind of, and nothing is being typed. */
@Composable
private fun AskToNotify(actions: Actions) {
    val reminds by actions.model.reminds.collectAsState()
    val settings by actions.model.settings.collectAsState()
    var asked by remember { mutableStateOf(actions.askedToNotify) }
    val calm = actions.places.here == Place.Notes || actions.places.here == Place.Today
    if (!reminds || !settings.reminders || actions.notifies || asked || !calm) return
    ConfirmDialog(
        tr("You have tasks with an hour. Let Mandu'a remind you of them?"),
        tr("Allow Notifications"),
        onDismiss = {
            asked = true
            actions.askedToNotify = true
        },
    ) {
        asked = true
        actions.allowNotifications()
    }
}

/** Everything in the window. */
@OptIn(ExperimentalComposeUiApi::class)
@Composable
fun App(actions: Actions) {
    val model = actions.model
    val settings by model.settings.collectAsState()
    val colours by model.colours.collectAsState()
    val note by model.note.collectAsState()
    val message by model.message.collectAsState()
    val snackbar = remember { SnackbarHostState() }
    val places = actions.places
    val focus = LocalFocusManager.current

    LaunchedEffect(note == null) {
        // It was deleted somewhere else, or by the user.
        if (note == null && places.has(Place.Note)) places.leaveNote()
    }
    LaunchedEffect(message) {
        val now = message ?: return@LaunchedEffect
        val long = if (now.warning || now.trashed) SnackbarDuration.Long else SnackbarDuration.Short
        val answer =
            snackbar.showSnackbar(
                now.text,
                actionLabel = if (now.trashed) Command.Undo.title else null,
                withDismissAction = now.lasting,
                duration = if (now.lasting) SnackbarDuration.Indefinite else long,
            )
        model.told(now)
        if (answer == SnackbarResult.ActionPerformed) actions.run(Command.Restore)
    }
    LaunchedEffect(Unit) {
        // It tells how long ago it was.
        while (true) {
            delay(30_000)
            model.readSync()
            model.passTime()
        }
    }
    BackHandler(places.canLeave) {
        focus.clearFocus()
        actions.back()
    }
    Look(colours, settings.light) {
        val under = if (places.here == Place.Notes) colours.sidebar else colours.surface
        CompositionLocalProvider(LocalContentColor provides colours.text.shown) {
            Box(
                Modifier.fillMaxSize().background(under.shown).safeDrawingPadding().semantics {
                    testTagsAsResourceId = true
                }
            ) {
                AnimatedContent(
                    places.here,
                    transitionSpec = { fadeIn(tween(120)) togetherWith fadeOut(tween(80)) },
                    contentKey = { it::class },
                    label = "screen",
                ) { place ->
                    when (place) {
                        Place.Notes -> NotesScreen(actions)
                        Place.Find -> FindScreen(actions)
                        Place.Note -> NoteScreen(actions)
                        Place.Today -> TodayScreen(actions)
                        Place.Setup -> SetupScreen(actions)
                        Place.AddDevice -> AddDeviceScreen(actions)
                        Place.Devices -> DevicesScreen(actions)
                        Place.Settings -> SettingsScreen(actions)
                        Place.About -> AboutScreen(actions)
                        Place.Licences -> LicencesScreen(actions)
                        is Place.Diagram -> DiagramScreen(actions, place)
                    }
                }
                AskToNotify(actions)
                SnackbarHost(
                    snackbar,
                    Modifier.align(Alignment.BottomCenter)
                        .padding(bottom = if (places.here == Place.Notes) 92.dp else 56.dp),
                )
            }
        }
    }
}
