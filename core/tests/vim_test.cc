#include "mandua/vim.h"

#include <random>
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
  target.vim.Inherit(source.vim);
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

TEST_CASE("Vim repeats the last change") {
  CHECK(Run("|one two three", "dw.") == "|three");
  CHECK(Run("|abcdef", "x3.") == "|ef");
  CHECK(Run("|abcdefgh", "2x.") == "|efgh");
  CHECK(Run("|a b c d e f", "d2w1.") == "|d e f");
  CHECK(Run("|a\nb\nc", "A!<Esc>j.") == "a!\nb|!\nc");
  CHECK(Run("|a\nb", "ox<Esc>.") == "a\nx\n|x\nb");
  CHECK(Run("|one two", "cwuno<Esc>w.") == "uno un|o");
  CHECK(Run("|one two", "ciwñu<Esc>w.") == "ñu ñ|u");
  CHECK(Run("|a\nb", "yyp.") == "a\na\n|a\nb");
  CHECK(Run("|abcd", "rxl.") == "x|xcd");
  CHECK(Run("|a,b,c", "df,.") == "|c");
  // Selections cover as much again.
  CHECK(Run("|abcdef", "vld.") == "|ef");
  CHECK(Run("|a\nb\nc\nd\ne", "Vjd.") == "|e");
  CHECK(Run("|ab cd", "vlcx<Esc>w.") == "x |x");
  // Neither motions nor undo count as changes.
  CHECK(Run("|abcd", "xl.") == "b|d");
  CHECK(Run("|abc", ".") == "|abc");
  // Leaving Insert mode without typing repeats as nothing typed.
  CHECK(Run("|one two", "cw<Esc>.").find("two") != std::string::npos);

  // What the editor itself added while typing is part of the change.
  Editor editor("|x\ny");
  editor.Type("A");
  editor.text.insert(editor.cursor, "\n- ");
  editor.cursor += 3;
  editor.Type("<Esc>jj.");
  CHECK(editor.text == "x\n- \ny\n- ");
}

TEST_CASE("Vim searches within the note") {
  CHECK(Run("|one two one", "/two<CR>") == "one |two one");
  CHECK(Run("|one two one", "/one<CR>") == "one two |one");
  CHECK(Run("|one two one", "/one<CR>n") == "|one two one");
  CHECK(Run("a |b a b a", "/a<CR>N") == "|a b a b a");
  CHECK(Run("a b a |b", "?a<CR>") == "a b |a b");
  CHECK(Run("a b a |b", "?a<CR>n") == "|a b a b");
  CHECK(Run("a b |a b", "?a<CR>N") == "a b |a b");
  CHECK(Run("|x a a a", "2/a<CR>") == "x a |a a");
  // Case matters once a capital is typed, beyond ASCII as well.
  CHECK(Run("|x One one", "/one<CR>") == "x |One one");
  CHECK(Run("|x one One", "/One<CR>") == "x one |One");
  CHECK(Run("|x ÑANDÚ", "/ñandú<CR>") == "x |ÑANDÚ");
  // Taken literally.
  CHECK(Run("|abc a.c", "/a.c<CR>") == "abc |a.c");
  // As a motion.
  CHECK(Run("|one two three", "d/th<CR>") == "|three");
  CHECK(Run("|a x b x c", "/x<CR>dn") == "a |x c");
  CHECK(Run("|one two", "v/w<CR>d") == "|o");
  CHECK(Run("|x a1 a2 a3", "/a<CR>dn.") == "x |a3");
  // Whole words.
  CHECK(Run("|to toe to", "*") == "to toe |to");
  CHECK(Run("to toe t|o", "#") == "|to toe to");
  CHECK(Run("|to toe to x to", "*n") == "to toe to x |to");
  // Cancelling, correcting and repeating.
  CHECK(Run("|a b", "/b<Esc>") == "|a b");
  CHECK(Run("|a b", "/<BS>x") == "| b");
  CHECK(Run("|a b c", "/bx<BS><CR>") == "a |b c");
  CHECK(Run("|a b b", "/b<CR>/<CR>") == "a b |b");
  CHECK(Run("|a ñ", "/ñ<BS>a<CR>") == "|a ñ");
  // A character asked for by another command opens no prompt.
  CHECK(Run("|a/b", "f/") == "a|/b");
  CHECK(Run("|a", "r/") == "|/");

  Editor editor("|abc");
  editor.Type("/zz");
  CHECK(editor.vim.Prompt() == "/zz");
  editor.Type("<CR>");
  CHECK(editor.vim.Prompt().empty());
  CHECK(editor.last.message == "Not found: zz");
  CHECK(editor.Marked() == "|abc");
  Editor other("|x abc");
  editor.Type("/b<CR>");
  other.vim.Inherit(editor.vim);
  CHECK(other.Type("n").Marked() == "x a|bc");
}

TEST_CASE("Vim moves between brackets and by half pages") {
  CHECK(Run("|f(a[1], b)", "%") == "f(a[1], b|)");
  CHECK(Run("f(a[1], b|)", "%") == "f|(a[1], b)");
  CHECK(Run("|[a](b)", "d%") == "|(b)");
  CHECK(Run("|f(a", "%") == "|f(a");
  Editor editor("|1\n2\n3\n4\n5\n6");
  editor.vim.SetHalfPage(2);
  CHECK(editor.Type("<C-d>").Marked() == "1\n2\n|3\n4\n5\n6");
  CHECK(editor.Type("<C-d><C-d>").Marked() == "1\n2\n3\n4\n5\n|6");
  CHECK(editor.Type("<C-u>").Marked() == "1\n2\n3\n|4\n5\n6");
  CHECK(editor.Type("v<C-d>").Selected() == "4\n5\n6");
}

TEST_CASE("Vim joins the selected lines") {
  CHECK(Run("|a\n  b\nc\nd", "VjjJ") == "a b| c\nd");
  CHECK(Run("|a\nb\nc", "vJ") == "a| b\nc");
}

TEST_CASE("Vim reaches the clipboard only when asked to") {
  std::string clipboard = "old";
  Editor editor("|one two\nthree");
  editor.vim.UseClipboard(
      [&] {
        return clipboard;
      },
      [&](const std::string& text) {
        clipboard = text;
      });
  editor.Type("yw");
  CHECK(clipboard == "old");
  editor.Type("\"+yw");
  CHECK(clipboard == "one ");
  editor.Type("\"+yy");
  CHECK(clipboard == "one two\n");
  clipboard = "x";
  editor.Type("\"+P");
  CHECK(editor.Marked() == "|xone two\nthree");
  editor.Type("ve\"*d");
  CHECK(clipboard == "xone");
  // Whole lines from anywhere are put as lines, with the note's endings.
  Editor lines("|a\r\nb");
  clipboard = "x\ny\n";
  lines.vim.UseClipboard(
      [&] {
        return clipboard;
      },
      [&](const std::string& text) {
        clipboard = text;
      });
  CHECK(lines.Type("\"+p").text == "a\r\nx\r\ny\r\nb");
  // Replacing a selection does not disturb the clipboard.
  Editor over("|abc");
  clipboard = "z";
  over.vim.UseClipboard(
      [&] {
        return clipboard;
      },
      [&](const std::string& text) {
        clipboard = text;
      });
  CHECK(over.Type("v\"+p").text == "zbc");
  CHECK(clipboard == "z");
  // An unknown register refuses the command.
  CHECK(Run("|abc", "\"qx") == "|abc");
  CHECK(Run("|a\nb", "\"qyyp") == "|a\nb");
  // Without a clipboard the register serves.
  CHECK(Run("|ab", "\"+x\"+p") == "b|a");
}

TEST_CASE("Vim commands save, close and replace text") {
  using mandua::CommandId;
  Editor editor("|abc");
  const auto asked = [&](const std::string& keys) {
    const auto& command = editor.Type(keys).last.command;
    REQUIRE(command);
    CHECK(editor.last.message.empty());
    return command->id;
  };
  for (const auto* keys : {":w<CR>", ":w!<CR>", ":wa<CR>", ": w <CR>"}) {
    CHECK(asked(keys) == CommandId::kSave);
  }
  for (const auto* keys :
       {":q<CR>", ":wq<CR>", ":x<CR>", ":wq!<CR>", ":bd<CR>", "ZZ"}) {
    CHECK(asked(keys) == CommandId::kCloseTab);
  }
  CHECK(asked(":qa<CR>") == CommandId::kQuit);
  CHECK(asked(":wqa<CR>") == CommandId::kQuit);
  CHECK(asked(":vs<CR>") == CommandId::kSplitRight);
  CHECK(asked(":preview<CR>") == CommandId::kPreview);
  CHECK(asked("gt") == CommandId::kNextTab);
  CHECK(asked("gT") == CommandId::kPreviousTab);
  CHECK(asked("gf") == CommandId::kFollowLink);
  CHECK(asked(":e  my plan <CR>") == CommandId::kQuickOpen);
  CHECK(editor.last.command->argument == "my plan");
  // Every edit is saved, so none can be thrown away by leaving.
  for (const auto* keys : {":q!<CR>", ":qa!<CR>", ":e!<CR>", "ZQ"}) {
    editor.Type(keys);
    CHECK_FALSE(editor.last.command);
    CHECK(editor.last.message.starts_with("Notes save themselves"));
  }
  for (const auto* keys : {":w other<CR>", ":2w<CR>", ":!<CR>"}) {
    editor.Type(keys);
    CHECK_FALSE(editor.last.command);
    CHECK(editor.last.message.starts_with("Not a command"));
  }
  CHECK(editor.Type("Zx").Marked() == "|abc");
  CHECK(Run("a\n|b", "gg") == "|a\nb");
  editor.Type(":frob<CR>");
  CHECK(editor.last.message == "Not a command: frob");
  CHECK_FALSE(editor.last.command);
  CHECK(editor.Marked() == "|abc");

  CHECK(Run("|a\nb\nc", ":2<CR>") == "a\n|b\nc");
  CHECK(Run("|a\nb\nc", ":$<CR>") == "a\nb\n|c");
  CHECK(Run("|a\nb\nc", ":99<CR>") == "a\nb\n|c");

  CHECK(Run("|a a\na a", ":s/a/b/<CR>") == "|b a\na a");
  CHECK(Run("|a a\na a", ":s/a/b/g<CR>") == "|b b\na a");
  CHECK(Run("|a a\na a", ":%s/a/b/g<CR>") == "b b\n|b b");
  CHECK(Run("|a\na\na\na", ":2,3s/a/b<CR>") == "a\nb\n|b\na");
  CHECK(Run("a\n|a\na", ":.,$s/a/b/<CR>") == "a\nb\n|b");
  CHECK(Run("|a\na\na", "Vj:s/a/b/<CR>") == "b\n|b\na");
  CHECK(Run("|A a", ":s/a/b/<CR>") == "|A b");
  CHECK(Run("|A a", ":s/a/b/gi<CR>") == "|b b");
  CHECK(Run("|a/b", ":s/\\//-/<CR>") == "|a-b");
  CHECK(Run("|a/b", ":s#/#-#<CR>") == "|a-b");
  CHECK(Run("|aa", ":s/a/aa/g<CR>") == "|aaaa");
  CHECK(Run("|abc", ":s/b//<CR>") == "|ac");
  CHECK(Run("|a.b", ":s/./x/<CR>") == "|axb");
  CHECK(Run("|a\r\nb", ":%s/b/c/<CR>") == "a\r\n|c");

  editor.Type(":%s/zz/y/<CR>");
  CHECK(editor.last.message == "Not found: zz");
  CHECK_FALSE(editor.last.edit);
  editor.Type(":s/a/b/c<CR>");
  CHECK_FALSE(editor.last.edit);
  CHECK_FALSE(editor.last.message.empty());
  CHECK(Run("|b b b", ":s/b/xx/g<CR>") == "|xx xx xx");
  // Cancelling keeps the note; the selection is still there.
  Editor selected("|abc");
  selected.Type("vl:s<Esc>");
  CHECK(selected.Selected() == "ab");
}

TEST_CASE("Vim stays within the note whatever is typed") {
  const std::string_view keys[] = {
      "d", "c",    "y",     "x",     "p",      "P",       ".",     "v",
      "V", "J",    "o",     "O",     "i",      "a",       "A",     "w",
      "b", "e",    "j",     "k",     "h",      "l",       "G",     "g",
      "%", "*",    "#",     "n",     "N",      "/",       "?",     ":",
      "s", "2",    "3",     "\"",    "+",      "f",       "t",     ";",
      "r", "~",    "0",     "$",     "{",      "}",       ">",     "<",
      "(", "ñ",    "<Esc>", "<CR>",  "<BS>",   "<C-d>",   "<C-u>", "<Del>",
      "u", "<CR>", "<Esc>", "<Esc>", "<Left>", "<Right>", "'",     ","};
  const std::string starts[] = {"|", "|\n", "|ñandú (uno) [dos]\n\n  tres\n",
                                "a|\r\n\r\n- b ⇥ c\r\n", "x|y\n/s:%"};
  std::mt19937 random(7);
  for (int round = 0; round < 600; ++round) {
    Editor editor(starts[static_cast<std::size_t>(round) % 5]);
    std::string typed;
    for (int i = 0; i < 60 && editor.text.size() < 4000; ++i) {
      const auto key = keys[random() % std::size(keys)];
      typed += key;
      // The harness types names as text while inserting; editors do not.
      if (editor.vim.Mode() == mandua::VimMode::kInsert && key.size() > 2 &&
          key != "<Esc>") {
        continue;
      }
      INFO("round " << round << ": " << typed);
      editor.Press(key);
      REQUIRE(editor.cursor <= editor.text.size());
      REQUIRE(editor.last.selection_begin <= editor.last.selection_end);
      REQUIRE(editor.last.selection_end <= editor.text.size());
      if (editor.cursor < editor.text.size()) {
        const auto byte =
            static_cast<unsigned char>(editor.text[editor.cursor]);
        REQUIRE((byte & 0xc0) != 0x80);
      }
    }
  }
}
