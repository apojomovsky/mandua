#include "mandua/code.h"

#include <chrono>
#include <random>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/live_view.h"
#include "mandua/markdown.h"

namespace mandua::markdown {
namespace {

// Writes the pieces as [k:if], with the first letter of what they are.
std::string Marked(std::string_view language, const std::string& code) {
  std::string marked;
  std::size_t at = 0;
  for (const auto& run : ColourCode(language, code)) {
    marked += code.substr(at, run.begin - at) + "[" +
              "pksnc"[static_cast<int>(run.ink)] + ":" +
              code.substr(run.begin, run.end - run.begin) + "]";
    at = run.end;
  }
  return marked + code.substr(at);
}

TEST_CASE("code: shell") {
  CHECK(Marked("bash", "if [ -f \"a b\" ]; then echo 'x' 12 # why\nfi") ==
        "[k:if] [ -f [s:\"a b\"] ]; [k:then] [k:echo] [s:'x'] [n:12] "
        "[c:# why]\n[k:fi]");
  CHECK(Marked("sh", "echo $# a#b if-not") == "[k:echo] $# a#b if-not");
  // A string can have several lines, but only if it ends.
  CHECK(Marked("sh", "awk '\nx' f") == "awk [s:'\nx'] f");
  CHECK(Marked("sh", "say don't\ndone") == "say don[s:'t]\n[k:done]");
  CHECK(Marked("sh", R"(a '\' "\"" b)") == R"(a [s:'\'] [s:"\""] b)");
}

TEST_CASE("code: C and C++") {
  CHECK(Marked("cpp", "#include <map>\nint x = 0x1F; // one") ==
        "[k:#include] [s:<map>]\n[k:int] x = [n:0x1F]; [c:// one]");
  CHECK(Marked("C++", "return 1'000 + 1.5e-3f; /* a\nb */ x2") ==
        "[k:return] [n:1'000] + [n:1.5e-3f]; [c:/* a\nb */] x2");
  CHECK(Marked("c", "char c = '\\''; s = \"a\\\"b\";") ==
        "[k:char] c = [s:'\\'']; s = [s:\"a\\\"b\"];");
  CHECK(Marked("c", "\"never\nint /* never\nint") ==
        "[s:\"never]\n[k:int] [c:/* never\nint]");
}

TEST_CASE("code: Python") {
  CHECK(Marked("py", "@cache\ndef f(x=None): # no\n  return 'a' + 1") ==
        "[k:@cache]\n[k:def] f(x=[n:None]): [c:# no]\n  [k:return] [s:'a'] + "
        "[n:1]");
  CHECK(Marked("python", "\"\"\"a\n\"b\" \"\"\" x '''never\nif") ==
        "[s:\"\"\"a\n\"b\" \"\"\"] x [s:'''never]\n[k:if]");
}

TEST_CASE("code: JavaScript and TypeScript") {
  CHECK(Marked("js", "const a = `x\n${b}`; // c") ==
        "[k:const] a = [s:`x\n${b}`]; [c:// c]");
  CHECK(Marked("js", "$if = null; `never\nlet") ==
        "$if = [n:null]; [s:`never]\n[k:let]");
  CHECK(Marked("ts", "interface A { b: string } /* c") ==
        "[k:interface] A { b: [k:string] } [c:/* c]");
  CHECK(Marked("js", "interface") == "interface");
}

TEST_CASE("code: data") {
  CHECK(Marked("json", R"({"a" : "b", "c": [-1.5, true]})") ==
        R"({[k:"a"] : [s:"b"], [k:"c"]: [[n:-1.5], [n:true]]})");
  CHECK(Marked("json", "{\"never") == "{[s:\"never]");
  CHECK(
      Marked("yml", "# c\na b: x\n- key: 'v' # d\n  url: http://x#y\n  n: 3") ==
      "[c:# c]\n[k:a b]: x\n- [k:key]: [s:'v'] [c:# d]\n  [k:url]: "
      "http://x#y\n  [k:n]: [n:3]");
  CHECK(Marked("yaml", "a: it's\nb: yes") == "[k:a]: it's\n[k:b]: [n:yes]");
  CHECK(Marked("yaml", "a: 'never\nb: \"x\"") ==
        "[k:a]: [s:'never]\n[k:b]: [s:\"x\"]");
}

TEST_CASE("code: pages") {
  CHECK(Marked("html", "<!-- a\nb --><a href=\"x\" b=1>if 'it'</a>") ==
        "[c:<!-- a\nb -->][k:<a] href=[s:\"x\"] b=1[k:>]if 'it'[k:</a>]");
  CHECK(Marked("html", "a < b <br/> <i x='never\n<b>") ==
        "a < b [k:<br/>] [k:<i] x=[s:'never]\n[k:<b>]");
  CHECK(Marked("html", "<!-- never\n<b>") == "[c:<!-- never\n<b>]");
  CHECK(Marked("css",
               "a:hover { color: #fff; width: 1.5em } /* c */\n@media x {\n"
               "b:hover { top: 0 }}") ==
        "a:hover { [k:color]: [n:#fff]; [k:width]: [n:1.5em] } [c:/* c "
        "*/]\n[k:@media] x {\nb:hover { [k:top]: [n:0] }}");
}

TEST_CASE("code: SQL and Rust") {
  CHECK(Marked("sql", "select a From b WHERE c = 'it''s' -- d\nLIMIT 5") ==
        "[k:select] a [k:From] b [k:WHERE] c = [s:'it''s'] [c:-- d]\n"
        "[k:LIMIT] [n:5]");
  CHECK(Marked("rust", "fn f<'a>(x: &'a u8) { 'b'; 0..10 } // c") ==
        "[k:fn] f<'a>(x: &'a [k:u8]) { [s:'b']; [n:0]..[n:10] } [c:// c]");
}

TEST_CASE("code: what is not known stays plain") {
  CHECK(ColourCode("", "if 1 'a'").empty());
  CHECK(ColourCode("mermaid", "if 1 'a'").empty());
  CHECK(ColourCode("python", "").empty());
}

TEST_CASE("code: any text gives pieces in order inside of it") {
  std::mt19937 random(7);
  const std::string some = "'\"`#/*-<>!=:;{}[]()\\ \n\t@$.ax1_\xc3\xa1";
  for (const auto* const language : {"sh", "cpp", "py", "js", "ts", "json",
                                     "yaml", "html", "css", "sql", "rs"}) {
    for (int round = 0; round < 300; ++round) {
      std::string code;
      for (int i = 0; i < 60; ++i) code += some[random() % some.size()];
      std::size_t at = 0;
      for (const auto& run : ColourCode(language, code)) {
        REQUIRE(run.begin >= at);
        REQUIRE(run.end > run.begin);
        REQUIRE(run.end <= code.size());
        at = run.end;
      }
    }
  }
}

TEST_CASE("code: a note tells it while it is written and when it is read") {
  const std::string source =
      "- a\n\n  ```py\n  if x: # c\n\n    y = 1\n  ```\n\n> ```sh\n> fi\n> "
      "```\n";
  const auto view = ViewLive(source);
  const auto ink = [&](std::string_view word) {
    return view.bytes.at(source.find(word)).ink;
  };
  CHECK(ink("if x") == Ink::kKeyword);
  CHECK(ink("x:") == Ink::kPlain);
  CHECK(ink("# c") == Ink::kComment);
  CHECK(ink("1\n") == Ink::kNumber);
  CHECK(ink("fi") == Ink::kKeyword);
  CHECK(ink("```py") == Ink::kPlain);

  const auto blocks = Parse("```py\nif x:\n  1\n```\n");
  REQUIRE(blocks.size() == 1);
  CHECK(CodeOf(blocks[0]) == "if x:\n  1");
  REQUIRE(blocks[0].spans.size() == 3);
  CHECK(blocks[0].spans[0].text == "if");
  CHECK(blocks[0].spans[0].ink == Ink::kKeyword);
  CHECK(blocks[0].spans[1].ink == Ink::kPlain);
  CHECK(blocks[0].spans[2].ink == Ink::kNumber);
  CHECK(ToHtml(blocks, {.code_keyword = "#123456"}).find("#123456") !=
        std::string::npos);
}

TEST_CASE("code: a long block takes no time", "[time]") {
  std::string code;
  for (int i = 0; i < 1000; ++i) {
    code +=
        "  for (int i = 0; i < 10; ++i) { Say(\"hello\", 'a'); }  // it's\n";
  }
  // The worst: each quote looks for an end that is not there.
  const std::string quotes(20000, '\'');
  const auto start = std::chrono::steady_clock::now();
  CHECK(ColourCode("cpp", code).size() == 7000);
  static_cast<void>(ColourCode("sh", quotes + "\n\"" + code));
  static_cast<void>(ColourCode("css", std::string(20000, 'a') + code));
  CHECK(std::chrono::steady_clock::now() - start <
        std::chrono::milliseconds(100));
}

}  // namespace
}  // namespace mandua::markdown
