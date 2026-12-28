package app.mandua.ui

import android.content.res.AssetManager
import androidx.annotation.DrawableRes
import androidx.compose.foundation.layout.size
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.unit.dp
import app.mandua.core.Colours

/** A colour of the core. */
val Int.shown
    get() = Color(0xFF000000 or toLong())

/** Fonts that come with the app, for all sizes. */
class Fonts(assets: AssetManager) {
    /** For views of Android. */
    val body = FontFiles.family(assets, "Inter")
    val mono = FontFiles.family(assets, "JetBrainsMono")

    /** For Compose. */
    val text = FontFiles.composed(assets, "Inter")
    val code = FontFiles.composed(assets, "JetBrainsMono")
}

val LocalFonts = staticCompositionLocalOf<Fonts> { error("There are no fonts") }
val LocalColours = staticCompositionLocalOf<Colours> { error("There are no colours") }

@Composable
fun Look(colours: Colours, light: Boolean, content: @Composable () -> Unit) {
    val assets = LocalContext.current.assets
    val fonts = remember {
        Fonts(assets)
    }
    val base = if (light) lightColorScheme() else darkColorScheme()
    val scheme =
        base.copy(
            primary = colours.accent.shown,
            onPrimary = colours.surface.shown,
            primaryContainer = colours.selection.shown,
            onPrimaryContainer = colours.bright.shown,
            secondary = colours.accent.shown,
            onSecondary = colours.surface.shown,
            secondaryContainer = colours.selection.shown,
            onSecondaryContainer = colours.bright.shown,
            background = colours.surface.shown,
            onBackground = colours.text.shown,
            surface = colours.surface.shown,
            onSurface = colours.text.shown,
            onSurfaceVariant = colours.muted.shown,
            surfaceVariant = colours.raised.shown,
            surfaceContainerLowest = colours.sidebar.shown,
            surfaceContainerLow = colours.sidebar.shown,
            surfaceContainer = colours.raised.shown,
            surfaceContainerHigh = colours.raised.shown,
            surfaceContainerHighest = colours.raised.shown,
            outline = colours.muted.shown,
            outlineVariant = colours.border.shown,
            error = colours.warning.shown,
            inverseSurface = colours.raised.shown,
            inverseOnSurface = colours.bright.shown,
            inversePrimary = colours.accent.shown,
        )
    fun TextStyle.own() =
        copy(fontFamily = fonts.text, letterSpacing = TextStyle.Default.letterSpacing)
    val usual = Typography()
    val type =
        Typography(
            headlineSmall = usual.headlineSmall.own(),
            titleLarge = usual.titleLarge.own(),
            titleMedium = usual.titleMedium.own(),
            titleSmall = usual.titleSmall.own(),
            bodyLarge = usual.bodyLarge.own(),
            bodyMedium = usual.bodyMedium.own(),
            bodySmall = usual.bodySmall.own(),
            labelLarge = usual.labelLarge.own(),
            labelMedium = usual.labelMedium.own(),
            labelSmall = usual.labelSmall.own(),
        )
    androidx.compose.runtime.CompositionLocalProvider(
        LocalFonts provides fonts,
        LocalColours provides colours,
    ) {
        MaterialTheme(scheme, typography = type, content = content)
    }
}

/** A picture of `res/drawable`. */
@Composable
fun Sign(
    @DrawableRes icon: Int,
    modifier: Modifier = Modifier,
    tint: Color = LocalContentColor.current,
) {
    Icon(painterResource(icon), contentDescription = null, modifier.size(22.dp), tint)
}

/** @param name what it does, for who hears the screen. */
@Composable
fun SignButton(
    @DrawableRes icon: Int,
    name: String,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    tint: Color = LocalContentColor.current,
    onClick: () -> Unit,
) {
    IconButton(onClick, modifier, enabled) {
        Icon(
            painterResource(icon),
            name,
            Modifier.size(22.dp),
            if (enabled) tint else tint.copy(alpha = 0.35f),
        )
    }
}
