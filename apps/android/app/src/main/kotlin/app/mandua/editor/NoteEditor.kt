package app.mandua.editor

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Canvas
import android.graphics.ColorFilter
import android.graphics.Paint
import android.graphics.Path
import android.graphics.PixelFormat
import android.graphics.Rect
import android.graphics.drawable.Drawable
import android.os.Bundle
import android.text.Editable
import android.text.InputFilter
import android.text.InputType
import android.text.Spannable
import android.text.Spanned
import android.text.TextWatcher
import android.text.style.LineHeightSpan
import android.util.TypedValue
import android.view.Gravity
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.accessibility.AccessibilityNodeInfo
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputMethodManager
import android.widget.EditText
import android.widget.ScrollView
import app.mandua.R
import app.mandua.core.Glyph
import app.mandua.core.Inset
import app.mandua.core.Look
import app.mandua.core.TextEdit
import app.mandua.core.TypedDate
import app.mandua.core.tr
import java.time.LocalDate
import kotlin.math.roundToInt

/** What the editor needs from the rest of the app. */
interface EditorHost {
    /** The user changed the text. */
    fun onEdit(text: String)

    /** The cursor moved, or the text around it changed. */
    fun onCursor()

    /**
     * @return the picture of [inset] if it is there; otherwise it comes later through
     *   [NoteEditor.picturesChanged].
     */
    fun picture(inset: Inset, width: Int): Picture?

    /** A diagram that was already open was tapped. */
    fun onDiagram(source: String)

    /** @return what a new line at [cursor] does, if not only that. */
    fun newLine(text: String, cursor: Int): TextEdit?

    /** @return what erasing before [cursor] does, if not only that. */
    fun eraseMark(text: String, cursor: Int): TextEdit?

    /** @return the date that the words at the end of the task at [at] say. */
    fun typedDate(text: String, at: Int): TypedDate?

    /** @return what ticking the task on the line at [at] does. */
    fun tick(text: String, at: Int): TextEdit?

    /** The label of the task with the cursor was tapped. */
    fun onDate()

    /** A cell of a drawn table was tapped; [at] is where its text is. */
    fun onTable(at: Int)
}

/**
 * The text field of Android with a note in it. The text is always the whole source; how it looks is
 * only spans, which neither keyboards nor undo see.
 */
@SuppressLint("ViewConstructor")
class NoteEditor(context: Context, private val host: EditorHost) : EditText(context) {
    private var style: Style? = null
    private var live = true
    private var look = Look.Plain
    private var looked: String? = null
    private var placed = emptyList<Pair<Placed, Decoration>>()
    // Set while the text changes because of the editor itself.
    private var own = false
    private var ready = false
    // A line break that was typed, to go on with a list.
    private var broken = -1
    // Set by a tick, until the user goes on: the cursor may be far from there.
    private var still = false
    private var ticking = false
    private val caret = Caret()
    // Whether the keyboard is to come as soon as it can.
    private var waiting = false
    private var downAt = -1f to -1f
    private val typing = DateTyping(host::typedDate)
    // The day that labels were made for.
    private var day = LocalDate.now()

    /** The date that is being typed, until the cursor leaves its line. */
    var typed: TypedDate? = null
        private set

    init {
        background = null
        gravity = Gravity.TOP or Gravity.START
        inputType =
            InputType.TYPE_CLASS_TEXT or
                InputType.TYPE_TEXT_FLAG_MULTI_LINE or
                InputType.TYPE_TEXT_FLAG_CAP_SENTENCES or
                InputType.TYPE_TEXT_FLAG_AUTO_CORRECT
        // On a wide phone the keyboard would otherwise hide the note with a field of its own.
        imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI or EditorInfo.IME_FLAG_NO_FULLSCREEN
        setHorizontallyScrolling(false)
        includeFontPadding = false
        setLineSpacing(0f, LINES)
        breakStrategy = android.graphics.text.LineBreaker.BREAK_STRATEGY_SIMPLE
        hyphenationFrequency = android.text.Layout.HYPHENATION_FREQUENCY_NONE
        filters = arrayOf(InputFilter(::guard))
        addTextChangedListener(Watcher())
        ready = true
    }

    /** What the note says. */
    val contents
        get() = text.toString()

    /** While finding, what is found is marked although the keyboard is elsewhere. */
    var finding = false
        set(value) {
            field = value
            invalidate()
        }

    private val foundArea = Path()
    private val foundBrush = Paint()

    override fun onDraw(canvas: Canvas) {
        // Android draws what is selected only where the keyboard is.
        if (finding && !isFocused && selectionStart < selectionEnd) {
            foundArea.reset()
            layout?.getSelectionPath(selectionStart, selectionEnd, foundArea)
            foundArea.offset(compoundPaddingLeft.toFloat(), extendedPaddingTop.toFloat())
            foundBrush.color = highlightColor
            canvas.drawPath(foundArea, foundBrush)
        }
        super.onDraw(canvas)
    }

    /** Takes another text, which cannot be undone. */
    fun load(contents: String, cursor: Int?, readOnly: Boolean) {
        val before = selectionStart
        own = true
        placed = emptyList()
        setText(contents, BufferType.EDITABLE)
        own = false
        setSelection((cursor ?: before).coerceIn(0, contents.length))
        isEnabled = !readOnly
        typing.forget()
        typed = null
        restyle()
    }

    /** @param missing targets of its wiki links that lead to no note. */
    fun apply(style: Style, live: Boolean, missing: Set<String> = emptySet()) {
        if (style == this.style && live == this.live && missing == this.missing) return
        if (missing != this.missing) looked = null
        this.missing = missing
        this.style = style
        this.live = live
        typeface = style.body
        setTextSize(TypedValue.COMPLEX_UNIT_SP, SIZE)
        setTextColor(style.text)
        highlightColor = style.selection
        caret.colour = style.accent
        caret.wide = (2 * style.density).roundToInt()
        setTextCursorDrawable(caret)
        for (handle in listOf(textSelectHandle, textSelectHandleLeft, textSelectHandleRight)) {
            handle?.setTint(style.accent)
        }
        restyle()
    }

    /** Some pictures are there now, or are no longer as they were. */
    fun picturesChanged() = restyle()

    /** Changes the text as the user would, and selects what the change says. */
    fun change(edit: TextEdit) {
        text.replace(edit.begin, edit.end, edit.text)
        setSelection(
            edit.selectionBegin.coerceAtMost(length()),
            edit.selectionEnd.coerceAtMost(length()),
        )
    }

    fun undo() {
        onTextContextMenuItem(android.R.id.undo)
    }

    fun redo() {
        onTextContextMenuItem(android.R.id.redo)
    }

    /** Puts text in place of what is selected. */
    fun insert(piece: String) {
        val begin = selectionStart.coerceAtLeast(0)
        text.replace(begin, selectionEnd.coerceAtLeast(begin), piece)
    }

    /** @return sources of the diagrams, and which one is at the cursor or follows it. */
    fun diagrams(): Pair<List<String>, Int> {
        val all = Look.of(contents).insets.filter { it.diagram }
        val at = all.indexOfFirst { it.end >= selectionStart }
        return all.map { it.source } to at.coerceAtLeast(0)
    }

    /** Begins to write, once nothing else such as a dialog has the keyboard. */
    fun showKeyboard() {
        requestFocus()
        waiting = true
        if (hasWindowFocus()) onWindowFocusChanged(true)
    }

    private var missing = emptySet<String>()

    override fun onWindowFocusChanged(focused: Boolean) {
        super.onWindowFocusChanged(focused)
        // It may be another day since.
        if (focused) restyle()
        if (!focused || !waiting) return
        waiting = false
        // The system has to know first that the text goes here.
        post {
            context.getSystemService(InputMethodManager::class.java).showSoftInput(this, 0)
        }
    }

    // Any change of the text shows the cursor, now and when it is next drawn.
    override fun bringPointIntoView(offset: Int): Boolean =
        !still && super.bringPointIntoView(offset)

    override fun onKeyDown(key: Int, event: KeyEvent): Boolean {
        still = false
        return super.onKeyDown(key, event)
    }

    /** Where a place of the note is, from the top of this. */
    fun yOf(at: Int): Int {
        val layout = layout ?: return 0
        return layout.getLineTop(layout.getLineForOffset(at.coerceIn(0, length()))) + paddingTop
    }

    /** The place of the note at a height of this. */
    fun placeAt(y: Int): Int {
        val layout = layout ?: return 0
        return layout.getLineStart(layout.getLineForVertical(y - paddingTop))
    }

    private val room
        get() = width - paddingLeft - paddingRight

    // How it looks.

    private fun plan(): Plan {
        val cursor = if (isFocused && selectionStart >= 0) selectionStart..selectionEnd else null
        return Plan(text, look, cursor, live, typed?.let { it.begin until it.end })
    }

    private fun restyle() {
        val style = style ?: return
        if (room <= 0) return
        val contents = contents
        val today = LocalDate.now()
        if (contents != looked || today != day) {
            day = today
            look = Look.of(contents, missing)
            looked = contents
        }
        val wanted = plan().place(style, room) { host.picture(it, room) }
        if (wanted.size == placed.size && wanted.indices.all { same(wanted[it], placed[it]) }) {
            return
        }
        keepingPlace { put(wanted) }
    }

    // Spans follow the text as it changes, so those that are still right stay.
    private fun same(wanted: Placed, had: Pair<Placed, Decoration>): Boolean {
        val (_, span) = had
        return wanted.decoration == had.first.decoration &&
            text.getSpanStart(span) == wanted.begin &&
            text.getSpanEnd(span) == wanted.end
    }

    private fun put(wanted: List<Placed>) {
        // Most of them are the same at the beginning and at the end.
        var begin = 0
        while (begin < wanted.size && begin < placed.size && same(wanted[begin], placed[begin])) {
            ++begin
        }
        var end = 0
        while (
            end < wanted.size - begin &&
                end < placed.size - begin &&
                same(wanted[wanted.size - 1 - end], placed[placed.size - 1 - end])
        ) {
            ++end
        }
        val height = layout?.height
        val gone = placed.subList(begin, placed.size - end)
        gone.forEach { text.removeSpan(it.second) }
        val added =
            wanted.subList(begin, wanted.size - end).map {
                text.setSpan(
                    it.decoration,
                    it.begin,
                    it.end,
                    if (it.lines) Spannable.SPAN_INCLUSIVE_INCLUSIVE
                    else Spannable.SPAN_EXCLUSIVE_EXCLUSIVE,
                )
                it to it.decoration
            }
        placed = placed.subList(0, begin) + added + placed.subList(placed.size - end, placed.size)
        if ((gone + added).any { it.second is LineHeightSpan } || layout?.height != height) {
            drawAgain()
        }
    }

    /**
     * Android keeps what it drew of a long text in blocks, and does not move those that follow a
     * change if there are as many lines as before, though some may be higher now. There is no
     * shadow, but this is the way to have all blocks drawn again.
     */
    private fun drawAgain() = setShadowLayer(0f, 0f, 0f, 0)

    // The row with the cursor, or else the first one on the screen, stays where it is.
    private fun keepingPlace(work: () -> Unit) {
        val scroller = parent as? ScrollView
        if (scroller == null || layout == null || !isLaidOut) return work()
        val top = scroller.scrollY
        val seen = top..top + scroller.height
        val cursor = selectionStart.coerceAtLeast(0)
        val kept = if (isFocused && yOf(cursor) in seen) cursor else placeAt(top)
        val before = yOf(kept)
        work()
        val moved = yOf(kept) - before
        if (moved != 0) scroller.post { scroller.scrollBy(0, moved) }
    }

    override fun onSizeChanged(width: Int, height: Int, oldWidth: Int, oldHeight: Int) {
        super.onSizeChanged(width, height, oldWidth, oldHeight)
        // Not now, as this is being laid out.
        if (width != oldWidth) post { restyle() }
    }

    override fun onFocusChanged(focused: Boolean, direction: Int, previous: Rect?) {
        super.onFocusChanged(focused, direction, previous)
        if (!ready) return
        if (!focused) finishDate()
        restyle()
    }

    override fun onSelectionChanged(begin: Int, end: Int) {
        super.onSelectionChanged(begin, end)
        if (!ready || own || begin < 0) return
        if (begin != end) {
            // Text does not move while it is being selected, but pictures go whole.
            extend(begin, end)
        } else {
            post {
                noticeDate()
                restyle()
            }
        }
        host.onCursor()
    }

    // Pictures in place of their lines.
    private fun resting(): List<Inset> {
        val begins =
            placed
                .filter { it.first.decoration is PictureLine }
                .map { text.getSpanStart(it.second) }
                .toSet()
        return look.insets.filter { it.begin in begins }
    }

    private fun extend(begin: Int, end: Int) {
        var from = begin
        var to = end
        for (inset in resting()) {
            if (from >= inset.end || to <= inset.begin) continue
            // One within a single picture is about its lines.
            if (from >= inset.begin && to <= inset.end) continue
            from = minOf(from, inset.begin)
            to = maxOf(to, inset.end)
        }
        if (from != begin || to != end) {
            post { if (to <= length()) setSelection(from, to) }
        }
    }

    // What is typed.

    // Deleting the line break beside a picture would join its source with other text, so it
    // only goes in.
    private fun guard(
        source: CharSequence,
        start: Int,
        end: Int,
        into: Spanned,
        begin: Int,
        finish: Int,
    ): CharSequence? {
        if (own || !ready || start != end || finish - begin != 1 || into[begin] != '\n') {
            return null
        }
        for (inset in resting()) {
            val after = begin == inset.end && finish < into.length && into[finish] != '\n'
            val before = finish == inset.begin && begin > 0 && into[begin - 1] != '\n'
            if (!after && !before) continue
            post { setSelection(if (after) inset.end else inset.begin) }
            return "\n"
        }
        return null
    }

    private inner class Watcher : TextWatcher {
        // What is about to be replaced.
        private var gone: CharSequence = ""
        // Where a blank or a line break was erased.
        private var erased = -1

        override fun beforeTextChanged(text: CharSequence, start: Int, count: Int, after: Int) {
            if (ready && !ticking) still = false
            gone = if (ready && !own) text.substring(start, start + count) else ""
        }

        override fun onTextChanged(text: CharSequence, start: Int, before: Int, count: Int) {
            broken = if (before == 0 && count == 1 && text[start] == '\n') start else -1
            erased = if (count == 0 && gone.length == 1 && gone.isBlank()) start else -1
            if (!ready || own) return
            // Keyboards replace the whole word that they are writing. What is only a letter
            // more is typed; what is pasted comes at once.
            val from = (0 until minOf(before, count)).firstOrNull { gone[it] != text[start + it] }
            val same = from ?: minOf(before, count)
            typing.follow(start + same, before - same, count - same)
            if (count - same == 1 && text[start + count - 1] != '\n') typing.type(start + count)
        }

        override fun afterTextChanged(text: Editable) {
            if (own || !ready) return
            val at = broken
            broken = -1
            if (at >= 0 && selectionStart == at + 1) continueList(text, at)
            if (erased >= 0 && selectionStart == erased) eraseMark(text, erased, gone)
            erased = -1
            noticeDate()
            restyle()
            host.onEdit(contents)
            host.onCursor()
        }
    }

    private fun continueList(text: Editable, at: Int) {
        val before = text.toString().removeRange(at, at + 1)
        val edit = host.newLine(before, at) ?: return
        if (at !in edit.begin..edit.end) return
        own = true
        // The line break that is already there is replaced too.
        text.replace(edit.begin, edit.end + 1, edit.text)
        setSelection(edit.selectionBegin, edit.selectionEnd)
        own = false
    }

    private fun eraseMark(text: Editable, at: Int, gone: CharSequence) {
        val before = StringBuilder(text).insert(at, gone).toString()
        val edit = host.eraseMark(before, at + 1) ?: return
        own = true
        text.insert(at, gone)
        text.replace(edit.begin, edit.end, edit.text)
        setSelection(edit.selectionBegin)
        own = false
    }

    override fun onTextContextMenuItem(id: Int): Boolean {
        // What is pasted has to look as the note says.
        val done =
            super.onTextContextMenuItem(
                if (id == android.R.id.paste) android.R.id.pasteAsPlainText else id
            )
        if (id == android.R.id.undo) {
            typing.undo(contents)
            typed = null
            restyle()
        }
        return done
    }

    // Dates that are typed.

    private fun noticeDate() {
        typed = if (isEnabled) typing.pending(contents) else null
        val found = typed ?: return
        val line = plan()
        if (selectionStart !in line.lineStart(found.begin)..line.lineEnd(found.end)) {
            // After the key that left the line, to be undone on its own.
            post { finishDate() }
        }
    }

    /** Turns the words that were being typed into a date. */
    fun finishDate() {
        val contents = contents
        val found = (if (isEnabled) typing.pending(contents) else null) ?: return
        typed = null
        typing.convert(contents, found)
        val before = selectionStart
        text.replace(found.edit.begin, found.edit.end, found.edit.text)
        val moved = found.edit.text.length - (found.edit.end - found.edit.begin)
        setSelection(
            when {
                before >= found.edit.end -> before + moved
                before > found.edit.begin -> found.edit.begin + found.edit.text.length
                else -> before
            }.coerceIn(0, length())
        )
    }

    // Fingers.

    override fun onTouchEvent(event: MotionEvent): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                downAt = event.x to event.y
                still = false
            }
            MotionEvent.ACTION_UP -> {
                val slop = android.view.ViewConfiguration.get(context).scaledTouchSlop
                val still =
                    Math.hypot(
                        (event.x - downAt.first).toDouble(),
                        (event.y - downAt.second).toDouble(),
                    ) < slop
                val tapped = event.eventTime - event.downTime < 400
                if (still && tapped && tap(event.x, event.y)) {
                    // Without this it would also move the cursor.
                    val cancelled = MotionEvent.obtain(event)
                    cancelled.action = MotionEvent.ACTION_CANCEL
                    super.onTouchEvent(cancelled)
                    cancelled.recycle()
                    performClick()
                    return true
                }
            }
        }
        return super.onTouchEvent(event)
    }

    override fun performClick(): Boolean = super.performClick()

    // For who hears the screen. A description would be read instead of the text.

    override fun onInitializeAccessibilityNodeInfo(info: AccessibilityNodeInfo) {
        super.onInitializeAccessibilityNodeInfo(info)
        info.hintText = tr("Note")
        val task = taskHere() ?: return
        val name = if (task.done) tr("Untick") else tr("Tick")
        info.addAction(AccessibilityNodeInfo.AccessibilityAction(R.id.tick, name))
    }

    override fun performAccessibilityAction(action: Int, arguments: Bundle?): Boolean {
        if (action != R.id.tick) return super.performAccessibilityAction(action, arguments)
        val task = taskHere() ?: return false
        tick(task)
        return true
    }

    // The box of the line with the cursor.
    private fun taskHere(): Glyph? {
        if (!isEnabled) return null
        val at = selectionStart.coerceAtLeast(0)
        val begin = contents.lastIndexOf('\n', at - 1) + 1
        val end = contents.indexOf('\n', at).let { if (it < 0) length() else it }
        return look.glyphs.firstOrNull { it.kind == Glyph.Kind.Task && it.begin in begin..end }
    }

    private fun tap(x: Float, y: Float): Boolean {
        val layout = layout ?: return false
        val line = layout.getLineForVertical((y - paddingTop).toInt())
        val start = layout.getLineStart(line)
        val end = layout.getLineEnd(line)
        val glyph = isEnabled && tick(x - paddingLeft, start, end)
        if (glyph) return true
        if (isEnabled && tapDate(x - paddingLeft, start, end)) return true
        if (isEnabled && openCell(x - paddingLeft, y - paddingTop, line)) return true
        // The picture below what is being edited.
        for ((place, span) in placed) {
            val below = place.decoration as? PictureBelow ?: continue
            if (text.getSpanEnd(span) !in start..end || !below.centred) continue
            if (y - paddingTop < layout.getLineBottom(line) - below.room) continue
            val at = text.getSpanEnd(span)
            val inset = look.insets.firstOrNull { it.end == at } ?: continue
            host.onDiagram(inset.source)
            return true
        }
        return false
    }

    // Opens the cell of a drawn table.
    private fun openCell(x: Float, y: Float, line: Int): Boolean {
        for ((place, span) in placed) {
            val at = text.getSpanStart(span)
            if (at < 0) continue
            val inset: Inset?
            val table: TableDrawing
            val top: Int
            when (val shown = place.decoration) {
                is PictureLine -> {
                    table = shown.picture.table ?: continue
                    if (layout.getLineForOffset(at) != line) continue
                    inset = look.insets.firstOrNull { it.begin == at }
                    top = layout.getLineTop(line) + shown.pad
                }
                is PictureBelow -> {
                    table = shown.picture.table ?: continue
                    val end = text.getSpanEnd(span)
                    top = layout.getLineBottom(line) - shown.room + shown.pad
                    if (layout.getLineForOffset(end) != line || y < top - shown.pad) continue
                    inset = look.insets.firstOrNull { it.end == end }
                }
                else -> continue
            }
            if (inset == null) continue
            host.onTable((inset.begin + table.placeAt(x, y - top)).coerceAtMost(length()))
            return true
        }
        return false
    }

    private fun tapDate(x: Float, start: Int, end: Int): Boolean {
        for ((place, span) in placed) {
            val label = place.decoration as? DateLabel ?: continue
            val at = text.getSpanStart(span)
            if (at !in start until end) continue
            val left = layout.getPrimaryHorizontal(at)
            val size = label.getSize(paint, text, at, text.getSpanEnd(span), null)
            if (x < left || x > left + size) continue
            setSelection(text.getSpanEnd(span))
            host.onDate()
            return true
        }
        return false
    }

    private fun tick(x: Float, start: Int, end: Int): Boolean {
        val plan = plan()
        for (glyph in look.glyphs) {
            if (glyph.kind != Glyph.Kind.Task || glyph.begin !in start until end) continue
            if (!plan.draws(glyph)) continue
            val left = layout.getPrimaryHorizontal(glyph.lead)
            val finger = 14 * resources.displayMetrics.density
            val size = textSize * 1.05f
            if (x < left - finger || x > left + size + finger) continue
            tick(glyph)
            return true
        }
        return false
    }

    private fun tick(task: Glyph) {
        host.tick(contents, task.begin)?.let {
            still = true
            ticking = true
            text.replace(it.begin, it.end, it.text)
            ticking = false
        }
    }

    /** A cursor as tall as text, also on lines that have a picture below. */
    private inner class Caret : Drawable() {
        private val brush = Paint()
        var colour = 0
        var wide = 2

        override fun draw(canvas: Canvas) {
            brush.color = colour
            val text = paint.fontMetrics
            val most = (text.descent - text.ascent) * 1.5f * LINES
            canvas.drawRect(
                bounds.left.toFloat(),
                bounds.top.toFloat(),
                bounds.right.toFloat(),
                minOf(bounds.bottom.toFloat(), bounds.top + most),
                brush,
            )
        }

        override fun getIntrinsicWidth() = wide

        override fun setAlpha(alpha: Int) {
            brush.alpha = alpha
        }

        override fun setColorFilter(filter: ColorFilter?) {
            brush.colorFilter = filter
        }

        @Deprecated("Android asks for it") override fun getOpacity() = PixelFormat.OPAQUE
    }

    companion object {
        /** Size of the text, in the units that follow the settings of Android. */
        const val SIZE = 16.5f
    }
}
