package app.mandua.editor

import app.mandua.core.TypedDate

/**
 * Follows what is typed, to turn words into dates; as `DateTyping` of the core does.
 *
 * Only words typed at the end of a task count, not those that were there or were pasted, nor those
 * that the user brought back by undoing.
 *
 * @property read finds the words in a text, at the end of the task at a place.
 */
internal class DateTyping(private val read: (String, Int) -> TypedDate?) {
    // Just after the last letter that was typed.
    private var typed = -1
    private var converted = ""
    private val leftAlone = mutableListOf<String>()

    /** A letter was typed, and [at] is after it. */
    fun type(at: Int) {
        typed = at
    }

    /** The text changed, whoever did it. */
    fun follow(begin: Int, removed: Int, added: Int) {
        if (typed < 0 || begin >= typed) return
        typed = maxOf(begin, typed - removed) + added
    }

    fun forget() {
        typed = -1
    }

    /** @return the date that is being typed, if any. */
    fun pending(text: String): TypedDate? {
        if (typed !in 0..text.length) return null
        val line = lineAt(text, typed)
        if (leftAlone.any(line::startsWith)) return null
        return read(text, typed)?.takeIf { typed > it.begin }
    }

    /** The words of [date] become a date now. */
    fun convert(text: String, date: TypedDate) {
        converted = lineAt(text, date.begin)
        typed = -1
    }

    /** The user undid something, which left [text]. */
    fun undo(text: String) {
        typed = -1
        if (converted.isEmpty() || converted !in text.lineSequence()) return
        leftAlone += converted
        converted = ""
    }

    private fun lineAt(text: String, at: Int): String {
        val begin = text.lastIndexOf('\n', at - 1) + 1
        val end = text.indexOf('\n', at)
        return text.substring(begin, if (end < 0) text.length else end)
    }
}
