package app.mandua

import android.Manifest
import android.annotation.SuppressLint
import android.app.KeyguardManager
import android.content.ActivityNotFoundException
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Intent
import android.content.pm.PackageManager
import android.content.res.Configuration
import android.graphics.Color
import android.hardware.biometrics.BiometricManager
import android.hardware.biometrics.BiometricPrompt
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.CancellationSignal
import android.os.PersistableBundle
import android.os.SystemClock
import android.provider.OpenableColumns
import android.provider.Settings
import android.view.KeyEvent
import android.webkit.MimeTypeMap
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.content.FileProvider
import androidx.core.content.edit
import androidx.core.net.toUri
import androidx.lifecycle.lifecycleScope
import app.mandua.core.tr
import app.mandua.ui.Actions
import app.mandua.ui.App
import app.mandua.ui.Keys
import app.mandua.ui.Outside
import app.mandua.ui.Place
import app.mandua.ui.Places
import java.io.File
import java.io.IOException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** The only window; its screens are in `ui`. */
class MainActivity : ComponentActivity(), Outside {
    private val model
        get() = (application as MainApplication).model

    private lateinit var actions: Actions

    private val chooser =
        registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
            if (uri != null) lifecycleScope.launch { insert(uri) }
        }

    override var reachesHome by mutableStateOf(true)
        private set

    private var afterAsking: () -> Unit = {}
    private val asking =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) {
            readPermission()
            afterAsking()
            afterAsking = {}
        }

    private fun readPermission() {
        reachesHome =
            Build.VERSION.SDK_INT < Build.VERSION_CODES.CINNAMON_BUN ||
                checkSelfPermission(Manifest.permission.ACCESS_LOCAL_NETWORK) ==
                    PackageManager.PERMISSION_GRANTED
    }

    override var notifies by mutableStateOf(true)
        private set

    override var exact by mutableStateOf(true)
        private set

    private fun readReminding() {
        val reminding = (application as MainApplication).reminding
        notifies = reminding.allowed
        exact = reminding.exact
    }

    private val preferences by lazy { getSharedPreferences("asked", MODE_PRIVATE) }

    override var askedToNotify
        get() = preferences.getBoolean(NOTIFY, false)
        set(asked) = preferences.edit { putBoolean(NOTIFY, asked) }

    override fun allowNotifications() {
        askedToNotify = true
        val settings =
            Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS)
                .putExtra(Settings.EXTRA_APP_PACKAGE, packageName)
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
            start(settings)
            return
        }
        val asked = SystemClock.elapsedRealtime()
        afterAsking = {
            readReminding()
            // An answer that comes at once is not of the user: Android asks only twice.
            if (!notifies && SystemClock.elapsedRealtime() - asked < 500) start(settings)
        }
        asking.launch(Manifest.permission.POST_NOTIFICATIONS)
    }

    override fun allowExact() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.S) return
        start(
            Intent(
                Settings.ACTION_REQUEST_SCHEDULE_EXACT_ALARM,
                Uri.fromParts("package", packageName, null),
            )
        )
    }

    override fun askForOwner(why: String, then: () -> Unit) {
        if (!getSystemService(KeyguardManager::class.java).isDeviceSecure) return then()
        val answer =
            object : BiometricPrompt.AuthenticationCallback() {
                override fun onAuthenticationSucceeded(
                    result: BiometricPrompt.AuthenticationResult
                ) = then()
            }
        BiometricPrompt.Builder(this)
            .setTitle(why)
            .setAllowedAuthenticators(
                BiometricManager.Authenticators.BIOMETRIC_WEAK or
                    BiometricManager.Authenticators.DEVICE_CREDENTIAL
            )
            .build()
            .authenticate(CancellationSignal(), mainExecutor, answer)
    }

    private val keys by lazy { Keys(actions) }

    // Before the text, which would take some for itself. The function is of Android and public:
    // only
    // the one in between, of a library, is marked as its own.
    @SuppressLint("RestrictedApi")
    override fun dispatchKeyEvent(event: KeyEvent): Boolean =
        keys.press(event) || super.dispatchKeyEvent(event)

    // A notification was touched.
    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        openReminder(intent)
        openComputer(intent)
        openShortcut(intent)
    }

    // The icon of the app was held, and something chosen there.
    private fun openShortcut(intent: Intent) {
        val chosen = Shortcut.entries.find { it.action == intent.action } ?: return
        // Turning the phone is not choosing it again.
        intent.action = Intent.ACTION_MAIN
        // Nor is coming back to the app from the recent ones.
        if (intent.flags and Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY == 0) {
            actions.run(chosen.command)
        }
    }

    // The camera read the code that a computer shows.
    private fun openComputer(intent: Intent) {
        if (intent.action != Intent.ACTION_VIEW) return
        val link = intent.dataString ?: return
        // Turning the phone is not scanning it again.
        intent.data = null
        // Nor is coming back to it from the recent apps, when the code is old.
        if (intent.flags and Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY == 0) {
            actions.openComputer(link)
        }
    }

    private fun openReminder(intent: Intent) {
        val tag = intent.getStringExtra(Reminding.TAG) ?: return
        // Turning the phone is not touching it again.
        intent.removeExtra(Reminding.TAG)
        actions.openReminder(tag)
    }

    // The user may have changed it in the settings of Android.
    override fun onResume() {
        super.onResume()
        readPermission()
        // On the minute, or as notifications, what waits may be another alarm.
        val before = notifies to exact
        readReminding()
        if (before != notifies to exact) lifecycleScope.launch { model.remind() }
    }

    override fun speak(language: String) =
        (application as MainApplication).languages.choose(language)

    // Also when the language is changed in the settings of Android.
    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        model.followSystem(newConfig.light)
        (application as MainApplication).languages.follow()
    }

    override fun askForHome(then: () -> Unit) {
        readPermission()
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.CINNAMON_BUN || reachesHome) return then()
        afterAsking = then
        asking.launch(Manifest.permission.ACCESS_LOCAL_NETWORK)
    }

    override fun allowHome() {
        val asked = SystemClock.elapsedRealtime()
        askForHome {
            // An answer that comes at once is not of the user: Android asks only twice.
            val answered = SystemClock.elapsedRealtime() - asked > 500
            if (!reachesHome && !answered) {
                start(
                    Intent(
                        Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                        Uri.fromParts("package", packageName, null),
                    )
                )
            }
            if (reachesHome && model.sync.value.connected) model.synchronize {}
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        (application as MainApplication).languages.follow()
        model.followSystem(resources.configuration.light)
        val places =
            Places(
                savedInstanceState?.getString(PLACES),
                if (model.settings.value.startHome) Place.Home else Place.Notes,
            )
        actions = Actions(model, places, Pictures(model, lifecycleScope), lifecycleScope, this)
        restore(places, savedInstanceState?.getString(NOTE))
        savedInstanceState?.getString(TABLE)?.let { actions.tables.restore(it) }
        lifecycleScope.launch {
            model.settings.collect {
                val style =
                    if (it.light) SystemBarStyle.light(Color.TRANSPARENT, Color.TRANSPARENT)
                    else SystemBarStyle.dark(Color.TRANSPARENT)
                enableEdgeToEdge(style, style)
            }
        }
        if (savedInstanceState == null) {
            openReminder(intent)
            openComputer(intent)
            openShortcut(intent)
        }
        setContent { App(actions) }
    }

    // Android may have ended the process since the user left; the model starts empty then.
    private fun restore(places: Places, note: String?) {
        if (places.has(Place.Setup) && model.setup.value == null) places.leaveSetup()
        if (!places.has(Place.Note) || model.note.value != null) return
        places.leaveNote()
        if (note != null) actions.showNote(model.open(note))
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        outState.putString(PLACES, actions.places.save())
        // A new one without a name becomes a note, which is then in the list.
        outState.putString(NOTE, model.note.value?.takeIf { it.named }?.id)
        outState.putString(TABLE, actions.tables.save())
    }

    override fun open(address: String): Boolean {
        val uri = address.toUri()
        // Notes may come from others, and may not start whatever there is.
        if (uri.scheme?.lowercase() !in setOf("http", "https", "mailto", "tel")) return false
        val action = if (uri.scheme == "tel") Intent.ACTION_DIAL else Intent.ACTION_VIEW
        return start(Intent(action, uri))
    }

    private fun addressOf(file: File): Uri =
        FileProvider.getUriForFile(this, "$packageName.files", file)

    // Not in the cache, which Android may empty.
    override val draft
        get() = File(noBackupFilesDir, "table.md")

    override val exports
        get() = File(cacheDir, "exports")

    override fun share(file: File) {
        val uri = addressOf(file)
        val send =
            Intent(Intent.ACTION_SEND)
                .setType(typeOf(file))
                .putExtra(Intent.EXTRA_STREAM, uri)
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        // Lets the list of apps show its name, and those apps read it.
        send.clipData = ClipData.newRawUri(file.name, uri)
        start(Intent.createChooser(send, null))
    }

    private fun typeOf(file: File) = if (file.extension == "zip") ZIP else PDF

    override fun store(file: File) =
        (if (file.extension == "zip") storingCopy else storing).launch(file.name)

    private val storingCopy =
        registerForActivityResult(ActivityResultContracts.CreateDocument(ZIP)) { uri ->
            if (uri != null) lifecycleScope.launch { store(uri) }
        }

    private val storing =
        registerForActivityResult(ActivityResultContracts.CreateDocument(PDF)) { uri ->
            if (uri != null) lifecycleScope.launch { store(uri) }
        }

    // Android may have ended the process meanwhile, but the file is still there.
    private suspend fun store(uri: Uri) =
        try {
            withContext(Dispatchers.IO) {
                val file = exports.listFiles()?.singleOrNull() ?: throw IOException(exports.name)
                contentResolver.openOutputStream(uri, "wt")?.use { to ->
                    file.inputStream().use { it.copyTo(to) }
                } ?: throw IOException(uri.toString())
            }
            model.say(tr("Saved"))
        } catch (error: IOException) {
            model.say(tr("Cannot write the file: {0}", error.message), warning = true)
        }

    override fun open(file: File): Boolean {
        val uri =
            try {
                addressOf(file)
            } catch (_: IllegalArgumentException) {
                return false
            }
        val type = MimeTypeMap.getSingleton().getMimeTypeFromExtension(file.extension.lowercase())
        return start(
            Intent(Intent.ACTION_VIEW)
                .setDataAndType(uri, type ?: "application/octet-stream")
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        )
    }

    private fun start(intent: Intent): Boolean =
        try {
            startActivity(intent)
            true
        } catch (_: ActivityNotFoundException) {
            false
        }

    override fun chooseFile() = chooser.launch(arrayOf("*/*"))

    // Some apps give another type to a file they received.
    override fun chooseCopy() = copyChooser.launch(arrayOf("*/*"))

    private val copyChooser =
        registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
            if (uri != null) lifecycleScope.launch { bringBack(uri) }
        }

    private suspend fun bringBack(uri: Uri) {
        val copy = File(cacheDir, "copy")
        try {
            withContext(Dispatchers.IO) {
                contentResolver.openInputStream(uri)?.use { from ->
                    copy.outputStream().use(from::copyTo)
                } ?: throw IOException("It has no contents")
            }
        } catch (error: IOException) {
            copy.delete()
            return model.say(tr("Cannot read the file: {0}", error.message), warning = true)
        }
        model.bringBackCopy(copy)
    }

    private suspend fun insert(uri: Uri) {
        val copy = File(cacheDir, "chosen")
        val name =
            try {
                withContext(Dispatchers.IO) {
                    contentResolver.openInputStream(uri)?.use { from ->
                        copy.outputStream().use(from::copyTo)
                    } ?: throw IOException("It has no contents")
                    nameOf(uri)
                }
            } catch (error: IOException) {
                return model.say(tr("Cannot read the file: {0}", error.message), warning = true)
            }
        val markdown = model.attach(name, copy)
        copy.delete()
        if (markdown != null) actions.insert?.invoke(markdown)
    }

    private fun nameOf(uri: Uri): String =
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
            if (it.moveToFirst()) it.getString(0) else null
        } ?: "file"

    override fun copy(text: String, secret: Boolean) {
        val clip = ClipData.newPlainText("Mandu'a", text)
        if (secret) {
            clip.description.extras =
                PersistableBundle().apply {
                    putBoolean(SENSITIVE, true)
                }
        }
        getSystemService(ClipboardManager::class.java).setPrimaryClip(clip)
        model.say(tr("Copied"))
    }

    private companion object {
        const val PLACES = "places"
        const val NOTE = "note"
        const val TABLE = "table"
        const val NOTIFY = "notify"
        const val PDF = "application/pdf"
        const val ZIP = "application/zip"
        // Its constant is of Android 13; earlier ones take it too.
        const val SENSITIVE = "android.content.extra.IS_SENSITIVE"
    }
}
