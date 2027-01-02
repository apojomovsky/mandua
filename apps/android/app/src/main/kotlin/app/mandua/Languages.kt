package app.mandua

import android.app.LocaleManager
import android.content.Context
import android.content.res.Resources
import android.os.Build
import android.os.LocaleList
import androidx.annotation.RequiresApi
import app.mandua.core.Language
import app.mandua.core.tr

/** Values of the setting, as `mandua/language.h` has them. */
val LanguageSettings = listOf("system", "en", "es")

/** What a value is called: languages, in themselves. */
fun languageName(setting: String): String =
    when (setting) {
        "en" -> "English"
        "es" -> "Español"
        else -> tr("System")
    }

/** Keeps the language of the app, which from Android 13 on is also a setting of Android. */
class Languages(private val application: MainApplication) {
    /** Speaks what the settings say now. */
    fun speak() = Language.speak(application.root, locale(), ofAndroid().orEmpty())

    /** Speaks it, and stores it if it was chosen in Android. */
    fun follow() {
        speak()
        Shortcut.offer(application)
        application.model.follow(ofAndroid())
    }

    /** The user chose another one here. */
    fun choose(setting: String) {
        Language.speak(application.root, locale(), setting)
        Shortcut.offer(application)
        application.model.follow(setting)
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) return
        manager().applicationLocales =
            if (setting == "system") LocaleList.getEmptyLocaleList()
            else LocaleList.forLanguageTags(setting)
    }

    // Null before Android 13, where only the app has the setting.
    private fun ofAndroid(): String? {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) return null
        val locales = manager().applicationLocales
        if (locales.isEmpty) return "system"
        return if (locales[0].language == "es") "es" else "en"
    }

    private fun locale() = Resources.getSystem().configuration.locales[0].toLanguageTag()

    @RequiresApi(Build.VERSION_CODES.TIRAMISU)
    private fun manager() = application.getSystemService(Context.LOCALE_SERVICE) as LocaleManager
}
