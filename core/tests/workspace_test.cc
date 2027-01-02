#include "mandua/workspace.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/text.h"
#include "mandua/trash.h"

#include "test_directory.h"

TEST_CASE("every change made through the workspace is announced") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  int changes = 0;
  workspace.OnChange([&] {
    ++changes;
  });
  workspace.Create("a");
  workspace.Save("a", "# a\n\n", "text");
  workspace.Rename("a", "b");
  workspace.Trash("b");
  REQUIRE(changes == 4);
  REQUIRE_FALSE(workspace.Read("b"));
  REQUIRE_FALSE(workspace.Trash("b"));
  REQUIRE(changes == 4);
}

TEST_CASE("notes are created from names and never overwritten") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  REQUIRE(workspace.Create("  Lists / Shopping List! ") ==
          "Lists/Shopping List!");
  REQUIRE(workspace.Read("Lists/Shopping List!") == "# Shopping List!\n\n");
  REQUIRE_THROWS_AS(workspace.Create("Lists/Shopping List!"),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Create("  "), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Create("Lists/ "), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Create("../x"), std::invalid_argument);
}

TEST_CASE("folders are listed before notes at every level") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  for (const auto* name : {"a", "b/z", "b/c/d", "b-side", "c/e"}) {
    workspace.Create(name);
  }
  REQUIRE(workspace.Notes() ==
          std::vector<std::string>{"b/c/d", "b/z", "c/e", "a", "b-side"});
}

TEST_CASE("names are listed without regard to case or accents") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  for (const auto* name :
       {"zebra", "Banana", "ápice", "apple", "Zoo/x", "Ideas"}) {
    workspace.Create(name);
  }
  REQUIRE(workspace.Notes() == std::vector<std::string>{"Zoo/x", "ápice",
                                                        "apple", "Banana",
                                                        "Ideas", "zebra"});
#ifdef _WIN32
  // They are the same name there.
  CHECK_THROWS_AS(workspace.Create("banana"), std::invalid_argument);
#else
  for (const auto* name : {"banana", "árbol/y", "Árbol/b"}) {
    workspace.Create(name);
  }
  REQUIRE(workspace.Notes() ==
          std::vector<std::string>{"Árbol/b", "árbol/y", "Zoo/x", "ápice",
                                   "apple", "Banana", "banana", "Ideas",
                                   "zebra"});
#endif
}

TEST_CASE("saving preserves changes made elsewhere as a conflict copy") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const auto id = workspace.Create("a");
  const auto original = *workspace.Read(id);
  std::ofstream(temporary.Path() / "a.md") << "external";
  const auto first = workspace.Save(id, original, "mine");
  REQUIRE(first.conflict);
  REQUIRE(first.id == "a-conflict");
  REQUIRE(workspace.Read(id) == "external");
  REQUIRE(workspace.Read(first.id) == "mine");
  REQUIRE(workspace.Save(id, original, "other").id == "a-conflict-2");
  const auto clean = workspace.Save(id, "external", "updated");
  REQUIRE_FALSE(clean.conflict);
  REQUIRE(workspace.Read(id) == "updated");
}

TEST_CASE("renaming moves a note without replacing another") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  workspace.Create("b");
  REQUIRE(workspace.Rename("a", " work / Plan ") == "work/Plan");
  REQUIRE(workspace.Read("work/Plan") == "# Plan\n\n");
  REQUIRE_FALSE(workspace.Read("a"));
  REQUIRE(workspace.Rename("work/Plan", "work/Plan") == "work/Plan");
  REQUIRE_THROWS_AS(workspace.Rename("b", "work/Plan"), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Rename("b", "../x"), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Rename("a", "c"), std::invalid_argument);
  REQUIRE(workspace.Read("b") == "# b\n\n");
}

TEST_CASE("trashing never overwrites earlier trashed notes") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  for (int i = 0; i < 2; ++i) {
    workspace.Create("a");
    REQUIRE(workspace.Trash("a"));
  }
  REQUIRE_FALSE(workspace.Trash("a"));
  REQUIRE(workspace.Notes().empty());
  workspace.Create("folder/a");
  REQUIRE(workspace.Trash("folder/a"));
  const auto trash = mandua::ListTrash(temporary.Path());
  REQUIRE(trash.size() == 3);
  CHECK(trash[0].path == "folder/a.md");
  CHECK(trash[1].path == "a.md");
  CHECK(trash[2].path == "a.md");
}

TEST_CASE("queries match identifiers and word prefixes in text") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("groceries");
  workspace.Create("work");
  workspace.Save("work", "# work\n\n", "Quarterly planning");
  REQUIRE(workspace.Notes("GROC") == std::vector<std::string>{"groceries"});
  REQUIRE(workspace.Notes("quarterly plan") ==
          std::vector<std::string>{"work"});
  REQUIRE(workspace.Notes("!!! \"").empty());
  REQUIRE(workspace.Notes().size() == 2);
}

TEST_CASE("queries find words in any order, whatever their accents") {
  using Ids = std::vector<std::string>;
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("Árbol genealógico");
  workspace.Save("Árbol genealógico", "# Árbol genealógico\n\n", "Familia");
  workspace.Create("Old map of the road");
  workspace.Create("trips/Salta");
  workspace.Save("trips/Salta", "# Salta\n\n", "Un PEQUEÑO camión en la ruta");
  for (const char* query : {"arbol", "árbol", "ÁRBOL", "GENEALOGICO arb",
                            "familia árbol", " árbol  - "}) {
    CAPTURE(query);
    CHECK(workspace.Notes(query) == Ids{"Árbol genealógico"});
  }
  CHECK(workspace.Notes("map road") == Ids{"Old map of the road"});
  CHECK(workspace.Notes("road ma") == Ids{"Old map of the road"});
  // One word in the name, others in the text or in the folder.
  CHECK(workspace.Notes("camion salta") == Ids{"trips/Salta"});
  CHECK(workspace.Notes("pequeno trips") == Ids{"trips/Salta"});
  CHECK(workspace.Notes("ruta road").empty());
  // In the text, only from the start of a word.
  CHECK(workspace.Notes("amion").empty());
}

TEST_CASE("a query among five thousand notes comes at once", "[time]") {
  TemporaryDirectory temporary;
  for (int i = 0; i < 5000; ++i) {
    std::ofstream(temporary.Path() / ("Note " + std::to_string(i) + ".md"))
        << "Some words about árboles and roads, number " << i << '\n';
  }
  mandua::Workspace workspace(temporary.Path());
  static_cast<void>(workspace.Notes("a"));
  for (const char* query : {"a", "arbol road", "note so"}) {
    std::chrono::duration<double, std::milli> best{1e9};
    for (int i = 0; i < 5; ++i) {
      const auto start = std::chrono::steady_clock::now();
      CHECK(workspace.Notes(query).size() == 5000);
      best = std::min<std::chrono::duration<double, std::milli>>(
          best, std::chrono::steady_clock::now() - start);
    }
    CAPTURE(query);
    CHECK(best.count() < 50);
  }
}

TEST_CASE("empty folders are listed with the notes") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const auto& root = temporary.Path();
  workspace.Create("b/note");
  REQUIRE(workspace.CreateFolder(" b / c ") == "b/c");
  REQUIRE(workspace.CreateFolder("a/x/y") == "a/x/y");
  REQUIRE(workspace.CreateFolder("z") == "z");
  std::filesystem::create_directories(root / ".hidden/inside");
  std::filesystem::create_directories(root / "assets");
  std::ofstream(root / "assets/picture.png") << "x";
  std::ofstream(root / "z/.keep") << "x";
  REQUIRE(workspace.EmptyFolders() ==
          std::vector<std::string>{"a/x/y", "b/c", "z"});
  REQUIRE(workspace.Tree() ==
          std::vector<std::string>{"a/x/y/", "b/c/", "b/note", "z/"});
  REQUIRE(workspace.Notes() == std::vector<std::string>{"b/note"});
}

TEST_CASE("folders are neither replaced nor created outside the notes") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a/note");
  for (const auto* name : {"a", "", "a/", "../x", ".git", "a//b"}) {
    REQUIRE_THROWS_AS(workspace.CreateFolder(name), std::invalid_argument);
  }
  std::filesystem::create_directory_symlink("/tmp", temporary.Path() / "link");
  REQUIRE_THROWS(workspace.CreateFolder("link/x"));
  REQUIRE_THROWS(workspace.RemoveFolder("link"));
}

TEST_CASE("only empty folders are removed") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a/note");
  workspace.CreateFolder("a/b/c");
  REQUIRE_THROWS_AS(workspace.RemoveFolder("a"), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.RemoveFolder("a/b"), std::invalid_argument);
  REQUIRE_THROWS(workspace.RemoveFolder("a/note.md"));
  REQUIRE_THROWS_AS(workspace.RemoveFolder("missing"), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.RemoveFolder(""), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.RemoveFolder(".."), std::invalid_argument);
  workspace.RemoveFolder("a/b/c");
  workspace.RemoveFolder("a/b");
  REQUIRE(workspace.EmptyFolders().empty());
  REQUIRE(workspace.Read("a/note"));
}

TEST_CASE("moving a folder takes everything and keeps links working") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const auto& root = temporary.Path();
  const auto write = [&](const std::string& id, const std::string& text) {
    workspace.Save(id, "", text);
  };
  write("a/Plan", "[[a/deep/Other]] [[Home]] ![x](../assets/x.png)");
  write("a/deep/Other", "[[Plan]] [near](../Plan.md)");
  write("Home", "[[a/Plan#Top|label]] [[Other]] [[ab/Note]]");
  write("ab/Note", "[[Plan]]");
  std::ofstream(root / "a/data.csv") << "1";
  std::filesystem::create_directories(root / "a/empty");
  int changes = 0;
  workspace.OnChange([&] {
    ++changes;
  });

  const auto move = workspace.RenameFolder("a", " work / b ");
  REQUIRE(move.path == "work/b");
  REQUIRE(move.notes == std::vector<std::pair<std::string, std::string>>{
                            {"a/Plan", "work/b/Plan"},
                            {"a/deep/Other", "work/b/deep/Other"}});
  REQUIRE(move.relinked == std::vector<std::string>{"Home"});
  REQUIRE(changes == 1);
  REQUIRE(workspace.Read("work/b/Plan") ==
          "[[work/b/deep/Other]] [[Home]] ![x](../../assets/x.png)");
  REQUIRE(workspace.Read("work/b/deep/Other") == "[[Plan]] [near](../Plan.md)");
  REQUIRE(workspace.Read("Home") ==
          "[[work/b/Plan#Top|label]] [[Other]] [[ab/Note]]");
  REQUIRE(workspace.Read("ab/Note") == "[[Plan]]");
  REQUIRE(std::filesystem::exists(root / "work/b/data.csv"));
  REQUIRE(std::filesystem::exists(root / "work/b/empty"));
  REQUIRE_FALSE(std::filesystem::exists(root / "a"));

  REQUIRE(workspace.RenameFolder("work/b", "work/b").notes.empty());
  REQUIRE(changes == 1);
}

TEST_CASE("folders are not moved over others, into themselves or away") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a/x");
  workspace.Create("b/y");
  workspace.Create("assets/note");
  workspace.CreateFolder("c");
  for (const auto* name : {"b", "c", "a/z", "", "../a", ".a", "assets"}) {
    REQUIRE_THROWS_AS(workspace.RenameFolder("a", name), std::invalid_argument);
  }
  for (const auto* id : {"missing", "assets", "", ".trash"}) {
    REQUIRE_THROWS_AS(workspace.RenameFolder(id, "d"), std::invalid_argument);
    REQUIRE_THROWS_AS(workspace.TrashFolder(id), std::invalid_argument);
  }
  REQUIRE(workspace.Notes() ==
          std::vector<std::string>{"a/x", "assets/note", "b/y"});
}

TEST_CASE("trashed folders keep their structure and never collide") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const auto& root = temporary.Path();
  workspace.Create("work/a/x");
  workspace.TrashFolder("work/a");
  workspace.Create("work/a/x");
  const auto id = workspace.TrashFolder("work/a");
  REQUIRE(mandua::ListTrash(root).size() == 2);
  REQUIRE(std::filesystem::exists(root / ".trash" / id / "files/work/a/x.md"));
  REQUIRE(workspace.Notes().empty());
  REQUIRE(workspace.EmptyFolders() == std::vector<std::string>{"work"});
}

TEST_CASE("a note is copied beside itself, byte for byte") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("f/a");
  workspace.Save("f/a", *workspace.Read("f/a"), "x\r\n\xff");
  CHECK(workspace.Duplicate("f/a") == "f/a copy");
  CHECK(workspace.Duplicate("f/a") == "f/a copy 2");
  CHECK(workspace.Read("f/a copy 2") == "x\r\n\xff");
  CHECK_THROWS_AS(workspace.Duplicate("none"), std::invalid_argument);
}

TEST_CASE("what was trashed comes back where it was, the latest first") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  mandua::Workspace workspace(root);
  CHECK_FALSE(workspace.RestoreLast());
  workspace.Create("a");
  workspace.Create("work/old/x");
  workspace.Create("links");
  workspace.Save("links", "# links\n\n", "[[x]]");
  workspace.Trash("a");
  workspace.TrashFolder("work/old");
  // The folder around it goes too.
  workspace.RemoveFolder("work");
  int changes = 0;
  workspace.OnChange([&] {
    ++changes;
  });
  auto restored = workspace.RestoreLast();
  REQUIRE(restored);
  CHECK(restored->path == "work/old");
  CHECK(restored->folder);
  CHECK(workspace.Read("work/old/x"));
  CHECK(workspace.Links("links")[0].id == "work/old/x");
  // Another program would find the rest.
  restored = mandua::Workspace(root).RestoreLast();
  REQUIRE(restored);
  CHECK(restored->path == "a");
  CHECK_FALSE(restored->folder);
  CHECK(workspace.Read("a") == "# a\n\n");
  CHECK(changes == 1);
  CHECK_FALSE(workspace.RestoreLast());
  CHECK(changes == 1);
}

TEST_CASE("notes go to the trash together or not at all") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  for (const auto* name : {"a", "work/b", "c"}) workspace.Create(name);
  // The last one is no note, which is known only on coming to it.
  CHECK_THROWS(workspace.TrashNotes({"a", "work/b", "../c"}));
  CHECK(workspace.Notes().size() == 3);
  const auto gone = workspace.TrashNotes({"a", "absent", "work/b"});
  CHECK(gone.size() == 2);
  CHECK(workspace.Notes() == std::vector<std::string>{"c"});
}

TEST_CASE("restoring replaces nothing and skips what is gone") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  mandua::Workspace workspace(root);
  std::vector<std::string> deletions;
  for (const auto* body : {"first", "second", "third"}) {
    const auto id = workspace.Create("a");
    workspace.Save(id, "# a\n\n", body);
    deletions.push_back(*workspace.Trash(id));
  }
  workspace.Create("a");
  std::filesystem::remove_all(root / ".trash" / deletions[1]);
  CHECK(workspace.RestoreLast()->path == "a-2");
  CHECK(workspace.Read("a-2") == "third");
  CHECK(workspace.RestoreLast()->path == "a-3");
  CHECK(workspace.Read("a-3") == "first");
  CHECK(workspace.Read("a") == "# a\n\n");
  CHECK_FALSE(workspace.RestoreLast());
}

TEST_CASE("a damaged record of the trash moves nothing outside") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  mandua::Workspace workspace(root);
  std::filesystem::create_directories(root / ".trash");
  std::filesystem::create_directories(root / ".mandua");
  std::ofstream(root / ".trash/a.md") << "kept";
  std::ofstream(root / ".mandua/trashed")
      << "a.md\t../out.md\n../a.md\tb.md\na.md\t.hidden.md\nnonsense\n"
         "a.md\tb.txt\na.md\tc/\na.md\tkept.md\n";
  CHECK(workspace.RestoreLast()->path == "kept");
  CHECK(workspace.Notes() == std::vector<std::string>{"kept"});
}

TEST_CASE("the beginning of a line is found by its number") {
  CHECK(mandua::StartOfLine("a\nbc\nd", 1) == 0);
  CHECK(mandua::StartOfLine("a\nbc\nd", 2) == 2);
  CHECK(mandua::StartOfLine("a\nbc\nd", 3) == 5);
  CHECK(mandua::StartOfLine("a\nbc\nd", 9) == 5);
  CHECK(mandua::StartOfLine("", 3) == 0);
}

TEST_CASE("renaming a note changes the title that has its old name") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const auto renamed = [&](const std::string& text, const std::string& name) {
    const auto id = workspace.Create("Trip plan");
    workspace.Save(id, workspace.Read(id).value(), text);
    const auto now = workspace.Rename(id, name);
    auto after = workspace.Read(now).value();
    workspace.Trash(now);
    return after;
  };
  CHECK(renamed("# Trip plan\n\ntext\n", "Holidays") == "# Holidays\n\ntext\n");
  CHECK(renamed("\n#  Trip plan \r\ntext\r\n", "work/Holidays") ==
        "\n#  Holidays \r\ntext\r\n");
  CHECK(renamed("# Trip plan", "Holidays") == "# Holidays");
  // The name is the same, in another folder.
  CHECK(renamed("# Trip plan\n", "work/Trip plan") == "# Trip plan\n");
  // Whatever somebody wrote stays.
  for (const std::string text :
       {"# Trip plan of ours\n", "# trip plan\n", "## Trip plan\n",
        "Trip plan\n", "text\n\n# Trip plan\n", "#Trip plan\n", ""}) {
    CAPTURE(text);
    CHECK(renamed(text, "Holidays") == text);
  }
}

TEST_CASE("a cursor stays at its text when the text around it changes") {
  using mandua::KeepPlace;
  // After what changed, at the end, before it, and in it.
  CHECK(KeepPlace("# Plan\nabc", "# Holidays\nabc", 8) == 12);
  CHECK(KeepPlace("# Plan\nabc", "# Holidays\nabc", 10) == 14);
  CHECK(KeepPlace("# Plan\nabc", "# Holidays\nabc", 1) == 1);
  CHECK(KeepPlace("# Plan", "# A", 5) <= 3);
  CHECK(KeepPlace("same", "same", 2) == 2);
  // Never in the middle of a letter.
  CHECK(KeepPlace("\xc3\xa1", "\xc3\xa9", 1) == 0);
}

namespace {

// Every file in the folder that has notes without a name.
std::vector<std::string> Unnamed(const std::filesystem::path& root) {
  std::vector<std::string> files;
  if (!std::filesystem::exists(root / ".mandua/new")) return files;
  for (const auto& entry :
       std::filesystem::recursive_directory_iterator(root / ".mandua/new")) {
    if (!entry.is_regular_file()) continue;
    std::ifstream file(entry.path(), std::ios::binary);
    files.emplace_back(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
  }
  return files;
}

using Ids = std::vector<std::string>;
using Naming = mandua::Workspace::Naming;

}  // namespace

TEST_CASE("a new note is on disk before it has a name") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  int changes = 0;
  workspace.OnChange([&] {
    ++changes;
  });
  CHECK_FALSE(workspace.SaveNew("", "Shop", Naming::kWhenFinished));
  CHECK(Unnamed(temporary.Path()) == Ids{"Shop"});
  // Others do not hear of it.
  CHECK(workspace.Notes().empty());
  CHECK(workspace.Tree().empty());
  CHECK(changes == 0);
  CHECK(workspace.SaveNew("", "Shopping\nbread", Naming::kWhenFinished) ==
        "Shopping");
  CHECK(workspace.Read("Shopping") == "Shopping\nbread");
  CHECK(Unnamed(temporary.Path()).empty());
  CHECK(changes == 1);
}

TEST_CASE("leaving a new note names it as it is, and an empty one is none") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  CHECK(workspace.SaveNew("a/b", "Shop", Naming::kNow) == "a/b/Shop");
  CHECK(workspace.Read("a/b/Shop") == "Shop");
  CHECK_FALSE(workspace.SaveNew("", "Typed", Naming::kWhenFinished));
  CHECK_FALSE(workspace.SaveNew("", " \n ", Naming::kNow));
  CHECK(Unnamed(temporary.Path()).empty());
  CHECK(workspace.Notes() == Ids{"a/b/Shop"});
  // Marks are not nothing.
  CHECK(workspace.SaveNew("", "- [ ] ", Naming::kNow) == "New Note");
  CHECK(workspace.Read("New Note") == "- [ ] ");
}

TEST_CASE("a new note never takes the place of another") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("shopping");
  const auto before = workspace.Read("shopping");
  CHECK(workspace.SaveNew("", "Shopping", Naming::kNow) == "Shopping 2");
  CHECK(workspace.SaveNew("", "Shopping", Naming::kNow) == "Shopping 3");
  CHECK(workspace.SaveNew("a", "Shopping", Naming::kNow) == "a/Shopping");
  CHECK(workspace.Read("shopping") == before);
  // That one is the Inbox.
  CHECK(workspace.SaveNew("", "Tasks", Naming::kNow) == "Tasks 2");
}

TEST_CASE("what was left without a name becomes a note") {
  TemporaryDirectory temporary;
  {
    mandua::Workspace workspace(temporary.Path());
    CHECK(workspace.NameLeftNew().empty());
    workspace.SaveNew("", "Half a li", Naming::kWhenFinished);
    workspace.SaveNew("work", "Other", Naming::kWhenFinished);
  }
  mandua::Workspace workspace(temporary.Path());
  CHECK(workspace.NameLeftNew() == Ids{"Half a li", "work/Other"});
  CHECK(workspace.Read("Half a li") == "Half a li");
  CHECK(workspace.Read("work/Other") == "Other");
  CHECK(workspace.NameLeftNew().empty());
}

TEST_CASE("a new note that cannot go to its place stays where it was") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  std::ofstream(temporary.Path() / "work") << "a file";
  CHECK_THROWS(workspace.SaveNew("work", "Of value", Naming::kNow));
  CHECK(Unnamed(temporary.Path()) == Ids{"Of value"});
  CHECK_THROWS(workspace.NameLeftNew());
  CHECK(Unnamed(temporary.Path()) == Ids{"Of value"});
  std::filesystem::remove(temporary.Path() / "work");
  CHECK(workspace.NameLeftNew() == Ids{"work/Of value"});
}
