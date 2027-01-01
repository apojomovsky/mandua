package app.mandua.core

import android.annotation.SuppressLint

/** The functions of `bridge/jni.cc`. Text goes as UTF-8. */
@SuppressLint("UnsafeDynamicallyLoadedCode")
internal object Bridge {
    init {
        // Tests on a computer say where theirs is.
        val library = System.getProperty("mandua.library")
        if (library != null) System.load(library) else System.loadLibrary("mandua_android")
    }

    /** Hears about what happens on its own, on any thread. */
    interface Listener {
        fun onEvent(event: ByteArray)
    }

    external fun prepare(
        home: ByteArray,
        name: ByteArray,
        tablet: Boolean,
        fonts: Array<ByteArray>,
    )

    /** Gives every text followed by its translation, if the language is not English. */
    external fun speak(root: ByteArray, locale: ByteArray, setting: ByteArray): Array<ByteArray>

    external fun open(root: ByteArray, listener: Listener): Long

    external fun close(handle: Long)

    external fun call(handle: Long, action: ByteArray, details: ByteArray): ByteArray

    external fun synchronizeOnce(root: ByteArray): Boolean

    external fun look(text: ByteArray, missing: ByteArray): Array<Any>

    /** Widths of the columns of a table; see `markdown::ShareColumns`. */
    external fun columns(least: DoubleArray, most: DoubleArray, room: Double): DoubleArray

    /** Every drawing of connecting devices, as JSON; see [Sketch]. */
    external fun sketches(): ByteArray

    external fun picture(
        source: ByteArray,
        dark: Boolean,
        scale: Double,
        width: Int,
        colours: Array<ByteArray>,
    ): ByteArray

    /**
     * [profile] is `page`, `phone`, `custom`, or empty for the last one used. Gives which one it
     * was, how many pages the file has, and then its problems.
     */
    external fun exportPdf(
        root: ByteArray,
        id: ByteArray,
        text: ByteArray,
        file: ByteArray,
        profile: ByteArray,
    ): Array<ByteArray>
}

/** Something that the core could not do, with a message for the user. */
class CoreException(message: ByteArray) : RuntimeException(message.decodeToString())
