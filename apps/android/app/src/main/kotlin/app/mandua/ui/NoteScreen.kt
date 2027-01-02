package app.mandua.ui

import android.content.Context
import android.view.ViewGroup
import android.widget.ScrollView
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.input.TextFieldLineLimits
import androidx.compose.foundation.text.input.rememberTextFieldState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.AssistChip
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import app.mandua.Command
import app.mandua.R
import app.mandua.core.Due
import app.mandua.core.Exported
import app.mandua.core.Ink
import app.mandua.core.Inset
import app.mandua.core.Link
import app.mandua.core.PdfProfile
import app.mandua.core.TextEdit
import app.mandua.core.TypedDate
import app.mandua.core.tr
import app.mandua.core.trn
import app.mandua.editor.EditorHost
import app.mandua.editor.NoteEditor
import app.mandua.editor.Picture
import app.mandua.editor.Style
import kotlinx.coroutines.delay

/** Size of a diagram beside the text of a note. */
internal const val DIAGRAM = 0.9f

/** Keeps the cursor in sight when the keyboard takes part of the screen. */
private class Scroller(context: Context) : ScrollView(context) {
    override fun onSizeChanged(width: Int, height: Int, oldWidth: Int, oldHeight: Int) {
        super.onSizeChanged(width, height, oldWidth, oldHeight)
        val editor = getChildAt(0) as? NoteEditor ?: return
        if (editor.isFocused) post { showCursor(editor, height < oldHeight) }
    }

    /**
     * With the lines before it, if there is room: they say what one is writing. With more room than
     * before, who had scrolled away from it stays there.
     */
    private fun showCursor(editor: NoteEditor, always: Boolean) {
        val layout = editor.layout ?: return
        val at = editor.selectionEnd.coerceAtLeast(0)
        val line = layout.getLineForOffset(at)
        val top = editor.totalPaddingTop
        val below = top + layout.getLineBottom(line)
        val seen = below > scrollY && top + layout.getLineTop(line) < scrollY + height
        if (!always && !seen) return
        val before = top + layout.getLineTop((line - 2).coerceAtLeast(0))
        val above = if (below - before <= height) before else top + layout.getLineTop(line)
        // At once: one of Android moves slowly, and ends in another place if the room changes.
        if (above < scrollY) scrollTo(0, above)
        else if (below > scrollY + height) scrollTo(0, below - height)
    }
}

/** What Compose knows about the text field, which is a view of Android. */
private class Editing(private val actions: Actions) : EditorHost {
    var view: NoteEditor? = null
    var moves by mutableIntStateOf(0)
    var focused by mutableStateOf(false)
    var loaded = -1
    var scale = 1f
    var style: Style? = null

    override fun onEdit(text: String) = actions.model.edit(text)

    override fun onCursor() {
        ++moves
    }

    override fun picture(inset: Inset, width: Int): Picture? =
        when (inset.kind) {
            Inset.Kind.Diagram ->
                actions.pictures.changing(inset.source, inset.begin, width, scale * DIAGRAM)
            Inset.Kind.Image -> actions.pictures.image(inset.source, width, scale)
            Inset.Kind.Table ->
                style?.let {
                    val size = NoteEditor.SIZE * scale
                    actions.pictures.table(inset.source, inset.begin, width, size, it)
                }
        }

    override fun onDiagram(source: String) {
        actions.places.go(Place.Diagram(listOf(source), 0))
    }

    override fun newLine(text: String, cursor: Int): TextEdit? = actions.model.newLine(text, cursor)

    override fun eraseMark(text: String, cursor: Int): TextEdit? =
        actions.model.eraseMark(text, cursor)

    override fun typedDate(text: String, at: Int): TypedDate? = actions.model.typedDate(text, at)

    override fun tick(text: String, at: Int): TextEdit? = actions.model.tickAt(text, at)

    /** The date that there is, while another one is asked for. */
    var dating by mutableStateOf<Due?>(null)

    override fun onDate() {
        val view = view ?: return
        view.finishDate()
        dating = actions.model.taskAt(view.contents, view.selectionEnd.coerceAtLeast(0)) ?: Due()
    }

    override fun onTable(at: Int) {
        val view = view ?: return
        view.finishDate()
        actions.tables.open(view.contents, at)
    }

    fun setDate(due: Due) {
        val view = view ?: return
        view.finishDate()
        val begin = view.selectionStart.coerceAtLeast(0)
        val end = view.selectionEnd.coerceAtLeast(begin)
        actions.model.setDate(view.contents, begin, end, due)?.let(view::change)
    }

    fun format(command: Command) {
        val view = view ?: return
        val edit =
            actions.model.format(command, view.contents, view.selectionStart, view.selectionEnd)
        if (edit != null) view.change(edit)
    }
}

private enum class Asked {
    Rename,
    Keep,
}

/** Tells that the note has other versions, and what to do about it. */
@Composable
private fun VersionBar(actions: Actions) {
    val versions by actions.model.versions.collectAsState()
    if (versions.others.isEmpty()) return
    val colours = LocalColours.current
    Column(Modifier.fillMaxWidth().background(colours.raised.shown).padding(top = 10.dp)) {
        Text(
            versions.about,
            Modifier.padding(horizontal = 20.dp),
            style = MaterialTheme.typography.bodyMedium,
            color = colours.warning.shown,
        )
        Row(Modifier.padding(horizontal = 8.dp)) {
            TextButton({ actions.run(Command.OtherVersion) }) { Text(tr("See the Other One")) }
            TextButton({ actions.run(Command.KeepVersion) }) { Text(tr("Keep This One...")) }
        }
    }
}

// With the bar of the note and the formats, less than this leaves under 200 for the text.
private val ROOM_FOR_BAR = 304.dp

// Two lines of text, what helps with a link or a date, and the formats.
private val ROOM_FOR_FORMATS = 150.dp

/** The height that the keyboard leaves, or no limit without it. */
@Composable
private fun roomToType(): Dp {
    val density = LocalDensity.current
    if (WindowInsets.ime.getBottom(density) == 0) return Dp.Infinity
    val insets = WindowInsets.safeDrawing
    val taken = with(density) { (insets.getTop(this) + insets.getBottom(this)).toDp() }
    // Large text needs more.
    return (LocalWindowInfo.current.containerDpSize.height - taken) /
        density.fontScale.coerceAtLeast(1f)
}

/** The open note. @param onList hides or shows the list beside it, if there is room for one. */
@Composable
fun NoteScreen(actions: Actions, onList: (() -> Unit)? = null) {
    val model = actions.model
    val open by model.note.collectAsState()
    val settings by model.settings.collectAsState()
    val backlinks by model.backlinks.collectAsState()
    val note = open ?: return
    val editing = remember { Editing(actions) }
    // Turning the phone may move the text to beside the list, and Android takes the keyboard away
    // from what moves. Asked here, before that.
    val wide = LocalWide.current
    val writing = remember(wide) { editing.focused }
    LaunchedEffect(wide) { if (writing) editing.view?.showKeyboard() }
    var asked by remember { mutableStateOf<Asked?>(null) }
    var finding by remember { mutableStateOf(false) }
    var replacing by remember { mutableStateOf(false) }

    DisposableEffect(editing) {
        actions.editing = { command ->
            val view = editing.view
            when (command) {
                Command.Undo -> view?.undo()
                Command.Redo -> view?.redo()
                Command.Find,
                Command.Replace -> {
                    actions.reading = false
                    replacing = command == Command.Replace
                    finding = true
                }
                Command.Rename -> asked = Asked.Rename
                // The one on the screen now: this lives on when another one is shown.
                Command.Trash ->
                    if (model.note.value?.named == false && model.text.isBlank()) actions.back()
                    else model.whenNamed { model.trash(it, folder = false) }
                Command.MoveToFolder -> model.whenNamed { model.askFolder(listOf(it)) }
                Command.Duplicate -> model.whenNamed { actions.showNote(model.duplicate(it)) }
                Command.OtherVersion -> model.otherVersion()
                Command.KeepVersion ->
                    if (model.versions.value.others.isEmpty()) {
                        model.say(tr("This note has only one version"))
                    } else {
                        asked = Asked.Keep
                    }
                Command.Diagrams -> {
                    val (sources, at) = view?.diagrams() ?: (emptyList<String>() to 0)
                    if (sources.isEmpty()) model.say(tr("There are no diagrams in this note"))
                    else actions.places.go(Place.Diagram(sources, at))
                }
                Command.FollowLink ->
                    view?.let { model.linkAt(it.contents, it.selectionEnd) }?.let(actions::follow)
                Command.SetDate -> editing.onDate()
                Command.Table -> view?.let { editing.onTable(it.selectionEnd.coerceAtLeast(0)) }
                Command.NewFolder -> Unit
                else -> editing.format(command)
            }
        }
        actions.insert = { editing.view?.insert(it) }
        actions.tables.editor = { editing.view }
        actions.finish = { editing.view?.finishDate() }
        onDispose {
            actions.editing = null
            actions.insert = null
            actions.tables.editor = null
            actions.finish = null
        }
    }

    val room = roomToType()
    Column(Modifier.fillMaxSize()) {
        if (room >= ROOM_FOR_BAR) NoteBar(note.name, actions, note.readOnly, onList)
        VersionBar(actions)
        if (finding && !actions.reading)
            FindBar(editing, replacing && !note.readOnly) { finding = false }
        Box(Modifier.weight(1f)) {
            if (actions.reading) {
                Reader(actions, actions.place) { actions.place = it }
            } else {
                Editor(actions, editing)
            }
        }
        if (settings.backlinks && backlinks.isNotEmpty() && !editing.focused) {
            HorizontalDivider()
            Column(
                Modifier.fillMaxWidth()
                    .heightIn(max = 180.dp)
                    .verticalScroll(rememberScrollState())
                    .testTag("backlinks")
            ) {
                Text(
                    tr("Linked from"),
                    Modifier.padding(start = 20.dp, top = 8.dp),
                    style = MaterialTheme.typography.labelMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                for (link in backlinks) {
                    Column(
                        Modifier.fillMaxWidth()
                            .clickable { actions.openBacklink(link.id, link.line) }
                            .padding(horizontal = 20.dp, vertical = 8.dp)
                    ) {
                        Text(link.id, style = MaterialTheme.typography.bodyMedium)
                        Text(
                            link.text,
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                    }
                }
            }
        }
        if (!actions.reading && !note.readOnly) {
            Helpers(actions, editing)
            if (settings.formatBar && !finding && room >= ROOM_FOR_FORMATS)
                Formats(actions, editing)
        }
    }
    when (asked) {
        Asked.Rename ->
            NameDialog(
                Command.Rename.title,
                tr("Rename"),
                if (note.named) note.id else if (note.folder.isEmpty()) "" else note.folder + "/",
                tr("Another folder before the / moves it"),
                { asked = null },
            ) {
                model.rename(note.id, false, it)
            }
        Asked.Keep -> {
            val versions by model.versions.collectAsState()
            AlertDialog(
                { asked = null },
                {
                    TextButton({
                        asked = null
                        model.keepVersion()
                    }) {
                        Text(tr("Keep This Version"))
                    }
                },
                dismissButton = { TextButton({ asked = null }) { Text(tr("Cancel")) } },
                title = { Text(versions.question) },
                text = { Text(versions.details) },
            )
        }
        null -> Unit
    }
    editing.dating?.let { before ->
        DateSheet(actions, before, { editing.dating = null }, editing::setDate)
    }
    actions.exported?.let { ExportedDialog(it, actions) }
}

/** The file is ready: asks where to. */
@Composable
private fun ExportedDialog(exported: Exported, actions: Actions) {
    fun close() {
        actions.exported = null
    }
    AlertDialog(
        onDismissRequest = ::close,
        title = { Text(exported.file.name) },
        text = {
            Column {
                Row {
                    for (profile in PdfProfile.entries) {
                        FilterChip(
                            profile == exported.profile,
                            { actions.exportFor(profile) },
                            { Text(profile.title) },
                            Modifier.padding(end = 8.dp),
                        )
                    }
                }
                Text(trn(exported.pages, "{0} page", "{0} pages"))
                for (problem in exported.problems) {
                    Text(problem, Modifier.padding(top = 8.dp), MaterialTheme.colorScheme.error)
                }
            }
        },
        confirmButton = {
            TextButton({
                close()
                actions.share(exported.file)
            }) {
                Text(tr("Share"))
            }
        },
        dismissButton = {
            TextButton({
                close()
                actions.store(exported.file)
            }) {
                Text(tr("Save"))
            }
        },
    )
}

@Composable
private fun NoteBar(
    name: String,
    actions: Actions,
    readOnly: Boolean,
    onList: (() -> Unit)?,
) {
    var menu by remember { mutableStateOf(false) }
    Bar(name, actions::back) {
        if (onList != null) {
            SignButton(R.drawable.icon_sidebar, Command.ToggleSidebar.title, onClick = onList)
        }
        if (!readOnly && !actions.reading) {
            SignButton(R.drawable.icon_undo, Command.Undo.title) { actions.run(Command.Undo) }
        }
        SignButton(
            if (actions.reading) R.drawable.icon_edit else R.drawable.icon_read,
            if (actions.reading) tr("Edit") else tr("Preview"),
        ) {
            actions.run(Command.Preview)
        }
        Box {
            SignButton(R.drawable.icon_more, tr("More")) { menu = true }
            DropdownMenu(menu, { menu = false }) {
                @Composable
                fun item(command: Command, title: String = command.title.removeSuffix("...")) =
                    DropdownMenuItem(
                        { Text(title) },
                        {
                            menu = false
                            actions.run(command)
                        },
                    )
                if (!readOnly && !actions.reading) item(Command.Redo)
                item(Command.QuickOpen)
                item(Command.Find)
                if (!readOnly && !actions.reading) item(Command.Replace)
                if (!readOnly && !actions.reading) item(Command.InsertFile)
                item(Command.Diagrams)
                val shown = actions.model.settings.collectAsState().value.backlinks
                item(Command.Backlinks, if (shown) tr("Hide Backlinks") else tr("Show Backlinks"))
                HorizontalDivider()
                item(Command.Rename)
                item(Command.MoveToFolder)
                item(Command.Duplicate)
                item(Command.ExportPdf)
                item(Command.Reveal, tr("Show in List"))
                item(Command.Trash)
                HorizontalDivider()
                item(Command.Sync)
            }
        }
    }
}

@Composable
private fun Editor(actions: Actions, editing: Editing) {
    val model = actions.model
    val note = model.note.collectAsState().value ?: return
    val settings by model.settings.collectAsState()
    val version by actions.pictures.version.collectAsState()
    val colours = LocalColours.current
    val fonts = LocalFonts.current
    val density = LocalDensity.current
    val style =
        remember(colours, fonts, density) {
            fun Int.solid() = this or (0xFF shl 24)
            Style(
                colours.text.solid(),
                colours.bright.solid(),
                colours.muted.solid(),
                colours.accent.solid(),
                colours.link.solid(),
                colours.date.solid(),
                colours.overdue.solid(),
                colours.code.solid(),
                Ink.entries.associateWith { colours.of(it).solid() },
                colours.raised.solid(),
                colours.surface.solid(),
                colours.selection.solid(),
                fonts.body,
                fonts.mono,
                density.density,
            )
        }
    editing.scale = density.density * density.fontScale
    editing.style = style
    val missing by model.missing.collectAsState()
    AndroidView(
        { context ->
            val editor = NoteEditor(context, editing)
            val side = (20 * density.density).toInt()
            // Room below, so that the last line can be away from the keyboard.
            editor.setPadding(side, side / 4, side, side * 6)
            editor.setOnFocusChangeListener { _, focused -> editing.focused = focused }
            editing.view = editor
            editing.loaded = -1
            Scroller(context).apply {
                isFillViewport = true
                addView(
                    editor,
                    ViewGroup.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT,
                        ViewGroup.LayoutParams.WRAP_CONTENT,
                    ),
                )
            }
        },
        // A view of Android draws what it scrolls also outside of its place.
        Modifier.fillMaxSize().clipToBounds().testTag("editor"),
        onRelease = {
            actions.place = editing.view?.placeAt(it.scrollY) ?: 0
            editing.view = null
            editing.focused = false
        },
    ) { scroller ->
        // Read here, so that a new one gets here.
        version
        val editor = scroller.getChildAt(0) as NoteEditor
        editor.apply(style, settings.livePreview, missing)
        editor.hint = if (note.named) null else tr("Start writing. The first line names the note.")
        editor.setHintTextColor(style.muted)
        if (editing.loaded != note.loaded) {
            val first = editing.loaded == -1
            val again = first && actions.place > 0
            editing.loaded = note.loaded
            // It may have been typed in a view that is no longer there.
            editor.load(model.text, if (again) actions.place else note.at, note.readOnly)
            if (note.at != null || again) {
                val at = if (again) actions.place else editor.selectionStart
                actions.place = 0
                scroller.post {
                    scroller.scrollTo(0, if (at == 0) 0 else editor.yOf(at) - scroller.height / 4)
                    // One that was just created is to be written.
                    if (note.at == Int.MAX_VALUE) editor.showKeyboard()
                }
            }
        } else {
            editor.picturesChanged()
        }
    }
}

/** What can be done where the cursor is: opening its link, or completing one. */
@Composable
private fun Helpers(actions: Actions, editing: Editing) {
    var link by remember { mutableStateOf<Link?>(null) }
    var names by remember { mutableStateOf(emptyList<String>()) }
    var typed by remember { mutableIntStateOf(-1) }
    // Of a task that has none: the date being typed, or empty.
    var undated by remember { mutableStateOf<String?>(null) }
    var dated by remember { mutableStateOf(false) }
    LaunchedEffect(editing.moves, editing.focused) {
        // Not at every key.
        delay(60)
        val view = editing.view
        val at = view?.selectionEnd ?: -1
        if (view == null || !editing.focused || at < 0 || at != view.selectionStart) {
            link = null
            names = emptyList()
            undated = null
            dated = false
            return@LaunchedEffect
        }
        val text = view.contents
        val task = actions.model.taskAt(text, at)
        undated = if (task == null || task.there) null else view.typed?.label.orEmpty()
        dated = task != null && task.there
        var begin = linkBeingTyped(text, at)
        var found = emptyList<String>()
        if (begin >= 0) {
            val name = text.substring(begin, at)
            found = actions.model.linkNames(name)
            // With the brackets after a name that exists, nothing is missing.
            if (text.startsWith("]]", at) && name in found) {
                begin = -1
                found = emptyList()
            }
        }
        typed = begin
        names = found
        link = if (begin < 0) actions.model.linkAt(text, at) else null
    }
    val dates = undated.takeIf { names.isEmpty() }
    if (link == null && names.isEmpty() && dates == null && !dated) return
    Row(
        Modifier.fillMaxWidth()
            .horizontalScroll(rememberScrollState())
            .padding(horizontal = 12.dp)
            .testTag("helpers")
    ) {
        for (name in names) {
            AssistChip(
                {
                    val view = editing.view ?: return@AssistChip
                    val end = view.selectionEnd
                    if (typed < 0 || typed > end) return@AssistChip
                    val text = view.contents
                    val closed = text.startsWith("]]", end)
                    val cursor = typed + name.length + 2
                    view.change(
                        TextEdit(typed, if (closed) end + 2 else end, "$name]]", cursor, cursor)
                    )
                },
                { Text(name) },
                Modifier.padding(end = 8.dp),
            )
        }
        link?.let {
            AssistChip(
                { actions.run(Command.FollowLink) },
                { Text(tr("Open {0}", it.target), maxLines = 1, overflow = TextOverflow.Ellipsis) },
                Modifier.padding(end = 8.dp),
                leadingIcon = { Sign(R.drawable.icon_link) },
            )
        }
        @Composable
        fun chip(name: String, onClick: () -> Unit) =
            AssistChip(onClick, { Text(name) }, Modifier.padding(end = 8.dp))
        if (!dates.isNullOrEmpty()) {
            chip("\u2192 $dates") { editing.view?.finishDate() }
        } else if (dates != null) {
            val today = java.time.LocalDate.now()
            chip(tr("Today")) { editing.setDate(Due(today.toString())) }
            chip(tr("Tomorrow")) { editing.setDate(Due(today.plusDays(1).toString())) }
            chip(tr("Date...")) { editing.onDate() }
        } else if (dated && names.isEmpty()) {
            chip(tr("Time and Reminders...")) { editing.onDate() }
        }
    }
}

/**
 * @return where the name begins in `[[na`, with the cursor at its end, or -1. Within a link that is
 *   closed nothing is being typed, except right before its brackets.
 */
internal fun linkBeingTyped(text: String, cursor: Int): Int {
    val next = text.indexOfAny(charArrayOf('[', ']', '\n'), cursor)
    if (next > cursor && text.startsWith("]]", next)) return -1
    var at = cursor
    while (at > 0 && text[at - 1] !in "[]\n|#") --at
    val opened = at >= 2 && text[at - 1] == '[' && text[at - 2] == '['
    return if (opened) at else -1
}

private val Styles = listOf(Command.Text, Command.Title, Command.Subtitle, Command.Section)

/** The row above the keyboard. */
@Composable
private fun Formats(actions: Actions, editing: Editing) {
    var style by remember { mutableStateOf(Command.Text) }
    var on by remember { mutableStateOf(emptySet<Command>()) }
    var menu by remember { mutableStateOf(false) }
    LaunchedEffect(editing.moves) {
        delay(60)
        val view = editing.view ?: return@LaunchedEffect
        style = actions.model.styleAt(view.contents, view.selectionEnd.coerceAtLeast(0))
        on =
            actions.model.formatsAt(
                view.contents,
                view.selectionStart.coerceAtLeast(0),
                view.selectionEnd.coerceAtLeast(0),
            )
    }
    HorizontalDivider()
    Row(
        Modifier.fillMaxWidth()
            .background(LocalColours.current.sidebar.shown)
            .horizontalScroll(rememberScrollState())
            .testTag("formats"),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box {
            TextButton({ menu = true }) {
                Text(style.title)
                Sign(R.drawable.icon_down, Modifier.padding(start = 4.dp))
            }
            DropdownMenu(menu, { menu = false }) {
                for (command in Styles) {
                    DropdownMenuItem(
                        { Text(command.title) },
                        {
                            menu = false
                            actions.run(command)
                        },
                    )
                }
            }
        }
        for ((command, icon) in
            listOf(
                Command.Bold to R.drawable.icon_bold,
                Command.Italic to R.drawable.icon_italic,
                Command.Bullets to R.drawable.icon_bullets,
                Command.Numbers to R.drawable.icon_numbers,
                Command.Tasks to R.drawable.icon_tasks,
                Command.Indent to R.drawable.icon_indent,
                Command.Outdent to R.drawable.icon_outdent,
                Command.SetDate to R.drawable.icon_calendar,
                Command.Quote to R.drawable.icon_quote,
                Command.Code to R.drawable.icon_code,
                Command.Link to R.drawable.icon_link,
                Command.Table to R.drawable.icon_table,
                Command.InsertFile to R.drawable.icon_attach,
            )) {
            val marked = command in on
            SignButton(
                icon,
                command.title.removeSuffix("..."),
                if (marked) {
                    Modifier.semantics { selected = true }
                        .background(
                            MaterialTheme.colorScheme.primary.copy(alpha = 0.16f),
                            RoundedCornerShape(8.dp),
                        )
                } else {
                    Modifier
                },
                tint = if (marked) MaterialTheme.colorScheme.primary else LocalContentColor.current,
            ) {
                actions.run(command)
            }
        }
    }
}

/** Finds text in the open note. */
@Composable
private fun FindBar(editing: Editing, replacing: Boolean, onClose: () -> Unit) {
    val typed = rememberTextFieldState()
    val replacement = rememberTextFieldState()
    val query = typed.text.toString()
    val focus = remember { FocusRequester() }
    val matches =
        remember(query, editing.moves) { matches(editing.view?.contents.orEmpty(), query) }
    val at = editing.view?.selectionStart ?: 0
    val current = matches.indexOf(at)
    fun select(match: Int) {
        val view = editing.view ?: return
        val scroller = view.parent as? ScrollView
        view.setSelection(match, match + query.length)
        scroller?.smoothScrollTo(0, view.yOf(match) - scroller.height / 3)
    }
    fun next() {
        (matches.firstOrNull { it > at } ?: matches.firstOrNull())?.let(::select)
    }
    fun previous() {
        (matches.lastOrNull { it < at } ?: matches.lastOrNull())?.let(::select)
    }
    /** The selected one, and on to the next. */
    fun replace() {
        val view = editing.view ?: return
        if (current < 0 || view.selectionEnd != at + query.length) return next()
        val with = replacement.text.toString()
        val past = at + with.length
        view.change(TextEdit(at, at + query.length, with, past, past))
        val left = matches(view.contents, query)
        (left.firstOrNull { it >= past } ?: left.firstOrNull())?.let(::select)
    }
    /** From the first to the last one it is a single change, so one undo brings all back. */
    fun replaceAll() {
        val view = editing.view ?: return
        val begin = matches.firstOrNull() ?: return
        val with = replacement.text.toString()
        val changed = StringBuilder()
        var end = begin
        for (match in matches) {
            changed.append(view.contents, end, match).append(with)
            end = match + query.length
        }
        val past = begin + changed.length
        view.change(TextEdit(begin, end, changed.toString(), past, past))
    }
    LaunchedEffect(Unit) { focus.requestFocus() }
    DisposableEffect(editing.view) {
        val view = editing.view
        view?.finding = true
        onDispose { view?.finding = false }
    }
    LaunchedEffect(query) {
        (matches.firstOrNull { it >= at } ?: matches.firstOrNull())?.let(::select)
    }
    Row(
        Modifier.fillMaxWidth().padding(start = 20.dp, end = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        BasicTextField(
            typed,
            Modifier.weight(1f).focusRequester(focus).testTag("find"),
            textStyle =
                MaterialTheme.typography.bodyLarge.copy(MaterialTheme.colorScheme.onSurface),
            lineLimits = TextFieldLineLimits.SingleLine,
            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search),
            onKeyboardAction = { next() },
            cursorBrush = SolidColor(MaterialTheme.colorScheme.primary),
            decorator = { field ->
                if (query.isEmpty()) {
                    Text(
                        Command.Find.title,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
                field()
            },
        )
        if (query.isNotEmpty()) {
            Text(
                if (matches.isEmpty()) tr("No matches")
                else tr("{0} of {1}", current + 1, matches.size),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        SignButton(R.drawable.icon_up, tr("Previous"), enabled = matches.isNotEmpty()) {
            previous()
        }
        SignButton(R.drawable.icon_down, tr("Next"), enabled = matches.isNotEmpty()) { next() }
        SignButton(R.drawable.icon_close, tr("Close"), onClick = onClose)
    }
    if (!replacing) return
    // With large texts the buttons go below.
    FlowRow(
        Modifier.fillMaxWidth().padding(start = 20.dp, end = 4.dp),
        itemVerticalAlignment = Alignment.CenterVertically,
    ) {
        BasicTextField(
            replacement,
            Modifier.weight(1f).widthIn(min = 120.dp).testTag("replacement"),
            textStyle =
                MaterialTheme.typography.bodyLarge.copy(MaterialTheme.colorScheme.onSurface),
            lineLimits = TextFieldLineLimits.SingleLine,
            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Next),
            onKeyboardAction = { replace() },
            cursorBrush = SolidColor(MaterialTheme.colorScheme.primary),
            decorator = { field ->
                if (replacement.text.isEmpty()) {
                    Text(
                        tr("Replace with"),
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
                field()
            },
        )
        TextButton(::replace, enabled = matches.isNotEmpty()) { Text(tr("Replace")) }
        TextButton(::replaceAll, enabled = matches.isNotEmpty()) { Text(tr("Replace All")) }
    }
}

/** @return where [query] is in [text], whatever the case. */
internal fun matches(text: String, query: String): List<Int> {
    if (query.isEmpty()) return emptyList()
    val all = mutableListOf<Int>()
    var at = text.indexOf(query, ignoreCase = true)
    while (at >= 0) {
        all += at
        at = text.indexOf(query, at + query.length, ignoreCase = true)
    }
    return all
}
