package app.mandua

import app.mandua.core.Event
import app.mandua.core.Notebook
import java.io.File
import java.nio.file.Files
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.newSingleThreadContext
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeout
import org.junit.After
import org.junit.Before

/** Tests with the C++ library, as built for this computer, and files of their own. */
open class RealCore {
    protected lateinit var home: File
    protected val root
        get() = File(home, "notes")

    @Before
    fun prepareHome() {
        home = Files.createTempDirectory("mandua").toFile()
        val fonts = File(System.getProperty("mandua.fonts")!!)
        Notebook.prepare(home, "Test phone", false, fonts.listFiles().orEmpty().toList())
    }

    @After
    fun removeHome() {
        home.deleteRecursively()
    }

    protected fun notebook(onEvent: (Event) -> Unit = {}) = Notebook(root, onEvent)

    protected fun write(id: String, text: String) =
        File(root, "$id.md").apply { parentFile!!.mkdirs() }.writeText(text)

    protected fun read(id: String) = File(root, "$id.md").readText()

    /** Runs with a model as in the app: one thread for the screen, and one for the notes. */
    @OptIn(ExperimentalCoroutinesApi::class, kotlinx.coroutines.DelicateCoroutinesApi::class)
    protected fun withModel(test: suspend (Model) -> Unit) {
        newSingleThreadContext("screen").use { screen ->
            newSingleThreadContext("notes").use { io ->
                val scope = CoroutineScope(SupervisorJob() + screen)
                val model = Model(root, scope, io)
                try {
                    runBlocking { withContext(screen) { test(model) } }
                } finally {
                    scope.cancel()
                    runBlocking { withContext(io) { model.close() } }
                }
            }
        }
    }

    protected suspend fun until(what: String, holds: () -> Boolean) {
        try {
            withTimeout(10_000) { while (!holds()) delay(5) }
        } catch (error: kotlinx.coroutines.TimeoutCancellationException) {
            throw AssertionError("Never: $what", error)
        }
    }
}
