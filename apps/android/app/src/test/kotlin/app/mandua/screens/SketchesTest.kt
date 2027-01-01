package app.mandua.screens

import androidx.activity.compose.setContent
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.MaterialTheme
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.semantics.getOrNull
import androidx.compose.ui.unit.dp
import app.mandua.core.Drawing
import app.mandua.core.Language
import app.mandua.core.Notebook
import app.mandua.core.Sketch
import app.mandua.ui.Look
import app.mandua.ui.SketchPicture
import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Test

/** The drawings of connecting devices, as the core describes them. */
class SketchesTest : Screen() {
    private val folder = Files.createTempDirectory("mandua").toFile()

    @After
    fun clean() {
        Language.speak(folder, "en-US", "en")
        folder.deleteRecursively()
    }

    private fun show(theme: String) {
        File(folder, ".mandua").mkdirs()
        File(folder, ".mandua/settings").writeText("theme=$theme\n")
        val colours = Notebook(folder) {}.use { it.colours() }
        rule.runOnUiThread {
            rule.activity.setContent {
                Look(colours, light = theme == "light") {
                    Column(Modifier.fillMaxSize().background(MaterialTheme.colorScheme.surface)) {
                        for (two in Sketch.entries.chunked(2)) {
                            Row {
                                for (one in two) {
                                    SketchPicture(one, Modifier.weight(1f).padding(8.dp))
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    private fun described(sketch: Sketch) =
        see(named(sketch.drawing.description))
            .fetchSemanticsNode()
            .config
            .getOrNull(SemanticsProperties.ContentDescription)

    @Test
    fun `the phone has every drawing of the core`() {
        assertEquals(Sketch.entries.toSet(), Drawing.all.keys)
    }

    @Test
    fun `each is drawn in both themes, and says what it shows`() {
        for (theme in listOf("dark", "light")) {
            show(theme)
            for (sketch in Sketch.entries) {
                assertEquals(listOf(sketch.drawing.description), described(sketch))
            }
            picture("sketches-$theme")
        }
    }

    @Test
    fun `it says so in the language of the app`() {
        show("dark")
        rule.runOnUiThread { Language.speak(folder, "es", "es") }
        see(named("Una computadora con un candado"))
        for (sketch in Sketch.entries) {
            assertNotEquals(
                sketch.drawing.description,
                app.mandua.core.tr(sketch.drawing.description),
            )
        }
    }
}
