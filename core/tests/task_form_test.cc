#include "mandua/task_form.h"

#include <catch2/catch_test_macros.hpp>

namespace mandua {
namespace {

using Came = DetailOutcome::Kind;
using Part = DetailChange::Kind;

TaskDetails Task() {
  TaskDetails task;
  task.text = "Paint";
  task.note = "Blue";
  task.steps = {{"Buy", true}, {"Sand"}, {"Dry"}};
  return task;
}

}  // namespace

TEST_CASE("form: what is typed is written part by part") {
  TaskForm form(Task());
  CHECK_FALSE(form.Pending());
  form.fields.text = "Paint it";
  form.fields.add = "Clean";
  auto change = form.Pending();
  REQUIRE(change);
  CHECK(change->kind == Part::kText);
  auto now = Task();
  now.text = "Paint it";
  // Another device changed it too, and that is shown.
  now.note = "Green";
  form.Take(*change, {Came::kWritten, now});
  CHECK(form.fields.note == "Green");
  change = form.Pending();
  REQUIRE(change);
  CHECK(change->step == 3);
  CHECK(change->text == "Clean");
  now.steps.push_back({"Clean"});
  form.Take(*change, {Came::kWritten, now});
  CHECK(form.fields.add.empty());
  CHECK(form.fields.steps.size() == 4);
  CHECK_FALSE(form.Pending());
}

TEST_CASE("form: a step without text goes, and the others stay as typed") {
  TaskForm form(Task());
  form.fields.steps[0].clear();
  form.fields.steps[2] = "Dry well";
  const auto change = form.Pending();
  REQUIRE(change);
  CHECK(change->step == 0);
  auto now = Task();
  now.steps.erase(now.steps.begin());
  form.Take(*change, {Came::kWritten, now});
  CHECK(form.fields.steps == std::vector<std::string>{"Sand", "Dry well"});
  CHECK(form.Pending()->step == 1);
}

TEST_CASE("form: somebody chooses what changed in two places") {
  auto now = Task();
  now.note = "Green";
  const DetailChange change{Part::kNote, "Red"};
  for (const bool mine : {true, false}) {
    TaskForm form(Task());
    form.fields.note = "Red";
    form.Take(change, {Came::kConflict, now, change, "Green"});
    REQUIRE(form.Question());
    CHECK(form.Question()->find("Green") != std::string::npos);
    CHECK(form.fields.note == "Red");
    const auto chosen = form.Choose(mine);
    CHECK_FALSE(form.Question());
    CHECK(chosen.has_value() == mine);
    if (chosen) CHECK(chosen->text == "Red");
    CHECK(form.fields.note == "Green");
    CHECK_FALSE(form.Pending());
  }
}

TEST_CASE("form: a step that is gone is written again as a new one") {
  TaskForm form(Task());
  form.fields.steps[2] = "Dry well";
  const auto change = form.Pending();
  REQUIRE(change);
  auto now = Task();
  now.steps.pop_back();
  form.Take(*change, {Came::kConflict, now, *change, ""});
  CHECK(form.fields.steps.size() == 2);
  const auto chosen = form.Choose(/*mine=*/true);
  REQUIRE(chosen);
  CHECK(chosen->step == 2);
  CHECK(chosen->text == "Dry well");
}

}  // namespace mandua
