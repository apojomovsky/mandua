package app.mandua.journeys

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.uiautomator.By
import org.junit.Test
import org.junit.runner.RunWith

/** The language of the app, on a phone that is in Spanish. */
@RunWith(AndroidJUnit4::class)
class SpanishTest : Phone() {
    private fun chosenInAndroid() =
        device.executeShellCommand("cmd locale get-app-locales $APP --user 0")

    private fun chosen(language: String) =
        until("$language is chosen") {
            see(By.res("language-$language")).isChecked
        }

    @Test
    fun followsThePhoneAndTheSettings() {
        // Nobody chose anything.
        text("Inicio")
        text("Notas")
        text("Tus notas y tareas se quedan contigo")
        picture("spanish-start")
        tap("Conectar a mi computadora")
        text("Conecta este teléfono a tu computadora")
        text("Tengo un código")
        picture("spanish-setup")
        press("Atrás")
        place("Notes")
        tap("Nueva nota")
        until("the keyboard is for the note") { see(By.hint("Nota")).isFocused }
        picture("spanish-blank")
        type("Lista")
        press("Más")
        text("Mover a la papelera")
        picture("spanish-menu")
        device.pressBack()
        press("Atrás")
        text("Lista")
        press("Configuración")
        text("Apariencia")
        chosen("system")
        picture("spanish-settings")
        // At once, and Android knows.
        tap("English")
        text("Appearance")
        until("Android has it") { "[en]" in chosenInAndroid() }
        close()
        open()
        text("Home")
        text("Tasks")

        // Changed in Android while the app is open, as its settings do.
        press("Settings")
        text("Appearance")
        device.executeShellCommand("cmd locale set-app-locales $APP --user 0 --locales es")
        text("Apariencia")
        chosen("es")
        tap(By.res("language-system"))
        until("Android forgot it") { "[]" in chosenInAndroid() }
        text("Apariencia")
    }
}
