package app.mandua.ui

import android.view.KeyEvent
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import app.mandua.Command

/** A keyboard that is connected asks for commands with the keys of the desktop. */
class Keys(private val actions: Actions) {
    // After `Ctrl+T`, until the next key.
    private var formatting = false
    private var pressed = -1

    /** @return whether it is for a command, and nobody else should have it. */
    fun press(event: KeyEvent): Boolean {
        if (event.action == KeyEvent.ACTION_UP) {
            val ours = event.keyCode == pressed
            if (ours) pressed = -1
            return ours
        }
        if (event.action != KeyEvent.ACTION_DOWN || KeyEvent.isModifierKey(event.keyCode))
            return false
        val ours = take(event)
        if (ours) pressed = event.keyCode
        return ours
    }

    private fun take(event: KeyEvent): Boolean {
        val here = actions.places.here
        // Those have keys of their own, or ask for something first.
        if (actions.tables.form != null || here == Place.Setup) return false
        val name = nameOf(event)
        if (formatting) {
            formatting = false
            val command = actions.model.keys["$FORMAT $name"]
            if (command != null) {
                run(command, event)
                return true
            }
        }
        val writing = here == Place.Note && actions.mayWrite
        val keys = (if (event.isCtrlPressed) "Ctrl+" else "") + shift(event) + alt(event) + name
        if (keys == FORMAT && writing) {
            formatting = true
            return true
        }
        val command = actions.model.keys[keys] ?: return false
        return run(command, event)
    }

    private fun shift(event: KeyEvent) = if (event.isShiftPressed) "Shift+" else ""

    private fun alt(event: KeyEvent) = if (event.isAltPressed) "Alt+" else ""

    private fun nameOf(event: KeyEvent): String =
        when (val code = event.keyCode) {
            in KeyEvent.KEYCODE_A..KeyEvent.KEYCODE_Z ->
                ('A' + (code - KeyEvent.KEYCODE_A)).toString()
            in KeyEvent.KEYCODE_0..KeyEvent.KEYCODE_9 ->
                ('0' + (code - KeyEvent.KEYCODE_0)).toString()
            in KeyEvent.KEYCODE_F1..KeyEvent.KEYCODE_F12 -> "F${code - KeyEvent.KEYCODE_F1 + 1}"
            KeyEvent.KEYCODE_COMMA -> ","
            KeyEvent.KEYCODE_MOVE_HOME -> "Home"
            KeyEvent.KEYCODE_FORWARD_DEL -> "Delete"
            KeyEvent.KEYCODE_TAB -> "Tab"
            else -> ""
        }

    private fun run(command: Command, event: KeyEvent): Boolean {
        if (actions.row?.invoke(command) == true) return true
        val inNote = actions.places.here == Place.Note
        when (command) {
            // Of the field where one is writing, which may be another one.
            Command.Undo,
            Command.Redo,
            Command.Indent,
            Command.Outdent -> return inNote && actions.mayWrite && actions.edit(command)
            in OfNote -> {
                if (!inNote) return false
                if (command in Writing && !actions.mayWrite) return true
            }
            else -> Unit
        }
        if (event.repeatCount > 0) return true
        actions.byKey = command == Command.TaskLists && actions.places.here != Place.Tasks
        // The same key closes it.
        if (actions.places.here == Place.Find && command in Finding) actions.back()
        else actions.run(command)
        return true
    }

    private companion object {
        const val FORMAT = "Ctrl+T"
        val Finding = setOf(Command.QuickOpen, Command.Search)
        val Writing =
            setOf(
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
                Command.Quote,
                Command.Table,
                Command.SetDate,
            )
        val OfNote =
            Writing +
                setOf(
                    Command.Rename,
                    Command.Trash,
                    Command.Find,
                    Command.Preview,
                    Command.FollowLink,
                )
    }
}

/**
 * While the arrows are on this row, [own] keys do something to it, and [asked] gets the commands
 * first. @return whether it took it.
 */
@Composable
fun Modifier.rowKeys(
    actions: Actions,
    own: Map<Int, () -> Unit>,
    asked: (Command) -> Boolean,
): Modifier {
    val mine = remember { arrayOf<(Command) -> Boolean>({ false }) }
    mine[0] = asked
    val answer = remember { { command: Command -> mine[0](command) } }
    DisposableEffect(actions) { onDispose { if (actions.row === answer) actions.row = null } }
    return onFocusChanged {
        if (it.isFocused) actions.row = answer else if (actions.row === answer) actions.row = null
    }
        .onPreviewKeyEvent {
            val event = it.nativeKeyEvent
            val run = own[event.keyCode]
            if (run == null || event.isShiftPressed || event.isAltPressed) false
            else if (event.isCtrlPressed != (event.keyCode == KeyEvent.KEYCODE_ENTER)) false
            else {
                if (it.type == KeyEventType.KeyDown && event.repeatCount == 0) run()
                true
            }
        }
}
