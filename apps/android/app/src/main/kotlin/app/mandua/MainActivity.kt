package app.mandua

import android.content.ActivityNotFoundException
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Intent
import android.graphics.Color
import android.net.Uri
import android.os.Bundle
import android.os.PersistableBundle
import android.provider.OpenableColumns
import android.webkit.MimeTypeMap
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.content.FileProvider
import androidx.core.net.toUri
import androidx.lifecycle.lifecycleScope
import app.mandua.ui.Actions
import app.mandua.ui.App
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

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val places = Places(savedInstanceState?.getString(PLACES))
        actions = Actions(model, places, Pictures(model, lifecycleScope), lifecycleScope, this)
        restore(places, savedInstanceState?.getString(NOTE))
        lifecycleScope.launch {
            model.settings.collect {
                val style =
                    if (it.light) SystemBarStyle.light(Color.TRANSPARENT, Color.TRANSPARENT)
                    else SystemBarStyle.dark(Color.TRANSPARENT)
                enableEdgeToEdge(style, style)
            }
        }
        setContent { App(actions) }
    }

    // Android may have ended the process since the user left; the model starts empty then.
    private fun restore(places: Places, note: String?) {
        if (places.has(Place.Setup) && model.setup.value == null) places.home()
        if (!places.has(Place.Note) || model.note.value != null) return
        places.home()
        if (note != null) actions.showNote(model.open(note))
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        outState.putString(PLACES, actions.places.save())
        outState.putString(NOTE, model.note.value?.id)
    }

    override fun open(address: String): Boolean {
        val uri = address.toUri()
        // Notes may come from others, and may not start whatever there is.
        if (uri.scheme?.lowercase() !in setOf("http", "https", "mailto", "tel")) return false
        val action = if (uri.scheme == "tel") Intent.ACTION_DIAL else Intent.ACTION_VIEW
        return start(Intent(action, uri))
    }

    override fun open(file: File): Boolean {
        val uri =
            try {
                FileProvider.getUriForFile(this, "$packageName.files", file)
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
                return model.say("Cannot read the file: ${error.message}", warning = true)
            }
        val markdown = model.attach(name, copy)
        copy.delete()
        if (markdown != null) actions.insert?.invoke(markdown)
    }

    private fun nameOf(uri: Uri): String =
        contentResolver
            .query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
            ?.use { if (it.moveToFirst()) it.getString(0) else null } ?: "file"

    override fun copy(text: String, secret: Boolean) {
        val clip = ClipData.newPlainText("Mandu'a", text)
        if (secret) {
            clip.description.extras =
                PersistableBundle().apply {
                    putBoolean(SENSITIVE, true)
                }
        }
        getSystemService(ClipboardManager::class.java).setPrimaryClip(clip)
        model.say("Copied")
    }

    private companion object {
        const val PLACES = "places"
        const val NOTE = "note"
        // Its constant is of Android 13; earlier ones take it too.
        const val SENSITIVE = "android.content.extra.IS_SENSITIVE"
    }
}
