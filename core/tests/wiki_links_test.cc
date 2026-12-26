#include "mandua/wiki_links.h"

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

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
  REQUIRE(workspace.OpenLink("work/Plan", "Next#soon") == "work/Next");
  REQUIRE(workspace.OpenLink("work/Plan", "next") == "work/Next");
  REQUIRE(workspace.OpenLink("work/Plan", "home/List") == "home/List");
  REQUIRE_THROWS_AS(workspace.OpenLink("work/Plan", "../out"),
                    std::invalid_argument);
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
