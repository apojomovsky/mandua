package app.mandua.core

import kotlinx.serialization.ExperimentalSerializationApi
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/** The drawings of connecting devices, named and described in `mandua/sketch.h`. */
@Serializable
enum class Sketch {
    NotJoined,
    Locked,
    RecoverySheet,
    PhoneReadsCode,
    PhoneSendsNotes,
    NumberFromPhone,
    NumberFromComputer,
    ComputerJoined,
    PhoneJoined,
    AlwaysOn,
    WhichComputer,
    CodeFromComputer,
    ComputerSendsNotes,
    ComputerApart,
    PhoneApart,
    BeginAgain,
    CodeFromPhone,
    ComputersJoined;

    val drawing
        get() = Drawing.all.getValue(this)
}

/** One thing to paint; `SketchShape` of the core says what each number is. */
@Serializable
data class SketchShape(
    val kind: Kind,
    val ink: Ink,
    val x: Float,
    val y: Float,
    val width: Float,
    val height: Float,
    val radius: Float,
    val start: Float,
    val sweep: Float,
    val text: String,
    val fill: Ink? = null,
) {
    @Serializable
    enum class Kind {
        Box,
        Line,
        Arc,
        Dot,
        Text,
    }

    /** What a colour is for. */
    @Serializable
    enum class Ink {
        Muted,
        Accent,
        Good,
        Warning,
        Text,
        Inside,
        Ground,
    }
}

/** @property description what it shows, in English, for who hears the screen. */
@Serializable
data class Drawing(val description: String, val shapes: List<SketchShape>) {
    companion object {
        /** Units of every drawing, whatever its size on the screen. */
        const val WIDTH = 320f
        const val HEIGHT = 110f
        const val STROKE = 2f

        // The core begins its names with a small letter.
        @OptIn(ExperimentalSerializationApi::class)
        private val json = Json { decodeEnumsCaseInsensitive = true }

        /** All of them, read once. */
        val all: Map<Sketch, Drawing> by lazy {
            json.decodeFromString(Bridge.sketches().decodeToString())
        }
    }
}
