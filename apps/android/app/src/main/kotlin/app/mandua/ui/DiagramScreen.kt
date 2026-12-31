package app.mandua.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectTransformGestures
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import app.mandua.R
import app.mandua.core.tr

/** One diagram, to zoom and move with the fingers. */
@Composable
fun DiagramScreen(actions: Actions, place: Place.Diagram) {
    val (sources, at) = place
    actions.pictures.version.collectAsState().value
    Column(Modifier.fillMaxSize()) {
        val title =
            if (sources.size > 1) tr("Diagram {0} of {1}", at + 1, sources.size) else tr("Diagram")
        Bar(title, actions::back) {
            if (sources.size > 1) {
                SignButton(R.drawable.icon_up, tr("Previous"), enabled = at > 0) {
                    actions.places.replace(place.copy(at = at - 1))
                }
                SignButton(R.drawable.icon_down, tr("Next"), enabled = at + 1 < sources.size) {
                    actions.places.replace(place.copy(at = at + 1))
                }
            }
        }
        BoxWithConstraints(
            Modifier.weight(1f).clipToBounds().testTag("diagram"),
            Alignment.Center,
        ) {
            val density = LocalDensity.current
            // Sharper than it needs to be, as it will be made larger.
            val wide = (constraints.maxWidth * 2).coerceAtMost(4096)
            val picture = actions.pictures.diagram(sources[at], wide, density.density * 2)
            if (picture == null) return@BoxWithConstraints
            val bitmap = picture.bitmap
            if (bitmap == null) {
                Text(picture.problem, Modifier.padding(24.dp))
                return@BoxWithConstraints
            }
            var zoom by remember(at) { mutableFloatStateOf(1f) }
            var move by remember(at) { mutableStateOf(Offset.Zero) }
            val room = Offset(constraints.maxWidth.toFloat(), constraints.maxHeight.toFloat())
            fun go(to: Offset, scale: Float) {
                zoom = scale.coerceIn(1f, 8f)
                val limit = room * ((zoom - 1) / 2)
                move = Offset(to.x.coerceIn(-limit.x, limit.x), to.y.coerceIn(-limit.y, limit.y))
            }
            Image(
                bitmap.asImageBitmap(),
                tr("Diagram"),
                Modifier.fillMaxSize()
                    .pointerInput(at, room) {
                        detectTransformGestures { centre, pan, change, _ ->
                            val from = centre - room / 2f
                            val scale = (zoom * change).coerceIn(1f, 8f)
                            go(from - (from - move) * (scale / zoom) + pan, scale)
                        }
                    }
                    .pointerInput(at, room) {
                        detectTapGestures(
                            onDoubleTap = { tap ->
                                if (zoom > 1f) go(Offset.Zero, 1f)
                                else go((room / 2f - tap) * 1.5f, 2.5f)
                            }
                        )
                    }
                    .graphicsLayer {
                        scaleX = zoom
                        scaleY = zoom
                        translationX = move.x
                        translationY = move.y
                    }
                    .padding(12.dp),
                contentScale = ContentScale.Fit,
            )
            // For who has one finger, or none, to touch with.
            Row(
                Modifier.align(Alignment.BottomEnd)
                    .padding(16.dp)
                    .clip(MaterialTheme.shapes.medium)
                    .background(LocalColours.current.raised.shown)
            ) {
                fun by(change: Float) {
                    val scale = (zoom * change).coerceIn(1f, 8f)
                    go(move * (scale / zoom), scale)
                }
                SignButton(R.drawable.icon_less, tr("Zoom Out"), enabled = zoom > 1f) {
                    by(1 / 1.5f)
                }
                SignButton(R.drawable.icon_add, tr("Zoom In"), enabled = zoom < 8f) { by(1.5f) }
            }
        }
    }
}
