#include "mandua/wiki_links.h"

#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/live_view.h"
#include "mandua/markdown.h"
#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

std::vector<std::string> Targets(const std::string& source) {
  std::vector<std::string> targets;
  for (const auto& link : mandua::FindWikiLinks(source)) {
    targets.push_back(link.target);
  }
  return targets;
}

void Write(mandua::Workspace& workspace, const std::string& name,
           const std::string& contents) {
  const auto id = workspace.Create(name);
  workspace.Save(id, *workspace.Read(id), contents);
}

}  // namespace

TEST_CASE("wiki links are found outside code, with their positions") {
  const std::string source =
      "# [[Head]]\n\n- [[a b|**the** label]] and `[[code]]`\n\n"
      "```\n[[fenced]]\n```\n[not](this) [[c#part]]\n";
  REQUIRE(Targets(source) == std::vector<std::string>{"Head", "a b", "c#part"});
  const auto links = mandua::FindWikiLinks(source);
  REQUIRE(source.substr(links[1].begin, links[1].end - links[1].begin) ==
          "[[a b|**the** label]]");
  REQUIRE(links[1].line == 3);
}

TEST_CASE("names resolve like a vault: nearest folder, then least nested") {
  const mandua::LinkResolver notes({"Plan", "work/Plan", "work/deep/Other",
                                    "home/Other", "home/x/Log", "C#"});
  REQUIRE(notes.Resolve("work/note", "plan") == "Plan");
  REQUIRE(notes.Resolve("note", "work/plan") == "work/Plan");
  REQUIRE(notes.Resolve("work/deep/note", "Other") == "work/deep/Other");
  REQUIRE(notes.Resolve("note", "Other") == "home/Other");
  REQUIRE(notes.Resolve("note", "deep/other") == "work/deep/Other");
  REQUIRE(notes.Resolve("note", "Log.md#today") == "home/x/Log");
  REQUIRE(notes.Resolve("note", "c#") == "C#");
  REQUIRE(notes.Resolve("note", "#section") == "note");
  REQUIRE_FALSE(notes.Resolve("note", "Missing"));
  REQUIRE(notes.NameFor("work/Plan", "work/note") == "work/Plan");
  REQUIRE(notes.NameFor("home/x/Log", "note") == "Log");
}

TEST_CASE("backlinks follow changes made through the workspace") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("work/Plan");
  Write(workspace, "b", "intro\nsee [[plan]] and [[Missing]]\n");
  auto backlinks = workspace.Backlinks("work/Plan");
  REQUIRE(backlinks.size() == 1);
  REQUIRE(backlinks[0].id == "b");
  REQUIRE(backlinks[0].line == 2);
  REQUIRE(backlinks[0].text == "see [[plan]] and [[Missing]]");

  const auto links = workspace.Links("b");
  REQUIRE(links.size() == 2);
  REQUIRE(links[0].id == "work/Plan");
  REQUIRE_FALSE(links[1].id);

  workspace.Save("b", *workspace.Read("b"), "nothing");
  REQUIRE(workspace.Backlinks("work/Plan").empty());
}

TEST_CASE("following a link to a missing note creates it beside the source") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("work/Plan");
  REQUIRE(workspace.OpenLink("work/Plan", "Next#soon").id == "work/Next");
  REQUIRE(workspace.OpenLink("work/Plan", "next").id == "work/Next");
  REQUIRE(workspace.OpenLink("work/Plan", "home/List").id == "home/List");
  REQUIRE_THROWS_AS(workspace.OpenLink("work/Plan", "../out"),
                    std::invalid_argument);
}

TEST_CASE("links that lead nowhere are told, and what they create goes back") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("work/Plan");
  workspace.Create("Home");
  const std::string text =
      "[[home]] [[Plan#soon]] [[#here]] [[Next|later]] [[a/B]] `[[Code]]`";
  CHECK(workspace.MissingLinks("work/Plan", text) ==
        std::set<std::string>{"Next", "a/B"});
  CHECK(workspace.MissingLinks("work/Plan", "none").empty());

  // Every view gets them marked.
  const std::string note = "[[home]] [[Next|later]]\n\n| [[Next]] |\n| - |\n";
  const auto missing = workspace.MissingLinks("work/Plan", note);
  auto view = mandua::markdown::ViewLive(note);
  mandua::markdown::MarkMissing(view, note, missing);
  CHECK_FALSE(view.bytes[note.find("home")].missing);
  CHECK(view.bytes[note.find("later")].missing);
  REQUIRE(view.insets.size() == 1);
  const auto& cell = view.insets[0].table->children.at(0).children.at(0);
  CHECK(cell.spans.at(0).missing);
  auto blocks = mandua::markdown::Parse(note);
  mandua::markdown::MarkMissing(blocks, missing);
  const auto html = mandua::markdown::ToHtml(blocks, {});
  CHECK(html.find("\"wiki:home\">home") != std::string::npos);
  CHECK(html.find("\"wiki:Next\"><font color=\"#666666\"><u>later") !=
        std::string::npos);

  CHECK_FALSE(workspace.OpenLink("work/Plan", "home").created);
  auto next = workspace.OpenLink("work/Plan", "Next");
  CHECK(next.created);
  REQUIRE(workspace.TakeBackLinked(next.id));
  CHECK_FALSE(workspace.Read(next.id));
  CHECK(workspace.InTrash().size() == 1);
  CHECK_FALSE(workspace.TakeBackLinked(next.id));
  // Not once something was written in it.
  next = workspace.OpenLink("work/Plan", "Next");
  workspace.Save(next.id, *workspace.Read(next.id), "# Next\n\nMine\n");
  CHECK_FALSE(workspace.TakeBackLinked(next.id));
  CHECK(workspace.Read(next.id) == "# Next\n\nMine\n");
}

TEST_CASE("renaming a note keeps links pointing at it") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("Plan");
  Write(workspace, "a", "[[plan]] [[Plan#top|the plan]] `[[Plan]]`\r\n");
  std::vector<std::string> relinked;
  workspace.Rename("Plan", "work/Road", &relinked);
  REQUIRE(workspace.Read("a") ==
          "[[Road]] [[Road#top|the plan]] `[[Plan]]`\r\n");
  REQUIRE(relinked == std::vector<std::string>{"a"});
}

TEST_CASE("renaming never lets a link drift to another note") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("Log");
  workspace.Create("work/Old");
  Write(workspace, "work/a", "[[Log]] [[Old]]");
  // "Log" already means the top-level note, so the path is needed.
  workspace.Rename("work/Old", "work/Log");
  REQUIRE(workspace.Read("work/a") == "[[Log]] [[work/Log]]");
}

TEST_CASE("links to a heading lead to it") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const std::string plan =
      "# Plan\n\ntext\n\n## Qué *hacer* hoy?\n\nmore\n\n> # Quoted\n\n"
      "```\n# Not one\n```\n\nLast\n====\n";
  Write(workspace, "work/Plan", plan);
  Write(workspace, "C#", "# C#\n");
  Write(workspace, "a", "");
  const auto second = plan.find("## Qu");
  const auto at = [&](const std::string& target) {
    const auto found = workspace.OpenLink("a", target);
    CHECK(found.id == "work/Plan");
    return found.at;
  };
  CHECK(at("Plan#Qué hacer hoy?") == second);
  CHECK(at("plan#que-hacer-hoy") == second);
  CHECK(at("Plan#Plan") == 0);
  CHECK(at("Plan#Quoted") == plan.find("> # Quoted"));
  CHECK(at("Plan#last") == plan.find("Last"));
  CHECK_FALSE(at("Plan"));
  CHECK_FALSE(at("Plan#"));
  CHECK_FALSE(at("Plan#Not one"));
  // The same note, and a name that has a `#`.
  CHECK(workspace.OpenLink("work/Plan", "#last").at == plan.find("Last"));
  CHECK_FALSE(workspace.OpenLink("a", "C#").at);

  // As other programs write them.
  const auto relative =
      workspace.FollowLink("a", "work/Plan.md#que%20hacer-hoy");
  REQUIRE(relative);
  CHECK(relative->id == "work/Plan");
  CHECK(relative->at == second);
  CHECK(workspace.FollowLink("work/Plan", "#last")->at == plan.find("Last"));
  CHECK_FALSE(workspace.FollowLink("a", "work/Plan.md")->at);
  CHECK_FALSE(workspace.FollowLink("a", "nothing.md"));
  CHECK_FALSE(workspace.FollowLink("a", "https://example.org/#last"));
}
