package app.mandua

import android.graphics.BitmapFactory
import android.util.LruCache
import app.mandua.core.Block
import app.mandua.core.Colours
import app.mandua.core.CoreException
import app.mandua.core.Inset
import app.mandua.core.Notebook
import app.mandua.core.tr
import app.mandua.editor.Picture
import app.mandua.editor.Style
import app.mandua.editor.TableDrawing
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

/** Diagrams, images and tables of notes, drawn or read once for each look and size. */
class Pictures(private val model: Model, private val scope: CoroutineScope) {
    private data class Key(
        val kind: Inset.Kind,
        val source: String,
        /** Images are found from their note. */
        val note: String,
        val width: Int,
        val scale: Float,
        val colours: Colours,
        /** Only for tables. */
        val style: Style? = null,
    )

    private val ready =
        object : LruCache<Key, Picture>((Runtime.getRuntime().maxMemory() / 6).toInt()) {
            override fun sizeOf(key: Key, value: Picture) =
                1024 + (value.bitmap?.allocationByteCount ?: 0) + 20 * key.source.length
        }
    private val coming = mutableMapOf<Key, Job>()
    private val one = Mutex()
    // The last good picture of the diagram at a place, to show while it is changed.
    private val last = mutableMapOf<Pair<String, Int>, Pair<Key, Picture>>()

    private val _version = MutableStateFlow(0)
    /** Grows when there are more pictures. */
    val version: StateFlow<Int> = _version.asStateFlow()

    /** Files may be others now. */
    fun forgetImages() {
        ready.snapshot().keys.filter { it.kind == Inset.Kind.Image }.forEach(ready::remove)
    }

    fun image(target: String, width: Int, density: Float): Picture? {
        val note = model.note.value?.id ?: return null
        return find(Key(Inset.Kind.Image, target, note, width, density, model.colours.value), 0)
    }

    /** @param scale pixels for each unit of a diagram. */
    fun diagram(source: String, width: Int, scale: Float): Picture? =
        find(Key(Inset.Kind.Diagram, source, "", width, scale, model.colours.value), 0)

    /** Like [diagram], for one that may be changing at [place] of the open note. */
    fun changing(source: String, place: Int, width: Int, scale: Float): Picture? =
        changing(Key(Inset.Kind.Diagram, source, "", width, scale, model.colours.value), place)

    /** The same for a table. @param size height of its text, in pixels. */
    fun table(source: String, place: Int, width: Int, size: Float, style: Style): Picture? =
        changing(
            Key(Inset.Kind.Table, source, "", width, size, model.colours.value, style),
            place,
        )

    private fun changing(key: Key, place: Int): Picture? {
        val at = model.note.value?.id.orEmpty() to place
        val before = last[at]
        val found = find(key, if (before == null) 0 else PAUSE)
        if (found?.there == true) {
            last[at] = key to found
            return found
        }
        if (before == null || !alike(before.first, key)) return found
        val old = before.second
        return Picture(old.bitmap, found?.problem.orEmpty(), old.scale, old.table)
    }

    // Another diagram may have come to the same place.
    private fun alike(one: Key, other: Key) =
        one.kind == other.kind &&
            one.width == other.width &&
            one.style == other.style &&
            one.colours == other.colours &&
            one.source.take(4) == other.source.take(4)

    private fun find(key: Key, pause: Long): Picture? {
        if (key.width <= 0) return null
        ready[key]?.let {
            return it
        }
        if (pause > 0) {
            // Only the last version of what is being typed is worth drawing.
            coming
                .filterKeys { it.kind == key.kind && it != key }
                .forEach { (old, job) ->
                    job.cancel()
                    coming.remove(old)
                }
        }
        coming.getOrPut(key) {
            scope.launch {
                delay(pause)
                val picture = one.withLock {
                    when (key.kind) {
                        Inset.Kind.Diagram -> draw(key)
                        Inset.Kind.Image -> read(key)
                        Inset.Kind.Table -> layOut(key)
                    }
                }
                coming.remove(key)
                ready.put(key, picture)
                ++_version.value
            }
        }
        return null
    }

    private suspend fun draw(key: Key): Picture =
        withContext(Dispatchers.Default) {
            try {
                val light = model.settings.value.light
                val file =
                    Notebook.picture(
                        key.source,
                        key.colours,
                        light,
                        key.scale.toDouble(),
                        key.width,
                    )
                Picture(BitmapFactory.decodeByteArray(file, 0, file.size))
            } catch (error: CoreException) {
                Picture(null, error.message.orEmpty().ifEmpty { tr("It cannot be drawn") })
            }
        }

    private suspend fun layOut(key: Key): Picture =
        withContext(Dispatchers.Default) {
            val table = TableDrawing(Block.of(key.source), key.style!!, key.scale, key.width)
            Picture(null, table = table)
        }

    private suspend fun read(key: Key): Picture {
        val file = model.linkedFile(key.source) ?: return Picture(null)
        return withContext(Dispatchers.IO) {
            val size = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            BitmapFactory.decodeFile(file.path, size)
            if (size.outWidth <= 0) return@withContext Picture(null)
            // Photos have many more pixels than the screen.
            val less = BitmapFactory.Options()
            less.inSampleSize = Integer.highestOneBit((size.outWidth / key.width).coerceAtLeast(1))
            val bitmap = BitmapFactory.decodeFile(file.path, less)
            val wide = minOf(size.outWidth * key.scale, key.width.toFloat())
            Picture(bitmap, scale = if (bitmap == null) 1f else wide / bitmap.width)
        }
    }

    private companion object {
        const val PAUSE = 300L
    }
}
