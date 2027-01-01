package app.mandua

import app.mandua.core.tr

/**
 * What the app can do, by the titles of `mandua/commands.h`. A test compares them with those that a
 * phone should have there.
 */
enum class Command(val english: String) {
    NewNote("New Note"),
    NewFolder("New Folder"),
    NewTask("New Task..."),
    NewList("New List..."),
    Rename("Rename Note"),
    MoveToFolder("Move to Folder..."),
    Duplicate("Duplicate Note"),
    OtherVersion("See the Other Version"),
    KeepVersion("Keep This Version..."),
    ExportPdf("Export to PDF..."),
    SaveCopy("Save a Copy..."),
    BringBackCopy("Bring Back a Copy..."),
    Trash("Move to Trash"),
    TrashView("Trash"),
    Sync("Sync Now"),
    ConnectComputer("Connect to My Computer..."),
    SetUpSync("Connect an Always-On Device..."),
    AddDevice("Add Another Device..."),
    Devices("Devices..."),
    Undo("Undo"),
    Redo("Redo"),
    InsertFile("Insert File..."),
    Find("Find in Note"),
    Replace("Replace in Note..."),
    Search("Search All Notes"),
    Text("Text"),
    Title("Title"),
    Subtitle("Subtitle"),
    Section("Section"),
    Bold("Bold"),
    Italic("Italic"),
    Code("Code"),
    Link("Link"),
    Bullets("Bulleted List"),
    Numbers("Numbered List"),
    Tasks("Checklist"),
    Indent("Indent"),
    Outdent("Outdent"),
    SetDate("Set Date..."),
    FileTask("Move Task to List..."),
    DeleteTask("Delete Task"),
    Quote("Quote"),
    Table("Table..."),
    Preview("Toggle Preview"),
    Diagrams("Show Diagrams"),
    ToggleSidebar("Toggle Sidebar"),
    CollapseAll("Collapse All Folders"),
    SortNotes("Sort Notes..."),
    Backlinks("Toggle Backlinks"),
    LivePreview("Toggle Live Preview"),
    FormatBar("Toggle Formatting Bar"),
    Theme("Toggle Light Theme"),
    Settings("Settings"),
    QuickOpen("Quick Open"),
    Home("Home"),
    Notes("Notes"),
    TaskLists("Tasks"),
    FollowLink("Follow Link"),
    Reveal("Reveal Note in Sidebar"),
    About("About Mandu'a");

    /** Its name in menus. */
    val title
        get() = tr(english)
}
