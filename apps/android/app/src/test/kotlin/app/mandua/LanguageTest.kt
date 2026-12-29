package app.mandua

import app.mandua.core.CoreException
import app.mandua.core.Language
import app.mandua.core.tr
import app.mandua.core.trn
import java.io.File
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

/** Texts come from the core, in the language of the phone or the one chosen. */
class LanguageTest : RealCore() {
    @After fun backToEnglish() = Language.speak(root, "en-US", "en")

    @Test
    fun `it is that of the phone unless another is chosen`() {
        Language.speak(root, "es-PY")
        assertEquals("Configuración", tr("Settings"))
        Language.speak(root, "fr-FR")
        assertEquals("Settings", tr("Settings"))
        Language.speak(root, "fr-FR", "es")
        assertEquals("Configuración", tr("Settings"))
        // As stored, which matters before Android 13.
        File(root, ".mandua").mkdirs()
        File(root, ".mandua/settings").writeText("language=en\nautosync=on\n")
        Language.speak(root, "es-PY")
        assertEquals("Settings", tr("Settings"))
    }

    @Test
    fun `texts are filled in as in the core`() {
        assertEquals("Created folder a {0} b", tr("Created folder {0}", "a {0} b"))
        assertEquals("{} {3}", tr("{} {3}", 1))
        val one = "Now it is {1}, with the links of {0} note"
        val many = "Now it is {1}, with the links of {0} notes"
        Language.speak(root, "es")
        assertEquals(
            "Ahora se llama a; se actualizaron los enlaces de 1 nota",
            trn(1, one, many, "a"),
        )
        assertEquals(
            "Ahora se llama a; se actualizaron los enlaces de 2 notas",
            trn(2, one, many, "a"),
        )
    }

    @Test
    fun `the core speaks it too, and commands still work`() {
        write("a", "uno")
        withModel { model ->
            Language.speak(root, "es")
            model.start().join()
            assertEquals("Solo en este teléfono", model.sync.value.label)
            model.follow("es").join()
            assertEquals("es", model.settings.value.language)
        }
        notebook().use {
            val error = assertThrows(CoreException::class.java) { it.rename("a", "b/") }
            assertEquals("El nombre está incompleto", error.message)
            assertTrue(it.format(Command.Bold.english, "uno", 0, 3) != null)
        }
    }
}
