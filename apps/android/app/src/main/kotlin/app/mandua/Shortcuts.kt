package app.mandua

import android.content.Context
import android.content.Intent
import android.content.pm.ShortcutInfo
import android.content.pm.ShortcutManager
import android.graphics.drawable.Icon

/** What holding the icon of the app offers, in the language of the app. */
enum class Shortcut(val action: String, val command: Command, private val icon: Int) {
    NewNote("app.mandua.NEW_NOTE", Command.NewNote, R.mipmap.shortcut_note),
    NewTask("app.mandua.NEW_TASK", Command.NewTask, R.mipmap.shortcut_task);

    private fun info(context: Context) =
        ShortcutInfo.Builder(context, action)
            .setShortLabel(command.title.removeSuffix("..."))
            .setIcon(Icon.createWithResource(context, icon))
            .setIntent(Intent(context, MainActivity::class.java).setAction(action))
            .setRank(ordinal)
            .build()

    companion object {
        /** Gives them to Android, which keeps them. Again once the language changes. */
        fun offer(context: Context) {
            context
                .getSystemService(ShortcutManager::class.java)
                ?.setDynamicShortcuts(entries.map { it.info(context) })
        }
    }
}
