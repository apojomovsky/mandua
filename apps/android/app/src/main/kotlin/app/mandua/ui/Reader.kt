package app.mandua.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.scrollBy
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.Layout
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.LinkAnnotation
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextLinkStyles
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.text.withLink
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import app.mandua.core.Block
import app.mandua.core.Language
import app.mandua.core.Link
import app.mandua.core.Span
import app.mandua.core.tr

/**
 * The open note, formatted.
 *
 * @param place of the note to begin at.
 * @param onLeave is told where the user ended.
 */
@Composable
fun Reader(actions: Actions, place: Int, onLeave: (Int) -> Unit) {
    val note = actions.model.note.collectAsState().value ?: return
    val missing by actions.model.missing.collectAsState()
    val read by
        produceState<Pair<Int, List<Block>>?>(
            null,
            note.id,
            note.base,
            note.loaded,
            missing,
            Language.changes,
        ) {
            value = note.loaded to actions.model.blocks(actions.model.text, missing)
        }
    val (loaded, shown) = read ?: return
    val list = rememberLazyListState(shown.at(place))
    var last by remember { mutableIntStateOf(loaded) }
    LaunchedEffect(loaded) {
        // Another note, or another place of this one.
        val to = note.at
        if (loaded == last || loaded != note.loaded || to == null) return@LaunchedEffect
        last = loaded
        val index = shown.at(to)
        list.scrollToItem(index)
        // A list or a table is one item, however long.
        val begin = shown.getOrNull(index)?.start() ?: return@LaunchedEffect
        val end = shown.getOrNull(index + 1)?.start() ?: actions.model.text.length
        val item = list.layoutInfo.visibleItemsInfo.find { it.index == index }
        if (item == null || to <= begin || end <= begin) return@LaunchedEffect
        val down = item.size.toLong() * (to - begin) / (end - begin)
        val room = list.layoutInfo.viewportSize.height
        if (down > room / 2) list.scrollBy(down - room / 3f)
    }
    DisposableEffect(shown) {
        onDispose { onLeave(shown.getOrNull(list.firstVisibleItemIndex)?.start() ?: 0) }
    }
    SelectionContainer {
        LazyColumn(
            Modifier.fillMaxSize().testTag("reader"),
            list,
            contentPadding = PaddingValues(20.dp, 4.dp, 20.dp, 80.dp),
        ) {
            items(shown) { BlockView(it, actions) }
        }
    }
}

/** Something that is not open, formatted. @param text its Markdown. */
@Composable
fun ReadOnly(actions: Actions, text: String, modifier: Modifier = Modifier) {
    val blocks by
        produceState(emptyList<Block>(), text, Language.changes) {
            value = actions.model.blocks(text)
        }
    SelectionContainer(modifier) {
        LazyColumn(
            Modifier.fillMaxSize().testTag("reader"),
            contentPadding = PaddingValues(20.dp, 4.dp, 20.dp, 80.dp),
        ) {
            items(blocks) { BlockView(it, actions) }
        }
    }
}

/** The block that has a place of the note. */
private fun List<Block>.at(place: Int): Int = indexOfLast {
    (it.start() ?: Int.MAX_VALUE) <= place
}
    .coerceAtLeast(0)

private fun Block.start(): Int? = begin ?: children.firstNotNullOfOrNull { it.start() }

@Composable
private fun Children(blocks: List<Block>, actions: Actions, modifier: Modifier = Modifier) {
    Column(modifier) { blocks.forEach { BlockView(it, actions) } }
}

private val Body = TextStyle(fontSize = 16.5.sp, lineHeight = 25.sp)

@Composable
private fun BlockView(block: Block, actions: Actions) {
    val colours = LocalColours.current
    val fonts = LocalFonts.current
    val body = Body.copy(color = colours.text.shown, fontFamily = fonts.text)
    when (block.kind) {
        "heading" -> {
            val size =
                when (block.level) {
                    1 -> 25.sp
                    2 -> 21.sp
                    3 -> 18.sp
                    else -> 16.5.sp
                }
            val style =
                body.copy(
                    color = colours.bright.shown,
                    fontSize = size,
                    lineHeight = size * 1.35f,
                    fontWeight = FontWeight.Bold,
                )
            Words(
                block.spans,
                style,
                actions,
                Modifier.padding(top = 14.dp, bottom = 4.dp).semantics { heading() },
            )
        }
        "code" -> {
            val source = block.diagram
            if (source != null) return Diagram(source, block, actions)
            CodeBox(block)
        }
        "quote" ->
            Children(
                block.children,
                actions,
                Modifier.padding(vertical = 6.dp)
                    .drawBehind {
                        drawRect(colours.accent.shown, size = Size(3.dp.toPx(), size.height))
                    }
                    .padding(start = 15.dp),
            )
        "list" ->
            Column(Modifier.padding(vertical = 2.dp)) {
                block.children.forEachIndexed { i, item ->
                    Row {
                        val task = item.task
                        if (task != null) {
                            Tick(task)
                        } else {
                            Text(
                                if (block.ordered) "${block.level + i}." else "\u2022",
                                Modifier.width(24.dp).padding(vertical = 3.dp),
                                style = body.copy(color = colours.accent.shown),
                            )
                        }
                        Column(Modifier.weight(1f)) { ItemView(item, body, actions) }
                    }
                }
            }
        "rule" -> HorizontalDivider(Modifier.padding(vertical = 12.dp))
        "table" -> Table(block, body, actions)
        else -> {
            Words(block.spans, body, actions, Modifier.padding(vertical = 6.dp))
            Children(block.children, actions)
        }
    }
}

@Composable
private fun ItemView(item: Block, style: TextStyle, actions: Actions) {
    if (item.spans.isNotEmpty()) {
        Words(item.spans, style, actions, Modifier.padding(vertical = 3.dp))
    }
    item.children.forEachIndexed { i, child ->
        // The text of an item is close to its symbol.
        if (i == 0 && child.kind == "paragraph") {
            Words(child.spans, style, actions, Modifier.padding(vertical = 3.dp))
            Children(child.children, actions)
        } else {
            BlockView(child, actions)
        }
    }
}

@Composable
private fun Tick(done: Boolean) {
    val colours = LocalColours.current
    val shape = MaterialTheme.shapes.extraSmall
    val said = if (done) tr("Done") else tr("To do")
    Box(Modifier.width(28.dp).padding(top = 7.dp).semantics { contentDescription = said }) {
        val box = Modifier.size(17.dp).clip(shape)
        Box(
            if (done) box.background(colours.accent.shown)
            else box.border(1.5.dp, colours.muted.shown, shape),
            contentAlignment = Alignment.Center,
        ) {
            if (done)
                Sign(app.mandua.R.drawable.icon_check, Modifier.size(13.dp), colours.surface.shown)
        }
    }
}

@Composable
private fun CodeBox(block: Block) {
    val colours = LocalColours.current
    Box(
        Modifier.fillMaxWidth()
            .padding(vertical = 6.dp)
            .clip(MaterialTheme.shapes.small)
            .background(colours.raised.shown)
            .horizontalScroll(rememberScrollState())
            .padding(12.dp)
    ) {
        Text(
            buildAnnotatedString {
                for (span in block.spans) {
                    withStyle(SpanStyle(colours.of(span.ink).shown)) {
                        append(if (span.lineBreak) span.text + "\n" else span.text)
                    }
                }
            },
            style =
                TextStyle(
                    colours.code.shown,
                    14.5.sp,
                    fontFamily = LocalFonts.current.code,
                    lineHeight = 21.sp,
                ),
            softWrap = false,
        )
    }
}

@Composable
private fun Diagram(source: String, block: Block, actions: Actions) {
    val density = LocalDensity.current
    // Drawn again once the picture is there.
    actions.pictures.version.collectAsState().value
    BoxWithConstraints(Modifier.fillMaxWidth().padding(vertical = 8.dp), Alignment.Center) {
        val scale = density.density * density.fontScale * DIAGRAM
        val picture = actions.pictures.diagram(source, constraints.maxWidth, scale)
        val bitmap = picture?.bitmap
        if (bitmap != null) {
            Image(
                bitmap.asImageBitmap(),
                tr("Diagram"),
                Modifier.size(
                        with(density) { picture.width.toDp() },
                        with(density) { picture.height.toDp() },
                    )
                    .clickable(onClickLabel = tr("Open")) {
                        actions.places.go(Place.Diagram(listOf(source), 0))
                    },
            )
        } else if (picture != null) {
            Column {
                CodeBox(block)
                Text(
                    picture.problem,
                    style = MaterialTheme.typography.bodySmall,
                    color = LocalColours.current.muted.shown,
                )
            }
        }
    }
}

/** Text with its styles and links, and its images on their own. */
@Composable
private fun Words(spans: List<Span>, style: TextStyle, actions: Actions, modifier: Modifier) {
    Column(modifier) {
        for (group in apart(spans)) {
            val image = group.singleOrNull()?.image
            if (image == null) {
                Text(formatted(group, actions), style = style)
                continue
            }
            actions.pictures.version.collectAsState().value
            BoxWithConstraints {
                val density = LocalDensity.current
                val picture = actions.pictures.image(image, constraints.maxWidth, density.density)
                val bitmap = picture?.bitmap
                if (bitmap != null) {
                    Image(
                        bitmap.asImageBitmap(),
                        group.single().text,
                        Modifier.size(
                            with(density) { picture.width.toDp() },
                            with(density) { picture.height.toDp() },
                        ),
                    )
                } else if (picture != null) {
                    Text("[${group.single().text.ifEmpty { image }}]", style = style)
                }
            }
        }
    }
}

/** @return the runs of [spans] without images, and each image alone. */
internal fun apart(spans: List<Span>): List<List<Span>> {
    val groups = mutableListOf<MutableList<Span>>()
    for (span in spans) {
        if (span.image != null || groups.isEmpty() || groups.last().last().image != null) {
            groups += mutableListOf(span)
        } else {
            groups.last() += span
        }
    }
    return groups.filter { group -> group.any { it.image != null || it.text.isNotBlank() } }
}

@Composable
private fun formatted(spans: List<Span>, actions: Actions) = buildAnnotatedString {
    val colours = LocalColours.current
    val fonts = LocalFonts.current
    for (span in spans) {
        val look =
            SpanStyle(
                color =
                    when {
                        span.code -> colours.code.shown
                        span.done -> colours.muted.shown
                        else -> androidx.compose.ui.graphics.Color.Unspecified
                    },
                fontWeight = if (span.bold) FontWeight.Bold else null,
                fontStyle = if (span.italic) FontStyle.Italic else null,
                fontFamily = if (span.code) fonts.code else null,
                textDecoration = if (span.strike) TextDecoration.LineThrough else null,
            )
        val target = span.link
        withStyle(look) {
            if (target == null) {
                append(span.text)
            } else {
                withLink(
                    LinkAnnotation.Clickable(
                        target,
                        TextLinkStyles(
                            if (span.missing) {
                                SpanStyle(
                                    colours.muted.shown,
                                    textDecoration = TextDecoration.Underline,
                                )
                            } else {
                                SpanStyle(colours.link.shown)
                            }
                        ),
                    ) {
                        actions.follow(Link(target, span.wiki))
                    }
                ) {
                    append(span.text)
                }
            }
        }
        if (span.lineBreak) append("\n")
    }
}

/** Columns as wide as they need, up to a limit; the whole moves sideways if it is wider. */
@Composable
private fun Table(table: Block, style: TextStyle, actions: Actions) {
    val colours = LocalColours.current
    val rows = table.children
    val columns = rows.maxOfOrNull { it.children.size } ?: return
    Box(Modifier.padding(vertical = 8.dp).horizontalScroll(rememberScrollState())) {
        Layout({
            for (row in rows) {
                for (i in 0 until columns) {
                    val cell = row.children.getOrNull(i)
                    val header = row.header
                    Box(
                        Modifier.background(
                                if (header) colours.raised.shown else colours.surface.shown
                            )
                            .border(0.5.dp, colours.border.shown)
                            .padding(10.dp, 7.dp)
                    ) {
                        // Images are named only: their size is not known before the table's.
                        Text(
                            formatted(cell?.spans.orEmpty(), actions),
                            Modifier.fillMaxWidth(),
                            textAlign =
                                when (cell?.side) {
                                    "right" -> TextAlign.End
                                    "centre" -> TextAlign.Center
                                    else -> TextAlign.Start
                                },
                            style = if (header) style.copy(fontWeight = FontWeight.Bold) else style,
                        )
                    }
                }
            }
        }) { cells, _ ->
            val most = 260.dp.roundToPx()
            val widths =
                List(columns) { column ->
                    (cells.indices step columns)
                        .maxOf { row ->
                            cells[row + column].maxIntrinsicWidth(Constraints.Infinity)
                        }
                        .coerceAtMost(most)
                }
            val heights =
                List(rows.size) { row ->
                    (0 until columns).maxOf {
                        cells[row * columns + it].minIntrinsicHeight(widths[it])
                    }
                }
            val placed = cells.mapIndexed { i, cell ->
                cell.measure(Constraints.fixed(widths[i % columns], heights[i / columns]))
            }
            layout(widths.sum(), heights.sum()) {
                var y = 0
                for (row in rows.indices) {
                    var x = 0
                    for (column in 0 until columns) {
                        placed[row * columns + column].place(x, y)
                        x += widths[column]
                    }
                    y += heights[row]
                }
            }
        }
    }
}
