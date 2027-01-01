package app.mandua.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.widthIn
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextMeasurer
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.dp
import app.mandua.core.Colours
import app.mandua.core.Drawing
import app.mandua.core.Sketch
import app.mandua.core.SketchShape
import app.mandua.core.tr

/**
 * One of the drawings of connecting devices, as wide as there is room for, up to a limit that
 * [modifier] can change.
 */
@Composable
fun SketchPicture(sketch: Sketch, modifier: Modifier = Modifier) {
    val colours = LocalColours.current
    val style = TextStyle(fontFamily = LocalFonts.current.text, fontWeight = FontWeight.Bold)
    val measurer = rememberTextMeasurer()
    val description = tr(sketch.drawing.description)
    Canvas(
        modifier
            .widthIn(max = 400.dp)
            .fillMaxWidth()
            .aspectRatio(Drawing.WIDTH / Drawing.HEIGHT)
            .semantics {
                contentDescription = description
                role = Role.Image
            }
    ) {
        scale(size.width / Drawing.WIDTH, pivot = Offset.Zero) {
            for (shape in sketch.drawing.shapes) draw(shape, colours, measurer, style)
        }
    }
}

private fun Colours.of(ink: SketchShape.Ink): Color =
    when (ink) {
        SketchShape.Ink.Muted -> muted
        SketchShape.Ink.Accent -> accent
        SketchShape.Ink.Good -> good
        SketchShape.Ink.Warning -> warning
        SketchShape.Ink.Text -> text
        SketchShape.Ink.Inside -> raised
        SketchShape.Ink.Ground -> surface
    }.shown

private val Line = Stroke(width = Drawing.STROKE, cap = StrokeCap.Round, join = StrokeJoin.Round)

private fun DrawScope.draw(
    shape: SketchShape,
    colours: Colours,
    measurer: TextMeasurer,
    style: TextStyle,
) {
    val colour = colours.of(shape.ink)
    val at = Offset(shape.x, shape.y)
    val size = Size(shape.width, shape.height)
    when (shape.kind) {
        SketchShape.Kind.Box -> {
            val corner = CornerRadius(shape.radius)
            shape.fill?.let { drawRoundRect(colours.of(it), at, size, corner) }
            drawRoundRect(colour, at, size, corner, Line)
        }
        SketchShape.Kind.Line ->
            drawLine(
                colour,
                at,
                at + Offset(shape.width, shape.height),
                Drawing.STROKE,
                StrokeCap.Round,
            )
        SketchShape.Kind.Arc ->
            drawArc(
                colour,
                shape.start,
                shape.sweep,
                useCenter = false,
                topLeft = at - Offset(shape.radius, shape.radius),
                size = Size(2 * shape.radius, 2 * shape.radius),
                style = Line,
            )
        SketchShape.Kind.Dot -> drawCircle(colour, shape.radius, at)
        SketchShape.Kind.Text -> {
            // In units of the drawing, whatever size the user chose for texts.
            val text = measurer.measure(shape.text, style.copy(fontSize = shape.radius.toSp()))
            drawText(
                text,
                colour,
                at - Offset(text.size.width / 2f, text.size.height / 2f),
            )
        }
    }
}
