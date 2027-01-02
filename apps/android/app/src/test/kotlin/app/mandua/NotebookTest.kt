package app.mandua

import app.mandua.core.CoreException
import app.mandua.core.Due
import app.mandua.core.Glyph
import app.mandua.core.Ink
import app.mandua.core.KnownCommand
import app.mandua.core.Look
import app.mandua.core.Notebook
import app.mandua.core.PdfProfile
import app.mandua.core.Scope
import app.mandua.core.Tree
import app.mandua.core.What
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

/** Kotlin and the core understand each other. */
class NotebookTest : RealCore() {
    // Not all of it can be written in the encoding that JNI uses for strings.
    private val odd = "\u00e1 \u00f1 \ud83d\ude00 \u0000 fin"

    @Test
    fun `text comes back as it went`() {
        notebook().use {
            val id = it.create("\u00f1and\u00fa \ud83d\ude00")
            assertEquals("\u00f1and\u00fa \ud83d\ude00", id)
            val base = it.read(id)!!.text
            assertFalse(it.save(id, base, odd.replace("\u0000", "")).conflict)
            assertEquals(odd.replace("\u0000", ""), it.read(id)!!.text)
        }
    }

    @Test
    fun `notes are listed in the order that was chosen`() {
        write("Chapter 10", "x")
        write("Chapter 2", "x")
        File(root, "Chapter 2.md").setLastModified(1_000_000_000_000)
        val names = { tree: Tree -> tree.rows.map { it.name } }
        notebook().use {
            assertEquals(listOf("Chapter 2", "Chapter 10"), names(it.tree()))
            assertEquals("", it.tree().rows.first().age)
            assertEquals(4, it.tree().orders.size)
            it.changeSettings(it.settings().copy(sort = "newest"))
            assertEquals(listOf("Chapter 10", "Chapter 2"), names(it.tree()))
            assertTrue("2001" in it.tree().rows.last().age)
        }
        notebook().use { assertEquals("newest", it.tree().sort) }
    }

    @Test
    fun `every answer can be read`() {
        write("work/plan", "# Plan\n[[other]] and [web](https://example.org)\n![p](assets/a.png)")
        write("other", "Hello [[plan]]")
        File(root, "work/assets").mkdirs()
        File(root, "work/assets/a.png").writeText("x")
        notebook().use {
            assertEquals(3, it.tree(emptySet()).rows.size)
            assertEquals(setOf("work"), it.tree(setOf("work")).collapsed)
            // It stays so, until something in it has to be seen.
            assertEquals(setOf("work"), it.tree().collapsed)
            assertEquals(emptySet<String>(), it.tree(reveal = "work/plan").collapsed)
            assertEquals(setOf("work"), it.tree(foldAll = true).collapsed)
            assertEquals("work/plan", it.find("plan", true).notes.first().id)
            assertEquals("other", it.backlinks("work/plan").single().id)
            assertEquals("other", it.openLink("work/plan", "other").note)
            assertTrue("other" in it.linkNames("work/plan", "oth"))
            assertEquals("https://example.org", it.follow("other", "https://example.org").address)
            assertEquals("other", it.follow("work/plan", "../other.md").note)
            assertTrue(it.linkedFile("work/plan", "assets/a.png")!!.exists())
            assertNull(it.linkedFile("work/plan", "../../../etc/passwd"))
            assertEquals("work/plan 2", it.duplicate("work/plan").replace(" copy", " 2"))
            assertEquals("b", it.createFolder("b"))
            assertTrue(it.about().libraries.isNotEmpty())
            assertFalse(it.syncState().connected)
            assertFalse(it.requestSync())
            assertEquals("server", it.beginSetup().step)
            assertEquals("server", it.setupState().step)
            assertTrue(it.endSetup())
            // With nothing to synchronize with, there is nothing to choose.
            assertFalse(it.beginAway().possible)
            assertEquals("", it.beginDevices().away)
            assertTrue(it.endDevices() && it.endAway())
            assertTrue(it.awayPage().startsWith("```mermaid"))
            assertNull(it.read("nothing"))
            assertFalse(Notebook.synchronizeOnce(root))
        }
    }

    @Test
    fun `an attachment is linked`() {
        write("a", "")
        val file = File(home, "chosen").apply { writeText("data") }
        notebook().use {
            val markdown = it.attach("a", "my file.txt", file)
            assertEquals("[my-file.txt](assets/my-file.txt)", markdown)
            assertEquals("data", File(root, "assets/my-file.txt").readText())
        }
    }

    @Test
    fun `failures are told`() {
        notebook().use { notebook ->
            notebook.create("a")
            val error = assertThrows(CoreException::class.java) { notebook.create("a") }
            assertTrue(error.message!!.isNotEmpty())
        }
    }

    @Test
    fun `settings and colours are kept`() {
        notebook().use {
            val dark = it.colours()
            val changed =
                it.settings()
                    .copy(theme = "light", light = true, accent = "green", backlinks = true)
            assertEquals(changed, it.changeSettings(changed))
            assertTrue(dark != it.colours())
        }
        notebook().use { assertEquals("green", it.settings().accent) }
    }

    @Test
    fun `a note becomes a PDF file`() {
        val folder = File(home, "exports").apply { mkdirs() }
        notebook().use {
            val usual = it.pdfFormat()
            assertEquals("a4", usual.paper)
            val text = "# Ñandú\n\n```mermaid\nflowchart LR\n  A --> B\n```\n"
            val one = it.exportPdf("work/Ñandú", text, folder)
            assertEquals("Ñandú.pdf", one.file.name)
            assertEquals(1, one.pages)
            assertEquals(PdfProfile.Page, one.profile)
            val page = one.file.readBytes()
            val phone = it.exportPdf("work/Ñandú", text, folder, PdfProfile.Phone)
            assertEquals(PdfProfile.Phone, phone.profile)
            assertFalse(page.contentEquals(phone.file.readBytes()))
            // The next one is for the same.
            assertEquals(PdfProfile.Phone, it.exportPdf("a", text, folder).profile)
            assertEquals(emptyList<String>(), one.problems)
            assertEquals("%PDF-", one.file.readText(Charsets.ISO_8859_1).take(5))

            val wide = usual.copy(paper = "letter", margin = 30.0, contents = true)
            assertEquals(wide, it.changePdfFormat(wide))
            assertEquals(wide, it.pdfFormat())

            val wrong = it.exportPdf("a", "```mermaid\nnothing\n```\n", folder)
            assertEquals(1, wrong.problems.size)

            File(root, ".mandua/pdf.json").writeText("{\"paper\": \"a9\"}")
            val error = assertThrows(CoreException::class.java) { it.pdfFormat() }
            assertTrue("paper" in error.message!!)
            assertThrows(CoreException::class.java) {
                it.exportPdf("b", "x", folder, PdfProfile.Custom)
            }
            assertFalse(File(folder, "b.pdf").exists())
        }
    }

    @Test
    fun `text is changed by formats`() {
        notebook().use {
            val bold = it.format("Bold", "\ud83d\ude00 word", 3, 7)!!
            assertEquals("**word**", bold.text)
            assertEquals("- ", it.newLine("- a", 3)!!.text.trimStart('\n'))
            assertNull(it.newLine("a", 1))
            assertEquals("  ", it.format("Indent", "- a\n- b", 7, 7)!!.text)
            assertNull(it.format("Indent", "- a", 3, 3))
            assertEquals(4, it.eraseMark("- a\n- b", 6)!!.begin)
            assertNull(it.eraseMark("- a\n- b", 7))
            assertEquals("Title", it.styleAt("# a", 2))
            assertEquals(listOf("Bulleted List", "Bold"), it.formatsAt("- **a**", 5, 5))
            assertEquals("b", it.linkAt("[[b]]", 3)!!.target)
            assertNull(it.linkAt("b", 1))
        }
    }

    @Test
    fun `tasks are dated, and listed when they are due`() {
        val day = java.time.LocalDate.now()
        write("a", "- [ ] Rent")
        notebook().use {
            assertNull(it.taskAt("Rent", 0))
            assertFalse(it.taskAt("- [ ] Rent", 3)!!.there)
            val edit = it.setDate("Rent", 0, 0, Due(day.toString(), "21:00"))!!
            assertEquals("- [ ] Rent due:$day at:21:00", edit.text)
            assertEquals(Due(day.toString(), "21:00"), it.taskAt(edit.text, 0))
            assertEquals("x", it.tickAt("- [ ] Rent", 4)!!.edit.text)
            val again = it.tickAt("- [ ] Rent due:$day every:day", 0)!!
            assertEquals("Done. Next: Tomorrow", again.told)
            assertNull(it.tickAt("Rent", 0))
            assertEquals(0, it.tasks().count)
            val task = it.addTask("Sweep").rows.last()
            assertEquals("Sweep", task.title)
            assertEquals("Tasks", task.id)
            assertTrue(it.tickTask(1, task).rows[1].done)
            assertFalse(it.tickTask(1, task).found)
            assertTrue(it.undoTask().found)
            assertEquals(0, it.moveTask(1, task, Due(day.plusDays(1).toString())).count)
            assertEquals("Sweep", it.foldTasks().rows.last().title)
            assertEquals(0, it.showTasks(Scope("today")).count)

            // One that is there begins on its own day.
            val later = day.plusDays(5).toString()
            assertEquals(later, it.openDateForm(Due(later, "21:00")).answer!!.day)
            assertEquals(later, it.toggleReminder(1).answer!!.day)
            val form = it.openDateForm(Due())
            assertEquals(day.toString(), form.answer!!.day)
            assertEquals(day.plusDays(1).toString(), it.chooseDate(1).answer!!.day)
            assertEquals("21:00", it.typeTime("9pm").answer!!.time)
            assertNull(it.typeTime("x").answer)
            it.typeTime("")
            val evening = it.toggleTime("21:00")
            assertEquals(
                listOf("21:00"),
                evening.times.filter { one -> one.chosen }.map { one -> one.time },
            )
            assertTrue(evening.summary.endsWith(", 21:00"))
            assertEquals("remind:0m,1h", it.toggleReminder(3).answer!!.remind)
            assertEquals("remind:1h", it.toggleReminder(0).answer!!.remind)
            assertEquals("remind:no", it.toggleReminder(5).answer!!.remind)
            assertEquals("", it.toggleReminder(0).answer!!.remind)
            assertEquals(4, evening.units.size)
            assertEquals("remind:0m,45m", it.addReminder("45", 0).answer!!.remind)
            assertEquals("remind:0m,45m,2w", it.addReminder("2", 3).answer!!.remind)
            assertEquals("remind:0m,45m,2w", it.addReminder("0", 3).answer!!.remind)
            assertEquals("", it.toggleTime("21:00").time)
            assertEquals(
                "2031-02-03",
                it.pickDay("2031-02-03")
                    .also { now ->
                        assertEquals(-1, now.selected)
                    }
                    .days
                    .single { cell -> cell.chosen }
                    .day,
            )
            assertEquals(42, it.turnMonth(1).days.size)
            assertFalse(
                it.queryDate("nothing like that").choices.any { one -> one.detail.isNotEmpty() }
            )
        }
    }

    @Test
    fun `a task reminds once, and can be done or told later`() {
        val now = java.time.LocalDateTime.now()
        fun at(minutes: Long) =
            now.plusMinutes(minutes).let {
                "due:${it.toLocalDate()} at:%02d:%02d".format(it.hour, it.minute)
            }
        notebook().use {
            write("a", "- [ ] Later ${at(30)} remind:10m\n")
            val first = it.remind()
            assertTrue(first.show.isEmpty())
            assertTrue(first.next > System.currentTimeMillis() + 18 * 60_000)
            write("a", "- [ ] Rent ${at(0)}\n- [ ] Sow ${at(0)}\n")
            val told = it.remind()
            assertEquals(listOf("Rent", "Sow"), told.show.map { one -> one.title })
            assertTrue(told.show.all { one -> one.alone })
            assertTrue(it.remind().show.isEmpty())
            val (rent, sow) = told.show.map { one -> one.tag }
            assertEquals("a", it.reminded(rent)!!.id)
            assertTrue(it.remindDone(rent))
            assertEquals("- [x] Rent ${at(0)}\n- [ ] Sow ${at(0)}\n", read("a"))
            assertFalse(it.remindDone(rent))
            it.remindLater(sow)
            val later = it.remind()
            assertEquals(listOf(rent), later.remove)
            assertTrue(later.next > System.currentTimeMillis() + 58 * 60_000)
            assertNull(it.reminded(sow))
            it.changeSettings(it.settings().copy(reminders = false))
            assertEquals(0L, it.remind().next)
        }
    }

    @Test
    fun `the pieces of a program are told apart`() {
        notebook().use {
            val code = it.parse("```py\nif 1: # c\n```\n").single()
            assertEquals(
                listOf(Ink.Keyword, Ink.Plain, Ink.Number, Ink.Plain, Ink.Comment),
                code.spans.map { span -> span.ink },
            )
            val colours = it.colours()
            assertEquals(5, Ink.entries.map(colours::of).toSet().size)
        }
    }

    @Test
    fun `a note is parsed`() {
        notebook().use {
            val blocks =
                it.parse(
                    "# T\n\n1. a\n2. [x] b\n\n|a|\n|-|\n|*b*|\n\n```mermaid\nflowchart LR\n```\n"
                )
            assertEquals(listOf("heading", "list", "table", "code"), blocks.map { b -> b.kind })
            assertTrue(blocks[1].ordered)
            assertEquals("flowchart LR", blocks[3].diagram!!.trim())
            assertTrue(blocks[2].children[0].header)
            assertTrue(blocks[2].children[1].children[0].spans[0].italic)
            val done = blocks[1].children[1].spans.single()
            assertTrue(done.done && done.strike)
            assertFalse(blocks[1].children[0].spans.single().strike)
        }
    }

    @Test
    fun `positions of the look are those of Kotlin`() {
        val text = "\ud83d\ude00 **bold**\n- [x] done\n"
        val look = Look.of(text)
        val bold = look.runs.single { it.bold && it.what != What.Hidden && it.what != What.Syntax }
        assertEquals("bold", text.substring(bold.begin, bold.end))
        val tick = look.glyphs.single { it.kind == Glyph.Kind.Task }
        assertTrue(tick.done)
        assertEquals("[x]", text.substring(tick.begin, tick.end))
        val struck = look.runs.single { it.strike }
        assertEquals("done", text.substring(struck.begin, struck.end))
    }

    @Test
    fun `diagrams are drawn, or say why not`() {
        notebook().use {
            val colours = it.colours()
            val file = Notebook.picture("flowchart LR\nA-->B", colours, false, 2.0, 800)
            assertEquals("PNG", String(file, 1, 3, Charsets.US_ASCII))
            val error =
                assertThrows(CoreException::class.java) {
                    Notebook.picture("flowchart LR\nA--", colours, false, 1.0, 0)
                }
            assertTrue(error.message!!.isNotEmpty())
        }
    }

    @Test
    fun `a copy brings the notes back`() {
        write("a", odd.replace("\u0000", ""))
        val copy = File(home, "\u00f1.zip")
        notebook().use {
            assertEquals("1 note", it.saveCopy(copy))
            File(root, "a.md").delete()
            assertEquals("1 note is back", it.bringBackCopy(copy))
            assertEquals(odd.replace("\u0000", ""), it.read("a")!!.text)
            copy.writeText("something else")
            assertThrows(CoreException::class.java) { it.bringBackCopy(copy) }
        }
    }

    @Test
    fun `the app has every command that a phone should`() {
        notebook().use {
            assertEquals(
                it.commands().map(KnownCommand::title).toSortedSet(),
                Command.entries.map(Command::english).toSortedSet(),
            )
        }
    }
}
