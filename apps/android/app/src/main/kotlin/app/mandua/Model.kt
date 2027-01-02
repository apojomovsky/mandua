package app.mandua

import app.mandua.core.About
import app.mandua.core.AwayState
import app.mandua.core.Backlink
import app.mandua.core.Block
import app.mandua.core.Board
import app.mandua.core.Colours
import app.mandua.core.CoreException
import app.mandua.core.DateForm
import app.mandua.core.Destination
import app.mandua.core.DevicesState
import app.mandua.core.Due
import app.mandua.core.DueRow
import app.mandua.core.Event
import app.mandua.core.Exported
import app.mandua.core.Findings
import app.mandua.core.FolderChoice
import app.mandua.core.Invitation
import app.mandua.core.Link
import app.mandua.core.Moved
import app.mandua.core.Notebook
import app.mandua.core.PdfFormat
import app.mandua.core.PdfProfile
import app.mandua.core.ReminderCheck
import app.mandua.core.Saved
import app.mandua.core.SavedCopy
import app.mandua.core.Scope
import app.mandua.core.Settings
import app.mandua.core.SetupState
import app.mandua.core.SyncState
import app.mandua.core.TaskForm
import app.mandua.core.TextEdit
import app.mandua.core.TrashPeriod
import app.mandua.core.TrashedRow
import app.mandua.core.TrashedText
import app.mandua.core.Tree
import app.mandua.core.Trouble
import app.mandua.core.Versions
import app.mandua.core.tr
import app.mandua.core.trn
import java.io.Closeable
import java.io.File
import java.time.LocalDate
import kotlinx.coroutines.CoroutineDispatcher
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

/**
 * The note on the screen.
 *
 * @property base what is on disk as far as the screen knows, which edits started from.
 * @property loaded grows when the editor has to take [base] instead of what it has.
 * @property at where to put the cursor when it does, or null to leave it.
 */
data class OpenNote(
    val id: String,
    val base: String,
    val readOnly: Boolean,
    val loaded: Int,
    val at: Int? = null,
    /** False for a new one until its first line names it; its [id] is then of no note. */
    val named: Boolean = true,
) {
    val name
        get() = if (named) id.substringAfterLast('/') else Command.NewNote.title

    /** Path of its folder, empty for the top level. */
    val folder
        get() = id.substringBeforeLast('/', "")
}

/**
 * Something to tell.
 *
 * @property lasting whether it stays until it was seen.
 * @property undo the deletion that it is about, which can be restored.
 * @property task whether it is about a deleted task, which can be brought back.
 */
data class Message(
    val text: String,
    val warning: Boolean = false,
    val lasting: Boolean = false,
    val undo: List<String> = emptyList(),
    /** A note that a link has just made, and where the link is, to take it back. */
    val made: Pair<String, String>? = null,
    val task: Boolean = false,
    /** A note went to a folder, and can go back. */
    val moved: Boolean = false,
)

// Milliseconds that typing without a pause puts off saving, at most.
private const val LONGEST_WITHOUT_SAVING = 5000L

// Name that no note can have, for one that nobody has named.
private const val UNNAMED = ".new"

// Pause before trying again to save what could not be saved.
private const val SAVE_AGAIN = 4000L

/**
 * What the app shows and does, without screens. Everything but [io] happens on the thread of
 * [scope], and what changes notes happens in the order it was asked for.
 */
class Model(
    root: File,
    private val scope: CoroutineScope,
    private val io: CoroutineDispatcher,
    systemLight: Boolean = false,
) : Closeable {
    private val notebook = Notebook(root) { event -> scope.launch { heard(event) } }
    private val order = Mutex()

    private val _tree = MutableStateFlow(Tree(emptyList(), emptySet()))
    private val _note = MutableStateFlow<OpenNote?>(null)
    private val _found = MutableStateFlow(Findings(emptyList(), exists = true))
    private val _backlinks = MutableStateFlow<List<Backlink>>(emptyList())
    private val _versions = MutableStateFlow(Versions())
    private val _settings = MutableStateFlow(notebook.followSystem(systemLight))
    private val _colours = MutableStateFlow(notebook.colours())
    private val _sync = MutableStateFlow(SyncState())
    private val _tasks = MutableStateFlow(Board())
    private val _setup = MutableStateFlow<SetupState?>(null)
    private val _devices = MutableStateFlow<DevicesState?>(null)
    private val _away = MutableStateFlow<AwayState?>(null)
    private val _invitation = MutableStateFlow<Invitation?>(null)
    private val _trash = MutableStateFlow<List<TrashedRow>?>(null)
    private var trashQuery = ""
    private var trashChecked: LocalDate? = null
    private val _message = MutableStateFlow<Message?>(null)
    // Whether the failing save was told, so that its retries are quiet. Its words
    // change with each try, as they bring the name of a temporary file.
    private var saveTold = false
    private var saveFailure: Message? = null
    private val _reminds = MutableStateFlow(false)

    /** Folders and notes. */
    val tree: StateFlow<Tree> = _tree.asStateFlow()
    val note: StateFlow<OpenNote?> = _note.asStateFlow()
    val found: StateFlow<Findings> = _found.asStateFlow()
    val backlinks: StateFlow<List<Backlink>> = _backlinks.asStateFlow()
    /** The other versions of the open note. */
    val versions: StateFlow<Versions> = _versions.asStateFlow()
    val settings: StateFlow<Settings> = _settings.asStateFlow()
    val colours: StateFlow<Colours> = _colours.asStateFlow()
    val sync: StateFlow<SyncState> = _sync.asStateFlow()
    /** The home or the tasks, whatever was shown last. */
    val tasks: StateFlow<Board> = _tasks.asStateFlow()
    /** Set while the folder is being connected to a server. */
    val setup: StateFlow<SetupState?> = _setup.asStateFlow()

    /** Those that share the notes, while they are shown. */
    val devices: StateFlow<DevicesState?> = _devices.asStateFlow()
    val away: StateFlow<AwayState?> = _away.asStateFlow()

    /** The code for another device, while it is shown. */
    val invitation: StateFlow<Invitation?> = _invitation.asStateFlow()

    /** What is in the trash, while it is shown. */
    val trash: StateFlow<List<TrashedRow>?> = _trash.asStateFlow()
    val message: StateFlow<Message?> = _message.asStateFlow()

    /** Whether some task reminds, now or later. */
    val reminds: StateFlow<Boolean> = _reminds.asStateFlow()

    /** Shows what [remind] found, and sets the next alarm. */
    var onRemind: (ReminderCheck) -> Unit = {}

    private var checking: Job? = null
    private val telling = Mutex()

    // What was typed and is not on disk yet.
    private var edited: String? = null
    private var autosave: Job? = null
    private var typing: Job? = null
    private var loads = 0
    private var query = ""

    /** Notes on disk have everything that was typed. */
    val saved
        get() = edited == null

    /** What the open note says now, typed or saved. */
    val text
        get() = edited ?: _note.value?.base.orEmpty()

    override fun close() = notebook.close()

    private suspend fun <T> core(work: Notebook.() -> T): T = withContext(io) { notebook.work() }

    private fun change(work: suspend () -> Unit): Job = scope.launch {
        order.withLock {
            try {
                work()
            } catch (error: CoreException) {
                say(error.message.orEmpty(), warning = true)
            }
        }
    }

    fun say(text: String, warning: Boolean = false, lasting: Boolean = false) {
        // It is still on the screen.
        if (_message.value?.text == text) return
        // What it offers would be lost.
        if (_message.value?.let { it.lasting && it.undo.isNotEmpty() } == true && !warning) return
        _message.value = Message(text, warning, lasting)
    }

    /** The message was seen. */
    fun told(message: Message) {
        _message.compareAndSet(message, null)
    }

    /** Reads the notes and starts to synchronize. */
    fun start() = change {
        // The app may have ended while one was being written.
        try {
            if (_note.value?.named != false) core { nameLeftNew() }
        } catch (error: CoreException) {
            say(error.message.orEmpty(), warning = true, lasting = true)
        }
        loadTree()
        core { startSync() }
        readSync()
    }

    /** The app is on the screen again; its files may have changed meanwhile. */
    fun resume() = change {
        core { changed() }
        reload()
        loadTree()
        readSync()
    }

    // The list of notes.

    private suspend fun loadTree(reveal: String = "") {
        _tree.value = core { tree(reveal = reveal) }
        _tasks.value = core { tasks() }
        readVersions()
        remindSoon()
    }

    // Reminders.

    /**
     * Tells what is due now. What the core answers it does not say again, so once it begins it goes
     * on to the end.
     */
    suspend fun remind() =
        withContext(NonCancellable) {
            telling.withLock {
                val check =
                    try {
                        core { remind() }
                    } catch (_: CoreException) {
                        // The notes cannot be read, which other things tell.
                        return@withContext
                    }
                _reminds.value = check.next != 0L || check.show.isNotEmpty()
                onRemind(check)
            }
        }

    // Many changes may come together.
    private fun remindSoon() {
        checking?.cancel()
        checking = scope.launch {
            delay(300)
            remind()
        }
    }

    /** Ticks the task of a notification. @return false if it is not as it was. */
    suspend fun remindDone(tag: String): Boolean {
        var done = false
        change {
            if (!saveNow()) return@change
            done = core { remindDone(tag) }
            if (!done) return@change
            reload()
            loadTree()
        }
            .join()
        return done
    }

    suspend fun remindLater(tag: String) = change { core { remindLater(tag) } }.join()

    /** @return the task of a notification, or null if it is about several. */
    suspend fun reminded(tag: String): DueRow? = core { reminded(tag) }

    // Tasks, and the home.

    private fun changeTasks(work: Notebook.() -> Board) = change {
        val now = core { work() }
        _tasks.value = now
        // Another change would be the one undone.
        _message.value?.let { if (it.task) told(it) }
        remindSoon()
        if (!now.found) say(tr("That task is not there any more"))
        else if (now.where.isNotEmpty()) say(tr("Moved to {0}", now.where))
    }

    fun tick(row: Int, task: DueRow) = changeTasks { tickTask(row, task) }

    fun move(row: Int, task: DueRow, due: Due) = changeTasks { moveTask(row, task, due) }

    /** Moves a task to a list, which is made if there is none with that name. */
    fun file(row: Int, task: DueRow, list: String) = changeTasks { fileTask(row, task, list) }

    /** Reads again what is shown; what was ticked stays. */
    fun readTasks() = changeTasks { tasks() }

    /** Shows other tasks, or the home; what was ticked goes away. */
    fun showTasks(scope: Scope) = changeTasks { showTasks(scope) }

    fun createList(name: String) = changeTasks { createList(name) }

    fun addTask(text: String) = change {
        val now = core { addTask(text) }
        _tasks.value = now
        _message.value?.let { if (it.task) told(it) }
        if (now.where.isNotEmpty()) say(tr("Added to {0}", now.where))
        loadTree()
    }

    /** Gives a list another name. */
    fun renameList(id: String, name: String) = change {
        if (!saveNow()) return@change
        val moved = core { renameList(id, name) }
        core { showTasks(Scope("note", moved.id)) }
        loadTree()
    }

    fun undoTask() = changeTasks { undoTask() }

    /** Deletes a task, and offers to bring it back. */
    fun deleteTask(row: Int, task: DueRow) = change {
        val now = core { deleteTask(row, task) }
        _tasks.value = now
        remindSoon()
        if (now.found) _message.value = Message(tr("Deleted {0}", task.title), task = true)
        else say(tr("That task is not there any more"))
    }

    fun foldTasks() = changeTasks { foldTasks() }

    /** Shows a note, with the cursor at the end of a task of it. */
    fun openTask(task: DueRow) = change {
        if (!saveNow()) return@change
        val text = core { read(task.id) }?.text.orEmpty()
        // The nearest one that is the same.
        val begins = text.indices.filter { it == 0 || text[it - 1] == '\n' }
        val same =
            begins.withIndex().filter { (_, at) ->
                text.startsWith(task.source, at) &&
                    text.getOrElse(at + task.source.length) { '\n' } in "\r\n"
            }
        val at = same.minByOrNull { (i, _) -> kotlin.math.abs(i + 1 - task.line) }?.value
        load(task.id, if (at == null) 0 else at + task.source.length)
    }

    /** One step of the task that is open, or null if nothing could be written. */
    suspend fun askTask(step: Notebook.() -> TaskForm): TaskForm? = order.withLock {
        try {
            if (!saveNow()) return@withLock null
            val now = core(step)
            _tasks.value = now.board
            remindSoon()
            now
        } catch (error: CoreException) {
            say(error.message.orEmpty(), warning = true)
            null
        }
    }

    /** One step of the form for a date, or null if it cannot be done. */
    suspend fun askDate(step: Notebook.() -> DateForm): DateForm? =
        try {
            core(step)
        } catch (error: CoreException) {
            say(error.message.orEmpty(), warning = true)
            null
        }

    /** Something of the form for a table, or null if it cannot be done. */
    suspend fun <T> askTable(work: Notebook.() -> T): T? =
        try {
            core(work)
        } catch (error: CoreException) {
            say(error.message.orEmpty(), warning = true)
            null
        }

    /** Writes what was typed. @return whether nothing is left. */
    suspend fun saveAll(): Boolean {
        saveNowInOrder()
        return saved
    }

    /** Saves the table that is being edited in a note that is not on the screen. */
    suspend fun putTable(id: String): Boolean {
        // The app ended while its note was still blank, and had no name.
        val blank = id.substringAfterLast('/') == UNNAMED
        val told =
            order.withLock {
                askTable {
                    if (blank) putNewTable(id.dropLast(UNNAMED.length + 1)) else putTable(id)
                }
            } ?: return false
        change {
            reload()
            loadTree()
            say(told)
        }
        return true
    }

    /** Looks whether another day has begun, which changes what is due. */
    fun passTime() {
        val today = LocalDate.now()
        if (trashChecked != today) {
            trashChecked = today
            change { if (core { checkTrash() } > 0) readTrash() }
        }
        if (_tasks.value.day != LocalDate.now().toString()) change { loadTree() }
    }

    fun foldAll() = change { _tree.value = core { tree(foldAll = true) } }

    fun fold(folder: String) = change {
        val collapsed = _tree.value.collapsed
        _tree.value = core {
            tree(if (folder in collapsed) collapsed - folder else collapsed + folder)
        }
    }

    /** Puts the list in the order of a [key]. */
    fun sort(key: String) = change {
        _settings.value = core { changeSettings(_settings.value.copy(sort = key)) }
        loadTree()
    }

    fun reveal(path: String) = change { loadTree(path) }

    fun create(name: String) = change {
        if (!saveNow()) return@change
        val id = core { create(name) }
        loadTree(id)
        load(id, at = Int.MAX_VALUE)
    }

    /** Opens a blank page, which becomes a note of [folder] named by its first line. */
    fun begin(folder: String = "") = change {
        if (!saveNow()) return@change
        // It would take the place of one that is still waiting.
        core {
            nameLeftNew()
            show("")
        }
        edited = null
        val id = if (folder.isEmpty()) UNNAMED else "$folder/$UNNAMED"
        _note.value = OpenNote(id, "", readOnly = false, ++loads, Int.MAX_VALUE, named = false)
        _backlinks.value = emptyList()
        _versions.value = Versions()
        _missing.value = emptySet()
    }

    /** Does what needs the open note to be in the list. */
    fun whenNamed(work: (String) -> Unit) = scope.launch {
        if (_note.value?.named == false) save().join()
        val open = _note.value ?: return@launch
        // What could not be saved was told.
        if (open.named) work(open.id)
        else if (text.isBlank()) say(tr("There is nothing in this note yet"))
    }

    fun createFolder(name: String) = change {
        val path = core { createFolder(name) }
        loadTree(path)
        say(tr("Created folder {0}", path))
    }

    fun duplicate(id: String) = change {
        if (!saveNow()) return@change
        val copy = core { duplicate(id) }
        loadTree(copy)
        load(copy)
    }

    private val _folders = MutableStateFlow<Pair<List<String>, List<FolderChoice>>?>(null)
    /** The notes that are to be moved, and the folders where they can go. */
    val folders = _folders.asStateFlow()

    fun askFolder(ids: List<String>) = change {
        _folders.value = ids to core { foldersFor(ids) }
    }

    fun leaveFolders() {
        _folders.value = null
    }

    fun moveNotes(ids: List<String>, folder: String) = change {
        if (!saveNow()) return@change
        val moved = core { moveNotes(ids, folder) }
        showMove(moved)
        _message.value = Message(moved.about, moved = true)
    }

    fun moveBack() = change {
        if (!saveNow()) return@change
        val moved = core { moveBack() }
        showMove(moved)
        val count = moved.moved.size
        say(
            if (count == 1) tr("Now it is {0}", moved.id)
            else trn(count, "{0} note is back", "{0} notes are back")
        )
    }

    private suspend fun showMove(moved: Moved) {
        _note.value?.takeIf(OpenNote::named)?.let { open ->
            val id = moved.moved[open.id] ?: open.id
            _note.value = open.copy(id = id)
            core { show(id) }
            reload()
        }
        loadTree(moved.id)
    }

    /** Renames a note or folder; `/` in the name moves it. */
    fun rename(path: String, folder: Boolean, name: String) = change {
        val unnamed = _note.value?.takeIf { !it.named && it.id == path && !folder }
        // Links in the open note may have to change too.
        if (!saveNow()) return@change
        if (unnamed != null) return@change name(name)
        val moved = core { if (folder) renameFolder(path, name) else rename(path, name) }
        showRenamed(path, folder, moved)
    }

    // The user named a new note before its first line did.
    private suspend fun name(name: String) {
        val open = _note.value ?: return
        if (open.named) {
            showRenamed(open.id, folder = false, core { rename(open.id, name) })
        } else {
            val id = core { create(name) }
            loadTree(id)
            load(id, at = Int.MAX_VALUE)
        }
    }

    private suspend fun showRenamed(path: String, folder: Boolean, moved: Moved) {
        val open = _note.value
        if (open != null && open.named) {
            val id = if (path == open.id && !folder) moved.id else moved.moved[open.id] ?: open.id
            _note.value = open.copy(id = id)
            core { show(id) }
            reload()
        }
        loadTree(moved.id)
        say(
            if (moved.relinked == 0) tr("Now it is {0}", moved.id)
            else
                trn(
                    moved.relinked,
                    "Now it is {1}, with the links of {0} note",
                    "Now it is {1}, with the links of {0} notes",
                    moved.id,
                )
        )
    }

    fun trash(path: String, folder: Boolean) = change {
        val open = _note.value?.id
        val within = open != null && if (folder) open.startsWith("$path/") else open == path
        // Also what was typed last goes to the trash.
        if (within && !saveNow()) return@change
        val deletion = core { if (folder) trashFolder(path) else trash(path) }
        if (within) forget()
        loadTree()
        _message.value = Message(tr("Moved to the trash: {0}", path), undo = listOf(deletion))
    }

    /** Moves notes to the trash together, with one way back. */
    fun trashNotes(ids: List<String>) = change {
        val within = _note.value?.id in ids
        if (within && !saveNow()) return@change
        val gone = core { trashNotes(ids) }
        if (within) forget()
        loadTree()
        _message.value = Message(gone.about, undo = gone.deletions)
    }

    /** Puts things of the trash back. @param shown called with the path of the last one. */
    fun restore(ids: Collection<String>, shown: (String) -> Unit = {}) = change {
        val restored = core { restoreTrashed(ids) }
        loadTree(restored.path)
        readTrash()
        say(restored.message)
        if (restored.path.isNotEmpty()) shown(restored.path)
    }

    /** Erases things of the trash for good. */
    fun erase(ids: Collection<String>) = change {
        val told = core { eraseTrashed(ids) }
        readTrash()
        say(told)
    }

    /** Lists the trash until [endTrash]. */
    fun beginTrash(query: String = "") = change {
        trashQuery = query
        _trash.value = core { trashRows(query) }
    }

    fun endTrash() = change { _trash.value = null }

    private suspend fun readTrash() {
        if (_trash.value != null) _trash.value = core { trashRows(trashQuery) }
    }

    suspend fun trashPeriod(): TrashPeriod = withContext(io) { notebook.trashPeriod() }

    fun keepTrash(days: Int, done: (TrashPeriod) -> Unit) = change {
        done(core { keepTrash(days) })
        readTrash()
    }

    suspend fun trashed(id: String): TrashedText? = withContext(io) { notebook.readTrashed(id) }

    /** Writes all notes to one file in an own [folder], emptied before. */
    fun saveCopy(folder: File, done: (SavedCopy) -> Unit) = change {
        // What is on the screen is part of it.
        if (!saveNow()) return@change
        done(
            core {
                folder.deleteRecursively()
                folder.mkdirs()
                val file = File(folder, tr("Notes {0}", LocalDate.now()) + ".zip")
                SavedCopy(file, saveCopy(file))
            }
        )
    }

    /** Adds the notes of a [file] by [saveCopy], which goes away. */
    fun bringBackCopy(file: File) = change {
        try {
            if (!saveNow()) return@change
            val told = core { bringBackCopy(file) }
            loadTree()
            say(told)
        } finally {
            file.delete()
        }
    }

    // Finding.

    /** Looks for notes. @param fresh whether the search just began. */
    fun find(wanted: String, fresh: Boolean = false) {
        query = wanted
        scope.launch {
            try {
                if (fresh) saveNowInOrder()
                val found = core { find(wanted, fresh) }
                // A later one may have been faster.
                if (query == wanted) _found.value = found
            } catch (error: CoreException) {
                say(error.message.orEmpty(), warning = true)
            }
        }
    }

    // The open note.

    private suspend fun load(id: String, at: Int? = 0) {
        val read = core {
            show(id)
            read(id)
        }
        if (read == null) {
            forget()
            return say(tr("No such note: {0}", id), warning = true)
        }
        edited = null
        _note.value = OpenNote(read.id, read.text, read.readOnly, ++loads, at)
        readLinks()
        readVersions()
    }

    private suspend fun readVersions() {
        val id = _note.value?.id
        _versions.value = if (id == null) Versions() else core { versions(id) }
    }

    /** Shows another version of the open note; with several, each time the next one. */
    fun otherVersion() = change {
        val id = _note.value?.id ?: return@change
        val others = _versions.value.others
        if (others.isEmpty()) return@change say(tr("This note has only one version"))
        if (saveNow()) load(others.firstOrNull { it > id } ?: others.first())
    }

    /** Leaves only the version that is open; the others go to the trash. */
    fun keepVersion() = change {
        if (!saveNow()) return@change
        val id = _note.value?.id ?: return@change
        val kept = core { keepVersion(id) }
        loadTree(kept)
        load(kept, at = null)
        say(tr("Only one version of {0} is left", kept))
    }

    private val _missing = MutableStateFlow(emptySet<String>())

    /** Targets of the wiki links of the open note that lead to no note. */
    val missing = _missing.asStateFlow()

    private suspend fun readMissing() {
        val id = _note.value?.id ?: return
        val text = text
        _missing.value = core { missingLinks(id, text) }
    }

    /** Puts the note that a link has just made in the trash, and goes back to the link. */
    fun unmake(id: String, from: String) = change {
        if (!saveNow()) return@change
        if (!core { takeBackLinked(id) }) {
            return@change say(tr("{0} has changed since, and stays", id))
        }
        loadTree()
        readTrash()
        load(from, null)
        say(tr("Moved to the trash: {0}", id))
    }

    private suspend fun readLinks() {
        val id = _note.value?.id ?: return
        readMissing()
        _backlinks.value = if (_settings.value.backlinks) core { backlinks(id) } else emptyList()
    }

    private suspend fun forget() {
        autosave?.cancel()
        edited = null
        _note.value = null
        _backlinks.value = emptyList()
        _versions.value = Versions()
        core { show("") }
    }

    /** Shows a note, with the cursor at a place. */
    fun open(id: String, at: Int = 0) = change { if (saveNow()) load(id, at) }

    /** Shows a note, with the cursor at the beginning of a line, from 1. */
    fun openLine(id: String, line: Int) = change {
        if (!saveNow()) return@change
        val text = core { read(id) }?.text.orEmpty()
        var at = 0
        repeat(line - 1) { at = text.indexOf('\n', at) + 1 }
        load(id, at)
    }

    /** Leaves the open note. */
    fun leave() = change {
        if (!saveNow()) return@change
        forget()
        loadTree()
    }

    /** The user typed; [text] is the whole note. */
    fun edit(text: String) {
        val open = _note.value ?: return
        if (open.readOnly) return
        edited = text.takeIf { it != open.base }
        autosave?.cancel()
        if (edited == null) return
        autosave = scope.launch {
            delay(_settings.value.autosaveMs)
            change { saveNow(retry = true) }
        }
        // Whoever writes without a pause does not lose it all if the phone stops.
        if (typing?.isActive == true) return
        typing = scope.launch {
            delay(maxOf(_settings.value.autosaveMs, LONGEST_WITHOUT_SAVING))
            change { saveNow(retry = true) }
        }
    }

    /** Writes what was typed. */
    fun save() = change { saveNow() }

    private suspend fun saveNowInOrder() = order.withLock { saveNow() }

    // Tells whether nothing that was typed is left. What is typed meanwhile is.
    private suspend fun saveNow(retry: Boolean = false): Boolean {
        val open = _note.value ?: return true
        // One without a name may be on disk, and still has to become a note.
        val waits = !open.named && !retry && open.base.isNotEmpty()
        val typed = edited ?: if (waits) open.base else return true
        autosave?.cancel()
        val saved =
            try {
                core {
                    if (open.named) save(open.id, open.base, typed)
                    else Saved(saveNew(open.folder, typed, !retry) ?: open.id, conflict = false)
                }
            } catch (error: CoreException) {
                edited = edited ?: typed
                // Whoever asks for something that needs it saved is always told why it
                // does not happen, unless it is on the screen.
                val shown = _message.value
                if (if (retry) !saveTold else shown == null || shown != saveFailure) {
                    say(
                        tr("{0} is not saved: {1}. Trying again…", open.name, error.message),
                        warning = true,
                        lasting = true,
                    )
                    saveFailure = _message.value
                    saveTold = true
                }
                autosave = scope.launch {
                    delay(SAVE_AGAIN)
                    change { saveNow(retry = true) }
                }
                return false
            }
        val becomes = !open.named && saved.id != open.id
        _note.value = open.copy(id = saved.id, base = typed, named = open.named || becomes)
        remindSoon()
        if (edited == typed) {
            edited = null
        } else {
            edit(text)
        }
        saveTold = false
        if (becomes) readLinks() else readMissing()
        saveFailure?.let(::told)
        saveFailure = null
        if (becomes || saved.conflict) {
            core { show(saved.id) }
            loadTree(saved.id)
        }
        if (saved.conflict) {
            say(
                tr(
                    "Another program changed {0}. What you wrote is in {1}",
                    open.name,
                    saved.id,
                ),
                warning = true,
                lasting = true,
            )
        }
        return true
    }

    // Shows what is on disk now, unless something was typed: saving that will tell.
    private suspend fun reload() {
        // One without a name is only on the screen.
        val open = _note.value?.takeIf(OpenNote::named) ?: return
        val read = core { read(open.id) }
        if (edited != null || _note.value != open) return
        if (read == null) {
            forget()
            return say(tr("{0} was deleted or renamed somewhere else", open.name), lasting = true)
        }
        if (read.text != open.base || read.readOnly != open.readOnly) {
            _note.value = OpenNote(read.id, read.text, read.readOnly, loaded = ++loads, at = null)
        }
        readLinks()
    }

    /** Copies a file to the notes. @return the Markdown for it, or null. */
    suspend fun attach(name: String, file: File): String? {
        val open = _note.value ?: return null
        // Only its folder counts.
        val id = if (open.named) open.id else open.id.replace(UNNAMED, "new")
        return try {
            core { attach(id, name, file) }
        } catch (error: CoreException) {
            say(error.message.orEmpty(), warning = true)
            null
        }
    }

    /** Opens what a link of the open note leads to. @param away opens other than notes. */
    fun follow(link: Link, away: (Destination) -> Unit) = change {
        // A missing note is created; its links must see what is on disk.
        if (!saveNow()) return@change
        val from = _note.value?.id ?: return@change
        if (link.wiki) {
            val to = core { openLink(from, link.target) }
            loadTree()
            load(to.note ?: return@change, to.at ?: 0)
            if (to.created)
                _message.value = Message(tr("Created {0}", to.note), made = to.note to from)
            return@change
        }
        val destination = core { follow(from, link.target) }
        if (destination.note != null) load(destination.note, destination.at ?: 0)
        else away(destination)
    }

    suspend fun linkedFile(target: String): File? {
        val from = _note.value?.id ?: return null
        return core { linkedFile(from, target) }
    }

    /** What a link in the open note can be to, once [query] was typed. */
    suspend fun linkNames(query: String): List<String> {
        val from = _note.value?.id ?: return emptyList()
        return core { linkNames(from, query) }
    }

    suspend fun blocks(text: String, missing: Set<String> = emptySet()): List<Block> =
        withContext(io) { notebook.parse(text, missing) }

    // Quick enough to wait for, as they answer to keys.
    fun format(command: Command, text: String, begin: Int, end: Int) =
        notebook.format(command.english, text, begin, end)

    /** What a keyboard asks for, by its keys as they are written. */
    val keys by lazy {
        val byTitle = Command.entries.associateBy(Command::english)
        notebook
            .commands()
            .filter { it.keys.isNotEmpty() }
            .associate {
                it.keys to byTitle.getValue(it.title)
            }
    }

    fun newLine(text: String, cursor: Int) = notebook.newLine(text, cursor)

    fun eraseMark(text: String, cursor: Int) = notebook.eraseMark(text, cursor)

    fun styleAt(text: String, at: Int): Command {
        val title = notebook.styleAt(text, at)
        return Command.entries.first { it.english == title }
    }

    fun formatsAt(text: String, begin: Int, end: Int): Set<Command> {
        val titles = notebook.formatsAt(text, begin, end)
        return Command.entries.filter { it.english in titles }.toSet()
    }

    fun taskAt(text: String, at: Int) = notebook.taskAt(text, at)

    fun setDate(text: String, begin: Int, end: Int, due: Due) =
        notebook.setDate(text, begin, end, due)

    fun tickAt(text: String, at: Int): TextEdit? {
        val tick = notebook.tickAt(text, at) ?: return null
        if (tick.told.isNotEmpty()) say(tick.told)
        return tick.edit
    }

    fun typedDate(text: String, at: Int) = notebook.typedDate(text, at)

    fun linkAt(text: String, at: Int): Link? = notebook.linkAt(text, at)

    // The app.

    /** Changes the settings as they are by then, as one before may not have been kept yet. */
    fun set(what: Settings.() -> Settings) = change {
        val now = core { changeSettings(_settings.value.what()) }
        _settings.value = now
        _colours.value = core { colours() }
        readLinks()
        readSync()
        remindSoon()
    }

    /** The phone is now [light], or dark. */
    fun followSystem(light: Boolean) = change {
        _settings.value = core { followSystem(light) }
        _colours.value = core { colours() }
    }

    /** The language changed. @param setting what to store, or null to keep it. */
    fun follow(setting: String?) = change {
        val now = _settings.value
        if (setting != null && setting != now.language) {
            _settings.value = core { changeSettings(now.copy(language = setting)) }
        }
        // These have texts of the core.
        loadTree()
        readTrash()
        if (_devices.value != null) readDevices()
        readSync()
    }

    suspend fun about(): About = core { about() }

    /** Fails with a [CoreException] if its file has something wrong. */
    suspend fun pdfFormat(): PdfFormat = core { pdfFormat() }

    fun setPdf(what: PdfFormat.() -> PdfFormat, done: (PdfFormat) -> Unit) = change {
        done(core { changePdfFormat(pdfFormat().what()) })
    }

    /** Turns the open note, saved or not, into a file in an own [folder], emptied before. */
    fun exportPdf(folder: File, profile: PdfProfile? = null, done: (Exported) -> Unit) = change {
        val id = _note.value?.id ?: return@change
        val text = text
        done(
            core {
                folder.deleteRecursively()
                folder.mkdirs()
                exportPdf(id, text, folder, profile)
            }
        )
    }

    // Synchronization.

    private suspend fun heard(event: Event) {
        when (event) {
            Event.Setup -> if (_setup.value != null) readSetup()
            Event.Devices -> if (_devices.value != null) readDevices()
            Event.Away -> if (_away.value != null) readAway()
            Event.Invitation ->
                if (_invitation.value != null) _invitation.value = core { invitation() }
            Event.Sync -> readSync()
        }
    }

    /** Reads how the synchronization is, which tells how long ago it was. */
    suspend fun readSync() {
        val now = core { syncState() }
        _sync.value = now
        if (now.notice.isNotEmpty()) {
            say(now.notice, now.warning, lasting = true)
        } else if (now.message.isNotEmpty()) {
            say(now.message, now.warning)
        }
        if (now.changedFiles) {
            change {
                val open = _note.value?.id
                core { changed() }
                reload()
                loadTree()
                readTrash()
                now.removals
                    .find { it.id == open && _note.value == null }
                    ?.let { _message.value = Message(it.text, true, true, listOf(it.deletion)) }
            }
        }
    }

    /** Synchronizes now, or offers to connect. @param connect shows how to. */
    fun synchronize(connect: () -> Unit) = change {
        saveNow()
        if (core { requestSync() }) readSync() else connect()
    }

    /** What is wrong with the synchronization, or null once all is well. */
    suspend fun syncTrouble(): Trouble? = withContext(io) { notebook.syncTrouble() }

    fun invite() = change { _invitation.value = core { beginInvitation() } }

    fun endInvitation() {
        _invitation.value = null
    }

    private suspend fun readAway() {
        val now = core { away() }
        if (_away.value != null) _away.value = now
    }

    fun beginAway() = change { _away.value = core { beginAway() } }

    /** Synchronizes away from home too, by a [relay], or only at home. */
    fun chooseAway(relay: Boolean) = change {
        val now = core { chooseAway(relay) }
        if (_away.value != null) _away.value = now
    }

    fun useOwnRelay(address: String) = change {
        val now = core { useOwnRelay(address) }
        if (_away.value != null) _away.value = now
    }

    fun endAway() = change {
        _away.value = null
        core { endAway() }
    }

    /** How synchronizing away from home works, in Markdown. */
    suspend fun awayPage(): String = withContext(io) { notebook.awayPage() }

    private suspend fun readDevices() {
        val now = core { devices() }
        if (_devices.value != null) _devices.value = now
    }

    fun beginDevices() = change { _devices.value = core { beginDevices() } }

    fun renameDevice(id: String, name: String) = change {
        val now = core { renameDevice(id, name) }
        if (_devices.value != null) _devices.value = now
    }

    fun removeDevice(id: String) = change {
        val now = core { removeDevice(id) }
        if (_devices.value != null) _devices.value = now
    }

    fun leaveDevices(anyway: Boolean) = change {
        val now = core { leaveDevices(anyway) }
        if (_devices.value != null) _devices.value = now
    }

    /** This phone was disconnected. */
    fun left() = change {
        say(tr("This device is disconnected. Its notes are still here."), lasting = true)
        core { requestSync() }
        readSync()
    }

    fun endDevices() = change {
        _devices.value = null
        core { endDevices() }
    }

    /** The user begins on this phone only. */
    fun startHere() = changeTasks {
        startFresh()
        tasks()
    }

    private suspend fun readSetup() {
        val before = _setup.value
        val now = core { setupState() }
        if (_setup.value == null) return
        _setup.value = now
        if (now.configured && before?.configured != true) {
            core { requestSync() }
            readSync()
        }
    }

    fun beginSetup(code: String? = null) = change {
        _setup.value = core {
            val begun = beginSetup()
            if (code == null) begun else join(code)
        }
    }

    /** Begins with the code of a computer, unless only the passphrase of before is missing. */
    fun beginConnecting() = change {
        _setup.value = core { beginSetup().takeIf { it.step == "unlock" } ?: beginComputer() }
    }

    /** Begins to connect to a computer, with its [code] if the camera read it. */
    fun beginComputer(code: String? = null) = change {
        _setup.value = core {
            val begun = beginComputer()
            if (code == null) begun else takeCode(code)
        }
    }

    /** Goes on with the setup, as in `{ join(code) }`. */
    fun continueSetup(step: Notebook.() -> SetupState) = change {
        core { step() }
        readSetup()
    }

    /** Makes the page with the recovery key in an own [folder], emptied before. */
    fun recoverySheet(folder: File, done: (File) -> Unit) = change {
        done(
            core {
                folder.deleteRecursively()
                folder.mkdirs()
                recoverySheet(folder)
            }
        )
    }

    fun endSetup() = change {
        _setup.value = null
        core { endSetup() }
        readSync()
    }
}
