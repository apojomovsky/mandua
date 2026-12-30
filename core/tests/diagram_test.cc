#include "mandua/diagram.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

namespace {

using mandua::Diagrams;
using mandua::PictureLook;

const std::pair<const char*, const char*> kKinds[] = {
    {"flowchart",
     "flowchart LR\n  A[Write] --> B{Online?}\n  B -->|yes| C[Send]"},
    {"sequence",
     "sequenceDiagram\n  App->>Server: Changes?\n  Server-->>App: Two"},
    {"class",
     "classDiagram\n  Vault \"1\" --> \"*\" Note : holds\n  class Note {\n    "
     "+string id\n  }"},
    {"state", "stateDiagram-v2\n  [*] --> Idle\n  Idle --> Busy : work"},
    {"entities",
     "erDiagram\n  DEVICE ||--o{ NOTE : keeps\n  NOTE {\n    string id\n  }"},
    {"journey", "journey\n  title Day\n  section Morning\n    Write: 5: Me"},
    {"gantt",
     "gantt\n  title Plan\n  dateFormat YYYY-MM-DD\n  section Build\n  Core "
     ":a, 2026-01-01, 10d"},
    {"pie", "pie title Notes\n  \"Work\" : 45\n  \"Home\" : 30"},
    {"quadrant",
     "quadrantChart\n  title Reach\n  x-axis Low --> High\n  y-axis Low --> "
     "High\n  A: [0.3, 0.6]"},
    {"requirement",
     "requirementDiagram\n  requirement fast {\n    id: 1\n    text: quick\n   "
     " risk: high\n    verifymethod: test\n  }"},
    {"git",
     "gitGraph\n  commit\n  branch dev\n  commit\n  checkout main\n  merge "
     "dev"},
    {"c4",
     "C4Context\n  title System\n  Person(a, \"Me\")\n  System(b, \"Notes\")\n "
     " Rel(a, b, \"Writes\")"},
    {"mindmap", "mindmap\n  root((Notes))\n    Work\n    Home"},
    {"timeline", "timeline\n  title History\n  2025 : Start\n  2026 : Release"},
    {"sankey", "sankey-beta\nA,B,10\nA,C,5"},
    {"xy",
     "xychart-beta\n  title Sales\n  x-axis [jan, feb]\n  y-axis 0 --> 10\n  "
     "bar [3, 7]"},
    {"block", "block-beta\n  columns 2\n  a b"},
    {"packet", "packet-beta\n  0-15: \"Source\"\n  16-31: \"Target\""},
    {"kanban", "kanban\n  Todo\n    [Write]\n  Done\n    [Read]"},
    {"architecture",
     "architecture-beta\n  service db(database)[Database]\n  service "
     "web(server)[Server]\n  db:L -- R:web"},
};

int PngSide(const std::string& png, std::size_t at) {
  REQUIRE(png.size() > 24);
  REQUIRE(png.substr(1, 3) == "PNG");
  int side = 0;
  for (std::size_t i = at; i < at + 4; ++i) {
    side = side << 8 | static_cast<unsigned char>(png[i]);
  }
  return side;
}

int Width(const std::string& png) {
  return PngSide(png, 16);
}

double Seconds(const std::function<void()>& work) {
  const auto start = std::chrono::steady_clock::now();
  work();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start)
      .count();
}

}  // namespace

TEST_CASE("Every kind of diagram is drawn as a picture") {
  Diagrams diagrams;
  for (const auto& [name, source] : kKinds) {
    CAPTURE(name);
    const auto light = diagrams.Picture(source, {});
    CHECK(light->problem.empty());
    CHECK(Width(light->content) > 20);
    const auto dark = diagrams.Picture(source, {.dark = true});
    CHECK(dark->content != light->content);
  }
}

TEST_CASE("Diagrams take other colours, unless they choose a theme") {
  Diagrams diagrams;
  const mandua::PictureLook own = {
      .colours = {{"#101010", "#202020", "#ff0000", "#00ff00", "#ffffff"}}};
  for (const auto& [name, source] : kKinds) {
    CAPTURE(name);
    CHECK(diagrams.Picture(source, own)->problem.empty());
  }
  const std::string plain = "flowchart LR\n  A --> B";
  CHECK(diagrams.Picture(plain, own)->content !=
        diagrams.Picture(plain, {})->content);
  for (const std::string source :
       {"pie\n  \"a\" : 1\n  \"b\" : 2", "mindmap\n  root\n    a\n    b",
        "xychart-beta\n  bar [1, 2]"}) {
    CAPTURE(source);
    CHECK(diagrams.Picture(source, own)->content !=
          diagrams.Picture(source, {})->content);
  }
  const std::string named = "---\ntitle: a\n---\nflowchart LR\n  A --> theme";
  CHECK(diagrams.Picture(named, own)->content !=
        diagrams.Picture(named, {})->content);
  for (const std::string settings : {"%%{init: {'theme': 'forest'}}%%\n",
                                     "---\nconfig:\n  theme: forest\n---\n"}) {
    CHECK(diagrams.Picture(settings + plain, own)->content ==
          diagrams.Picture(settings + plain, {})->content);
  }
}

TEST_CASE("Every kind of diagram is drawn with characters") {
  Diagrams diagrams;
  for (const auto& [name, source] : kKinds) {
    CAPTURE(name);
    const auto text = diagrams.Text(source, 78);
    CHECK(text->problem.empty());
    CHECK(text->content.find('\n') != std::string::npos);
    CHECK(text->columns > 0);
  }
}

TEST_CASE("Pictures have the size asked for") {
  Diagrams diagrams;
  const std::string source = kKinds[0].second;
  const int natural = Width(diagrams.Picture(source, {})->content);
  const int twice = Width(diagrams.Picture(source, {.scale = 2})->content);
  CHECK(std::abs(twice - 2 * natural) <= 2);
  // Those that are too wide shrink, and the others do not grow.
  CHECK(Width(diagrams.Picture(source, {.width = 200})->content) == 200);
  CHECK(Width(diagrams.Picture(source, {.width = 5000})->content) == natural);
}

TEST_CASE("Text fits in narrow places when it can") {
  Diagrams diagrams;
  std::string source = "flowchart LR\n";
  for (char c = 'A'; c < 'H'; ++c) {
    source += std::string("  ") + c + "[Step " + c + "] --> " +
              static_cast<char>(c + 1) + "[Step " + static_cast<char>(c + 1) +
              "]\n";
  }
  CHECK(diagrams.Text(source, 0)->columns > 60);
  const auto narrow = diagrams.Text(source, 40);
  CHECK(narrow->columns <= 40);
  CHECK(narrow->content.find("Step H") != std::string::npos);
}

TEST_CASE("What cannot be drawn says why") {
  Diagrams diagrams;
  const auto broken =
      diagrams.Picture("flowchart LR\n  A --> B\n  C[ --> D", {});
  CHECK(broken->content.empty());
  CHECK(broken->problem ==
        "Not a valid diagram, line 3: Unterminated node label (missing `]`)");
  CHECK(diagrams.Text("flowchart LR\n  A --> B\n  C[ --> D", 60)->problem ==
        broken->problem);
  CHECK(diagrams.Text("no such thing\n  A", 60)->problem ==
        "This is not a kind of diagram that Mermaid has");
  CHECK_FALSE(diagrams.Text("", 60)->problem.empty());
  CHECK(
      diagrams.Text("flowchart LR\n" + std::string(60000, ' '), 60)->problem ==
      "This diagram is too large to draw");
}

TEST_CASE("Enormous diagrams give up soon") {
  Diagrams diagrams;
  std::string source = "flowchart TB\n";
  for (int i = 0; i < 1500; ++i) {
    source += "  n" + std::to_string(i * 7 % 400) + " --> n" +
              std::to_string(i * 13 % 397) + "\n";
  }
  // The first one also reads the fonts, which has a limit of its own.
  diagrams.Picture("flowchart LR\n  A", {});
  // Twice the limit, as one that is too large is tried again at a smaller size.
  CHECK(Seconds([&] {
          CHECK_FALSE(
              diagrams.Picture(source, {.width = 800})->problem.empty());
        }) < 6);
  std::string nested = "flowchart TB\n";
  for (int i = 0; i < 2000; ++i)
    nested += "subgraph s" + std::to_string(i) + "\n";
  CHECK(Seconds([&] {
          CHECK_FALSE(diagrams.Text(nested, 80)->problem.empty());
        }) < 6);
}

TEST_CASE("Diagrams cannot read files") {
  Diagrams diagrams;
  const TemporaryDirectory directory;
  const auto draw = [&](const std::string& name) {
    return diagrams
        .Picture("flowchart LR\n  A[\"<img src='file://" +
                     (directory.Path() / name).string() +
                     "' width='90' height='90'/>x\"]\n",
                 {})
        ->content;
  };
  // A large black square, which would show.
  const auto square = diagrams.Picture(
      "flowchart LR\n  A[B]\n  style A fill:#000,color:#000", {});
  std::ofstream(directory.Path() / "a.png", std::ios::binary)
      << square->content;
  CHECK(draw("a.png") == draw("b.png"));
}

TEST_CASE("Other alphabets are drawn with the fonts of the system") {
#if defined(__ANDROID__) || defined(_WIN32)
  // Beside the tests; the others are those of the device.
  const std::filesystem::path inter = "fonts/Inter-Regular.otf";
#else
  const std::filesystem::path inter =
      "/usr/share/fonts/opentype/inter/Inter-Regular.otf";
#endif
  if (!std::filesystem::exists(inter)) SKIP("Inter is not installed here");
  Diagrams own({inter});
  Diagrams system;
  CHECK(own.Picture("flowchart LR\n  A[Hello] --> B[Ñandutí]", {})
            ->problem.empty());
  const auto japanese =
      own.Picture("flowchart LR\n  A[\xE6\x97\xA5\xE6\x9C\xAC] --> B", {});
  CHECK(japanese->problem.empty());
  CHECK(Width(japanese->content) ==
        Width(system
                  .Picture("flowchart LR\n  A[\xE6\x97\xA5\xE6\x9C\xAC] --> B",
                           {})
                  ->content));
}

TEST_CASE("Preparing reads the fonts of the system beforehand") {
#if defined(__ANDROID__) || defined(_WIN32)
  // Beside the tests; the others are those of the device.
  const std::filesystem::path inter = "fonts/Inter-Regular.otf";
#else
  const std::filesystem::path inter =
      "/usr/share/fonts/opentype/inter/Inter-Regular.otf";
#endif
  if (!std::filesystem::exists(inter)) SKIP("Inter is not installed here");
  Diagrams diagrams({inter});
  diagrams.Prepare();
  diagrams.Prepare();
  std::shared_ptr<const mandua::Drawing> japanese;
  // The reading was paid in Prepare, so this is an ordinary drawing.
  CHECK(Seconds([&] {
          japanese = diagrams.Picture(
              "flowchart LR\n  A[\xE6\x97\xA5\xE6\x9C\xAC] --> B", {});
        }) < 6);
  CHECK(japanese->problem.empty());
}

TEST_CASE("Diagrams are drawn while the fonts of the system are read") {
#if defined(__ANDROID__) || defined(_WIN32)
  const std::filesystem::path inter = "fonts/Inter-Regular.otf";
#else
  const std::filesystem::path inter =
      "/usr/share/fonts/opentype/inter/Inter-Regular.otf";
#endif
  if (!std::filesystem::exists(inter)) SKIP("Inter is not installed here");
  Diagrams diagrams({inter});
  std::thread reader([&] {
    diagrams.Prepare();
  });
  std::vector<std::string> problems;
  for (int i = 0; i < 20; ++i) {
    problems.push_back(
        diagrams
            .Picture("flowchart LR\n  A[" + std::to_string(i) + "] --> B", {})
            ->problem);
  }
  problems.push_back(
      diagrams.Picture("flowchart LR\n  A[\xE6\x97\xA5\xE6\x9C\xAC] --> B", {})
          ->problem);
  reader.join();
  for (const auto& problem : problems) CHECK(problem.empty());
}

TEST_CASE("A diagram is drawn once") {
  Diagrams diagrams;
  const std::string source = kKinds[0].second;
  const auto first = diagrams.Picture(source, {});
  CHECK(diagrams.Picture(source, {}) == first);
  CHECK(diagrams.Picture(source, {.dark = true}) != first);
  const auto text = diagrams.Text(source, 80);
  CHECK(diagrams.Text(source, 80) == text);
  for (int i = 0; i < 100; ++i) {
    diagrams.Text("flowchart LR\n  A --> B" + std::to_string(i), 80);
  }
  // Forgotten, but still there for whoever has it.
  CHECK(diagrams.Picture(source, {}) != first);
  CHECK(first->problem.empty());
}
