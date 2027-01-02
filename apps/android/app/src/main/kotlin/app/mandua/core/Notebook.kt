package app.mandua.core

import java.io.Closeable
import java.io.File
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonObjectBuilder
import kotlinx.serialization.json.add
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.decodeFromJsonElement
import kotlinx.serialization.json.encodeToJsonElement
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonArray

/** One of `mandua/commands.h`. @property keys such as `Ctrl+P`, or empty. */
@Serializable data class KnownCommand(val title: String, val keys: String)

/** A line of the tree of notes. */
@Serializable
data class Row(
    val path: String,
    val name: String,
    val depth: Int,
    val folder: Boolean,
    /** How many versions the note has, as in "2 versions", or nothing. */
    val versions: String = "",
    /** How long ago it changed, if the list is in that order. */
    val age: String = "",
)

/** The [others] of a note that changed in several places at once, and how to tell it. */
@Serializable
data class Versions(
    val others: List<String> = emptyList(),
    val about: String = "",
    val question: String = "",
    val details: String = "",
)

/** An order for the list of notes. */
@Serializable data class Order(val key: String, val title: String)

/** The list of notes, in the order [sort] of [orders]. */
@Serializable
data class Tree(
    val rows: List<Row>,
    val collapsed: Set<String>,
    val sort: String = "name",
    val orders: List<Order> = emptyList(),
)

/** A note as it is on disk. */
@Serializable data class Note(val id: String, val text: String, val readOnly: Boolean)

@Serializable data class Saved(val id: String, val conflict: Boolean)

/** Where something moved, and how many notes had links to it. */
@Serializable
data class Moved(
    val id: String,
    val relinked: Int,
    val moved: Map<String, String> = emptyMap(),
    val about: String = "",
)

/** What went to the trash together, and how to tell it. */
@Serializable data class Trashing(val deletions: List<String>, val about: String)

/** A folder where a note can go; [path] is empty for none. */
@Serializable data class FolderChoice(val path: String, val label: String)

/** What came back from the trash: where it is, or nothing, and how to tell it. */
@Serializable data class Restored(val path: String, val message: String)

/** One thing in the trash, or the heading of those below. */
@Serializable
data class TrashedRow(
    val kind: String,
    val title: String,
    val place: String = "",
    val `when`: String = "",
    val id: String = "",
)

/** How long the trash keeps things; no [days] are for ever. */
@Serializable
data class TrashPeriod(
    val days: Int,
    val choices: List<Choice>,
    val about: String,
    /** What is about to be erased, if anything. */
    val notice: String,
) {
    @Serializable data class Choice(val days: Int, val name: String)
}

/** Something in the trash, to be read. */
@Serializable data class TrashedText(val title: String, val about: String, val text: String)

/** A text and the parts of it that were looked for. */
@Serializable data class Marked(val text: String, val marks: List<List<Int>>)

@Serializable
data class Found(
    val id: String,
    val name: Marked,
    val folder: Marked,
    val byText: Boolean,
    val line: Marked,
    val at: Int,
)

@Serializable data class Findings(val notes: List<Found>, val exists: Boolean)

@Serializable data class Backlink(val id: String, val line: Int, val text: String)

/** A replacement in a text and the selection afterwards. */
@Serializable
data class TextEdit(
    val begin: Int,
    val end: Int,
    val text: String,
    val selectionBegin: Int,
    val selectionEnd: Int,
)

/** When a task is due; both are empty if it is not. */
@Serializable
data class Due(val day: String = "", val time: String = "", val remind: String = "") {
    val there
        get() = day.isNotEmpty()
}

/** Words that say a date, noticed while they are typed, and what turns them into one. */
@Serializable
data class TypedDate(val begin: Int, val end: Int, val label: String, val edit: TextEdit)

/** What ticking a task does. [told] is empty unless it comes again, and then says when. */
@Serializable data class TaskTick(val edit: TextEdit, val told: String)

/** Which tasks are shown; [kind] is `home`, `today`, `upcoming` or `note`, which has an [id]. */
@Serializable data class Scope(val kind: String, val id: String = "")

/** Something to choose in the tasks: [list] and [own] tell what can be done with it. */
@Serializable
data class TaskEntry(
    val scope: Scope,
    val name: String,
    val count: Int,
    val list: Boolean,
    val own: Boolean,
)

/**
 * A row of tasks or of the home; [kind] is `heading`, `task`, `fold`, `remark`, `more`, `continue`
 * or `note`.
 */
@Serializable
data class DueRow(
    val kind: String,
    val title: String,
    val `when`: String = "",
    val note: String = "",
    /** How many of its steps are done, such as `1/3`. */
    val steps: String = "",
    /** Whether it is in an ordinary note, and not in a list. */
    val linked: Boolean = false,
    val overdue: Boolean = false,
    val open: Boolean = false,
    val done: Boolean = false,
    val id: String = "",
    /** Its line, which tells whether it is still the same one. */
    val source: String = "",
    val line: Int = 0,
    val date: Due = Due(),
    /** Whether it can go to another list. */
    val files: Boolean = false,
)

/** What is to be done. [found] is false if a task was no longer there. */
@Serializable
data class Board(
    val rows: List<DueRow> = emptyList(),
    val entries: List<TaskEntry> = emptyList(),
    val scope: Scope = Scope(""),
    val title: String = "",
    /** How many there are for today. */
    val count: Int = 0,
    val day: String = "",
    /** Whether there is nothing yet, and what to do is shown instead of the rows. */
    val welcome: Boolean = false,
    val found: Boolean = true,
    /** Where a new one went. */
    val added: String = "",
    val where: String = "",
)

/** A notification to show. */
@Serializable
data class Reminder(
    val tag: String,
    val title: String,
    val body: String,
    /** Whether it is about one task, which can be done from it. */
    val alone: Boolean,
)

/** What there is to do about reminders. */
@Serializable
data class ReminderCheck(
    val show: List<Reminder> = emptyList(),
    /** Tags of those to take away. */
    val remove: List<String> = emptyList(),
    /** When to look again, in milliseconds since 1970, or 0. */
    val next: Long = 0,
)

/** What is typed in an open task. */
@Serializable
data class TaskFields(
    val text: String,
    val note: String,
    val add: String,
    val steps: List<String>,
)

/** The task that is open, after each step. [task] is null once it is not there any more. */
@Serializable
data class TaskForm(
    val board: Board,
    val task: Task? = null,
    /** What was typed and could not be written, as the task is gone. */
    val lost: String = "",
) {
    @Serializable data class Step(val text: String, val done: Boolean, val date: String)

    @Serializable
    data class Task(
        val text: String,
        val note: String,
        val add: String,
        val steps: List<Step>,
        /** Whether there is something below it that only its note shows. */
        val more: Boolean,
        /** What has to be chosen before anything else is written; may be empty. */
        val question: String,
        val `when`: String,
        val date: Due,
        val id: String,
        val source: String,
        val line: Int,
    ) {
        val fields
            get() = TaskFields(text, note, add, steps.map { it.text })
    }
}

/** The form that asks for a date, as it is after each step. */
@Serializable
data class DateForm(
    val choices: List<Choice>,
    /** Which of them is chosen, or -1 for a day of the calendar. */
    val selected: Int,
    val month: String,
    val weekdays: List<String>,
    val days: List<Cell>,
    val time: String,
    /** The hours to offer. */
    val times: List<Time>,
    /** The reminders to offer; none without a date. */
    val reminders: List<Reminder>,
    /** What a reminder of any length can be counted in, and what follows that. */
    val units: List<String>,
    val hint: String,
    val timeIsValid: Boolean,
    /** Says what [answer] is, or why there is none. */
    val summary: String,
    /** What accepting it means, or null while it means nothing. */
    val answer: Due? = null,
) {
    @Serializable data class Choice(val label: String, val detail: String)

    @Serializable data class Time(val time: String, val chosen: Boolean)

    @Serializable data class Reminder(val label: String, val chosen: Boolean)

    @Serializable
    data class Cell(
        val day: String,
        /** With its weekday and month. */
        val name: String,
        val number: Int,
        val within: Boolean,
        val today: Boolean,
        val chosen: Boolean,
    )
}

/**
 * Something done to a table; [kind] is as the core names it, and [by] is negative for up or left.
 */
@Serializable
data class TableStep(
    val kind: String,
    val text: String = "",
    val row: Int = 0,
    val column: Int = 0,
    val by: Int = 0,
)

/** The form that edits a table, as it is after each step. */
@Serializable
data class TableForm(
    /** The names of the columns, or their numbers. */
    val names: List<String>,
    /** The side of each: 0 is the left, 1 the centre and 2 the right. */
    val sides: List<Int>,
    /** How each cell looks; the first row has the names. */
    val rows: List<List<List<Span>>>,
    val row: Int,
    val column: Int,
    /** The Markdown of the current cell, and what it is called. */
    val cell: String,
    val name: String,
    val size: String,
    /** Whether some rows had text that the note does not show. */
    val hadMore: Boolean,
    val changed: Boolean,
)

/** What saving a table does to a note, and what there is to tell about it. */
@Serializable data class TableWritten(val edit: TextEdit?, val notice: String)

@Serializable data class Link(val target: String, val wiki: Boolean)

/** Where a link leads: one of them is there. */
@Serializable
data class Destination(
    val note: String? = null,
    /** Where the heading that the link names begins in the note. */
    val at: Int? = null,
    val file: String? = null,
    val address: String? = null,
    /** Whether the note was made just now. */
    val created: Boolean = false,
)

/** A run of text of a formatted note. */
@Serializable
data class Span(
    val text: String = "",
    val bold: Boolean = false,
    val italic: Boolean = false,
    val strike: Boolean = false,
    val done: Boolean = false,
    val code: Boolean = false,
    val ink: Ink = Ink.Plain,
    val link: String? = null,
    val wiki: Boolean = false,
    /** Whether that leads to no note. */
    val missing: Boolean = false,
    val image: String? = null,
    val lineBreak: Boolean = false,
)

/** An element of a formatted note. */
@Serializable
data class Block(
    val kind: String,
    val level: Int = 0,
    val language: String = "",
    val ordered: Boolean = false,
    val header: Boolean = false,
    /** Of a cell: `right`, `centre`, or nothing. */
    val side: String = "",
    val task: Boolean? = null,
    val begin: Int? = null,
    val diagram: String? = null,
    val spans: List<Span> = emptyList(),
    val children: List<Block> = emptyList(),
) {
    companion object {
        /** Reads one as the core tells it. */
        fun of(told: String): Block = json.decodeFromString(told)
    }
}

@Serializable
data class Settings(
    /** What was chosen: `system`, `light` or `dark`. */
    val theme: String = "system",
    /** Whether it is light now, which the core works out. */
    val light: Boolean = false,
    val accent: String = "coral",
    val livePreview: Boolean = true,
    val formatBar: Boolean = true,
    val backlinks: Boolean = false,
    val autoSync: Boolean = true,
    /** Whether tasks remind on this phone. */
    val reminders: Boolean = true,
    val language: String = "system",
    /** Key of the order of the list of notes. */
    val sort: String = "name",
    /** Whether the app opens on its home. */
    val startHome: Boolean = true,
    val autosaveMs: Long = 800,
)

/** How PDF files look, as far as the app lets one choose. */
@Serializable
data class PdfFormat(
    val paper: String,
    val margin: Double,
    val textSize: Double,
    val pageNumbers: Boolean,
    val contents: Boolean,
)

/** What a PDF file is for. */
enum class PdfProfile {
    Page,
    Phone,
    Custom;

    val key = name.lowercase()
    val title
        get() =
            when (this) {
                Page -> tr("Page")
                Phone -> tr("Phone")
                Custom -> tr("Custom")
            }
}

/** A PDF file that is ready. [problems] tell what is not as one would expect. */
data class Exported(
    val file: File,
    val profile: PdfProfile,
    val pages: Int,
    val problems: List<String>,
)

/** A file with all notes, and what it has as a text. */
data class SavedCopy(val file: File, val told: String)

/** Colours as 0xRRGGBB. */
@Serializable
data class Colours(
    val sidebar: Int,
    val surface: Int,
    val raised: Int,
    val border: Int,
    val text: Int,
    val bright: Int,
    val muted: Int,
    val accent: Int,
    val link: Int,
    val date: Int,
    val overdue: Int,
    val selection: Int,
    val warning: Int,
    val good: Int,
    val code: Int,
    val codeKeyword: Int,
    val codeString: Int,
    val codeNumber: Int,
) {
    /** The colour of a piece of a program. */
    fun of(ink: Ink) =
        when (ink) {
            Ink.Plain -> code
            Ink.Keyword -> codeKeyword
            Ink.Text -> codeString
            Ink.Number -> codeNumber
            Ink.Comment -> muted
        }
}

/** @property made where, with a [heart] in it that is drawn in [heartColour]. */
@Serializable
data class About(
    val version: String,
    val commit: String,
    val author: String,
    val made: String,
    val heart: String,
    val heartColour: Int,
    val address: String,
    val libraries: List<String>,
)

/**
 * A note that another device deleted.
 *
 * @property text what to say if it was open.
 * @property deletion what brings it back.
 */
@Serializable data class Removal(val id: String, val text: String, val deletion: String)

@Serializable
data class SyncState(
    val connected: Boolean = false,
    /** Whether a code or the passphrase is missing to show or add devices. */
    val mustConnect: Boolean = false,
    val state: String = "off",
    val label: String = "",
    val progress: String = "",
    val error: String = "",
    /** Whether [Notebook.syncTrouble] has something to tell. */
    val trouble: Boolean = false,
    val good: Boolean = false,
    val message: String = "",
    val warning: Boolean = false,
    val notice: String = "",
    val changedFiles: Boolean = false,
    val told: String = "",
    val removals: List<Removal> = emptyList(),
)

/** What is wrong with the synchronization, and what the [button] does about it. */
@Serializable
data class Trouble(
    val title: String,
    val text: List<String>,
    val files: List<LeftFile>,
    val last: String,
    val button: String,
    /** Whether it asks for what is missing to be let in, instead of trying again. */
    val connect: Boolean,
) {
    @Serializable data class LeftFile(val name: String, val reason: String)
}

@Serializable
data class SetupState(
    val step: String,
    val title: String,
    val explanation: String,
    val busy: Boolean = false,
    val mayLeave: Boolean = true,
    /** Whether one can go back to the code. */
    val mayReturn: Boolean = false,
    /** Whether it was connected with an earlier version. */
    val again: Boolean = false,
    val error: String = "",
    val recoveryKey: String = "",
    /** What is typed on the computer. */
    val number: String = "",
    val configured: Boolean = false,
)

@Serializable private data class Page(val id: String, val text: String)

/** What a device looks like. */
@Serializable
enum class Form {
    @SerialName("computer") Computer,
    @SerialName("phone") Phone,
    @SerialName("tablet") Tablet,
}

/** One of those that share the notes. */
@Serializable
data class Device(
    val id: String,
    val name: String,
    /** Its system and when it was seen, in words. */
    val details: String,
    val form: Form,
    val ours: Boolean = false,
    /** What to ask before removing it. */
    val removal: String = "",
)

/** Where making a code for another device is. */
@Serializable
data class Invitation(
    val busy: Boolean = true,
    val code: String = "",
    val error: String = "",
)

@Serializable
data class DevicesState(
    val busy: Boolean = false,
    /** Whether the server answered, so that they can be named. */
    val current: Boolean = false,
    /** Whether this phone was disconnected. */
    val left: Boolean = false,
    /** What to ask if the others could not be told; empty if there is nothing. */
    val cannotLeave: String = "",
    /** How the list is, in words, and whether that is a problem. */
    val note: String = "",
    val wrong: Boolean = false,
    /** What is done away from home, in words; empty if it cannot be chosen. */
    val away: String = "",
    val devices: List<Device> = emptyList(),
)

/** Choosing whether to synchronize away from home too. */
@Serializable
data class AwayState(
    val busy: Boolean = false,
    val possible: Boolean = false,
    /** What is chosen, in words. */
    val now: String = "",
    val error: String = "",
    val question: String = "",
    val explanation: String = "",
)

/** What an event of the core is about. */
enum class Event {
    Sync,
    Setup,
    Devices,
    Invitation,
    Away,
}

private val json = Json { ignoreUnknownKeys = true }

// Also says what has its usual value.
private val every = Json { encodeDefaults = true }

/**
 * A folder of notes. Every function may take a while, except those about a text alone, and throws
 * [CoreException] if it fails.
 */
class Notebook(val root: File, onEvent: (Event) -> Unit) : Closeable {
    private val listener =
        object : Bridge.Listener {
            override fun onEvent(event: ByteArray) {
                onEvent(
                    when (event.decodeToString()) {
                        "setup" -> Event.Setup
                        "devices" -> Event.Devices
                        "invitation" -> Event.Invitation
                        "away" -> Event.Away
                        else -> Event.Sync
                    }
                )
            }
        }
    private val handle = Bridge.open(root.path.encodeToByteArray(), listener)

    override fun close() = Bridge.close(handle)

    private fun ask(action: String, details: JsonObject): JsonElement =
        json.parseToJsonElement(
            Bridge.call(
                    handle,
                    action.encodeToByteArray(),
                    details.toString().encodeToByteArray(),
                )
                .decodeToString()
        )

    private inline fun <reified T> call(
        action: String,
        details: JsonObjectBuilder.() -> Unit = {},
    ): T = json.decodeFromJsonElement(ask(action, buildJsonObject(details)))

    private inline fun <reified T : Any> callOrNull(
        action: String,
        details: JsonObjectBuilder.() -> Unit = {},
    ): T? {
        val answer = ask(action, buildJsonObject(details))
        return if (answer is JsonNull) null else json.decodeFromJsonElement<T>(answer)
    }

    /** The folders stay as they were left, unless [collapsed] says otherwise. */
    fun tree(
        collapsed: Set<String>? = null,
        reveal: String = "",
        foldAll: Boolean = false,
    ): Tree =
        call("tree") {
            if (collapsed != null) putJsonArray("collapsed") { collapsed.forEach { add(it) } }
            put("reveal", reveal)
            put("foldAll", foldAll)
        }

    fun create(name: String): String = call("create") { put("name", name) }

    fun createFolder(name: String): String = call("createFolder") { put("name", name) }

    fun duplicate(id: String): String = call("duplicate") { put("id", id) }

    /** The folders where notes can go. */
    fun foldersFor(ids: Collection<String>): List<FolderChoice> =
        call("foldersFor") { putJsonArray("ids") { ids.forEach { add(it) } } }

    /** @param folder created if there is none; empty for none. */
    fun moveNotes(ids: Collection<String>, folder: String): Moved =
        call("moveNotes") {
            putJsonArray("ids") { ids.forEach { add(it) } }
            put("folder", folder)
        }

    /** Undoes the last [moveNotes]. */
    fun moveBack(): Moved = call("moveBack") {}

    fun versions(id: String): Versions = call("versions") { put("id", id) }

    /** Keeps one version and trashes the others. @return its name now. */
    fun keepVersion(id: String): String = call("keepVersion") { put("id", id) }

    fun rename(id: String, name: String): Moved =
        call("rename") {
            put("id", id)
            put("name", name)
        }

    fun renameFolder(path: String, name: String): Moved =
        call("renameFolder") {
            put("path", path)
            put("name", name)
        }

    /** @return the deletion, which restores it; empty if there is no such note. */
    fun trash(id: String): String = call("trash") { put("id", id) }

    /** All of them or none. */
    fun trashNotes(ids: Collection<String>): Trashing =
        call("trashNotes") { putJsonArray("ids") { ids.forEach { add(it) } } }

    fun trashFolder(path: String): String = call("trashFolder") { put("path", path) }

    /** @param query what names and places must have. */
    fun trashRows(query: String = ""): List<TrashedRow> = call("trashRows") { put("query", query) }

    fun trashPeriod(): TrashPeriod = call("trashPeriod")

    fun keepTrash(days: Int): TrashPeriod = call("keepTrash") { put("days", days) }

    /** Erases what stayed long enough, and marks what soon will have. @return how many went. */
    fun checkTrash(): Int = call("checkTrash")

    /** @return null if it is no longer there. */
    fun readTrashed(id: String): TrashedText? = callOrNull("readTrashed") { put("id", id) }

    fun restoreTrashed(ids: Collection<String>): Restored =
        call("restoreTrashed") { putJsonArray("ids") { ids.forEach { add(it) } } }

    /** Erases for good. @return how many, as a text. */
    fun eraseTrashed(ids: Collection<String>): String =
        call("eraseTrashed") { putJsonArray("ids") { ids.forEach { add(it) } } }

    /** Writes all notes and their files to one. @return how many notes, as a text. */
    fun saveCopy(file: File): String = call("saveCopy") { put("path", file.path) }

    /** Adds the notes of such a file, and replaces none. @return what came back, as a text. */
    fun bringBackCopy(file: File): String = call("bringBackCopy") { put("path", file.path) }

    /** @param fresh whether to look at which notes there are now. */
    fun find(query: String, fresh: Boolean): Findings =
        call("find") {
            put("query", query)
            put("fresh", fresh)
        }

    /** Tells which note is on the screen, or none. */
    fun show(id: String): Boolean = call("show") { put("id", id) }

    fun read(id: String): Note? = callOrNull("read") { put("id", id) }

    /** @param base what the edit started from. */
    fun save(id: String, base: String, text: String): Saved =
        call("save") {
            put("id", id)
            put("base", base)
            put("text", text)
        }

    /**
     * Writes a new note that has no name yet.
     *
     * @param now whether to name it although its first line may not be finished.
     * @return its name once it is among the others, or null.
     */
    fun saveNew(folder: String, text: String, now: Boolean): String? =
        callOrNull("saveNew") {
            put("folder", folder)
            put("text", text)
            put("now", now)
        }

    /** Names what [saveNew] left without a name when the app ended. @return the names. */
    fun nameLeftNew(): List<String> = call("nameLeftNew")

    fun changed(): Boolean = call("changed")

    /** @return the Markdown for the file. */
    fun attach(id: String, name: String, file: File): String =
        call("attach") {
            put("id", id)
            put("name", name)
            put("path", file.path)
        }

    fun backlinks(id: String): List<Backlink> = call("backlinks") { put("id", id) }

    /** @return targets of the wiki links of a note that lead to none. */
    fun missingLinks(from: String, text: String): Set<String> =
        call("missingLinks") {
            put("from", from)
            put("text", text)
        }

    /** Puts a note that [openLink] made in the trash. @return false if it was written in. */
    fun takeBackLinked(id: String): Boolean = call("takeBackLinked") { put("id", id) }

    /** @return the note that a wiki link means, which may be new. */
    fun openLink(from: String, target: String): Destination =
        call("openLink") {
            put("from", from)
            put("target", target)
        }

    fun follow(from: String, target: String): Destination =
        call("follow") {
            put("from", from)
            put("target", target)
        }

    /** @return what a link can be to, the best for [query] first. */
    fun linkNames(from: String, query: String): List<String> =
        call("linkNames") {
            put("from", from)
            put("query", query)
        }

    fun linkedFile(from: String, target: String): File? =
        callOrNull<String>("linkedFile") {
                put("from", from)
                put("target", target)
            }
            ?.let(::File)

    /** @param format title of its command. */
    fun format(format: String, text: String, begin: Int, end: Int): TextEdit? =
        callOrNull("format") {
            put("format", format)
            put("text", text)
            put("begin", begin)
            put("end", end)
        }

    fun newLine(text: String, cursor: Int): TextEdit? =
        callOrNull("newLine") {
            put("text", text)
            put("cursor", cursor)
        }

    /** @return what erasing before [cursor] does where the text of an item begins. */
    fun eraseMark(text: String, cursor: Int): TextEdit? =
        callOrNull("eraseMark") {
            put("text", text)
            put("cursor", cursor)
        }

    /** @return title of the command that gives the line its style. */
    fun styleAt(text: String, at: Int): String =
        call("styleAt") {
            put("text", text)
            put("at", at)
        }

    /** @return titles of the commands of the formats that are on. */
    fun formatsAt(text: String, begin: Int, end: Int): List<String> =
        call("formatsAt") {
            put("text", text)
            put("begin", begin)
            put("end", end)
        }

    fun linkAt(text: String, at: Int): Link? =
        callOrNull("linkAt") {
            put("text", text)
            put("at", at)
        }

    /** @return the date of the task on the line at [at], or null if it is not a task. */
    fun taskAt(text: String, at: Int): Due? =
        callOrNull("taskAt") {
            put("text", text)
            put("at", at)
        }

    /** Dates the selected lines, which become tasks. */
    fun setDate(text: String, begin: Int, end: Int, due: Due): TextEdit? =
        callOrNull("setDate") {
            put("text", text)
            put("begin", begin)
            put("end", end)
            put("day", due.day)
            put("time", due.time)
            put("remind", due.remind)
        }

    /** Ticks the task on the line at [at], or unticks it. */
    fun tickAt(text: String, at: Int): TaskTick? =
        callOrNull("tickAt") {
            put("text", text)
            put("at", at)
        }

    /** @return the date that the words at the end of the task at [at] say. */
    fun typedDate(text: String, at: Int): TypedDate? =
        callOrNull("typedDate") {
            put("text", text)
            put("at", at)
        }

    /** What is shown now; what was ticked stays until [showTasks]. */
    fun tasks(): Board = call("tasks")

    fun showTasks(scope: Scope): Board =
        call("showTasks") {
            put("kind", scope.kind)
            put("id", scope.id)
        }

    /** Moves a task to the list with that name, which is made if needed. */
    fun fileTask(row: Int, task: DueRow, list: String): Board =
        call("fileTask") {
            which(row, task)
            put("list", list)
        }

    /** Gives a list another name. */
    fun renameList(id: String, name: String): Moved =
        rename(id, id.substringBeforeLast('/') + "/" + name)

    /** Makes a list, and shows it. */
    fun createList(name: String): Board = call("createList") { put("name", name) }

    private fun JsonObjectBuilder.which(row: Int, task: DueRow) {
        put("row", row)
        put("source", task.source)
    }

    fun tickTask(row: Int, task: DueRow): Board = call("tickTask") { which(row, task) }

    fun moveTask(row: Int, task: DueRow, due: Due): Board =
        call("moveTask") {
            which(row, task)
            put("day", due.day)
            put("time", due.time)
            put("remind", due.remind)
        }

    fun addTask(text: String): Board = call("addTask") { put("text", text) }

    fun undoTask(): Board = call("undoTask")

    /** Deletes a task with what is below it; [undoTask] brings it back. */
    fun deleteTask(row: Int, task: DueRow): Board = call("deleteTask") { which(row, task) }

    fun foldTasks(): Board = call("foldTasks")

    /** Opens a task of [showTasks], to change what is written in it. */
    fun openForm(row: Int, task: DueRow): TaskForm =
        call("taskForm") { put("open", buildJsonObject { which(row, task) }) }

    /** Writes what is typed, part by part. */
    fun writeForm(typed: TaskFields): TaskForm =
        call("taskForm") {
            put("fields", json.encodeToJsonElement(typed))
            put("commit", true)
        }

    fun tickStep(typed: TaskFields, step: Int): TaskForm =
        call("taskForm") {
            put("fields", json.encodeToJsonElement(typed))
            put("commit", true)
            put("tick", step)
        }

    /** Answers [TaskForm.Task.question]. */
    fun chooseText(mine: Boolean): TaskForm = call("taskForm") { put("choose", mine) }

    fun moveForm(due: Due): TaskForm =
        call("taskForm") { put("due", json.encodeToJsonElement(due)) }

    /** Begins to ask for a date. @param before the one that there is. */
    fun openDateForm(before: Due): DateForm =
        call("dateForm") { put("open", json.encodeToJsonElement(before)) }

    fun queryDate(text: String): DateForm = call("dateForm") { put("query", text) }

    fun typeTime(text: String): DateForm = call("dateForm") { put("time", text) }

    /** Chooses one of [DateForm.reminders] besides the others, or no longer. */
    fun toggleReminder(index: Int): DateForm = call("dateForm") { put("remind", index) }

    /** Adds a reminder of so many of one of [DateForm.units]; nothing if that is no number. */
    fun addReminder(count: String, unit: Int): DateForm =
        call("dateForm") {
            put("add", count)
            put("unit", unit)
        }

    /** Chooses one of the hours, or takes it off. */
    fun toggleTime(time: String): DateForm = call("dateForm") { put("toggle", time) }

    fun chooseDate(choice: Int): DateForm = call("dateForm") { put("choose", choice) }

    fun pickDay(day: String): DateForm = call("dateForm") { put("pick", day) }

    fun turnMonth(months: Int): DateForm = call("dateForm") { put("months", months) }

    /** Begins to edit the table at a place of a note, or a new one, and does [steps]. */
    fun openTable(text: String, at: Int, steps: List<TableStep>): TableForm =
        call("tableForm") {
            put("text", text)
            put("at", at)
            put("steps", every.encodeToJsonElement(steps))
        }

    fun stepTable(steps: List<TableStep>): TableForm =
        call("tableForm") { put("steps", every.encodeToJsonElement(steps)) }

    /** @return what saving the table does to a note, which may have changed meanwhile. */
    fun writeTable(text: String, cursor: Int): TableWritten =
        call("writeTable") {
            put("text", text)
            put("cursor", cursor)
        }

    /** Saves the table in a note that is not on the screen. @return what to tell. */
    fun putTable(id: String): String = call("putTable") { put("id", id) }

    /** Saves the table in a new note of a folder, which it names. @return what to tell. */
    fun putNewTable(folder: String): String = call("putNewTable") { put("folder", folder) }

    /** @param missing targets of its wiki links that lead to no note. */
    fun parse(text: String, missing: Set<String> = emptySet()): List<Block> =
        call("parse") {
            put("text", text)
            putJsonArray("missing") { missing.forEach { add(it) } }
        }

    /** The commands that a phone has. */
    fun commands(): List<KnownCommand> = call("commands")

    /** Finds what to tell now, and takes it as told. */
    fun remind(): ReminderCheck = call("remind")

    /** Ticks the task of a notification. @return false if it is not as it was. */
    fun remindDone(tag: String): Boolean = call("remindDone") { put("tag", tag) }

    /** Tells it again in an hour. */
    fun remindLater(tag: String) {
        ask("remindLater", buildJsonObject { put("tag", tag) })
    }

    /** @return the task of a notification, or null if it is about several. */
    fun reminded(tag: String): DueRow? = callOrNull("reminded") { put("tag", tag) }

    fun settings(): Settings = call("settings")

    /** Tells whether the phone is [light]. @return the settings, with the theme in use. */
    fun followSystem(light: Boolean): Settings =
        json.decodeFromJsonElement(ask("followSystem", buildJsonObject { put("light", light) }))

    fun changeSettings(settings: Settings): Settings =
        json.decodeFromJsonElement(
            ask("changeSettings", every.encodeToJsonElement(settings) as JsonObject)
        )

    /** Fails with a [CoreException] if somebody wrote something wrong in its file. */
    fun pdfFormat(): PdfFormat = call("pdfFormat")

    fun changePdfFormat(format: PdfFormat): PdfFormat =
        json.decodeFromJsonElement(
            ask("changePdfFormat", every.encodeToJsonElement(format) as JsonObject)
        )

    /**
     * Turns a note, with the text that it has now, into a PDF file in [folder].
     *
     * @param profile what it is for, or null for the last one used.
     */
    fun exportPdf(
        id: String,
        text: String,
        folder: File,
        profile: PdfProfile? = null,
    ): Exported {
        val file = File(folder, id.substringAfterLast('/') + ".pdf")
        val told =
            Bridge.exportPdf(
                    root.path.encodeToByteArray(),
                    id.encodeToByteArray(),
                    text.encodeToByteArray(),
                    file.path.encodeToByteArray(),
                    profile?.key.orEmpty().encodeToByteArray(),
                )
                .map { it.decodeToString() }
        val used = PdfProfile.entries.first { it.key == told[0] }
        return Exported(file, used, told[1].toInt(), told.drop(2))
    }

    fun colours(): Colours = call("colours")

    fun about(): About = call("about")

    fun startSync(): Boolean = call("startSync")

    fun requestSync(): Boolean = call("requestSync")

    /** Messages in it are told once. */
    fun syncState(): SyncState = call("syncState")

    /** Tells what is wrong, or nothing if all is well. */
    fun syncTrouble(): Trouble? = callOrNull("syncTrouble")

    /** Asks the server for a code that connects another device. */
    fun beginInvitation(): Invitation = call("beginInvitation")

    fun invitation(): Invitation = call("invitation")

    /** Asks the server for the devices, until [endDevices]. */
    fun beginDevices(): DevicesState = call("beginDevices")

    fun devices(): DevicesState = call("devices")

    fun renameDevice(id: String, name: String): DevicesState =
        call("renameDevice") {
            put("id", id)
            put("name", name)
        }

    /** It gets nothing more from now on. */
    fun removeDevice(id: String): DevicesState = call("removeDevice") { put("id", id) }

    /** Disconnects this phone, [anyway] if the others cannot be told. */
    fun leaveDevices(anyway: Boolean): DevicesState = call("leaveDevices") { put("anyway", anyway) }

    fun endDevices(): Boolean = call("endDevices")

    fun startFresh(): Boolean = call("startFresh")

    fun beginSetup(): SetupState = call("beginSetup")

    /** Connects to a computer that is beside the phone, in place of an always-on device. */
    fun beginComputer(): SetupState = call("beginComputer")

    /** Takes what was typed, or the link that the camera read. */
    fun takeCode(code: String): SetupState = call("takeCode") { put("code", code) }

    fun confirmComputer(): SetupState = call("confirmComputer")

    fun setupState(): SetupState = call("setupState")

    fun join(code: String): SetupState = call("join") { put("code", code) }

    fun connect(url: String, token: String, allowHttp: Boolean): SetupState =
        call("connect") {
            put("url", url)
            put("token", token)
            put("allowHttp", allowHttp)
        }

    fun unlock(secret: String): SetupState = call("unlock") { put("secret", secret) }

    fun createVault(passphrase: String): SetupState =
        call("createVault") { put("passphrase", passphrase) }

    /** Makes the page with the recovery key, to print or store, in a [folder]. */
    fun recoverySheet(folder: File): File {
        val page: Page = call("recoverySheet")
        val file = File(folder, page.id + ".pdf")
        Bridge.exportPdf(
            root.path.encodeToByteArray(),
            page.id.encodeToByteArray(),
            page.text.encodeToByteArray(),
            file.path.encodeToByteArray(),
            "sheet".encodeToByteArray(),
        )
        return file
    }

    fun confirmSaved(): SetupState = call("confirmSaved")

    fun returnToCode(): SetupState = call("returnToCode")

    fun endSetup(): Boolean = call("endSetup")

    /** Answers whether to synchronize away from home too, by a relay. */
    fun chooseInSetup(relay: Boolean): SetupState = call("chooseInSetup") { put("relay", relay) }

    /** Begins to change that, until [endAway]. */
    fun beginAway(): AwayState = call("beginAway")

    fun away(): AwayState = call("away")

    fun chooseAway(relay: Boolean): AwayState = call("chooseAway") { put("relay", relay) }

    /** Uses a relay of the user, once it is seen that it lets this phone in. */
    fun useOwnRelay(address: String): AwayState = call("useOwnRelay") { put("address", address) }

    fun endAway(): Boolean = call("endAway")

    /** How synchronizing away from home works, in Markdown. */
    fun awayPage(): String = call("awayPage")

    companion object {
        /**
         * Tells the core where to keep things. Goes before anything else.
         *
         * @param home private folder of the app.
         * @param name what this phone is called on the other devices.
         * @param tablet whether it is a tablet, and not a phone.
         * @param fonts files for the text of diagrams.
         */
        fun prepare(home: File, name: String, tablet: Boolean, fonts: List<File>) =
            Bridge.prepare(
                home.path.encodeToByteArray(),
                name.encodeToByteArray(),
                tablet,
                fonts.map { it.path.encodeToByteArray() }.toTypedArray(),
            )

        /** Synchronizes without a screen. @return false without a server. */
        fun synchronizeOnce(root: File): Boolean =
            Bridge.synchronizeOnce(root.path.encodeToByteArray())

        /**
         * Draws a diagram.
         *
         * @param width widest it can be, in pixels, or 0.
         * @return PNG file.
         */
        fun picture(source: String, colours: Colours, light: Boolean, scale: Double, width: Int) =
            Bridge.picture(
                source.encodeToByteArray(),
                !light,
                scale,
                width,
                with(colours) { listOf(surface, raised, accent, muted, text) }
                    .map { "#%06x".format(it).encodeToByteArray() }
                    .toTypedArray(),
            )
    }
}
