package app.mandua

import app.mandua.core.Link
import app.mandua.core.Scope
import java.io.File
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.launch
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test

/** What the app does with notes, without its screens. */
class ModelTest : RealCore() {
    private val Model.id
        get() = note.value?.id

    @Test
    fun `a note is created, typed and saved by itself`() = withModel { model ->
        model.create("work/plan").join()
        assertEquals("work/plan", model.id)
        assertEquals(listOf("work", "work/plan"), model.tree.value.rows.map { it.path })
        model.edit("# plan\none")
        model.edit("# plan\ntwo")
        assertFalse(model.saved)
        until("it is saved") { model.saved }
        assertEquals("# plan\ntwo", read("work/plan"))
        assertEquals("# plan\ntwo", model.note.value!!.base)
    }

    private fun files() =
        root
            .walk()
            .filter { it.extension == "md" }
            .map { it.relativeTo(root).path.removeSuffix(".md") }
            .sorted()
            .toList()

    private val waiting
        get() = File(root, ".mandua/new/new.md").takeIf(File::exists)?.readText()

    @Test
    fun `a new note is on disk at once and named by its first line`() = withModel { model ->
        model.start().join()
        model.begin().join()
        assertFalse(model.note.value!!.named)
        assertEquals("New Note", model.note.value!!.name)
        model.edit("Shop")
        until("it is on disk") { waiting == "Shop" }
        until("nothing is left to save") { model.saved }
        assertFalse(model.note.value!!.named)
        assertTrue(model.tree.value.rows.isEmpty())
        val loaded = model.note.value!!.loaded
        model.edit("Shopping\nbr")
        until("it is in the list") { model.tree.value.rows.isNotEmpty() }
        assertEquals("Shopping", model.id)
        assertEquals(listOf("Shopping"), files())
        assertEquals("Shopping", model.tree.value.rows.single().path)
        // The text stays where it is, with the cursor.
        assertEquals(loaded, model.note.value!!.loaded)
        // Only once.
        model.edit("Food\nbread")
        model.leave().join()
        assertEquals(listOf("Shopping"), files())
        assertEquals("Food\nbread", read("Shopping"))
    }

    @Test
    fun `an empty new note leaves no file`() = withModel { model ->
        model.begin().join()
        model.leave().join()
        assertNull(model.id)
        model.begin("work").join()
        model.edit("x")
        until("it is on disk") { files().isNotEmpty() }
        model.edit(" \n")
        model.leave().join()
        assertNull(model.id)
        assertEquals(emptyList<String>(), files())
    }

    @Test
    fun `leaving the app names a new note, which stays open`() = withModel { model ->
        model.begin("work").join()
        model.edit("Half a li")
        // As when the app goes away.
        model.save().join()
        assertEquals("work/Half a li", model.id)
        model.edit("Half a line\nmore")
        model.save().join()
        assertEquals(listOf("work/Half a li"), files())
        assertEquals("Half a line\nmore", read("work/Half a li"))
    }

    @Test
    fun `a new note that was already saved is named when left`() = withModel { model ->
        model.begin().join()
        model.edit("Of value")
        until("it is on disk") { model.saved && waiting == "Of value" }
        model.open("other").join()
        assertEquals("Of value", read("Of value"))
        assertNull(waiting)
    }

    @Test
    fun `an app that ends while a new note is written loses nothing`() {
        withModel { model ->
            model.begin().join()
            model.edit("Of great value")
            until("it is on disk") { waiting != null }
        }
        // Nobody left the note: the process was gone.
        withModel { model ->
            // What is asked for first does not take its place.
            model.begin().join()
            model.start().join()
            assertEquals("Of great value", read("Of great value"))
            assertEquals("", model.text)
            model.edit("Another")
            model.leave().join()
        }
        assertEquals(listOf("Another", "Of great value"), files())
    }

    @Test
    fun `what arrives does not touch a new note`() = withModel { model ->
        model.begin().join()
        model.edit("Garden")
        until("it is on disk") { waiting != null && model.saved }
        val before = model.note.value!!
        write("Garden", "from another device")
        model.resume().join()
        assertEquals(before, model.note.value)
        assertNull(model.message.value)
        model.edit("Garden\nmine")
        model.leave().join()
        assertEquals("from another device", read("Garden"))
        assertEquals("Garden\nmine", read("Garden 2"))
    }

    @Test
    fun `whoever names a new note decides its name`() = withModel { model ->
        model.begin("work").join()
        model.edit("# Draft\ntext")
        model.rename(model.id!!, folder = false, "work/Plan").join()
        assertEquals("work/Plan", model.id)
        assertEquals("# Plan\ntext", model.text)
        assertEquals(listOf("work/Plan"), files())
        model.begin().join()
        model.rename(model.id!!, folder = false, "Early").join()
        assertEquals("Early", model.id)
        assertEquals("# Early\n\n", read("Early"))
    }

    @Test
    fun `a new note that cannot be saved stays open`() = withModel { model ->
        model.start().join()
        // Its folder cannot be made.
        File(root, "work").writeText("a file")
        model.begin("work").join()
        model.edit("Of value")
        model.leave().join()
        assertEquals("Of value", model.text)
        assertTrue(model.message.value!!.warning)
        assertEquals("Of value", File(root, ".mandua/new/work/new.md").readText())
        File(root, "work").delete()
        model.leave().join()
        assertNull(model.id)
        assertEquals("Of value", read("work/Of value"))
    }

    @Test
    fun `a new note is named when something needs it in the list`() = withModel { model ->
        model.start().join()
        model.begin().join()
        var given: String? = null
        model.whenNamed { given = it }.join()
        assertNull(given)
        assertEquals("There is nothing in this note yet", model.message.value!!.text)
        model.edit("[[Seeds]] to buy")
        model.whenNamed { given = it }.join()
        assertEquals("Seeds to buy", given)
        model.begin().join()
        model.edit("See [[Seeds]]")
        model.follow(Link("Seeds", wiki = true)) { error("It is a note") }.join()
        assertEquals("Seeds", model.id)
        assertEquals("See [[Seeds]]", read("See Seeds"))
    }

    @Test
    fun `what is due is ticked, opened and added`() = withModel { model ->
        val today = java.time.LocalDate.now().toString()
        write("a", "# a\n\n- [ ] Rent due:$today\n- [ ] later\n")
        model.start().join()
        assertEquals(1, model.tasks.value.count)
        val rent = model.tasks.value.rows[1]
        model.tick(1, rent).join()
        assertEquals("# a\n\n- [x] Rent due:$today\n- [ ] later\n", read("a"))
        assertEquals(0, model.tasks.value.count)
        model.undoTask().join()
        model.openTask(rent).join()
        assertEquals("a", model.id)
        assertEquals(read("a").indexOf("\n- [ ] later"), model.note.value!!.at)
        model.leave().join()
        // It stays as it is if it changed meanwhile.
        write("a", "- [ ] Other due:$today\n")
        model.tick(1, rent).join()
        assertEquals("- [ ] Other due:$today\n", read("a"))
        assertNotNull(model.message.value)
        model.addTask("Sweep").join()
        assertTrue(read("Tasks").endsWith("- [ ] Sweep due:$today\n"))
        // Lists are not among the notes.
        assertFalse(model.tree.value.rows.any { it.path == "Tasks" })
        assertEquals(2, model.tasks.value.count)
    }

    @Test
    fun `a reminder is told although another check takes the place of its own`() =
        withModel { model ->
            val now = java.time.LocalDateTime.now()
            // From here on it reminds.
            model.remind()
            val told = mutableListOf<String>()
            model.onRemind = { check -> told += check.show.map { it.title } }
            write(
                "a",
                "- [ ] Rent due:${now.toLocalDate()} at:%02d:%02d".format(now.hour, now.minute),
            )
            coroutineScope {
                val check = launch(start = CoroutineStart.UNDISPATCHED) { model.remind() }
                // The core has answered, and this thread did not hear it yet.
                val state = File(root, ".mandua/reminders")
                while ("Rent" !in state.readText()) Thread.sleep(1)
                check.cancel()
            }
            model.remind()
            assertEquals(listOf("Rent"), told)
        }

    @Test
    fun `the welcome goes away when told, for good`() = withModel { model ->
        model.start().join()
        model.showTasks(Scope("home")).join()
        assertTrue(model.tasks.value.welcome)
        model.startHere().join()
        assertTrue(!model.tasks.value.welcome)
        assertTrue(model.tasks.value.rows.isNotEmpty())
        model.showTasks(Scope("home")).join()
        assertTrue(!model.tasks.value.welcome)
    }

    @Test
    fun `tasks go to lists, which are renamed`() = withModel { model ->
        model.start().join()
        model.showTasks(Scope("home")).join()
        assertTrue(model.tasks.value.welcome)
        model.addTask("Shelf").join()
        assertTrue(!model.tasks.value.welcome)
        assertEquals("Added to Inbox", model.message.value!!.text)
        model.createList("House").join()
        assertEquals("House", model.tasks.value.title)
        model.showTasks(Scope("note", "Tasks")).join()
        val shelf = model.tasks.value.rows.single()
        assertTrue(shelf.files)
        model.file(0, shelf, "House").join()
        assertTrue(read("Tasks/House").endsWith("- [ ] Shelf\n"))
        model.renameList("Tasks/House", "Home").join()
        assertEquals(Scope("note", "Tasks/Home"), model.tasks.value.scope)
        assertEquals("Shelf", model.tasks.value.rows.single().title)
        model.trash("Tasks/Home", folder = false).join()
        assertEquals("today", model.tasks.value.scope.kind)
    }

    @Test
    fun `what is typed without a pause is saved too`() = withModel { model ->
        model.create("a").join()
        var typed = ""
        until("some of it is saved while typing") {
            typed += "x"
            model.edit(typed)
            read("a").startsWith("x")
        }
    }

    @Test
    fun `typing back what was there leaves nothing to save`() = withModel { model ->
        model.create("a").join()
        val before = model.text
        model.edit("x")
        model.edit(before)
        assertTrue(model.saved)
    }

    @Test
    fun `leaving saves first`() = withModel { model ->
        model.create("a").join()
        model.edit("typed")
        model.leave().join()
        assertNull(model.id)
        assertEquals("typed", read("a"))
    }

    @Test
    fun `opening another saves first, and what is typed later is of the other`() =
        withModel { model ->
            write("b", "b")
            model.create("a").join()
            model.edit("typed")
            model.open("b", 1).join()
            assertEquals("typed", read("a"))
            assertEquals("b", model.text)
            assertEquals(1, model.note.value!!.at)
            model.edit("bb")
            model.save().join()
            assertEquals("bb", read("b"))
        }

    @Test
    fun `what is typed while saving is saved too`() = withModel { model ->
        model.create("a").join()
        model.edit("one")
        val saving = model.save()
        kotlinx.coroutines.yield()
        model.edit("two")
        saving.join()
        assertEquals("two", model.text)
        until("it is saved") { model.saved }
        assertEquals("two", read("a"))
    }

    @Test
    fun `a change from elsewhere shows if nothing was typed`() = withModel { model ->
        model.create("a").join()
        val before = model.note.value!!
        write("a", "elsewhere")
        model.resume().join()
        assertEquals("elsewhere", model.text)
        assertTrue(model.note.value!!.loaded > before.loaded)
        assertNull(model.note.value!!.at)
    }

    @Test
    fun `both versions stay if something was typed`() = withModel { model ->
        model.create("a").join()
        model.edit("here")
        write("a", "elsewhere")
        model.resume().join()
        assertEquals("here", model.text)
        model.save().join()
        assertEquals("elsewhere", read("a"))
        val copy = model.id!!
        assertTrue(copy != "a")
        assertEquals("here", read(copy))
        assertTrue(model.message.value!!.lasting)
    }

    @Test
    fun `a note deleted elsewhere goes away`() = withModel { model ->
        model.create("a").join()
        File(root, "a.md").delete()
        model.resume().join()
        assertNull(model.id)
        assertNotNull(model.message.value)
    }

    @Test
    fun `the open note follows its new name`() = withModel { model ->
        write("other", "[[a]]")
        model.create("x/a").join()
        model.edit("typed")
        model.rename("x/a", folder = false, "x/b").join()
        assertEquals("x/b", model.id)
        assertEquals("typed", read("x/b"))
        assertEquals("[[b]]", read("other"))
        model.rename("x", folder = true, "y").join()
        assertEquals("y/b", model.id)
        assertEquals("typed", model.text)
    }

    @Test
    fun `renaming shows the links that changed in the open note`() = withModel { model ->
        write("a", "")
        write("b", "[[a]]")
        model.start().join()
        model.open("b").join()
        model.rename("a", folder = false, "c").join()
        assertEquals("[[c]]", model.text)
    }

    @Test
    fun `trashing closes the open note only if it goes`() = withModel { model ->
        write("b", "")
        model.create("x/a").join()
        model.trash("b", folder = false).join()
        assertEquals("x/a", model.id)
        model.trash("x", folder = true).join()
        assertNull(model.id)
        assertTrue(File(root, ".trash").walk().any { it.name.startsWith("a") })
        val folder = model.message.value!!.undo.single()
        model.beginTrash().join()
        val note = model.trash.value!!.last()
        assertEquals("b", note.title)
        assertEquals("a", model.trashed(folder)!!.text.trim().removePrefix("- "))
        var shown = ""
        model.restore(listOf(folder)) { shown = it }.join()
        assertEquals("x", shown)
        assertEquals("Restored x", model.message.value!!.text)
        assertEquals(2, model.trash.value!!.size)
        assertTrue(File(root, "x/a.md").exists())
        model.restore(listOf(folder)) { shown = "nothing" }.join()
        assertEquals("x", shown)
        assertEquals("It is no longer in the trash", model.message.value!!.text)
        model.keepTrash(7) { assertTrue(it.notice.startsWith("1 thing")) }.join()
        assertEquals("7 days left", model.trash.value!!.last().`when`)
        model.erase(listOf(note.id)).join()
        assertEquals(emptyList<Any>(), model.trash.value)
        assertFalse(File(root, "b.md").exists())
    }

    @Test
    fun `what fails is told and changes nothing`() = withModel { model ->
        model.create("a").join()
        model.create("a").join()
        assertTrue(model.message.value!!.warning)
        assertEquals("a", model.id)
        model.told(model.message.value!!)
        assertNull(model.message.value)
    }

    @Test
    fun `a failure is told once, and again to whoever asks`() = withModel { model ->
        model.create("a").join()
        root.setWritable(false, false)
        try {
            model.edit("typed")
            model.save().join()
            val first = model.message.value!!
            assertTrue(first.warning)
            assertTrue(first.text.startsWith("a is not saved: its folder"))
            // It is on the screen, so leaving does not tell it again.
            model.leave().join()
            assertSame(first, model.message.value)
            assertEquals("a", model.id)
            // Once it is gone, leaving says why the note stays open.
            model.told(first)
            assertNull(model.message.value)
            model.leave().join()
            assertTrue(model.message.value!!.text.startsWith("a is not saved: its folder"))
            assertEquals("a", model.id)
        } finally {
            root.setWritable(true, false)
        }
        model.leave().join()
        assertNull(model.id)
        // And a failure after that is told again.
        root.setWritable(false, false)
        try {
            model.open("a").join()
            model.edit("more")
            model.save().join()
            assertTrue(model.message.value!!.text.startsWith("a is not saved: its folder"))
        } finally {
            root.setWritable(true, false)
        }
    }

    @Test
    fun `folders fold and are revealed`() = withModel { model ->
        write("x/y/a", "")
        model.start().join()
        assertEquals(3, model.tree.value.rows.size)
        model.fold("x").join()
        assertEquals(1, model.tree.value.rows.size)
        model.reveal("x/y/a").join()
        assertEquals(3, model.tree.value.rows.size)
        model.createFolder("z").join()
        assertEquals(4, model.tree.value.rows.size)
    }

    @Test
    fun `finding sees what was just typed`() = withModel { model ->
        model.create("a").join()
        model.edit("a word about guarani")
        model.find("guarani", fresh = true)
        until("it is found") { model.found.value.notes.any { it.id == "a" && it.byText } }
        assertFalse(model.found.value.exists)
    }

    @Test
    fun `links are followed`() = withModel { model ->
        write("a", "")
        write("b", "one\ntwo\nthree")
        model.open("a").join()
        model.follow(Link("b.md", wiki = false)) { error("It is a note") }.join()
        assertEquals("b", model.id)
        model.follow(Link("new one", wiki = true)) { error("It is a note") }.join()
        assertEquals("new one", model.id)
        // It is taken back as long as nothing was written in it.
        val made = model.message.value!!.made!!
        assertEquals("new one" to "b", made)
        model.unmake(made.first, made.second).join()
        assertEquals("b", model.id)
        assertFalse(File(root, "new one.md").exists())
        model.open("a").join()
        model.edit("[[b]] [[new one]]")
        model.save().join()
        until("the link is told apart") { model.missing.value == setOf("new one") }
        var address: String? = null
        model.follow(Link("https://example.org", wiki = false)) { address = it.address }.join()
        assertEquals("https://example.org", address)
        model.openLine("b", 3).join()
        assertEquals("one\ntwo\n".length, model.note.value!!.at)
        write("c", "# Á\n\n## Qué\n")
        model.follow(Link("c#que", wiki = true)) { error("It is a note") }.join()
        assertEquals("# Á\n\n".length, model.note.value!!.at)
        model.follow(Link("#a", wiki = false)) { error("It is a note") }.join()
        assertEquals(0, model.note.value!!.at)
        model.follow(Link("c.md#qu%C3%A9", wiki = false)) { error("It is a note") }.join()
        assertEquals("# Á\n\n".length, model.note.value!!.at)
    }

    @Test
    fun `settings change the colours and the backlinks`() = withModel { model ->
        write("a", "")
        write("b", "[[a]]")
        model.open("a").join()
        assertTrue(model.backlinks.value.isEmpty())
        val dark = model.colours.value
        model.set { copy(theme = "light", backlinks = true) }.join()
        assertTrue(model.colours.value != dark)
        assertEquals("b", model.backlinks.value.single().id)
    }

    @Test
    fun `synchronizing without a server offers to connect`() = withModel { model ->
        var offered = false
        model.synchronize { offered = true }.join()
        assertTrue(offered)
        model.beginSetup().join()
        assertEquals("server", model.setup.value!!.step)
        model.continueSetup { join("not a code") }.join()
        until("it is refused") { model.setup.value!!.error.isNotEmpty() }
        model.endSetup().join()
        assertNull(model.setup.value)
    }
}
