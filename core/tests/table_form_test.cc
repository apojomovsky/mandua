#include "mandua/table_form.h"

#include <chrono>
#include <random>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/markdown.h"
#include "mandua/merge.h"
#include "mandua/table.h"
#include "mandua/text.h"

namespace {

using mandua::TableForm;
using mandua::markdown::Side;
using Place = TableForm::Place;

std::string Apply(const std::string& note, const TableForm::Saved& saved) {
  std::string after = note;
  after.replace(saved.edit.begin, saved.edit.end - saved.edit.begin,
                saved.edit.text);
  CHECK(saved.edit.selection_begin <= after.size());
  return after;
}

std::string Save(const TableForm& form, const std::string& note,
                 std::size_t cursor = 0, Place place = Place::kThere) {
  const auto saved = form.Save(note, cursor);
  if (!saved) return note;
  CHECK(saved->place == place);
  return Apply(note, *saved);
}

// The same, with `^` where the cursor goes.
std::string SaveWithCursor(const TableForm& form, const std::string& note,
                           std::size_t cursor = 0) {
  const auto saved = form.Save(note, cursor);
  REQUIRE(saved);
  return Apply(note, *saved).insert(saved->edit.selection_begin, "^");
}

TableForm Open(const std::string& note, const std::string& at) {
  auto form = TableForm::Open(note, note.find(at));
  REQUIRE(form);
  return *form;
}

TableForm Days() {
  TableForm form;
  for (const char* text : {"Day", "Where", "Cost", "Monday", "Old harbour"}) {
    form.Write(text);
    form.Next();
  }
  form.Write("120");
  form.SetSide(Side::kRight);
  return form;
}

const std::string kDays =
    "| Day    | Where       | Cost |\n"
    "| ------ | ----------- | ---: |\n"
    "| Monday | Old harbour |  120 |";
const std::string kPlain = "|a|b|\n|--|:--|\n|1|2|\n| 3 |4\n";

}  // namespace

TEST_CASE("a new table is written aligned") {
  TableForm form = Days();
  CHECK(form.IsNew());
  CHECK(form.Size() == "3 columns, 1 row");
  CHECK(Save(form, "") == kDays + "\n\n");
  // The rows that a key added are written only with something in them.
  form.Next();
  CHECK(form.Rows() == 3);
  CHECK(form.Current() == TableForm::Spot{2, 0});
  CHECK(Save(form, "") == kDays + "\n\n");
  CHECK_FALSE(form.Below());
  // Those asked for are always written.
  form.AddRow();
  CHECK(Save(form, "") == kDays + "\n|        |             |      |\n\n");
  CHECK(form.Alone() == kDays + "\n|        |             |      |\n");
  CHECK_FALSE(TableForm().Changed());
  CHECK_FALSE(TableForm().Save("x", 0));
}

TEST_CASE("a new table goes below what has the cursor") {
  TableForm form;
  form.Write("N");
  form.DeleteColumn();
  form.DeleteColumn();
  form.Write("N");
  form.Below();
  form.Write("x");
  const std::string table = "| N   |\n| --- |\n| x   |";
  CHECK(SaveWithCursor(form, "one\ntwo\n\nthree\n", 1) ==
        "one\ntwo\n\n" + table + "\n\n^three\n");
  CHECK(SaveWithCursor(form, "one\n\nthree\n", 4) ==
        "one\n\n" + table + "\n\n^three\n");
  CHECK(SaveWithCursor(form, "one\n\n\n\nthree", 5) ==
        "one\n\n" + table + "\n\n^three");
  CHECK(SaveWithCursor(form, "one", 3) == "one\n\n" + table + "\n\n^");
  CHECK(SaveWithCursor(form, "one\n", 4) == "one\n\n" + table + "\n\n^");
  CHECK(SaveWithCursor(form, "```\na\n\nb\n```\nx", 5) ==
        "```\na\n\nb\n```\n\n" + table + "\n\n^x");
  CHECK(SaveWithCursor(form, "> a\n> b\n\nx", 1) ==
        "> a\n> b\n\n" + table + "\n\n^x");
  // In an item it belongs to it.
  CHECK(SaveWithCursor(form, "- a\n- b\n", 2) ==
        "- a\n\n  | N   |\n  | --- |\n  | x   |\n\n^- b\n");
  CHECK(SaveWithCursor(form, "10. a\n\n    b\n", 12) ==
        "10. a\n\n    b\n\n    | N   |\n    | --- |\n    | x   |\n\n^");
  // The line ends are those of the note.
  CHECK(Save(form, "one\r\n\r\ntwo\r\n") ==
        "one\r\n\r\n| N   |\r\n| --- |\r\n| x   |\r\n\r\ntwo\r\n");
  // What was written is a table in all of them.
  for (const std::string note :
       {"one\ntwo", "- a\n- b", "- a\n  1. b\n     c\n- d", "```\nx", "# T\nx",
        "| a |\n| - |\nx\n\ny", "~~~\na\n~~~", "* [ ] t\n\n  more\n"}) {
    for (std::size_t at = 0; at <= note.size(); ++at) {
      const auto after = Save(form, note, at);
      INFO(after);
      const auto count = [](const std::string& text) {
        return mandua::markdown::TablesIn(mandua::markdown::Parse(text)).size();
      };
      CHECK(count(after) == count(note) + (note == "```\nx" ? 0 : 1));
    }
  }
}

TEST_CASE("opening a table and closing it changes nothing") {
  for (const std::string& note : {kPlain, kDays, "x\n\n" + kDays + "\n\ny"}) {
    auto form = TableForm::Open(note, note.find('|'));
    REQUIRE(form);
    CHECK_FALSE(form->Changed());
    CHECK_FALSE(form->Save(note, 0));
    // Writing something and taking it back is the same.
    const std::string before = form->Cell(form->Current());
    form->Write("other");
    CHECK(form->Changed());
    form->Write(before);
    CHECK_FALSE(form->Changed());
  }
  CHECK_FALSE(TableForm::Open("no table", 2));
  CHECK_FALSE(TableForm::Open("> | a |\n> | - |\n> | b |\n", 14));
  CHECK_FALSE(TableForm::Open(kDays + "\n\nafter", kDays.size() + 4));
}

TEST_CASE("the form opens at a cell") {
  CHECK(Open(kDays, "Where").Current() == TableForm::Spot{0, 1});
  CHECK(Open(kDays, "120").Current() == TableForm::Spot{1, 2});
  CHECK(Open(kDays, "---:").Current() == TableForm::Spot{0, 0});
  CHECK(Open("- | a | b |\n  |---|---|\n  | c | d |\n", "d").Current() ==
        TableForm::Spot{1, 1});
  CHECK(Open("- | a | b |\n  |---|---|\n  | c | d |\n", "a").Current() ==
        TableForm::Spot{0, 0});
}

TEST_CASE("only the rows that changed are written again") {
  TableForm form = Open(kPlain, "4");
  form.Write("five");
  CHECK(SaveWithCursor(form, kPlain) ==
        "|a|b|\n|--|:--|\n|1|2|\n| 3 | ^five |\n");
  form.AddRow(true);
  form.Write("|");
  CHECK(Save(form, kPlain) ==
        "|a|b|\n|--|:--|\n|1|2|\n|  | \\| |\n| 3 | five |\n");
  form.Undo();
  form.Undo();
  form.MoveRow(-1);
  CHECK(Save(form, kPlain) == "|a|b|\n|--|:--|\n| 3 | five |\n|1|2|\n");
  form.DeleteRow();
  CHECK(Save(form, kPlain) == "|a|b|\n|--|:--|\n|1|2|\n");
  form = Open(kPlain, "2");
  form.SetSide(Side::kCentre);
  CHECK(Save(form, kPlain) == "|a|b|\n| --- | :-: |\n|1|2|\n| 3 |4\n");
  // The cursor stays where it was, unless it was in the table.
  const std::string around = "x\n\n" + kPlain + "\nabc";
  form = Open(around, "2");
  form.Write("22");
  CHECK(SaveWithCursor(form, around, 1).starts_with("x^\n"));
  CHECK(SaveWithCursor(form, around, around.size() - 1).ends_with("ab^c"));
  // Inside of a list, and with other line ends.
  const std::string item = "- | a | b |\r\n  |---|---|\r\n  | c | d |\r\n";
  form = Open(item, "d");
  form.Write("e");
  CHECK(Save(form, item) == "- | a | b |\r\n  |---|---|\r\n  | c | e |\r\n");
  form.AddRow();
  form.Write("f");
  CHECK(Save(form, item) ==
        "- | a | b |\r\n  |---|---|\r\n  | c | e |\r\n  |  | f |\r\n");
}

TEST_CASE("an aligned table stays aligned") {
  TableForm form = Open(kDays, "120");
  form.Write("7");
  CHECK(Save(form, kDays) ==
        "| Day    | Where       | Cost |\n"
        "| ------ | ----------- | ---: |\n"
        "| Monday | Old harbour |    7 |");
  form.Write("1000000");
  CHECK(Save(form, kDays) ==
        "| Day    | Where       |    Cost |\n"
        "| ------ | ----------- | ------: |\n"
        "| Monday | Old harbour | 1000000 |");
  // A long one goes out of its own line only.
  const std::string text(60, 'x');
  form.Write(text);
  CHECK(Save(form, kDays) ==
        "| Day    | Where       | Cost |\n"
        "| ------ | ----------- | ---: |\n"
        "| Monday | Old harbour | " +
            text + " |");
  // Wide letters take two columns.
  form = Open("| a    |\n| ---- |\n| b    |", "b");
  form.Write("\xE6\x97\xA5");
  CHECK(Save(form, "| a    |\n| ---- |\n| b    |") ==
        "| a    |\n| ---- |\n| \xE6\x97\xA5   |");
}

TEST_CASE("changing the columns aligns all") {
  TableForm form = Open(kPlain, "a");
  form.AddColumn();
  form.Write("name");
  CHECK(Save(form, kPlain) ==
        "| a   | name | b   |\n"
        "| --- | ---- | :-- |\n"
        "| 1   |      | 2   |\n"
        "| 3   |      | 4   |\n");
  form.MoveColumn(-1);
  CHECK(form.Current().column == 0);
  form.MoveColumn(-1);
  CHECK(form.Cell({0, 0}) == "name");
  form.DeleteColumn();
  CHECK(form.Columns() == 2);
  CHECK_FALSE(form.Changed());
  form.DeleteColumn();
  form.DeleteColumn();
  CHECK(form.Columns() == 1);
  CHECK(Save(form, kPlain) == "| b   |\n| :-- |\n| 2   |\n| 4   |\n");
  for (int i = 0; i < 200; ++i) form.AddColumn(true);
  CHECK(form.Columns() == TableForm::kMostColumns);
}

TEST_CASE("text beyond the last column is not lost") {
  const std::string note = "| a |\n|---|\n| 1 | hidden |\n";
  TableForm form = Open(note, "1");
  CHECK(form.HadMore());
  CHECK_FALSE(form.Changed());
  CHECK(form.Cell({1, 1}) == "hidden");
  CHECK(form.NameOf(1) == "Column 2");
  CHECK(form.NameOf(TableForm::Spot{1, 0}) == "a, row 1");
  form.Write("2");
  CHECK(Save(form, note) ==
        "| a   |        |\n| --- | ------ |\n| 2   | hidden |\n");
}

TEST_CASE("changes in the form are undone") {
  TableForm form = Days();
  CHECK(form.Undo());
  CHECK(form.SideOf(2) == Side::kLeft);
  CHECK(form.Undo());
  CHECK(form.Cell({1, 2}).empty());
  CHECK(form.Redo());
  CHECK(form.Redo());
  CHECK_FALSE(form.Redo());
  CHECK(Save(form, "") == kDays + "\n\n");
  // What is typed in one cell is a single step.
  form.GoTo({1, 0});
  for (const char* text : {"T", "Tu", "Tue"}) form.Write(text);
  CHECK(form.Undo());
  CHECK(form.Cell({1, 0}) == "Monday");
  while (form.Undo()) {
  }
  CHECK_FALSE(form.Changed());
}

TEST_CASE("letters change the table, and cells have a look") {
  TableForm form = Days();
  CHECK(form.Letter('A'));
  CHECK(form.SideOf(2) == Side::kLeft);
  CHECK(form.Letter('R'));
  CHECK(form.Rows() == 3);
  CHECK(form.Letter('D'));
  CHECK(form.Letter('C'));
  CHECK(form.Columns() == 4);
  CHECK(form.Letter('X'));
  CHECK(form.Columns() == 3);
  CHECK_FALSE(form.Letter('Q'));
  form.GoTo({1, 0});
  form.Write("# a **b** | `c|d`");
  const auto looks = form.Looks({1, 0});
  REQUIRE(looks.size() > 3);
  CHECK(looks[0].text == "# a ");
  CHECK(looks[1].bold);
  std::string code;
  for (const auto& look : looks) code += look.code ? look.text : "";
  CHECK(code == "c|d");
}

TEST_CASE("a note that changed meanwhile keeps both tables") {
  const std::string note = "x\n\n" + kDays + "\n\ny\n";
  TableForm form = Open(note, "120");
  form.Write("99");
  const std::string mine =
      "| Day    | Where       | Cost |\n"
      "| ------ | ----------- | ---: |\n"
      "| Monday | Old harbour |   99 |";
  CHECK(Save(form, "new\n\nx\n\n" + kDays + "\n\ny\n") ==
        "new\n\nx\n\n" + mine + "\n\ny\n");
  std::string other = note;
  other.replace(other.find("120"), 3, "130");
  CHECK(Save(form, other, 0, Place::kBelow) ==
        other.substr(0, other.find("\n\ny")) + "\n\n" + mine + "\n\ny\n");
  CHECK(Save(form, "x\n\ny\n", 0, Place::kAtEnd) ==
        "x\n\ny\n\n" + mine + "\n\n");
  // Of several equal ones, the same.
  const std::string twice = kDays + "\n\n" + kDays;
  auto second = TableForm::Open(twice, twice.rfind("120"));
  REQUIRE(second);
  second->Write("99");
  CHECK(Save(*second, twice) == kDays + "\n\n" + mine);
}

TEST_CASE("what is written in a table is read back") {
  std::mt19937 random(7);
  const std::vector<std::string> pieces = {"a",
                                           " ",
                                           "|",
                                           "\\",
                                           "`",
                                           "``",
                                           "**b**",
                                           "[[Ana|she]]",
                                           "<br>",
                                           "\t",
                                           "\xE6\x97\xA5",
                                           "~~",
                                           "[x](y|z)",
                                           "&amp;",
                                           "-",
                                           ":",
                                           "#",
                                           ">"};
  const auto any = [&](std::size_t below) {
    return std::uniform_int_distribution<std::size_t>(0, below - 1)(random);
  };
  const auto cell = [&] {
    std::string text;
    for (std::size_t i = any(5); i > 0; --i) text += pieces[any(pieces.size())];
    return text;
  };
  for (int round = 0; round < 2000; ++round) {
    TableForm form;
    form.Write("n");
    for (std::size_t i = 0; i < 9; ++i) {
      if (any(6) == 0) form.AddColumn(any(2) == 0);
      form.Next();
      form.Write(cell());
    }
    const std::string note = form.Alone();
    INFO(note);
    const auto blocks = mandua::markdown::Parse(note);
    const auto tables = mandua::markdown::TablesIn(blocks);
    REQUIRE(tables.size() == 1);
    auto read = TableForm::Open(note, 0);
    REQUIRE(read);
    CHECK_FALSE(read->HadMore());
    REQUIRE(read->Columns() == form.Columns());
    // As it is drawn, each text is in its own cell.
    for (std::size_t row = 1; row < tables[0]->children.size(); ++row) {
      const auto& cells = tables[0]->children[row].children;
      REQUIRE(cells.size() == read->Columns());
      for (std::size_t i = 0; i < cells.size(); ++i) {
        const bool empty = read->Cell({row, i}).empty();
        CHECK(cells[i].spans.empty() == empty);
      }
    }
    // Read and written again it is the same.
    CHECK(read->Alone() == note);
    // A change in one row changes one line.
    read->GoTo({1 + any(read->Rows() - 1), any(read->Columns())});
    read->Write(std::string(50, 'z'));
    const std::string after = Save(*read, note);
    std::size_t different = 0;
    std::size_t at = 0;
    for (std::size_t line = 1; at < note.size(); ++line) {
      const auto one = note.substr(at, note.find('\n', at) - at);
      if (after.find(one) == std::string::npos) ++different;
      at = mandua::StartOfLine(note, line + 1);
      if (note.find('\n', at) == std::string::npos) break;
    }
    CHECK(different <= 1);
  }
}

TEST_CASE("two devices that change different rows of a table merge") {
  const std::string note =
      "| a | b |\n|--|--|\n| 1 | one |\n| 2 | two |\n| 3 | three |\n";
  const auto changed = [&](std::string_view cell, std::string_view text) {
    auto form = TableForm::Open(note, note.find(cell));
    REQUIRE(form);
    form->Write(text);
    return Save(*form, note);
  };
  const auto merged = mandua::MergeLines(note, changed("one", "first"),
                                         changed("three", "last"));
  REQUIRE(merged);
  CHECK(*merged ==
        "| a | b |\n|--|--|\n| 1 | first |\n| 2 | two |\n| 3 | last |\n");
}

TEST_CASE("typing in a large table is fast", "[time]") {
  std::string note = "| a | b | c | d | e | f | g | h | i | j |\n";
  note += "|---|---|---|---|---|---|---|---|---|---|\n";
  for (int i = 0; i < 200; ++i) {
    for (int j = 0; j < 10; ++j) note += "| some text of a cell ";
    note += "|\n";
  }
  auto form = TableForm::Open(note, note.size() - 5);
  REQUIRE(form);
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < 20; ++i) {
    form->GoTo({static_cast<std::size_t>(i) + 1, 1});
    form->Write("x");
    CHECK(form->Changed());
  }
  const auto each = (std::chrono::steady_clock::now() - start) / 20;
  CHECK(each < std::chrono::milliseconds(16));
}
