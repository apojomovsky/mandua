package app.mandua.core

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import java.io.File

/** The language of the texts, whose translations are in the core. */
object Language {
    // Screens that read it are drawn again when it changes.
    private var texts by mutableStateOf(emptyMap<String, String>())

    /** Another number after each change, for screens that keep texts of the core. */
    var changes by mutableIntStateOf(0)
        private set

    /**
     * Chooses the language, also for what the core tells.
     *
     * @param root folder whose settings are asked, unless [setting] is given.
     * @param locale language of the system, such as `es-PY`.
     */
    fun speak(root: File, locale: String, setting: String = "") {
        val told =
            Bridge.speak(
                    root.path.encodeToByteArray(),
                    locale.encodeToByteArray(),
                    setting.encodeToByteArray(),
                )
                .map(ByteArray::decodeToString)
        texts = told.chunked(2).associate { (english, other) -> english to other }
        changes++
    }

    /** Fills in a text of the table; the places are `{0}`, `{1}` and so on. */
    fun fill(english: String, values: Array<out Any?>): String {
        val text = texts[english] ?: english
        if (values.isEmpty()) return text
        return Place.replace(text) {
            val which = it.groupValues[1].toInt()
            if (which < values.size) values[which].toString() else it.value
        }
    }

    private val Place = Regex("""\{(\d)\}""")
}

/** Gives a text in the language in use, by its English, with the values in their places. */
fun tr(english: String, vararg values: Any?): String = Language.fill(english, values)

/** Gives a text about a number of things, which is `{0}`. */
fun trn(count: Int, one: String, many: String, vararg values: Any?): String =
    Language.fill(if (count == 1) one else many, arrayOf(count, *values))
