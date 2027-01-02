#include <chrono>
#include <condition_variable>
#include <fstream>
#include <mutex>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <nlohmann/json.hpp>

#include "mandua/commands.h"
#include "mandua/dates.h"
#include "mandua/sketch.h"
#include "mandua/sync/connection.h"

#include "android/bridge/notebook.h"
#include "android/bridge/sketches.h"
#include "android/bridge/units.h"
#include "test_directory.h"
#include "test_server.h"

namespace {

using Json = nlohmann::json;
using mandua::android::LookOf;
using mandua::android::Notebook;
using mandua::android::Units;

class Phone {
 public:
  Phone()
      : notebook_(directory_.Path() / "notes", [this](std::string_view) {
          const std::lock_guard lock(mutex_);
          ++events_;
          heard_.notify_all();
        }) {}

  Json operator()(std::string_view action,
                  const Json& details = Json::object()) {
    return Json::parse(notebook_.Call(action, details.dump()));
  }

  // Waits for the answer to `action` to be as wanted.
  template <typename Test>
  Json Until(std::string_view action, Test test) {
    const auto end =
        std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (true) {
      auto answer = (*this)(action);
      if (test(answer)) return answer;
      std::unique_lock lock(mutex_);
      if (heard_.wait_until(lock,
                            std::min(end, std::chrono::steady_clock::now() +
                                              std::chrono::milliseconds(50))) ==
              std::cv_status::timeout &&
          std::chrono::steady_clock::now() >= end) {
        FAIL("Still " << answer.dump());
      }
    }
  }

  std::filesystem::path Root() const { return directory_.Path() / "notes"; }

 private:
  TemporaryDirectory directory_;
  std::mutex mutex_;
  std::condition_variable heard_;
  int events_ = 0;
  Notebook notebook_;
};

bool Shows(const Json& value, const std::string& text) {
  return value.get<std::string>().find(text) != std::string::npos;
}

std::string Disk(const Phone& phone, const std::string& name) {
  std::ifstream file(phone.Root() / name, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

}  // namespace

TEST_CASE("units: places are the same in plain text") {
  const Units units("plain");
  CHECK(units.FromByte(3) == 3);
  CHECK(units.ToByte(3) == 3);
  CHECK(units.FromByte(99) == 5);
  CHECK(units.ToByte(99) == 5);
}

TEST_CASE("units: letters take one unit and emoji two") {
  // n-tilde has 2 bytes and 1 unit, the euro 3 and 1, the emoji 4 and 2.
  const std::string text = "\xc3\xb1\xe2\x82\xac\xf0\x9f\x98\x80x";
  const Units units(text);
  CHECK(units.FromByte(0) == 0);
  CHECK(units.FromByte(2) == 1);
  CHECK(units.FromByte(5) == 2);
  CHECK(units.FromByte(9) == 4);
  CHECK(units.FromByte(10) == 5);
  CHECK(units.ToByte(1) == 2);
  CHECK(units.ToByte(2) == 5);
  CHECK(units.ToByte(4) == 9);
  CHECK(units.ToByte(5) == 10);
  // Inside of a character is its start.
  CHECK(units.FromByte(3) == 1);
  CHECK(units.ToByte(3) == 5);
}

TEST_CASE("look: places are units") {
  const auto look = LookOf("\xf0\x9f\x98\x80 **b**\n");
  REQUIRE(look.runs.size() >= 9);
  // The first symbols, hidden; the emoji and the space take three units.
  CHECK(look.runs[0] == 3);
  CHECK(look.runs[1] == 5);
  CHECK((look.runs[2] & 15) == 9);
  CHECK(look.runs[3] == 5);
  CHECK(look.runs[4] == 6);
  CHECK((look.runs[5] & 16) != 0);
}

TEST_CASE("look: the pieces of a program") {
  const auto look = LookOf("```py\nif 1:\n```\n");
  std::vector<int> inks;
  for (std::size_t i = 2; i < look.runs.size(); i += 3) {
    if ((look.runs[i] & 15) == 6) inks.push_back(look.runs[i] >> 8);
  }
  CHECK(inks == std::vector<int>{0, 1, 0, 3, 0});
}

TEST_CASE("look: tasks, pictures and their sources") {
  const auto look =
      LookOf("- [x] done\n\n```mermaid\npie\n```\n\n![](a.png)\n");
  REQUIRE(look.glyphs.size() == 5);
  CHECK(look.glyphs[0] == 1);
  CHECK(look.glyphs[4] == 1);
  REQUIRE(look.insets.size() == 6);
  CHECK(look.insets[0] == 0);
  CHECK(look.insets[1] == 12);
  CHECK(look.insets[3] == 1);
  REQUIRE(look.sources.size() == 2);
  CHECK(look.sources[0].starts_with("pie"));
  CHECK(look.sources[1] == "a.png");
}

TEST_CASE("look: a table is told whole, with places in units of the phone") {
  const auto look = LookOf("ñ\n\n| ñandú | b |\n|---|--:|\n| | 𝄞 x |\n");
  REQUIRE(look.insets.size() == 3);
  CHECK(look.insets[0] == 2);
  CHECK(look.insets[1] == 3);
  const auto table = Json::parse(look.sources[0]);
  CHECK(table["kind"] == "table");
  const auto& header = table["children"][0];
  CHECK(header["header"] == true);
  CHECK(header["children"][0]["begin"] == 2);
  CHECK(header["children"][1]["begin"] == 10);
  CHECK(header["children"][1]["side"] == "right");
  CHECK(table["children"][1]["children"][1]["spans"][0]["text"] == "𝄞 x");
}

// Saves over what is there now.
Json Write(Phone& phone, const std::string& id, const std::string& text) {
  const auto base = phone("read", {{"id", id}})["text"];
  return phone("save", {{"id", id}, {"base", base}, {"text", text}});
}

TEST_CASE("notebook: notes are created, edited and listed") {
  Phone phone;
  CHECK(phone("create", {{"name", "work/plan"}}) == "work/plan");
  const auto note = phone("read", {{"id", "work/plan"}});
  CHECK(note["text"] == "# plan\n\n");
  CHECK(note["readOnly"] == false);
  const auto saved = Write(phone, "work/plan", "# plan\n\n\xf0\x9f\x98\x80");
  CHECK(saved["id"] == "work/plan");
  CHECK(saved["conflict"] == false);
  CHECK(Disk(phone, "work/plan.md") == "# plan\n\n\xf0\x9f\x98\x80");
  const auto tree = phone("tree");
  REQUIRE(tree["rows"].size() == 2);
  CHECK(tree["rows"][0]["folder"] == true);
  CHECK(tree["rows"][1]["path"] == "work/plan");
  CHECK(phone("tree", {{"collapsed", {"work"}}})["rows"].size() == 1);
  CHECK(
      phone("tree", {{"collapsed", {"work"}}, {"reveal", "work/plan"}})["rows"]
          .size() == 2);
  CHECK(phone("trash", {{"id", "work/plan"}}) != "");
  CHECK(phone("read", {{"id", "work/plan"}}).is_null());
}

TEST_CASE("notebook: a new note gets its name from its text") {
  Phone phone;
  const auto save = [&phone](const char* text, bool now) {
    return phone("saveNew", {{"folder", "work"}, {"text", text}, {"now", now}});
  };
  CHECK(save("Pla", false).is_null());
  CHECK(phone("nameLeftNew", Json::object()) == Json{"work/Pla"});
  CHECK(save("Plan\nmore", false) == "work/Plan");
  CHECK(Disk(phone, "work/Plan.md") == "Plan\nmore");
  CHECK(save("Plan", true) == "work/Plan 2");
  CHECK(save("", true).is_null());
  // A table whose note had no name when the app ended.
  Json steps = Json::array();
  steps.push_back({{"kind", "write"}, {"text", "Sun"}});
  phone("tableForm", {{"text", ""}, {"at", 0}, {"steps", steps}});
  CHECK(phone("putNewTable", {{"folder", ""}}) == "Saved in Sun");
  CHECK(Disk(phone, "Sun.md").starts_with("| Sun"));
}

TEST_CASE("notebook: what changed elsewhere is kept as a conflict") {
  Phone phone;
  phone("create", {{"name", "a"}});
  std::ofstream(phone.Root() / "a.md") << "elsewhere";
  const auto saved =
      phone("save", {{"id", "a"}, {"base", "# a\n\n"}, {"text", "here"}});
  CHECK(saved["conflict"] == true);
  CHECK(saved["id"] != "a");
  CHECK(Disk(phone, "a.md") == "elsewhere");
  CHECK(Disk(phone, saved["id"].get<std::string>() + ".md") == "here");
}

TEST_CASE("notebook: what is not text cannot be edited") {
  Phone phone;
  std::ofstream(phone.Root() / "a.md") << "\xff\xfe";
  CHECK(phone("read", {{"id", "a"}})["readOnly"] == true);
}

TEST_CASE("notebook: moving tells where notes went") {
  Phone phone;
  phone("create", {{"name", "x/a"}});
  phone("create", {{"name", "b"}});
  Write(phone, "b", "[[a]]");
  auto moved = phone("rename", {{"id", "x/a"}, {"name", "x/c"}});
  CHECK(moved["id"] == "x/c");
  CHECK(moved["relinked"] == 1);
  CHECK(Disk(phone, "b.md") == "[[c]]");
  moved = phone("renameFolder", {{"path", "x"}, {"name", "y"}});
  CHECK(moved["id"] == "y");
  CHECK(moved["moved"]["x/c"] == "y/c");
  const auto deletion = phone("trashFolder", {{"path", "y"}});
  CHECK(phone("read", {{"id", "y/c"}}).is_null());
  auto restored = phone("restoreTrashed", {{"ids", {deletion}}});
  CHECK(restored == Json({{"path", "y"}, {"message", "Restored y"}}));
  CHECK(phone("read", {{"id", "y/c"}})["id"] == "y/c");
  restored = phone("restoreTrashed", {{"ids", {deletion}}});
  CHECK(restored["path"] == "");
}

TEST_CASE("notebook: how long the trash keeps things is chosen") {
  Phone phone;
  phone("create", {{"name", "a"}});
  phone("trash", {{"id", "a"}});
  auto period = phone("trashPeriod");
  CHECK(period["days"] == 0);
  CHECK(period["choices"].size() == 5);
  CHECK(period["notice"] == "");
  CHECK(phone("checkTrash") == 0);
  period = phone("keepTrash", {{"days", 45}});
  CHECK(period["days"] == 45);
  CHECK(period["choices"][3]["name"] == "After 45 days");
  period = phone("keepTrash", {{"days", 7}});
  CHECK(period["notice"].get<std::string>().starts_with("1 thing will be"));
  CHECK(phone("trashRows")[1]["when"] == "7 days left");
  CHECK(phone("keepTrash", {{"days", 0}})["days"] == 0);
}

TEST_CASE("notebook: the trash is listed, read, restored and erased") {
  Phone phone;
  for (const auto* name : {"x/a", "b", "c"}) {
    phone("create", {{"name", name}});
    phone("trash", {{"id", name}});
  }
  auto rows = phone("trashRows");
  REQUIRE(rows.size() == 4);
  CHECK(rows[0]["kind"] == "heading");
  CHECK(rows[0]["title"] == "Today");
  CHECK(rows[1]["title"] == "c");
  CHECK(rows[3]["place"] == "x");
  const auto read = phone("readTrashed", {{"id", rows[3]["id"]}});
  CHECK(read["title"] == "a");
  CHECK(read["text"] == "# a\n\n");
  CHECK(read["about"].get<std::string>().starts_with("Was in x · Deleted on "));
  CHECK(phone("trashRows", {{"query", "x"}}).size() == 2);

  const auto restored =
      phone("restoreTrashed", {{"ids", {rows[1]["id"], rows[2]["id"]}}});
  CHECK(restored["message"] == "Restored 2 things");
  CHECK(phone("eraseTrashed", {{"ids", {rows[3]["id"]}}}) ==
        "Erased from this phone: 1 thing");
  CHECK(phone("trashRows").empty());
  CHECK(phone("readTrashed", {{"id", rows[3]["id"]}}).is_null());
  CHECK(phone("read", {{"id", "b"}})["id"] == "b");
}

TEST_CASE("notebook: finding marks letters in units") {
  Phone phone;
  phone("create", {{"name", "\xf0\x9f\x98\x80 trip"}});
  phone("create", {{"name", "other"}});
  Write(phone, "other", "\xf0\x9f\x98\x80 about the trip\n");
  const auto found = phone("find", {{"query", "trip"}, {"fresh", true}});
  REQUIRE(found["notes"].size() == 2);
  CHECK(found["exists"] == false);
  CHECK(found["notes"][0]["name"]["marks"] == Json({{3, 7}}));
  CHECK(found["notes"][1]["byText"] == true);
  CHECK(found["notes"][1]["at"] == 13);
}

TEST_CASE("notebook: formats and lists work in units") {
  Phone phone;
  const std::string text = "\xf0\x9f\x98\x80 word";
  auto edit = phone(
      "format", {{"format", "Bold"}, {"text", text}, {"begin", 3}, {"end", 7}});
  CHECK(edit["begin"].get<int>() <= 3);
  CHECK(edit["selectionBegin"] == 5);
  CHECK(edit["selectionEnd"] == 9);
  edit = phone("newLine", {{"text", "- [ ] \xc3\xb1"}, {"cursor", 7}});
  CHECK(edit["text"] == "\n- [ ] ");
  CHECK(phone("newLine", {{"text", "plain"}, {"cursor", 5}}).is_null());
  CHECK(phone("styleAt", {{"text", "## \xc3\xb1"}, {"at", 4}}) == "Subtitle");
  CHECK(phone("formatsAt",
              {{"text", "\xc3\xb1\n- **b**"}, {"begin", 6}, {"end", 6}}) ==
        Json({"Bulleted List", "Bold"}));
  CHECK_THROWS(phone(
      "format", {{"format", "Blink"}, {"text", ""}, {"begin", 0}, {"end", 0}}));
}

TEST_CASE("notebook: links lead to notes, files and addresses") {
  Phone phone;
  phone("create", {{"name", "a"}});
  phone("create", {{"name", "b"}});
  CHECK(phone("linkAt", {{"text", "\xf0\x9f\x98\x80 [[b]]"},
                         {"at", 6}})["target"] == "b");
  const auto link = phone("linkAt", {{"text", "x\n[t](b.md) y"}, {"at", 5}});
  CHECK(link["target"] == "b.md");
  CHECK(link["wiki"] == false);
  CHECK(phone("linkAt", {{"text", "x\n[t](b.md) y"}, {"at", 13}}).is_null());
  CHECK(phone("linkAt", {{"text", "\xf0\x9f\x98\x80 [[b]]"}, {"at", 1}})
            .is_null());
  CHECK(phone("openLink", {{"from", "a"}, {"target", "new"}}) ==
        Json{{"note", "new"}, {"created", true}});
  CHECK(phone("missingLinks", {{"from", "a"}, {"text", "[[b]] [[gone]]"}}) ==
        Json{"gone"});
  const auto parsed =
      phone("parse", {{"text", "[[b]] [[gone]]"}, {"missing", Json{"gone"}}});
  CHECK_FALSE(parsed[0]["spans"][0].contains("missing"));
  CHECK(parsed[0]["spans"][2]["missing"] == true);
  CHECK(phone("takeBackLinked", {{"id", "new"}}) == true);
  CHECK(phone("takeBackLinked", {{"id", "none"}}) == false);
  // The last one is the only one marked.
  const auto look = LookOf("[[b]] [[gone]]", {"gone"});
  CHECK(look.runs[2] >> 16 == 0);
  CHECK(look.runs[look.runs.size() - 4] >> 16 == 1);
  CHECK(phone("follow", {{"from", "a"}, {"target", "b.md"}})["note"] == "b");
  CHECK(phone("follow",
              {{"from", "a"}, {"target", "https://x.org"}})["address"] ==
        "https://x.org");
  CHECK_THROWS(phone("follow", {{"from", "a"}, {"target", "none.md"}}));
  const auto picked = phone.Root().parent_path() / "picked";
  std::ofstream(picked) << "bytes";
  CHECK(phone("attach",
              {{"id", "a"}, {"name", "c.png"}, {"path", picked.string()}}) ==
        "![c](assets/c.png)");
  CHECK(Disk(phone, "assets/c.png") == "bytes");
  const auto file =
      phone("linkedFile", {{"from", "a"}, {"target", "assets/c.png"}});
  CHECK(file.get<std::string>().ends_with("assets/c.png"));
  CHECK(
      phone("linkedFile", {{"from", "a"}, {"target", "../picked"}}).is_null());
}

TEST_CASE("notebook: the formatted note") {
  Phone phone;
  const auto blocks = phone(
      "parse",
      {{"text", "# \xc3\xb1 **b**\n\n- [x] t\n\n```mermaid\npie\n```\n"}});
  REQUIRE(blocks.size() == 3);
  CHECK(blocks[0]["kind"] == "heading");
  CHECK(blocks[0]["spans"][1]["bold"] == true);
  CHECK(blocks[1]["children"][0]["task"] == true);
  CHECK(blocks[2]["diagram"].get<std::string>().starts_with("pie"));
}

TEST_CASE("notebook: the theme is that of the phone until one is chosen") {
  Phone phone;
  CHECK(phone("settings")["light"] == false);
  const auto dark = phone("colours");
  CHECK(phone("followSystem", {{"light", true}})["light"] == true);
  CHECK(phone("colours") != dark);
  // Other settings do not change it.
  CHECK(phone("changeSettings", {{"accent", "coral"}})["light"] == true);
  CHECK(phone("changeSettings", {{"theme", "dark"}})["light"] == false);
  CHECK(phone("followSystem", {{"light", true}})["light"] == false);
}

TEST_CASE("notebook: settings keep those of other apps") {
  Phone phone;
  std::filesystem::create_directories(phone.Root() / ".mandua");
  std::ofstream(phone.Root() / ".mandua/settings") << "vim=on\ntab_width=2\n";
  const auto now =
      phone("changeSettings", {{"theme", "light"}, {"accent", "green"}});
  CHECK(now["light"] == true);
  CHECK(phone("colours")["accent"] == 0x1f673f);
  const auto file = Disk(phone, ".mandua/settings");
  CHECK(file.find("vim=on") != std::string::npos);
  CHECK(file.find("tab_width=2") != std::string::npos);
  CHECK(file.find("theme=light") != std::string::npos);
}

TEST_CASE(
    "notebook: the format of PDF files keeps what the app does not show") {
  Phone phone;
  const auto usual = phone("pdfFormat");
  CHECK(usual["paper"] == "a4");
  CHECK(usual["margin"] == 22);
  CHECK(usual["textSize"] == 10.5);
  CHECK(usual["pageNumbers"] == true);
  CHECK(usual["contents"] == false);

  std::filesystem::create_directories(phone.Root() / ".mandua");
  const auto file = phone.Root() / ".mandua/pdf.json";
  std::ofstream(file) << R"({"margin": {"top": 30, "left": 10},
                             "footer": "{title}", "font": "Inter"})";
  auto format = phone("pdfFormat");
  CHECK(format["margin"] == 30);
  CHECK(format["pageNumbers"] == true);
  format["paper"] = "letter";
  CHECK(phone("changePdfFormat", format)["paper"] == "letter");
  auto stored = Json::parse(Disk(phone, ".mandua/pdf.json"));
  CHECK(stored["margin"]["left"] == 10);
  CHECK(stored["footer"] == "{title}");
  CHECK(stored["font"] == "Inter");

  phone("changePdfFormat", {{"margin", 15}, {"pageNumbers", false}});
  stored = Json::parse(Disk(phone, ".mandua/pdf.json"));
  CHECK(stored["margin"] == 15);
  CHECK(stored["footer"] == "");
  CHECK(phone("changePdfFormat", {{"pageNumbers", true}})["pageNumbers"] ==
        true);
  CHECK(!Json::parse(Disk(phone, ".mandua/pdf.json")).contains("footer"));

  std::ofstream(file) << R"({"papel": "a4"})";
  CHECK_THROWS(phone("pdfFormat"));
  CHECK_THROWS(phone("changePdfFormat", {{"paper", "a5"}}));
}

TEST_CASE("notebook: commands are those of a phone") {
  Phone phone;
  const auto commands = phone("commands");
  const auto keys = [&commands](const char* title) {
    const auto found =
        std::find_if(commands.begin(), commands.end(), [&](const Json& one) {
          return one["title"] == title;
        });
    return found == commands.end() ? "missing"
                                   : (*found)["keys"].get<std::string>();
  };
  CHECK(keys("New Note") == "Ctrl+N");
  CHECK(keys("New Folder").empty());
  CHECK(keys("Split Right") == "missing");
  CHECK_THROWS(phone("nothing"));
}

TEST_CASE(
    "notebook: a phone is asked about other networks, and may change it") {
  TestServer server(/*asks=*/true);
  Phone phone;
  const auto step = [](const char* wanted) {
    return [wanted](const Json& state) {
      return state["busy"] == false && state["step"] == wanted;
    };
  };
  phone("beginSetup");
  phone("join", {{"code", server.Code()}});
  phone.Until("setupState", step("create"));
  phone("createVault", {{"passphrase", "correct horse battery"}});
  phone.Until("setupState", step("recovery"));
  phone("confirmSaved");
  CHECK(phone("setupState")["step"] == "away");
  phone("chooseInSetup", {{"relay", false}});
  phone.Until("setupState", step("done"));
  phone("endSetup");
  phone("beginDevices");
  CHECK(phone("devices")["away"] == "Only at home");
  phone("endDevices");
  CHECK(phone("beginAway")["possible"] == true);
  CHECK(phone("away")["now"] == "Only at home");
  phone("chooseAway", {{"relay", false}});
  const auto chosen = phone.Until("away", [](const Json& state) {
    return state["busy"] == false;
  });
  CHECK(chosen["error"] == "");
  phone("endAway");
  CHECK(phone("awayPage").get<std::string>().find("mermaid") !=
        std::string::npos);
}

TEST_CASE("notebook: two phones share notes through a server") {
  TestServer server;
  Phone first;
  Phone second;
  const auto step = [](const char* wanted) {
    return [wanted](const Json& state) {
      return state["busy"] == false && state["step"] == wanted;
    };
  };
  first("create", {{"name", "plan"}});
  CHECK(first("syncState")["connected"] == false);
  CHECK(first("requestSync") == false);
  first("startSync");
  first("beginSetup");
  first("join", {{"code", server.Code()}});
  first.Until("setupState", step("create"));
  first("createVault", {{"passphrase", "correct horse battery"}});
  const auto created = first.Until("setupState", step("recovery"));
  CHECK_FALSE(created["recoveryKey"].get<std::string>().empty());
  const auto sheet = first("recoverySheet");
  CHECK(sheet["text"].get<std::string>().find(
            created["recoveryKey"].get<std::string>()) != std::string::npos);
  first("confirmSaved");
  CHECK(first("setupState")["step"] == "done");
  first("endSetup");
  CHECK(first("requestSync") == true);
  first.Until("syncState", [](const Json& state) {
    return state["good"] == true;
  });

  second("beginSetup");
  first("beginInvitation");
  const auto invited = first.Until("invitation", [](const Json& state) {
    return state["busy"] == false;
  });
  CHECK(invited["error"] == "");
  second("join", {{"code", invited["code"]}});
  second.Until("setupState", step("unlock"));
  second("unlock", {{"secret", "wrong"}});
  const auto refused = second.Until("setupState", step("unlock"));
  CHECK_FALSE(refused["error"].get<std::string>().empty());
  second("unlock", {{"secret", "correct horse battery"}});
  second.Until("setupState", step("done"));
  second("endSetup");
  // In the background, with no screen.
  CHECK(mandua::android::SynchronizeOnce(second.Root()));
  CHECK(Disk(second, "plan.md") == "# plan\n\n");
  // Then live.
  second("startSync");
  Write(first, "plan", "changed");
  bool told = false;
  second.Until("syncState", [&](const Json& state) {
    told = told || state["changedFiles"] == true;
    return told;
  });
  CHECK(Disk(second, "plan.md") == "changed");

  // What cannot arrive is told with its reason, until it does.
  CHECK(second("syncTrouble").is_null());
  std::filesystem::create_directory(second.Root() / "trip.md");
  first("create", {{"name", "trip"}});
  second.Until("syncState", [](const Json& state) {
    return state["trouble"] == true && state["good"] == false;
  });
  const auto trouble = second("syncTrouble");
  REQUIRE(trouble["files"].size() == 1);
  CHECK(trouble["files"][0]["name"] == "trip");
  CHECK(trouble["connect"] == false);
  std::filesystem::remove(second.Root() / "trip.md");
  CHECK(second("requestSync") == true);
  second.Until("syncState", [](const Json& state) {
    return state["good"] == true;
  });

  // Each knows the other, which has not told its name.
  second("beginDevices");
  const auto quiet = [](const Json& state) {
    return state["busy"] == false;
  };
  auto listed = second.Until("devices", quiet);
  REQUIRE(listed["devices"].size() == 2);
  CHECK(listed["wrong"] == false);
  CHECK(listed["current"] == true);
  CHECK(listed["note"] ==
        "Up to date. The device at 127.0.0.1 shares your notes.");
  CHECK(listed["devices"][0]["ours"] == true);
  CHECK(listed["devices"][0]["details"] == "Linux · This device");
  CHECK(listed["devices"][0]["form"] == "computer");
  second("renameDevice",
         {{"id", listed["devices"][1]["id"]}, {"name", "Tablet"}});
  listed = second.Until("devices", quiet);
  CHECK(listed["devices"][1]["name"] == "Tablet");
  second("removeDevice", {{"id", listed["devices"][1]["id"]}});
  listed = second.Until("devices", quiet);
  CHECK(listed["devices"].size() == 1);
  second("endDevices");
  CHECK(second("devices")["devices"].empty());
  // The other learns it, and has to be connected again.
  Write(first, "plan", "too late");
  first.Until("syncState", [](const Json& state) {
    return state["state"] == "failed";
  });
  CHECK(first("requestSync") == false);
  CHECK(Disk(second, "plan.md") == "changed");
}

TEST_CASE("notebook: a phone disconnects itself and keeps its notes") {
  TestServer server;
  Phone phone;
  server.Connect(phone.Root(), "correct horse");
  phone("create", {{"name", "plan"}});
  Write(phone, "plan", "mine");
  const auto quiet = [](const Json& state) {
    return state["busy"] == false;
  };
  phone("beginDevices");
  auto listed = phone.Until("devices", quiet);
  CHECK(listed["left"] == false);
  CHECK(listed["cannotLeave"] == "");
  CHECK(Shows(listed["devices"][0]["removal"], "Disconnect this device?"));
  server.Stop();
  phone("leaveDevices", {{"anyway", false}});
  listed = phone.Until("devices", quiet);
  CHECK(listed["left"] == false);
  CHECK(Shows(listed["cannotLeave"], "Disconnect anyway?"));
  phone("leaveDevices", {{"anyway", true}});
  CHECK(phone.Until("devices", quiet)["left"] == true);
  CHECK(phone("requestSync") == false);
  CHECK(Disk(phone, "plan.md") == "mine");
}

TEST_CASE("notebook: a folder without a server has nothing to synchronize") {
  const Phone phone;
  CHECK_FALSE(mandua::android::SynchronizeOnce(phone.Root()));
}

TEST_CASE("look: dates of tasks are told with their label") {
  const auto today = mandua::Now().day;
  const auto day = [&](int days) {
    return mandua::WriteDay(mandua::AddDays(today, days));
  };
  const auto look = LookOf("- [ ] \xc3\xb1 due:" + day(0) +
                           " at:21:00\n- [ ] b due:" + day(-1) +
                           "\n- [x] c due:" + day(-1) + "\n");
  REQUIRE(look.dates.size() == 9);
  REQUIRE(look.labels.size() == 3);
  CHECK(look.dates[0] == 8);
  CHECK(look.dates[1] == 8 + 14 + 9);
  CHECK(look.dates[2] == 1);
  CHECK(look.labels[0] == "Today, 21:00");
  CHECK(look.dates[5] == 2);
  CHECK(look.labels[1].starts_with("Overdue"));
  CHECK(look.dates[8] == 3);
  CHECK(LookOf("due:" + day(0)).dates.empty());
}

TEST_CASE("bridge: a date is set, read and noticed while it is typed") {
  Phone phone;
  const auto tomorrow = mandua::WriteDay(mandua::AddDays(mandua::Now().day, 1));
  CHECK(phone("taskAt", {{"text", "a\n- [ ] b"}, {"at", 0}}).is_null());
  const std::string text = "\xc3\xb1\n- [ ] b";
  CHECK(phone("taskAt", {{"text", text}, {"at", 9}})["day"] == "");
  const auto set = phone("setDate", {{"text", text},
                                     {"begin", 9},
                                     {"end", 9},
                                     {"day", tomorrow},
                                     {"time", "21:00"}});
  CHECK(set["text"].get<std::string>().ends_with("due:" + tomorrow +
                                                 " at:21:00"));
  const auto typed =
      phone("typedDate", {{"text", text + " tomorrow 9pm"}, {"at", 22}});
  CHECK(typed["begin"] == 10);
  CHECK(typed["end"] == 22);
  CHECK(typed["label"] == "Tomorrow, 21:00");
  CHECK(typed["edit"]["text"] == "due:" + tomorrow + " at:21:00");
  const auto daily =
      phone("typedDate", {{"text", text + " tomorrow every day"}, {"at", 22}});
  CHECK(daily["label"] == "Tomorrow, every day");
  CHECK(daily["edit"]["text"] == "due:" + tomorrow + " every:day");
  CHECK(phone("typedDate", {{"text", text}, {"at", 9}}).is_null());

  CHECK(phone("tickAt", {{"text", "ñ\n- [ ] b"}, {"at", 2}})["edit"] ==
        nlohmann::json({{"begin", 5},
                        {"end", 6},
                        {"text", "x"},
                        {"selectionBegin", 2},
                        {"selectionEnd", 2}}));
  const auto today = mandua::WriteDay(mandua::Now().day);
  const auto again = phone(
      "tickAt", {{"text", "- [ ] b due:" + today + " every:day"}, {"at", 0}});
  CHECK(again["told"] == "Done. Next: Tomorrow");
  CHECK(phone("tickAt", {{"text", "b"}, {"at", 0}}).is_null());
}

TEST_CASE("bridge: what is due is ticked, moved, added and undone") {
  Phone phone;
  const auto day = [](int days) {
    return mandua::WriteDay(mandua::AddDays(mandua::Now().day, days));
  };
  const std::string rent = "- [ ] Rent due:" + day(0);
  std::ofstream(phone.Root() / "n.md") << rent << "\n";
  phone("changed");
  auto today = phone("tasks");
  CHECK(today["count"] == 1);
  CHECK(today["day"] == day(0));
  REQUIRE(today["rows"].size() == 2);
  CHECK(today["rows"][0]["kind"] == "heading");
  CHECK(today["rows"][1]["title"] == "Rent");
  const Json row = {{"row", 1}, {"source", rent}};
  today = phone("tickTask", row);
  CHECK(today["found"] == true);
  CHECK(today["rows"][1]["done"] == true);
  CHECK(Disk(phone, "n.md") == "- [x] Rent due:" + day(0) + "\n");
  // The row is not that one any more.
  CHECK(phone("tickTask", row)["found"] == false);
  CHECK(phone("undoTask")["found"] == true);
  CHECK(phone("undoTask")["found"] == false);
  auto later = row;
  later["day"] = day(2);
  CHECK(phone("moveTask", later)["count"] == 0);
  CHECK(Disk(phone, "n.md") == "- [ ] Rent due:" + day(2) + "\n");
  CHECK(phone("foldTasks")["rows"].back()["title"] == "Rent");
  const auto added = phone("addTask", {{"text", "Sweep"}});
  CHECK(added["count"] == 1);
  CHECK(added["added"] == "Inbox");
  CHECK(added["where"] == "");
  CHECK(phone("addTask", {{"text", "Rent 2099-03-05"}})["where"] ==
        "Inbox · Thu 5 Mar 2099");
  CHECK(phone("undoTask")["found"] == true);
  CHECK(Disk(phone, "Tasks.md").ends_with("- [ ] Sweep due:" + day(0) + "\n"));
  CHECK(phone("showTasks", {{"kind", "today"}})["count"] == 1);
}

TEST_CASE("bridge: the home, and lists of tasks") {
  Phone phone;
  std::ofstream(phone.Root() / "n.md") << "# n\n";
  phone("changed");
  phone("show", {{"id", "n"}});
  // Searching counts it as used, however short that was.
  phone("find", {{"query", ""}, {"fresh", true}});
  auto told = phone("showTasks", {{"kind", "home"}});
  CHECK(told["scope"]["kind"] == "home");
  CHECK(told["rows"][0]["kind"] == "continue");
  CHECK(told["rows"][0]["id"] == "n");
  CHECK(told["rows"][1]["when"] == mandua::LongDay(mandua::Now().day));
  // From there it goes to the Inbox, and needs no date.
  told = phone("addTask", {{"text", "Shelf"}});
  CHECK(told["added"] == "Inbox");
  CHECK(Disk(phone, "Tasks.md").ends_with("- [ ] Shelf\n"));

  told = phone("createList", {{"name", "House"}});
  CHECK(told["title"] == "House");
  CHECK(told["scope"]["id"] == "Tasks/House");
  told = phone("showTasks", {{"kind", "note"}, {"id", "Tasks"}});
  REQUIRE(told["entries"].size() == 4);
  CHECK(told["entries"][2]["name"] == "Inbox");
  CHECK(told["entries"][2]["own"] == false);
  CHECK(told["entries"][3]["own"] == true);
  CHECK(told["rows"][0]["files"] == true);
  Json row = {{"row", 0}, {"source", "- [ ] Shelf"}, {"list", "House"}};
  CHECK(phone("fileTask", row)["found"] == true);
  CHECK(Disk(phone, "Tasks/House.md").ends_with("- [ ] Shelf\n"));
  CHECK(phone("fileTask", row)["found"] == false);
  CHECK(phone("undoTask")["found"] == true);
  CHECK(phone("deleteTask", row)["found"] == true);
  CHECK(Disk(phone, "Tasks.md").find("Shelf") == std::string::npos);
  CHECK(phone("deleteTask", row)["found"] == false);
  CHECK(phone("undoTask")["found"] == true);
  row["list"] = "Garden";
  CHECK(phone("fileTask", row)["found"] == true);
  CHECK(Disk(phone, "Tasks/Garden.md").ends_with("- [ ] Shelf\n"));
}

TEST_CASE("bridge: the form for a date goes step by step") {
  Phone phone;
  CHECK_THROWS(phone("dateForm", {{"time", "9"}}));
  const auto today = mandua::Now().day;
  const auto next = mandua::WriteDay(mandua::AddDays(today, 1));
  auto form = phone("dateForm", {{"open", {{"day", next}, {"time", ""}}}});
  // On the day of the task, so that setting it does not move the task.
  CHECK(form["selected"] == -1);
  CHECK(form["answer"]["day"] == next);
  CHECK(form["days"].size() == 42);
  // For who hears it, a number alone says little.
  CHECK(form["days"][0]["name"].get<std::string>().find(' ') !=
        std::string::npos);
  CHECK(form["weekdays"].size() == 7);
  // A time alone keeps the day.
  form = phone("dateForm", {{"time", "9pm"}});
  CHECK(form["selected"] == -1);
  CHECK(form["answer"]["day"] == next);
  CHECK(form["answer"]["time"] == "21:00");
  form = phone("dateForm", {{"time", "x"}});
  CHECK(form["timeIsValid"] == false);
  CHECK(form["answer"].is_null());
  phone("dateForm", {{"time", ""}});
  form = phone("dateForm", {{"query", "in 3 days"}});
  CHECK(form["answer"]["day"] == mandua::WriteDay(mandua::AddDays(today, 3)));
  const auto month = form["month"];
  CHECK(phone("dateForm", {{"months", 1}})["month"] != month);
  form = phone("dateForm", {{"pick", "2031-02-03"}});
  CHECK(form["answer"]["day"] == "2031-02-03");
  form = phone("dateForm", {{"query", "no date"}});
  CHECK(form["answer"]["day"] == "");
}

TEST_CASE("bridge: the form for a table goes step by step") {
  Phone phone;
  using Steps = std::vector<nlohmann::json>;
  CHECK_THROWS(phone("tableForm", {{"steps", Steps{}}}));
  // The places are those of Android, where the first letter is one.
  const std::string text = "ñ\n\n| Day | Cost |\n| - | - |\n| Mon | **1** |\n";
  auto form =
      phone("tableForm",
            {{"text", text}, {"at", text.find("Mon") - 1}, {"steps", Steps{}}});
  CHECK(form["names"] == std::vector<std::string>{"Day", "Cost"});
  CHECK(form["cell"] == "Mon");
  CHECK(form["changed"] == false);
  CHECK(form["rows"][1][1][0]["bold"] == true);
  form =
      phone("tableForm", {{"steps", Steps{{{"kind", "write"}, {"text", "Sun"}},
                                          {{"kind", "next"}},
                                          {{"kind", "side"}, {"by", 1}}}}});
  CHECK(form["column"] == 1);
  CHECK(form["sides"][1] == 2);
  CHECK(form["changed"] == true);
  const auto written =
      phone("writeTable", {{"text", text}, {"cursor", text.size() - 1}});
  CHECK(written["notice"] == "");
  CHECK(written["edit"]["text"].get<std::string>().find("| Sun |") !=
        std::string::npos);
  // In a note that is not on the screen, and then in one that was deleted.
  phone("save", {{"id", "n"}, {"base", ""}, {"text", text}});
  phone("putTable", {{"id", "n"}});
  CHECK(phone("read", {{"id", "n"}})["text"].get<std::string>().find("Sun") !=
        std::string::npos);
  phone("putTable", {{"id", "gone"}});
  CHECK(phone("read", {{"id", "gone"}})["text"].get<std::string>().starts_with(
      "| "));
  CHECK_THROWS(phone("tableForm", {{"steps", Steps{{{"kind", "fly"}}}}}));
}

TEST_CASE("bridge: every drawing arrives whole") {
  const auto all = Json::parse(mandua::android::Sketches());
  CHECK(all.size() == std::size(mandua::kSketches));
  for (const auto sketch : mandua::kSketches) {
    const auto& drawing = all.at(std::string(mandua::NameOf(sketch)));
    CHECK(drawing["description"] == mandua::DescriptionOf(sketch));
    CHECK(drawing["shapes"].size() == mandua::ShapesOf(sketch).size());
  }
  const auto& base = all["notJoined"]["shapes"][1];
  CHECK(base["kind"] == "box");
  CHECK(base["ink"] == "accent");
  CHECK(base["fill"] == "inside");
  CHECK(base["width"] == 104);
}
