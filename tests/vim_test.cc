#include "mandua/vim.h"

#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

namespace {

// Applies keys the way an editor would. `|` marks the cursor.
struct Editor {
  explicit Editor(std::string marked) : text(std::move(marked)) {
    cursor = text.find('|');
    text.erase(cursor, 1);
  }

  Editor& Type(std::string_view keys) {
    for (std::size_t i = 0; i < keys.size();) {
      std::size_t length = 1;
      const auto close = keys.find('>', i);
      if (keys[i] == '<' && close != std::string_view::npos && close > i + 1) {
        length = close - i + 1;
      } else {
        while (i + length < keys.size() &&
               (static_cast<unsigned char>(keys[i + length]) & 0xc0) == 0x80) {
          ++length;
        }
      }
      Press(keys.substr(i, length));
      i += length;
    }
    return *this;
  }

  void Press(std::string_view key) {
    last = vim.Key(key, text, cursor);
    if (!last.handled) {
      if (key == "<Esc>") return;
      text.insert(cursor, key);
      cursor += key.size();
      return;
    }
    if (last.edit) {
      text.replace(last.edit->begin, last.edit->end - last.edit->begin,
                   last.edit->text);
    }
    cursor = last.cursor;
  }

  std::string Marked() const {
    auto result = text;
    result.insert(cursor, "|");
    return result;
  }

  std::string Selected() const {
    return text.substr(last.selection_begin,
                       last.selection_end - last.selection_begin);
  }

  std::string text;
  std::size_t cursor = 0;
  mandua::Vim vim;
  mandua::VimResult last;
};

std::string Run(const std::string& before, std::string_view keys) {
  return Editor(before).Type(keys).Marked();
}

}  // namespace

TEST_CASE("Vim motions move by character, word and line") {
  CHECK(Run("|abc def", "l") == "a|bc def");
  CHECK(Run("ab|c", "5l") == "ab|c");
  CHECK(Run("|one, two\nthree", "w") == "one|, two\nthree");
  CHECK(Run("|one, two\nthree", "3w") == "one, two\n|three");
  CHECK(Run("one tw|o", "b") == "one |two");
  CHECK(Run("|one two", "e") == "on|e two");
  CHECK(Run("  ab|cd", "0") == "|  abcd");
  CHECK(Run("  abc|d", "^") == "  |abcd");
  CHECK(Run("|abc\nd", "$") == "ab|c\nd");
  CHECK(Run("a\nb\n|c", "gg") == "|a\nb\nc");
  CHECK(Run("|a\nb\n  c", "G") == "a\nb\n  |c");
  CHECK(Run("|a\nb\nc", "2G") == "a\n|b\nc");
  CHECK(Run("|a\nb\n\nc", "}") == "a\nb\n|\nc");
  CHECK(Run("|a, b, c", "f,") == "a|, b, c");
  CHECK(Run("|a, b, c", "f,;") == "a, b|, c");
  CHECK(Run("|a, b", "t,") == "|a, b");
  CHECK(Run("abc|d", "Fa") == "|abcd");
}

TEST_CASE("Vim vertical motion keeps the column across short lines") {
  CHECK(Run("abc|d\nx\nabcd", "j") == "abcd\n|x\nabcd");
  CHECK(Run("abc|d\nx\nabcd", "jj") == "abcd\nx\nabc|d");
  CHECK(Run("abcd\nx\nabc|d", "kk") == "abc|d\nx\nabcd");
  CHECK(Run("añ|b\nwxyz", "j") == "añb\nwx|yz");
}

TEST_CASE("Vim insert mode leaves typing to the editor") {
  CHECK(Run("a|c", "ib<Esc>") == "a|bc");
  CHECK(Run("|ac", "ab<Esc>") == "a|bc");
  CHECK(Run("  b|c", "Ia<Esc>") == "  |abc");
  CHECK(Run("|ab", "Ac<Esc>") == "ab|c");
  CHECK(Run("a|\nc", "ob<Esc>") == "a\n|b\nc");
  CHECK(Run("a\n|c", "Ob<Esc>") == "a\n|b\nc");
  Editor editor("|x");
  editor.Type("i");
  CHECK(editor.vim.Mode() == mandua::VimMode::kInsert);
  CHECK_FALSE(editor.vim.Key("j", editor.text, 0).handled);
  editor.Type("<Esc>");
  CHECK(editor.vim.Mode() == mandua::VimMode::kNormal);
}

TEST_CASE("Vim operators delete, change and yank over motions") {
  CHECK(Run("|one two", "dw") == "|two");
  CHECK(Run("one |two\nthree", "dw") == "one| \nthree");
  CHECK(Run("|one two three", "2dw") == "|three");
  CHECK(Run("|one two three", "d2w") == "|three");
  CHECK(Run("|one two", "cwuno<Esc>") == "un|o two");
  CHECK(Run("one t|wo", "d0") == "|wo");
  CHECK(Run("one t|wo", "D") == "one |t");
  CHECK(Run("one t|wo", "Cx<Esc>") == "one t|x");
  CHECK(Run("|a, b", "df,") == "| b");
  CHECK(Run("|a, b", "dt,") == "|, b");
  CHECK(Run("a\n|b\nc", "dd") == "a\n|c");
  CHECK(Run("a\nb\n|c", "dd") == "a\n|b");
  CHECK(Run("|a", "dd") == "|");
  CHECK(Run("|a\nb\nc", "2dd") == "|c");
  CHECK(Run("|a\nb\nc", "dj") == "|c");
  CHECK(Run("a\n|b\nc", "dG") == "|a");
  CHECK(Run("x\n  |b\ny", "ccz<Esc>") == "x\n  |z\ny");
  CHECK(Run("|a\nb", "yyp") == "a\n|a\nb");
  CHECK(Run("a\n|b", "yyP") == "a\n|b\nb");
  CHECK(Run("|ab cd", "ywP") == "ab| ab cd");
}

TEST_CASE("Vim single key edits") {
  CHECK(Run("a|bc", "x") == "a|c");
  CHECK(Run("ab|c", "x") == "a|b");
  CHECK(Run("|abcd", "3x") == "|d");
  CHECK(Run("ab|c", "X") == "a|c");
  CHECK(Run("|abc", "sz<Esc>") == "|zbc");
  CHECK(Run("|abc", "rñ") == "|ñbc");
  CHECK(Run("|abc", "~~") == "AB|c");
  CHECK(Run("|a\n  b", "J") == "a| b");
  CHECK(Run("|ab", "xp") == "b|a");
  CHECK(Run("|- a\n- b", ">>") == "    |- a\n- b");
  CHECK(Run("    |- a", "<<") == "|- a");
}

TEST_CASE("Vim text objects select words and pairs") {
  CHECK(Run("one t|wo three", "diw") == "one | three");
  CHECK(Run("one t|wo three", "daw") == "one |three");
  CHECK(Run("say \"he|llo\" now", "ci\"bye<Esc>") == "say \"by|e\" now");
  CHECK(Run("f(a, (b|), c)", "di(") == "f(a, (|), c)");
  CHECK(Run("f(a, (b), |c)", "da(") == "|f");
  CHECK(Run("[li|nk](x)", "di]") == "[|](x)");
  CHECK(Run("no |pairs", "di(") == "no |pairs");
}

TEST_CASE("Vim visual modes select, then operate") {
  Editor editor("a|bcd");
  editor.Type("vl");
  CHECK(editor.Selected() == "bc");
  CHECK(editor.vim.Mode() == mandua::VimMode::kVisual);
  editor.Type("d");
  CHECK(editor.Marked() == "a|d");

  Editor lines("a\n|b\nc\nd");
  lines.Type("Vj");
  CHECK(lines.Selected() == "b\nc\n");
  lines.Type("y");
  CHECK(lines.Marked() == "a\n|b\nc\nd");
  lines.Type("P");
  CHECK(lines.Marked() == "a\n|b\nc\nb\nc\nd");

  CHECK(Run("|one two", "viwcuno<Esc>") == "un|o two");
  CHECK(Run("ab|cd", "vhod") == "a|d");
}

TEST_CASE("Vim keeps CRLF line endings and multi-byte characters") {
  // The final line ending terminates the last line; it does not start another.
  CHECK(Run("|a\n  b\n", "G") == "a\n  |b\n");
  CHECK(Run("a\n|b\n", "j") == "a\n|b\n");
  CHECK(Run("a\n|bc\n", "w") == "a\nb|c\n");
  CHECK(Run("a\n  b\n|c\n", "dd") == "a\n  |b\n");
  CHECK(Run("|a\n\n", "G") == "a\n|\n");
  CHECK(Run("a|\r\nb", "oc<Esc>") == "a\r\n|c\r\nb");
  CHECK(Run("|a\r\nb", "$") == "|a\r\nb");
  CHECK(Run("|a\r\nb", "yyp") == "a\r\n|a\r\nb");
  CHECK(Run("a\r\n|b", "dd") == "|a");
  CHECK(Run("ñand|utí", "x") == "ñand|tí");
  CHECK(Run("|ñandutí che", "dw") == "|che");
}

TEST_CASE("Vim registers can be shared between editors") {
  Editor source("|one\ntwo");
  source.Type("yy");
  Editor target("|three");
  target.vim.TakeRegister(source.vim);
  CHECK(target.Type("p").text == "three\none");
}

TEST_CASE("Vim hands history to the editor and swallows unknown keys") {
  Editor editor("|abc");
  editor.Type("u");
  CHECK(editor.last.history == mandua::VimResult::History::kUndo);
  editor.Type("<C-r>");
  CHECK(editor.last.history == mandua::VimResult::History::kRedo);
  editor.Type("Zqdq<Esc>");
  CHECK(editor.Marked() == "|abc");
  CHECK_FALSE(editor.vim.Key("<F1>", editor.text, 0).handled);
  CHECK(Run("|", "xddp$0wbe") == "|\n");
}
