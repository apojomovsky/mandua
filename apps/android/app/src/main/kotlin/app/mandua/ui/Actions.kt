package app.mandua.ui

import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.focus.FocusRequester
import app.mandua.Command
import app.mandua.Model
import app.mandua.Pictures
import app.mandua.core.Destination
import app.mandua.core.Exported
import app.mandua.core.Link
import app.mandua.core.PdfProfile
import app.mandua.core.SavedCopy
import app.mandua.core.Scope
import app.mandua.core.tr
import java.io.File
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch

/** Things outside of the app. */
interface Outside {
    /** @return whether something opens it. */
    fun open(address: String): Boolean

    fun open(file: File): Boolean

    /** Lets the user choose a file for the open note. */
    fun chooseFile()

    /** Lets the user choose a copy of the notes to bring back. */
    fun chooseCopy()

    /** Private folder for the file that is shared or stored next. */
    val exports: File

    /** Private file for the note as it was when the form of a table opened. */
    val draft: File

    /** Lets the user choose an app that gets the file. */
    fun share(file: File)

    /** Lets the user choose where to put a copy of the file. */
    fun store(file: File)

    /** @param secret whether the system should not show it. */
    fun copy(text: String, secret: Boolean)

    /** Whether Android lets the app reach other computers of the same network. */
    val reachesHome: Boolean

    /** Asks the user for that if it is needed, and goes on whatever the answer. */
    fun askForHome(then: () -> Unit)

    /** As [askForHome], or shows where to allow it once Android does not ask any more. */
    fun allowHome()

    /** Whether Android shows notifications of the app, and whether they come on the minute. */
    val notifies: Boolean
    val exact: Boolean

    /** Whether the user was asked already to allow notifications. */
    var askedToNotify: Boolean

    /** Asks for that, or shows where to allow it once Android does not ask any more. */
    fun allowNotifications()

    /** Shows where to allow alarms on the minute. */
    fun allowExact()

    /** Asks for the screen lock of the phone, if it has one, and goes on only if it is right. */
    fun askForOwner(why: String, then: () -> Unit)

    /** Changes the language, also in the settings of Android. */
    fun speak(language: String)
}

/** What the commands do, whatever screen they come from. */
@Stable
class Actions(
    val model: Model,
    val places: Places,
    val pictures: Pictures,
    private val scope: CoroutineScope,
    private val outside: Outside,
) {
    /** A note to point out in the list. */
    var revealed by mutableStateOf<String?>(null)

    /** A file of the open note, waiting for where to send it. */
    /** Makes the file of the open note again, for something else. */
    fun exportFor(profile: PdfProfile) = model.exportPdf(outside.exports, profile) { exported = it }

    var exported by mutableStateOf<Exported?>(null)

    /** The page with the recovery key, until it is told where to. */
    var sheet by mutableStateOf<File?>(null)

    fun saveSheet() = model.recoverySheet(outside.exports) { sheet = it }

    /** A copy of all notes, waiting for where to send it. */
    var copied by mutableStateOf<SavedCopy?>(null)

    /** Whether the open note is shown formatted instead of edited. */
    var reading by mutableStateOf(false)

    /** Where in the open note the user was when its text went away, or 0. */
    var place: Int
        get() = kept.second.takeIf { kept.first == model.note.value?.loaded } ?: 0
        set(at) {
            kept = (model.note.value?.loaded ?: -1) to at
        }

    private var kept = -1 to 0

    /** Whether there is room for a list beside what is open. */
    var wide = false

    /** Whether the list of notes is in sight beside the open one. */
    var besideList = false

    /** Set while the note is on the screen; takes the commands about its text. */
    var editing: ((Command) -> Unit)? = null

    /** Set with [editing]; ends what is being typed, before leaving the text. */
    var finish: (() -> Unit)? = null

    /** Whether a dialog asks for a new task, wherever one is. */
    var askTask by mutableStateOf(false)

    /** Set while the arrows are on a row of a list, which takes the commands about it. */
    var row: ((Command) -> Boolean)? = null

    /** Whether the user goes to the tasks with a key, and the arrows need a beginning. */
    var byKey = false

    /** The first task of the screen. */
    val firstRow = FocusRequester()

    /** Set with the list beside the note; hides or shows it. */
    var toggleList: (() -> Unit)? = null

    /** Whether the open note is shown as text that can be changed. */
    val mayWrite
        get() = !reading && model.note.value?.readOnly == false

    /** @return whether [command] did something where one is writing, if that is the note. */
    fun edit(command: Command): Boolean {
        val view = tables.editor?.invoke()?.takeIf { it.isFocused } ?: return false
        if (command == Command.Undo) view.undo()
        else if (command == Command.Redo) view.redo()
        else {
            val change =
                model.format(command, view.contents, view.selectionStart, view.selectionEnd)
            view.change(change ?: return false)
        }
        return true
    }

    /** Set with the window; the keyboard goes away, as nobody is writing any more. */
    var rest: (() -> Unit)? = null

    /** The form that edits a table of a note. */
    val tables = Tables(model, scope, outside.draft)

    /** Set with [editing]; puts text where the cursor is. */
    var insert: ((String) -> Unit)? = null

    // Notes that links led from, for going back.
    private val trail = mutableListOf<String>()

    /** Goes to the note once [opening] it ended well. */
    fun showNote(opening: Job, instead: Boolean = false) {
        scope.launch {
            opening.join()
            if (model.note.value == null) return@launch
            if (instead) places.replace(Place.Note) else places.go(Place.Note)
        }
    }

    /** Shows a note of the list, which may be beside another one. */
    fun openFromList(id: String) {
        finish?.invoke()
        trail.clear()
        showNote(model.open(id))
    }

    /** Opens a blank page, to write at once. @param folder where the note goes. */
    fun newNote(folder: String = "") {
        finish?.invoke()
        trail.clear()
        scope.launch {
            model.begin(folder).join()
            // What could not be saved stays on the screen.
            if (model.note.value?.named != false) return@launch
            reading = false
            places.go(Place.Note)
        }
    }

    fun follow(link: Link) {
        rest?.invoke()
        scope.launch {
            // A new note gets its name first, to come back to it.
            model.save().join()
            val from = model.note.value?.id ?: return@launch
            model.follow(link, ::goAway).join()
            if (model.note.value?.id != from) trail += from
        }
    }

    fun openBacklink(id: String, line: Int) {
        val from = model.note.value?.id ?: return
        trail += from
        scope.launch { showNote(model.openLine(id, line)) }
    }

    private fun goAway(to: Destination) {
        val file = to.file
        val address = to.address
        val opened =
            if (file != null) outside.open(File(file)) else address != null && outside.open(address)
        if (!opened) model.say(tr("Nothing here opens {0}", address ?: file), warning = true)
    }

    fun openAddress(address: String) = outside.open(address)

    fun copy(text: String, secret: Boolean = false) = outside.copy(text, secret)

    fun share(file: File) = outside.share(file)

    fun store(file: File) = outside.store(file)

    val reachesHome
        get() = outside.reachesHome

    fun askForHome(then: () -> Unit) = outside.askForHome(then)

    fun allowHome() = outside.allowHome()

    fun speak(language: String) = outside.speak(language)

    val notifies
        get() = outside.notifies

    val exact
        get() = outside.exact

    var askedToNotify
        get() = outside.askedToNotify
        set(asked) {
            outside.askedToNotify = asked
        }

    fun allowNotifications() = outside.allowNotifications()

    fun allowExact() = outside.allowExact()

    fun askForOwner(why: String, then: () -> Unit) = outside.askForOwner(why, then)

    /** Shows the task of a notification, or what is due if it is about several. */
    fun openReminder(tag: String) {
        scope.launch {
            val task = model.reminded(tag)
            if (task == null) {
                finish?.invoke()
                trail.clear()
                model.leave().join()
                // What could not be saved stays on the screen.
                if (model.note.value != null) return@launch
                model.showTasks(Scope("today"))
                return@launch places.go(Place.Tasks)
            }
            finish?.invoke()
            trail.clear()
            reading = false
            showNote(model.openTask(task))
        }
    }

    /** To one of the places that are always in sight; what was ticked goes away. */
    fun goTo(place: Place) {
        finish?.invoke()
        // Of the tasks, those that were there; once more, those of today.
        val last = model.tasks.value.scope
        if (place == Place.Home) model.showTasks(Scope("home"))
        if (place == Place.Tasks) {
            val again = places.here != place && last.kind != "home"
            model.showTasks(if (again) last else Scope("today"))
        }
        places.go(place)
        // It stays open beside the list, whatever was seen meanwhile.
        if (place == Place.Notes && wide && model.note.value != null) places.go(Place.Note)
    }

    /** Where going back leads, if it can be shown before the user decides. */
    val preview: Place?
        get() {
            val before = places.before ?: return null
            return when (places.here) {
                // It may ask first, or lead to another note.
                Place.Setup -> null
                Place.Note -> before.takeIf { trail.isEmpty() }
                // Both show the same rows, and one would take those of the other.
                Place.Tasks -> before.takeIf { it != Place.Home }
                else -> before
            }
        }

    fun back() {
        if (places.here == Place.Setup) return leaveSetup()
        if (places.here != Place.Note) return places.back()
        finish?.invoke()
        val before = trail.removeLastOrNull()
        if (before != null) {
            model.open(before)
        } else {
            leaveNote()
        }
    }

    /** To where it was opened from. @param toList to the list of notes instead. */
    fun leaveNote(toList: Boolean = false) {
        finish?.invoke()
        rest?.invoke()
        trail.clear()
        scope.launch {
            // What could not be saved stays on the screen.
            model.leave().join()
            if (model.note.value != null) return@launch
            // The list was already in sight, and the user may have gone on from there.
            if (places.here != Place.Note && places.here !in roots) return@launch
            if (toList) places.go(Place.Notes) else places.leaveNote()
        }
    }

    /** The camera read the code of a computer. It only leads to a question. */
    fun openComputer(link: String) {
        val setup = model.setup.value
        // A recovery key that was not saved is not left behind.
        if (setup != null && (setup.busy || !setup.mayLeave)) return
        finish?.invoke()
        model.beginComputer(link)
        if (places.here != Place.Setup) places.go(Place.Setup)
    }

    private fun leaveSetup() {
        val setup = model.setup.value
        if (setup != null && !setup.mayLeave) {
            if (!setup.busy)
                model.say(tr("Save the recovery key first, and say so."), warning = true)
            return
        }
        // The key does not stay behind in a file of the app.
        outside.exports.deleteRecursively()
        model.endSetup()
        places.back()
    }

    fun run(command: Command) {
        val settings = model.settings.value
        when (command) {
            Command.QuickOpen,
            Command.Search -> places.go(Place.Find)
            Command.Home -> goTo(Place.Home)
            Command.Notes -> goTo(Place.Notes)
            Command.TaskLists -> goTo(Place.Tasks)
            Command.Settings -> places.go(Place.Settings)
            Command.About -> places.go(Place.About)
            Command.Sync -> model.synchronize { run(Command.Devices) }
            Command.Devices ->
                // A code, or the passphrase, comes first.
                if (model.sync.value.mustConnect) {
                    model.beginConnecting()
                    places.go(Place.Setup)
                } else {
                    places.go(Place.Devices)
                }
            Command.Backlinks -> model.set { copy(backlinks = !backlinks) }
            Command.LivePreview -> model.set { copy(livePreview = !livePreview) }
            Command.FormatBar -> model.set { copy(formatBar = !formatBar) }
            Command.Theme -> model.set { copy(theme = if (light) "dark" else "light") }
            Command.Reveal ->
                model.whenNamed {
                    revealed = it
                    model.reveal(it)
                    if (!besideList) leaveNote(toList = true)
                }
            Command.CollapseAll -> model.foldAll()
            Command.TrashView -> places.go(Place.Trash)
            Command.InsertFile -> outside.chooseFile()
            Command.ExportPdf ->
                model.whenNamed { model.exportPdf(outside.exports) { exported = it } }
            Command.SaveCopy -> model.saveCopy(outside.exports) { copied = it }
            Command.BringBackCopy -> outside.chooseCopy()
            Command.Preview -> {
                finish?.invoke()
                rest?.invoke()
                reading = !reading
            }
            Command.NewNote -> newNote()
            Command.NewTask -> askTask = true
            Command.ToggleSidebar ->
                if (places.here == Place.Note) toggleList?.invoke() ?: leaveNote(toList = true)
            // These need a dialog, which the list of notes and the note have.
            Command.NewFolder,
            Command.NewList,
            Command.FileTask,
            Command.DeleteTask,
            Command.Rename,
            Command.Trash,
            Command.MoveToFolder,
            Command.Duplicate,
            Command.OtherVersion,
            Command.KeepVersion -> editing?.invoke(command)
            Command.Diagrams,
            // The list has a menu for it.
            Command.SortNotes,
            Command.Undo,
            Command.Redo,
            Command.Find,
            Command.Replace,
            Command.Text,
            Command.Title,
            Command.Subtitle,
            Command.Section,
            Command.Bold,
            Command.Italic,
            Command.Code,
            Command.Link,
            Command.Bullets,
            Command.Numbers,
            Command.Tasks,
            Command.Indent,
            Command.Outdent,
            Command.SetDate,
            Command.Quote,
            Command.Table,
            Command.FollowLink -> editing?.invoke(command)
        }
    }
}
