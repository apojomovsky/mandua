package app.mandua.ui

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/** A screen of the app. */
@Serializable
sealed interface Place {
    @Serializable data object Home : Place

    @Serializable data object Notes : Place

    @Serializable data object Tasks : Place

    @Serializable data object Find : Place

    @Serializable data object Note : Place

    @Serializable data object Setup : Place

    @Serializable data object AddDevice : Place

    @Serializable data object Devices : Place

    /** Whether to synchronize away from home. */
    @Serializable data object Away : Place

    /** How that works. */
    @Serializable data object AwayPage : Place

    @Serializable data object Trash : Place

    /** One thing of the trash, by its deletion. */
    @Serializable data class Trashed(val id: String) : Place

    @Serializable data object Settings : Place

    @Serializable data object About : Place

    @Serializable data object Licences : Place

    /** One of several diagrams. */
    @Serializable data class Diagram(val sources: List<String>, val at: Int) : Place
}

/** Those that are always in sight, in the bar at the bottom. */
val roots = listOf(Place.Home, Place.Notes, Place.Tasks)

/** Where the user is, and where going back leads: at last, to the [first] place. */
class Places(saved: String? = null, private val first: Place = Place.Home) {
    private var stack by
        mutableStateOf(saved?.let { Json.decodeFromString<List<Place>>(it) } ?: listOf(first))

    val here
        get() = stack.last()

    /** The one of [roots] that is marked in a wide window. A note is with the notes. */
    val root
        get() = if (here == Place.Note) Place.Notes else here

    val canLeave
        get() = stack.size > 1

    /** Where going back leads, or null at the first place. */
    val before
        get() = stack.getOrNull(stack.size - 2)

    fun go(place: Place) {
        if (place in roots) stack = listOf(first, place).distinct()
        else if (here != place) stack = stack + place
    }

    /** Goes on to [place], and going back does not return here. */
    fun replace(place: Place) {
        stack = stack.dropLast(1).ifEmpty { listOf(first) }
        go(place)
    }

    fun back() {
        if (canLeave) stack = stack.dropLast(1)
    }

    /** Out of the open note, to the place where it was opened. Connecting goes on. */
    fun leaveNote() {
        stack = stack.filter { it in roots || it == Place.Setup }.ifEmpty { listOf(first) }
    }

    /** Out of connecting, and of what was opened from there. */
    fun leaveSetup() {
        stack = stack.takeWhile { it != Place.Setup }.ifEmpty { listOf(first) }
    }

    fun has(place: Place) = place in stack

    /** @return what the constructor takes. */
    fun save(): String {
        // A large diagram does not fit in what Android keeps.
        return Json.encodeToString(stack.filter { it !is Place.Diagram })
    }
}
