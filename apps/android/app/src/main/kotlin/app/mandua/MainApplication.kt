package app.mandua

import android.app.Application
import androidx.lifecycle.DefaultLifecycleObserver
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.ProcessLifecycleOwner
import app.mandua.core.Notebook
import java.io.File
import java.util.concurrent.Executors
import kotlinx.coroutines.MainScope
import kotlinx.coroutines.asCoroutineDispatcher

/** The process, which has one folder of notes for as long as it lives. */
class MainApplication : Application() {
    val root
        get() = File(filesDir, "notes")

    val model by lazy {
        val io = Executors.newSingleThreadExecutor { Thread(it, "notes") }
        Model(root, MainScope(), io.asCoroutineDispatcher())
    }

    val languages by lazy { Languages(this) }

    override fun onCreate() {
        super.onCreate()
        Notebook.prepare(filesDir, fonts())
        languages.speak()
        ProcessLifecycleOwner.get()
            .lifecycle
            .addObserver(
                object : DefaultLifecycleObserver {
                    private var started = false

                    override fun onStart(owner: LifecycleOwner) {
                        if (started) model.resume() else model.start()
                        started = true
                    }

                    override fun onStop(owner: LifecycleOwner) {
                        // From here on Android may end the process at any time.
                        model.save()
                        SyncWorker.enqueue(this@MainApplication)
                    }
                }
            )
    }

    // The engine of diagrams reads files, not what is inside of the package.
    private fun fonts(): List<File> {
        val folder = File(filesDir, "fonts").apply { mkdirs() }
        val version = packageManager.getPackageInfo(packageName, 0).lastUpdateTime.toString()
        val stamp = File(folder, "version")
        val names = assets.list("fonts").orEmpty().filter { it.startsWith("Inter") }
        if (!stamp.exists() || stamp.readText() != version) {
            for (name in names) {
                assets.open("fonts/$name").use { from ->
                    File(folder, name).outputStream().use(from::copyTo)
                }
            }
            stamp.writeText(version)
        }
        return names.map { File(folder, it) }
    }
}
