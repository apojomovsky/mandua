package app.mandua.ui

import android.content.res.AssetManager
import android.graphics.Typeface
import android.graphics.fonts.Font as SystemFont
import android.graphics.fonts.FontFamily
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight

/** Families made of the files in `assets/fonts`, such as `Inter-Bold.ttf`. */
object FontFiles {
    private fun files(assets: AssetManager, name: String) =
        assets.list("fonts").orEmpty().filter { it.startsWith("$name-") }.sorted()

    fun composed(assets: AssetManager, name: String) =
        androidx.compose.ui.text.font.FontFamily(
            files(assets, name).map {
                Font(
                    "fonts/$it",
                    assets,
                    if ("Bold" in it) FontWeight.Bold else FontWeight.Normal,
                    if ("Italic" in it) FontStyle.Italic else FontStyle.Normal,
                )
            }
        )

    fun family(assets: AssetManager, name: String): Typeface {
        val fonts = files(assets, name).map { SystemFont.Builder(assets, "fonts/$it").build() }
        if (fonts.isEmpty()) return Typeface.DEFAULT
        val family = FontFamily.Builder(fonts.first())
        fonts.drop(1).forEach(family::addFont)
        return Typeface.CustomFallbackBuilder(family.build())
            .setSystemFallback("sans-serif")
            .build()
    }
}
