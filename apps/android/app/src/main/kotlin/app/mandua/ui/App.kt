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
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.layout.wrapContentWidth
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.SnackbarResult
import androidx.compose.material3.Text
import androidx.compose.material3.VerticalDivider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.movableContentOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTagsAsResourceId
import androidx.compose.ui.unit.Dp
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
            else model.restore(now.undo) { actions.revealed = it }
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
    val width = LocalWindowInfo.current.containerSize.width
    val wide = with(LocalDensity.current) { width.toDp() } >= WIDE
    SideEffect { actions.wide = wide }
    // Turning the tablet moves it with what is being typed, instead of beginning again.
    val open = remember {
        movableContentOf { onList: (() -> Unit)? -> NoteScreen(actions, onList) }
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
        val inSight = places.here in roots || wide && places.here == Place.Note
        val top = wide && inSight && !typing && table == null
        val bar = !wide && inSight && !typing && table == null
        val sides = if (bar) WindowInsetsSides.Top + WindowInsetsSides.Horizontal else null
        val insets = WindowInsets.safeDrawing
        CompositionLocalProvider(
            LocalContentColor provides colours.text.shown,
            LocalWide provides wide,
        ) {
            Column(
                Modifier.fillMaxSize().background(under.shown).semantics {
                    testTagsAsResourceId = true
                }
            ) {
                if (top) TopRow(actions, settings.light)
                Box(
                    Modifier.weight(1f)
                        .fillMaxWidth()
                        .then(
                            if (top)
                                Modifier.consumeWindowInsets(insets.only(WindowInsetsSides.Top))
                            else Modifier
                        )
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
                        // Beside each other, they are one.
                        contentKey = {
                            if (wide && it == Place.Note) Place.Notes::class else it::class
                        },
                    ) { place ->
                        val ground = if (place == Place.Notes) colours.sidebar else colours.surface
                        // Lines as long as a tablet are hard to read.
                        val whole = place in BESIDE || place is Place.Diagram
                        Box(
                            Modifier.fillMaxSize()
                                .background(ground.shown)
                                .wrapContentWidth()
                                .widthIn(max = if (wide && !whole) READABLE else Dp.Unspecified)
                                .fillMaxWidth()
                        ) {
                            when (place) {
                                Place.Home -> HomeScreen(actions)
                                Place.Notes,
                                Place.Note -> NotesAndNote(actions, place, open)
                                Place.Tasks -> TasksScreen(actions)
                                Place.Find -> FindScreen(actions)
                                Place.Setup -> SetupScreen(actions)
                                Place.AddDevice -> AddDeviceScreen(actions)
                                Place.Devices -> DevicesScreen(actions)
                                Place.Away -> AwayScreen(actions)
                                Place.AwayPage -> AwayPageScreen(actions)
                                Place.Trash -> TrashScreen(actions)
                                is Place.Trashed -> TrashedScreen(actions, place.id)
                                Place.Settings -> SettingsScreen(actions)
                                Place.About -> AboutScreen(actions)
                                Place.Licences -> LicencesScreen(actions)
                                is Place.Diagram -> DiagramScreen(actions, place)
                            }
                        }
                    }
                    FolderDialog(model)
                    MakingDialog(actions)
                    if (table != null) TableScreen(actions, table) else AskToNotify(actions)
                    SnackbarHost(
                        snackbar,
                        Modifier.align(Alignment.BottomCenter)
                            .padding(bottom = if (places.here in roots && !wide) 84.dp else 56.dp),
                    )
                }
                if (bar) PlacesBar(actions)
            }
        }
    }
}

/** Asks for a task or a note, from any place. */
@Composable
private fun MakingDialog(actions: Actions) {
    val making = actions.making ?: return
    val task = making == Command.NewTask
    NameDialog(
        making.title.removeSuffix("..."),
        if (task) tr("Add") else tr("Create"),
        hint =
            if (task) tr("Such as Pay rent friday 9pm")
            else tr("A / makes folders, as in work/Plan"),
        onDismiss = { actions.making = null },
    ) {
        if (task) actions.model.addTask(it) else actions.showNote(actions.model.create(it))
    }
}

/** The list of notes and the open one: both if there is room, or else one of them. */
@Composable
private fun NotesAndNote(
    actions: Actions,
    place: Place,
    open: @Composable ((() -> Unit)?) -> Unit,
) {
    val wide = LocalWide.current
    var list by rememberSaveable { mutableStateOf(true) }
    val note by actions.model.note.collectAsState()
    SideEffect {
        actions.besideList = wide && (list || place == Place.Notes)
        actions.toggleList = if (wide) ({ list = !list }) else null
    }
    if (!wide) {
        if (place == Place.Note) open(null) else NotesScreen(actions)
        return
    }
    // With nothing beside it, it cannot be hidden.
    val shown = list || place == Place.Notes
    Beside({ NotesScreen(actions, note?.id) }, shown) {
        if (place == Place.Note) {
            Box(Modifier.fillMaxSize(), Alignment.TopCenter) {
                Box(Modifier.widthIn(max = READABLE)) {
                    open { actions.run(Command.ToggleSidebar) }
                }
            }
        } else {
            Box(Modifier.fillMaxSize(), Alignment.Center) {
                Text(tr("No note is open"), color = LocalColours.current.muted.shown)
            }
        }
    }
}

/** Shows [list] at the left of [content] in a wide window, or else only [content]. */
@Composable
fun Beside(
    list: @Composable () -> Unit,
    shown: Boolean = true,
    content: @Composable ColumnScope.() -> Unit,
) {
    val colours = LocalColours.current
    Row(Modifier.fillMaxSize()) {
        if (LocalWide.current && shown) {
            Box(Modifier.width(320.dp).fillMaxHeight().background(colours.sidebar.shown)) { list() }
            VerticalDivider()
        }
        Column(
            Modifier.weight(1f).fillMaxHeight().background(colours.surface.shown),
            content = content,
        )
    }
}

/** The places of the app in a wide window, over all, as on a computer. */
@Composable
private fun TopRow(actions: Actions, light: Boolean) {
    val colours = LocalColours.current
    val board by actions.model.tasks.collectAsState()
    val sides = WindowInsetsSides.Top + WindowInsetsSides.Horizontal
    Row(
        Modifier.fillMaxWidth()
            .background(colours.sidebar.shown)
            .windowInsetsPadding(WindowInsets.safeDrawing.only(sides))
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Image(
            painterResource(if (light) R.drawable.logo_light else R.drawable.logo_dark),
            "Mandu'a",
            Modifier.padding(end = 12.dp).size(width = 38.dp, height = 28.dp),
        )
        Row(Modifier.weight(1f).selectableGroup()) {
            for ((place, command, icon) in inBar) {
                val here = place == actions.places.root
                Row(
                    Modifier.clip(CircleShape)
                        .background(if (here) colours.raised.shown else colours.sidebar.shown)
                        .selectable(here, role = Role.Tab) { actions.run(command) }
                        .testTag("place${command.name}")
                        .heightIn(min = 48.dp)
                        .padding(horizontal = 16.dp),
                    Arrangement.spacedBy(8.dp),
                    Alignment.CenterVertically,
                ) {
                    val tint = if (here) colours.accent.shown else colours.muted.shown
                    Sign(icon, Modifier.size(20.dp), tint)
                    Text(
                        command.title,
                        color = if (here) colours.bright.shown else colours.muted.shown,
                    )
                    if (place == Place.Tasks && board.count > 0) {
                        Text(
                            board.count.toString(),
                            Modifier.testTag("due"),
                            color = colours.accent.shown,
                        )
                    }
                }
            }
        }
        SignButton(R.drawable.icon_search, tr("Find")) { actions.run(Command.QuickOpen) }
        SignButton(R.drawable.icon_settings, Command.Settings.title) {
            actions.run(Command.Settings)
        }
    }
    HorizontalDivider()
}

/** Whether there is room for a list beside what is open, as on a tablet on its side. */
val LocalWide = compositionLocalOf { false }

// What Android calls expanded.
private val WIDE = 840.dp

private val READABLE = 800.dp

// Those that have a list beside them.
private val BESIDE = setOf(Place.Notes, Place.Note, Place.Tasks)

private val inBar =
    listOf(
        Triple(Place.Home, Command.Home, R.drawable.icon_home),
        Triple(Place.Notes, Command.Notes, R.drawable.icon_note),
        Triple(Place.Tasks, Command.TaskLists, R.drawable.icon_check_box),
    )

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
        inBar.forEach { (place, command, icon) ->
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
