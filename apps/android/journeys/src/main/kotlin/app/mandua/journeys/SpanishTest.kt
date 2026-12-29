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
            see(By.text(language)).run { isChecked || parent.isChecked }
        }

    @Test
    fun followsThePhoneAndTheSettings() {
        // Nobody chose anything.
        text("Inicio")
        text("Notas")
        text("Tus notas y tareas se quedan contigo")
        picture("spanish-start")
        tap("Ya uso Mandu'a en otro dispositivo...")
        text("Conecta tu dispositivo siempre encendido")
        text("Código de conexión")
        picture("spanish-setup")
        press("Atrás")
        place("Notes")
        tap("Nueva nota")
        see(FIELD).text = "trabajo/Lista"
        tap("Crear")
        see(By.desc("Nota"))
        press("Más")
        text("Mover a la papelera")
        picture("spanish-menu")
        device.pressBack()
        press("Atrás")
        text("Lista")
        press("Configuración")
        text("Apariencia")
        chosen("Sistema")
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
        chosen("Español")
        tap("Sistema")
        until("Android forgot it") { "[]" in chosenInAndroid() }
        text("Apariencia")
    }
}
