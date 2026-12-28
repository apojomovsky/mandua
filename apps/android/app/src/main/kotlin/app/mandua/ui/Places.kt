package app.mandua.ui

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/** A screen of the app. */
@Serializable
sealed interface Place {
    @Serializable data object Notes : Place

    @Serializable data object Find : Place

    @Serializable data object Note : Place

    /** What is due. */
    @Serializable data object Today : Place

    @Serializable data object Setup : Place

    @Serializable data object AddDevice : Place

    @Serializable data object Devices : Place

    @Serializable data object Settings : Place

    @Serializable data object About : Place

    @Serializable data object Licences : Place

    /** One of several diagrams. */
    @Serializable data class Diagram(val sources: List<String>, val at: Int) : Place
}

/** Where the user is, and where going back leads. */
class Places(saved: String? = null) {
    private var stack by
        mutableStateOf(saved?.let { Json.decodeFromString<List<Place>>(it) } ?: listOf(Place.Notes))

    val here
        get() = stack.last()

    val canLeave
        get() = stack.size > 1

    fun go(place: Place) {
        if (here != place) stack = stack + place
    }

    /** Goes on to [place], and going back does not return here. */
    fun replace(place: Place) {
        stack = stack.dropLast(1).ifEmpty { listOf(Place.Notes) }
        go(place)
    }

    fun back() {
        if (canLeave) stack = stack.dropLast(1)
    }

    /** Out of the open note, to where it was opened. */
    fun leaveNote() {
        stack = stack.takeWhile { it == Place.Notes || it == Place.Today }
    }

    /** To the notes. */
    fun home() {
        stack = listOf(Place.Notes)
    }

    fun has(place: Place) = place in stack

    /** @return what the constructor takes. */
    fun save(): String {
        // A large diagram does not fit in what Android keeps.
        return Json.encodeToString(stack.filter { it !is Place.Diagram })
    }
}
