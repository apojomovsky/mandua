package app.mandua.ui

import androidx.activity.BackEventCompat
import androidx.activity.compose.PredictiveBackHandler
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.ContentTransform
import androidx.compose.animation.EnterTransition
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.SeekableTransitionState
import androidx.compose.animation.core.rememberTransition
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.SnackbarResult
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTagsAsResourceId
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.tr
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull

/** Asks to allow notifications once there is something to remind of, and nothing is being typed. */
@Composable
private fun AskToNotify(actions: Actions) {
    val reminds by actions.model.reminds.collectAsState()
    val settings by actions.model.settings.collectAsState()
    var asked by remember { mutableStateOf(actions.askedToNotify) }
    val calm = actions.places.here in roots
    // Not over what somebody is writing.
    val typing = WindowInsets.ime.getBottom(LocalDensity.current) > 0
    if (!reminds || !settings.reminders || actions.notifies || asked || !calm || typing) return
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
    val scope = rememberCoroutineScope()

    LaunchedEffect(note == null) {
        // It was deleted somewhere else, or by the user.
        if (note == null && places.has(Place.Note)) places.leaveNote()
    }
    LaunchedEffect(message) {
        val now = message ?: return@LaunchedEffect
        val long =
            if (now.warning || now.undo.isNotEmpty() || now.task || now.moved || now.made != null)
                SnackbarDuration.Long
            else SnackbarDuration.Short
        val answer =
            snackbar.showSnackbar(
                now.text,
                actionLabel =
                    when {
                        now.task || now.moved || now.made != null -> Command.Undo.title
                        now.undo.isEmpty() -> null
                        now.lasting -> tr("Restore")
                        else -> Command.Undo.title
                    },
                withDismissAction = now.lasting,
                duration = if (now.lasting) SnackbarDuration.Indefinite else long,
            )
        model.told(now)
        if (answer == SnackbarResult.ActionPerformed) {
            if (now.made != null) model.unmake(now.made.first, now.made.second)
            else if (now.task) model.undoTask()
            else if (now.moved) model.moveBack()
            else model.restore(listOf(now.undo)) { actions.revealed = it }
        }
    }
    LaunchedEffect(Unit) {
        // It tells how long ago it was.
        while (true) {
            delay(30_000)
            model.readSync()
            model.passTime()
        }
    }
    val keyboard = LocalSoftwareKeyboardController.current
    DisposableEffect(actions, focus, keyboard) {
        actions.rest = {
            focus.clearFocus()
            keyboard?.hide()
        }
        onDispose { actions.rest = null }
    }
    val screens = remember { SeekableTransitionState(places.here) }
    // To the side where the finger goes, or 0 if there is no finger.
    var side by remember { mutableIntStateOf(0) }
    LaunchedEffect(places.here) {
        screens.animateTo(places.here)
        side = 0
    }
    PredictiveBackHandler(places.canLeave) { gesture ->
        val from = places.here
        val to = actions.preview
        try {
            gesture.collect {
                if (to == null) return@collect
                side = if (it.swipeEdge == BackEventCompat.EDGE_RIGHT) -1 else 1
                screens.seekTo(it.progress, to)
            }
        } catch (left: CancellationException) {
            // This is over, but not the screen.
            scope.launch {
                screens.animateTo(places.here)
                side = 0
            }
            throw left
        }
        focus.clearFocus()
        actions.back()
        if (side == 0) return@PredictiveBackHandler
        // A note that could not be saved stays.
        withTimeoutOrNull(3000) { snapshotFlow { places.here }.first { it != from } }
            ?: screens.animateTo(from)
    }
    Look(colours, settings.light) {
        val under = if (places.here == Place.Notes) colours.sidebar else colours.surface
        // Room for the keyboard is worth more than the bar.
        val typing = WindowInsets.ime.getBottom(LocalDensity.current) > 0
        val table = actions.tables.form
        val bar = places.here in roots && !typing && table == null
        val sides = if (bar) WindowInsetsSides.Top + WindowInsetsSides.Horizontal else null
        val insets = WindowInsets.safeDrawing
        CompositionLocalProvider(LocalContentColor provides colours.text.shown) {
            Column(
                Modifier.fillMaxSize().background(under.shown).semantics {
                    testTagsAsResourceId = true
                }
            ) {
                Box(
                    Modifier.weight(1f)
                        .fillMaxWidth()
                        .windowInsetsPadding(if (sides == null) insets else insets.only(sides))
                ) {
                    rememberTransition(screens, "screen").AnimatedContent(
                        // What is behind the form is not there for who hears the screen.
                        if (table == null) Modifier else Modifier.clearAndSetSemantics {},
                        transitionSpec = {
                            if (side == 0) fadeIn(tween(120)) togetherWith fadeOut(tween(80))
                            else
                                ContentTransform(
                                    EnterTransition.None,
                                    slideOutHorizontally(tween(200, easing = LinearEasing)) {
                                        it * side
                                    },
                                    // The one that leaves is over it.
                                    targetContentZIndex = -1f,
                                )
                        },
                        contentKey = { it::class },
                    ) { place ->
                        val ground = if (place == Place.Notes) colours.sidebar else colours.surface
                        Box(Modifier.fillMaxSize().background(ground.shown)) {
                            when (place) {
                                Place.Home -> HomeScreen(actions)
                                Place.Notes -> NotesScreen(actions)
                                Place.Tasks -> TasksScreen(actions)
                                Place.Find -> FindScreen(actions)
                                Place.Note -> NoteScreen(actions)
                                Place.Setup -> SetupScreen(actions)
                                Place.AddDevice -> AddDeviceScreen(actions)
                                Place.Devices -> DevicesScreen(actions)
                                Place.Trash -> TrashScreen(actions)
                                is Place.Trashed -> TrashedScreen(actions, place.id)
                                Place.Settings -> SettingsScreen(actions)
                                Place.About -> AboutScreen(actions)
                                Place.Licences -> LicencesScreen(actions)
                                is Place.Diagram -> DiagramScreen(actions, place)
                            }
                        }
                    }
                    if (table != null) TableScreen(actions, table) else AskToNotify(actions)
                    SnackbarHost(
                        snackbar,
                        Modifier.align(Alignment.BottomCenter)
                            .padding(bottom = if (places.here in roots) 84.dp else 56.dp),
                    )
                }
                if (bar) PlacesBar(actions)
            }
        }
    }
}

/** The places of the app, at the bottom. */
@Composable
private fun PlacesBar(actions: Actions) {
    val colours = LocalColours.current
    val board by actions.model.tasks.collectAsState()
    val sides = WindowInsetsSides.Bottom + WindowInsetsSides.Horizontal
    Row(
        Modifier.fillMaxWidth()
            .background(colours.sidebar.shown)
            .windowInsetsPadding(WindowInsets.safeDrawing.only(sides))
            .heightIn(min = 64.dp)
            .selectableGroup()
    ) {
        listOf(
                Triple(Place.Home, Command.Home, R.drawable.icon_home),
                Triple(Place.Notes, Command.Notes, R.drawable.icon_note),
                Triple(Place.Tasks, Command.TaskLists, R.drawable.icon_check_box),
            )
            .forEach { (place, command, icon) ->
                val here = actions.places.here == place
                Column(
                    Modifier.weight(1f)
                        .selectable(here, role = Role.Tab) { actions.run(command) }
                        .testTag("place${command.name}")
                        .padding(vertical = 8.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    Box(
                        Modifier.clip(CircleShape)
                            .background(if (here) colours.raised.shown else colours.sidebar.shown)
                            .padding(horizontal = 18.dp, vertical = 4.dp)
                    ) {
                        Sign(
                            icon,
                            Modifier.size(22.dp),
                            if (here) colours.accent.shown else colours.muted.shown,
                        )
                        if (place == Place.Tasks && board.count > 0) {
                            Text(
                                board.count.toString(),
                                Modifier.align(Alignment.TopEnd)
                                    .offset(x = 14.dp, y = (-4).dp)
                                    .testTag("due"),
                                style = MaterialTheme.typography.labelSmall,
                                color = colours.accent.shown,
                            )
                        }
                    }
                    Text(
                        command.title,
                        style = MaterialTheme.typography.labelMedium,
                        color = if (here) colours.bright.shown else colours.muted.shown,
                    )
                }
            }
    }
}
