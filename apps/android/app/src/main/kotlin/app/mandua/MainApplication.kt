package app.mandua

import android.app.Application
import android.content.res.Configuration
import android.os.Build
import android.provider.Settings
import androidx.lifecycle.DefaultLifecycleObserver
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.ProcessLifecycleOwner
import app.mandua.core.Notebook
import java.io.File
import java.util.concurrent.Executors
import kotlinx.coroutines.MainScope
import kotlinx.coroutines.asCoroutineDispatcher
import kotlinx.coroutines.launch

/** The process, which has one folder of notes for as long as it lives. */
class MainApplication : Application() {
    private val scope = MainScope()

    val root
        get() = File(filesDir, "notes")

    val model by lazy {
        val io = Executors.newSingleThreadExecutor { Thread(it, "notes") }
        Model(root, scope, io.asCoroutineDispatcher(), resources.configuration.light).also {
            it.onRemind = reminding::apply
        }
    }

    val reminding by lazy { Reminding(this) }

    val languages by lazy { Languages(this) }

    override fun onCreate() {
        super.onCreate()
        // The line that Android itself draws between them.
        val tablet = resources.configuration.smallestScreenWidthDp >= 600
        Notebook.prepare(filesDir, deviceName(), tablet, fonts())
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
                        scope.launch { model.remind() }
                        SyncWorker.enqueue(this@MainApplication)
                    }
                }
            )
    }

    // As the user named it in the settings of Android, or its model.
    private fun deviceName() =
        Settings.Global.getString(contentResolver, Settings.Global.DEVICE_NAME)?.ifBlank { null }
            ?: Build.MODEL

    // The engine of diagrams and of PDF files reads files, not what is inside of the package.
    private fun fonts(): List<File> {
        val folder = File(filesDir, "fonts").apply { mkdirs() }
        val version = packageManager.getPackageInfo(packageName, 0).lastUpdateTime.toString()
        val stamp = File(folder, "version")
        val names = assets.list("fonts").orEmpty()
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

/** Whether the phone is light, and not dark. */
val Configuration.light: Boolean
    get() = uiMode and Configuration.UI_MODE_NIGHT_MASK != Configuration.UI_MODE_NIGHT_YES
