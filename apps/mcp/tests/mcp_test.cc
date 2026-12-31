#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "mandua/dates.h"

#include "mcp/export.h"
#include "mcp/freshness.h"
#include "mcp/server.h"
#include "test_directory.h"

using nlohmann::json;

namespace {

json Send(mandua::mcp::Server& server, const json& message) {
  const auto response = server.Handle(message.dump());
  REQUIRE(response);
  REQUIRE(response->find('\n') == std::string::npos);
  return json::parse(*response);
}

json Request(const std::string& method, json params = json::object()) {
  params["_meta"] = {
      {"io.modelcontextprotocol/protocolVersion", "2026-07-28"},
      {"io.modelcontextprotocol/clientCapabilities", json::object()}};
  return {
      {"jsonrpc", "2.0"}, {"id", 1}, {"method", method}, {"params", params}};
}

json Call(mandua::mcp::Server& server, const std::string& tool,
          const json& arguments = json::object()) {
  return Send(server,
              Request("tools/call", {{"name", tool}, {"arguments", arguments}}))
      .at("result");
}

bool Failed(const json& result) {
  return result.at("isError").get<bool>();
}

json Data(const json& result) {
  REQUIRE_FALSE(Failed(result));
  return result.at("structuredContent");
}

}  // namespace

TEST_CASE("agents can synchronize and learn what changed") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  mandua::mcp::Server alone(workspace);
  REQUIRE(Failed(Call(alone, "sync_notes")));

  mandua::sync::Report report;
  report.downloaded = {"a.md"};
  report.uploaded = {"b.md", "c.md"};
  mandua::mcp::Server server(workspace, [&] {
    return std::optional<mandua::sync::Report>(report);
  });
  const auto data = Data(Call(server, "sync_notes"));
  REQUIRE(data.at("received") == json{"a.md"});
  REQUIRE(data.at("sent").size() == 2);
  REQUIRE(data.at("conflicts").empty());
}

TEST_CASE("read-only agents cannot change notes") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("plan");
  mandua::mcp::Server server(workspace, {}, {.read_only = true});

  const auto tools =
      Send(server, Request("tools/list")).at("result").at("tools");
  CHECK(tools.size() == 10);
  for (const auto& tool : tools) {
    INFO(tool.at("name"));
    CHECK((tool.at("annotations").at("readOnlyHint") ||
           tool.at("name") == "sync_notes"));
  }
  CHECK(Data(Call(server, "read_note", {{"id", "plan"}})).at("id") == "plan");
  const auto refused = Call(server, "trash_note", {{"id", "plan"}});
  CHECK(Failed(refused));
  CHECK(refused.dump().find("read-only") != std::string::npos);
  CHECK(workspace.Read("plan"));
}

TEST_CASE("agents are told when notes may be out of date") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("plan");
  std::string warning = "Old notes";
  mandua::mcp::Server server(workspace, {}, {.warning = [&] {
                               return warning;
                             }});
  auto result = Call(server, "read_note", {{"id", "plan"}});
  CHECK(Data(result).at("warning") == "Old notes");
  CHECK(result.at("content").dump().find("Old notes") != std::string::npos);
  result = Call(server, "read_note", {{"id", "other"}});
  CHECK(Failed(result));
  CHECK(result.dump().find("Old notes") != std::string::npos);
  // It says by itself how it went.
  CHECK(Call(server, "sync_notes").dump().find("Old notes") ==
        std::string::npos);

  warning.clear();
  CHECK_FALSE(
      Data(Call(server, "read_note", {{"id", "plan"}})).contains("warning"));
}

TEST_CASE("agents learn once that notes stay on this computer") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  std::string told;
  mandua::mcp::Server server(workspace, {},
                             {.place =
                                  [] {
                                    return "In ~/notes.";
                                  },
                              .after_change =
                                  [&] {
                                    return told;
                                  }});
  CHECK(Send(server, Request("server/discover")).dump().find("In ~/notes.") !=
        std::string::npos);
  CHECK_FALSE(
      Data(Call(server, "create_note", {{"name", "a"}})).contains("warning"));
  // The user disconnected meanwhile.
  told = "Only here";
  CHECK_FALSE(Data(Call(server, "list_notes")).contains("warning"));
  CHECK(Data(Call(server, "create_note", {{"name", "b"}})).at("warning") ==
        "Only here");
  CHECK_FALSE(
      Data(Call(server, "create_note", {{"name", "c"}})).contains("warning"));
}

TEST_CASE("the first answer waits for the notes, but not for long") {
  using mandua::sync::AutoState;
  using mandua::sync::AutoStatus;
  using std::chrono::milliseconds;
  const auto told = [](AutoState state, bool finished) {
    AutoStatus status;
    status.state = state;
    status.finished = finished;
    return status;
  };

  SECTION("until they are here") {
    mandua::mcp::Freshness freshness(true, std::chrono::seconds(30));
    freshness.Told(told(AutoState::kSyncing, false));
    std::thread worker([&] {
      std::this_thread::sleep_for(milliseconds(30));
      // Another program was synchronizing; it is tried again.
      freshness.Told(told(AutoState::kSyncing, true));
      freshness.Told(told(AutoState::kIdle, true));
    });
    CHECK(freshness.Warning().empty());
    worker.join();
  }
  SECTION("or the time is over") {
    mandua::mcp::Freshness freshness(true, milliseconds(20));
    auto status = told(AutoState::kSyncing, false);
    status.progress = {.done = 3, .total = 40};
    freshness.Told(status);
    CHECK(freshness.Warning().find("3 of 40") != std::string::npos);
    freshness.Told(told(AutoState::kIdle, true));
    CHECK(freshness.Warning().empty());
  }
  SECTION("or the server does not answer") {
    mandua::mcp::Freshness freshness(true, std::chrono::seconds(30));
    auto status = told(AutoState::kFailed, true);
    status.error = "No answer";
    freshness.Told(status);
    CHECK(freshness.Warning().find("No answer") != std::string::npos);
    // Trying again does not make them newer.
    freshness.Told(told(AutoState::kSyncing, false));
    CHECK_FALSE(freshness.Warning().empty());
    freshness.Told(told(AutoState::kIdle, true));
    CHECK(freshness.Warning().empty());
  }
  SECTION("and not at all without a server") {
    mandua::mcp::Freshness freshness(true, std::chrono::seconds(30));
    freshness.Told(told(AutoState::kOff, true));
    CHECK(freshness.Warning().empty());
    mandua::mcp::Freshness off(false, std::chrono::seconds(30));
    CHECK(off.Warning().empty());
  }
}

TEST_CASE("agents can attach files and read them back") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("work/plan");
  mandua::mcp::Server server(workspace);

  const auto attached =
      Data(Call(server, "attach_file",
                {{"id", "work/plan"}, {"name", "dot.png"}, {"data", "cG5n"}}));
  CHECK(attached.at("path") == "assets/dot.png");
  CHECK(workspace.Read("work/plan") == "# plan\n\n![dot](../assets/dot.png)\n");

  const auto read =
      Call(server, "read_attachment",
           {{"id", "work/plan"}, {"target", "../assets/dot.png"}});
  CHECK(Data(read).at("mimeType") == "image/png");
  CHECK(read.at("content")[0] ==
        json{{"type", "image"}, {"data", "cG5n"}, {"mimeType", "image/png"}});

  CHECK(Failed(Call(server, "attach_file",
                    {{"id", "work/plan"}, {"name", "a"}, {"data", "!"}})));
  CHECK(Failed(Call(server, "attach_file",
                    {{"id", "none"}, {"name", "a"}, {"data", "cG5n"}})));
  CHECK(Failed(Call(server, "read_attachment",
                    {{"id", "work/plan"}, {"target", "../../x"}})));
}

TEST_CASE("a note is exported as a file, without writing any") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const auto root = temporary.Path();
  std::ofstream(root / "Plan.md")
      << "# Plan\n\n```mermaid\nflowchart LR\n  A --\n```\n";
  const auto program =
      std::filesystem::read_symlink("/proc/self/exe").parent_path();
  mandua::mcp::Options options;
  options.read_only = true;
  options.pdf = [&](const std::string& id, const std::string& profile) {
    return mandua::mcp::Export(program / "mandua-pdf", root, id, profile);
  };
  mandua::mcp::Server server(workspace, {}, options);
  const auto result = Call(server, "export_pdf", {{"id", "Plan"}});
  CHECK(Data(result).at("name") == "Plan.pdf");
  CHECK(Data(result)
            .at("problems")
            .get<std::string>()
            .starts_with("Not a valid diagram"));
  const auto resource = result.at("content")[0].at("resource");
  CHECK(resource.at("uri") == "note:Plan.pdf");
  CHECK(resource.at("mimeType") == "application/pdf");
  // `%PDF-` in base64.
  CHECK(resource.at("blob").get<std::string>().starts_with("JVBERi"));
  CHECK_FALSE(std::filesystem::exists(root / "Plan.pdf"));
  const auto phone =
      Call(server, "export_pdf", {{"id", "Plan"}, {"format", "phone"}});
  CHECK_FALSE(Failed(phone));
  CHECK(phone != result);
  CHECK(Failed(
      Call(server, "export_pdf", {{"id", "Plan"}, {"format", "watch"}})));
  const auto lost = Call(server, "export_pdf", {{"id", "Nowhere"}});
  CHECK(Failed(lost));
  CHECK(lost.at("content")[0].at("text") == "Note not found: Nowhere");
  mandua::mcp::Server without(workspace);
  CHECK(Failed(Call(without, "export_pdf", {{"id", "Plan"}})));
}

TEST_CASE("both protocol eras are served") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  mandua::mcp::Server server(workspace);

  const auto discover = Send(server, Request("server/discover"));
  REQUIRE(discover["result"]["supportedVersions"][0] == "2026-07-28");
  REQUIRE(discover["result"]["resultType"] == "complete");

  const json bare = {{"jsonrpc", "2.0"}, {"id", 2}, {"method", "tools/list"}};
  REQUIRE(Send(server, bare)["error"]["code"] == -32602);

  const auto hello =
      Send(server, {{"jsonrpc", "2.0"},
                    {"id", "a"},
                    {"method", "initialize"},
                    {"params", {{"protocolVersion", "2025-06-18"}}}});
  REQUIRE(hello["id"] == "a");
  REQUIRE(hello["result"]["protocolVersion"] == "2025-06-18");
  REQUIRE_FALSE(server.Handle(
      R"({"jsonrpc":"2.0","method":"notifications/initialized"})"));
  REQUIRE(Send(server, bare)["result"]["tools"].size() == 25);
}

TEST_CASE("malformed messages get protocol errors") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  mandua::mcp::Server server(workspace);
  REQUIRE(json::parse(*server.Handle("{"))["error"]["code"] == -32700);
  REQUIRE(json::parse(*server.Handle("[]"))["error"]["code"] == -32600);
  REQUIRE(Send(server, Request("nope"))["error"]["code"] == -32601);
  REQUIRE(Send(server, Request("tools/call",
                               {{"name", "nope"}}))["error"]["code"] == -32602);
  auto future = Request("tools/list");
  future["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"] = "2999";
  const auto error = Send(server, future)["error"];
  REQUIRE(error["code"] == -32022);
  REQUIRE(error["data"]["requested"] == "2999");
}

TEST_CASE("an agent can create, find, edit and trash notes") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  mandua::mcp::Server server(workspace);

  const auto created =
      Data(Call(server, "create_note",
                {{"name", "work/Plan"}, {"content", "# Plan\nbuy yerba\n"}}));
  REQUIRE(created["id"] == "work/Plan");
  REQUIRE(Failed(Call(server, "create_note", {{"name", "work/Plan"}})));
  REQUIRE(Data(Call(server, "list_notes", {{"folder", "work"}}))["notes"] ==
          json{"work/Plan"});
  REQUIRE(Data(Call(server, "find_notes", {{"query", "wpl"}}))["notes"] ==
          json{"work/Plan"});
  const auto found = Data(Call(server, "search_notes", {{"query", "Yerba"}}));
  REQUIRE(found["results"][0]["id"] == "work/Plan");
  REQUIRE(found["results"][0]["excerpt"] == "buy yerba");
  const auto words =
      Data(Call(server, "search_notes", {{"query", "yérba WORK buy"}}));
  REQUIRE(words["total"] == 1);
  REQUIRE(words["results"][0]["excerpt"] == "buy yerba");

  const auto read = Data(Call(server, "read_note", {{"id", "work/Plan"}}));
  REQUIRE(read["content"] == "# Plan\nbuy yerba\n");
  Data(Call(server, "append_to_note", {{"id", "work/Plan"}, {"text", "more"}}));
  REQUIRE(workspace.Read("work/Plan") == "# Plan\nbuy yerba\nmore\n");

  const json stale = {
      {"id", "work/Plan"}, {"content", "lost"}, {"revision", read["revision"]}};
  REQUIRE(Failed(Call(server, "update_note", stale)));
  REQUIRE(workspace.Read("work/Plan") == "# Plan\nbuy yerba\nmore\n");
  auto fresh = stale;
  fresh["revision"] =
      Data(Call(server, "read_note", {{"id", "work/Plan"}}))["revision"];
  Data(Call(server, "update_note", fresh));
  REQUIRE(workspace.Read("work/Plan") == "lost");

  Data(Call(server, "rename_note", {{"id", "work/Plan"}, {"name", "Done"}}));
  REQUIRE(workspace.Read("Done") == "lost");
  REQUIRE_FALSE(workspace.Read("work/Plan"));
  Data(Call(server, "rename_note", {{"id", "Done"}, {"name", "work/Plan"}}));

  const auto moved =
      Data(Call(server, "move_notes",
                {{"ids", json::array({"work/Plan"})}, {"folder", "far/away"}}));
  REQUIRE(moved["ids"] == json::array({"far/away/Plan"}));
  REQUIRE(Failed(
      Call(server, "move_notes", {{"ids", "work/Plan"}, {"folder", "x"}})));
  Data(Call(server, "move_notes",
            {{"ids", json::array({"far/away/Plan"})}, {"folder", "work"}}));
  REQUIRE(workspace.Read("work/Plan") == "lost");

  Data(Call(server, "trash_note", {{"id", "work/Plan"}}));
  REQUIRE(Failed(Call(server, "read_note", {{"id", "work/Plan"}})));
  workspace.Create("work/Plan");
  Data(Call(server, "trash_note", {{"id", "work/Plan"}}));
  const auto trash = Data(Call(server, "list_trash")).at("trash");
  REQUIRE(trash.size() == 2);
  CHECK(trash[1].at("path") == "work/Plan.md");
  CHECK(trash[1].at("deleted").get<std::string>().size() == 16);
  const auto back = Data(
      Call(server, "restore_trashed", {{"trash_id", trash[1].at("trash_id")}}));
  CHECK(back.at("id") == "work/Plan");
  CHECK(workspace.Read("work/Plan") == "lost");
  CHECK(Failed(Call(server, "restore_trashed",
                    {{"trash_id", trash[1].at("trash_id")}})));
  CHECK(Failed(Call(server, "restore_trashed", {{"trash_id", "../work"}})));
  CHECK(Data(Call(server, "list_trash")).at("trash").size() == 1);
}

TEST_CASE("agents cannot escape the notes or damage unreadable files") {
  TemporaryDirectory temporary;
  const auto root = temporary.Path() / "notes";
  mandua::Workspace workspace(root);
  std::ofstream(temporary.Path() / "secret.md") << "secret";
  std::ofstream(root / "binary.md", std::ios::binary) << "\xff\xfe";
  mandua::mcp::Server server(workspace);
  REQUIRE(Failed(Call(server, "read_note", {{"id", "../secret"}})));
  REQUIRE(Failed(Call(server, "create_note", {{"name", "../escape"}})));
  REQUIRE_FALSE(std::filesystem::exists(temporary.Path() / "escape.md"));
  REQUIRE(Failed(Call(server, "read_note", {{"id", "binary"}})));
  REQUIRE(Failed(
      Call(server, "append_to_note", {{"id", "binary"}, {"text", "x"}})));
  REQUIRE(Failed(Call(server, "read_note", {{"id", 3}})));
  REQUIRE(workspace.Read("binary") == "\xff\xfe");
}

TEST_CASE("agents can follow links in both directions") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("Plan");
  mandua::mcp::Server server(workspace);
  Data(Call(server, "create_note",
            {{"name", "log"}, {"content", "did [[plan]], [[later]]\n"}}));
  const auto plan = Data(Call(server, "note_links", {{"id", "Plan"}}));
  REQUIRE(plan.at("backlinks").at(0).at("id") == "log");
  const auto log = Data(Call(server, "note_links", {{"id", "log"}}));
  REQUIRE(log.at("links").at(0).at("id") == "Plan");
  REQUIRE(log.at("links").at(1).at("id").is_null());
  const auto renamed = Data(
      Call(server, "rename_note", {{"id", "Plan"}, {"name", "work/Road"}}));
  REQUIRE(renamed.at("updated") == json{"log"});
}

TEST_CASE("agents can create, see and remove empty folders") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  mandua::mcp::Server server(workspace);
  workspace.Create("work/Plan");
  REQUIRE(Data(Call(server, "create_folder", {{"name", "work/Ideas"}}))["id"] ==
          "work/Ideas");
  REQUIRE(Failed(Call(server, "create_folder", {{"name", "work"}})));
  const auto listed = Data(Call(server, "list_notes", {{"folder", "work"}}));
  REQUIRE(listed["empty_folders"] == json{"work/Ideas"});
  REQUIRE(listed["notes"] == json{"work/Plan"});
  REQUIRE(Data(Call(server, "list_notes", {{"folder", "x"}}))["empty_folders"]
              .empty());
  REQUIRE(Failed(Call(server, "remove_folder", {{"id", "work"}})));
  Data(Call(server, "remove_folder", {{"id", "work/Ideas"}}));
  REQUIRE_FALSE(std::filesystem::exists(temporary.Path() / "work/Ideas"));
}

TEST_CASE("agents can move and trash folders") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  mandua::mcp::Server server(workspace);
  workspace.Create("work/Plan");
  workspace.Create("Home");
  workspace.Save("Home", "# Home\n\n", "[[work/Plan]]");
  const auto moved =
      Data(Call(server, "rename_folder", {{"id", "work"}, {"name", "old/w"}}));
  REQUIRE(moved["id"] == "old/w");
  REQUIRE(moved["updated"] == json{"Home"});
  REQUIRE(workspace.Read("Home") == "[[old/w/Plan]]");
  REQUIRE(Failed(
      Call(server, "rename_folder", {{"id", "old"}, {"name", "old/x"}})));
  Data(Call(server, "trash_folder", {{"id", "old"}}));
  REQUIRE_FALSE(workspace.Read("old/w/Plan"));
  REQUIRE(Failed(Call(server, "trash_folder", {{"id", "old"}})));
  const auto back = Data(Call(server, "restore_trashed", json::object()));
  REQUIRE(back["id"] == "old");
  REQUIRE(back["folder"] == true);
  REQUIRE(workspace.Read("old/w/Plan"));
  REQUIRE(Failed(Call(server, "restore_trashed", json::object())));
}

TEST_CASE("agents list, add, tick and move tasks") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  mandua::mcp::Server server(workspace);
  const auto day = [](int ahead) {
    return mandua::WriteDay(mandua::AddDays(mandua::Now().day, ahead));
  };
  workspace.Create("plan");
  workspace.Save("plan", *workspace.Read("plan"),
                 "- [ ] Old due:" + day(-3) + "\n- [ ] Far due:" + day(30) +
                     " at:21:00\n");
  CHECK(Data(Call(server, "add_task", {{"text", "Pay rent tomorrow 9pm"}})) ==
        json{{"id", "Tasks"},
             {"text", "- [ ] Pay rent due:" + day(1) + " at:21:00"}});
  auto list = Data(Call(server, "list_tasks"));
  CHECK(list.at("total") == 2);
  CHECK(list.at("today") == day(0));
  const auto old = list.at("overdue").at(0);
  CHECK(old.at("title") == "Old");
  CHECK(old.at("line") == 1);
  CHECK(list.at("later").at(0).at("at") == "21:00");
  list = Data(Call(server, "list_tasks", {{"until", day(30)}}));
  CHECK(list.at("total") == 3);
  CHECK(Failed(Call(server, "list_tasks", {{"until", "soon"}})));

  json change = {{"id", "plan"},
                 {"line", old.at("line")},
                 {"text", old.at("text")},
                 {"due", "tomorrow"}};
  Data(Call(server, "change_task", change));
  CHECK(workspace.Read("plan")->starts_with("- [ ] Old due:" + day(1) + "\n"));
  // It is not the same line any more.
  const auto refused = Call(server, "change_task", change);
  CHECK(Failed(refused));
  CHECK(refused.dump().find("changed since") != std::string::npos);
  change["text"] = "- [ ] Old due:" + day(1);
  change["due"] = "none";
  change["done"] = "true";
  Data(Call(server, "change_task", change));
  CHECK(workspace.Read("plan")->starts_with("- [x] Old\n"));
  change["text"] = "- [x] Old";
  workspace.Save("plan", *workspace.Read("plan"),
                 "- [ ] Rent due:" + day(0) + " every:day\n");
  const auto again =
      Data(Call(server, "change_task",
                {{"id", "plan"},
                 {"line", 1},
                 {"text", "- [ ] Rent due:" + day(0) + " every:day"},
                 {"done", true}}));
  CHECK(again.at("next") == day(1));
  CHECK(workspace.Read("plan") == "- [ ] Rent due:" + day(1) + " every:day\n");

  // When to remind, alone or with the date.
  json remind = {{"id", "plan"},
                 {"line", 1},
                 {"text", "- [ ] Rent due:" + day(1) + " every:day"},
                 {"remind", "1h"}};
  CHECK(Failed(Call(server, "change_task", remind)));
  remind["due"] = "tomorrow 9pm";
  Data(Call(server, "change_task", remind));
  const auto reminding = "- [ ] Rent due:" + day(1) + " at:21:00 remind:1h";
  CHECK(workspace.Read("plan") == reminding + " every:day\n");
  list = Data(Call(server, "list_tasks"));
  CHECK(list.dump().find(R"("remind":"1h")") != std::string::npos);
  remind.erase("due");
  remind["text"] = reminding + " every:day";
  for (const char* wrong : {"often", "1h,often", "1h,no"}) {
    remind["remind"] = wrong;
    CHECK(Failed(Call(server, "change_task", remind)));
  }
  remind["remind"] = "0m,1h";
  Data(Call(server, "change_task", remind));
  CHECK(workspace.Read("plan")->find("remind:0m,1h ") != std::string::npos);
  remind["text"] =
      "- [ ] Rent due:" + day(1) + " at:21:00 remind:0m,1h every:day";
  remind["remind"] = "default";
  Data(Call(server, "change_task", remind));
  CHECK(workspace.Read("plan") ==
        "- [ ] Rent due:" + day(1) + " at:21:00 every:day\n");
  CHECK(
      Data(Call(server, "add_task", {{"text", "Call tomorrow 9pm remind:10m"}}))
          .at("text") == "- [ ] Call due:" + day(1) + " at:21:00 remind:10m");

  change["due"] = "some day";
  CHECK(Failed(Call(server, "change_task", change)));
}

TEST_CASE("agents read and change the note and the steps of a task") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  mandua::mcp::Server server(workspace);
  workspace.Create("Tasks/House");
  workspace.Save("Tasks/House", *workspace.Read("Tasks/House"),
                 "- [ ] Paint due:2027-01-08\n  Blue\n  - [x] Buy\n"
                 "  - [ ] Sand\n- [ ] Rest\n");
  const auto list =
      Data(Call(server, "list_tasks", {{"list", "House"}})).dump();
  CHECK(list.find(R"("note":"Blue")") != std::string::npos);
  CHECK(list.find(R"({"done":true,"text":"Buy"})") != std::string::npos);
  json change = {{"id", "Tasks/House"},
                 {"line", 1},
                 {"text", "- [ ] Paint due:2027-01-08"}};
  const auto with = [&](json more) {
    more.update(change);
    return Call(server, "change_task", more);
  };
  Data(with({{"note", "Red\nor green"}}));
  Data(with({{"step", 2}, {"done", true}}));
  Data(with({{"step", 3}, {"step_text", "Dry"}}));
  Data(with({{"step", 1}, {"step_text", ""}}));
  const auto told = Data(with({{"title", "Paint it"}}));
  CHECK(told.at("text") == "- [ ] Paint it due:2027-01-08");
  CHECK(workspace.Read("Tasks/House") ==
        "- [ ] Paint it due:2027-01-08\n  Red\n  or green\n"
        "  - [x] Sand\n  - [ ] Dry\n- [ ] Rest\n");
  // Its line is another one now.
  CHECK(Failed(with({{"note", "x"}})));
  change["text"] = told.at("text");
  CHECK(Failed(with({{"step", 9}, {"step_text", "x"}})));
  CHECK(Failed(with({{"step", 0}, {"step_text", "x"}})));
  CHECK(Failed(with({{"step", 1}})));
  CHECK(Failed(with({{"note", "x"}, {"done", true}})));
}

TEST_CASE("agents use the lists of tasks") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  mandua::mcp::Server server(workspace);
  // Without a date, it has none.
  CHECK(Data(Call(server, "add_task", {{"text", "Buy a shelf"}})) ==
        json{{"id", "Tasks"}, {"text", "- [ ] Buy a shelf"}});
  CHECK(Data(Call(server, "add_task", {{"text", "Paint"}, {"list", "House"}}))
            .at("id") == "Tasks/House");
  const auto all = Data(Call(server, "list_tasks"));
  CHECK(all.at("total") == 0);
  CHECK(all.at("lists") == json{"Inbox", "House"});
  auto list = Data(Call(server, "list_tasks", {{"list", "Inbox"}}));
  CHECK(list.at("total") == 1);
  const auto shelf = list.at("tasks").at(0);
  CHECK(shelf.at("title") == "Buy a shelf");
  CHECK_FALSE(shelf.contains("due"));
  CHECK(Failed(Call(server, "list_tasks", {{"list", "Garden"}})));

  json move = {{"id", shelf.at("id")},
               {"line", shelf.at("line")},
               {"text", shelf.at("text")},
               {"list", "House"}};
  move["done"] = true;
  CHECK(Failed(Call(server, "change_task", move)));
  move.erase("done");
  CHECK(Data(Call(server, "change_task", move)).at("id") == "Tasks/House");
  CHECK(Failed(Call(server, "change_task", move)));
  list = Data(Call(server, "list_tasks", {{"list", "House"}}));
  CHECK(list.at("total") == 2);
  CHECK(Data(Call(server, "list_tasks", {{"list", "Inbox"}})).at("total") == 0);

  const auto paint = list.at("tasks").at(0);
  const json gone = {{"id", paint.at("id")},
                     {"line", paint.at("line")},
                     {"text", paint.at("text")}};
  CHECK(Data(Call(server, "delete_task", gone)).at("deleted") == "- [ ] Paint");
  CHECK(Failed(Call(server, "delete_task", gone)));
  CHECK(Data(Call(server, "list_tasks", {{"list", "House"}})).at("total") == 1);

  workspace.Create("plan");
  workspace.Save("plan", *workspace.Read("plan"), "- [ ] Mint\n");
  move["id"] = "plan";
  move["line"] = 1;
  move["text"] = "- [ ] Mint";
  CHECK(Failed(Call(server, "change_task", move)));
  CHECK(Failed(Call(server, "add_task",
                    {{"text", "Both"}, {"id", "plan"}, {"list", "House"}})));
}
