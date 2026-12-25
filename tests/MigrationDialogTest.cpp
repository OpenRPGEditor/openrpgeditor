#include "Editor/Project/MigrationDialog.hpp"
#include <cstdio>

#define CHECK(test)                                                                                                                                                                                    \
  do {                                                                                                                                                                                                 \
    if (!(test)) {                                                                                                                                                                                     \
      std::fprintf(stderr, "MigrationDialogTest:%d: %s\n", __LINE__, #test);                                                                                                                           \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

int main() {
  using enum glacier::render::InputEventType;
  glacier::Application app("Migration test");
  constexpr glacier::Rect viewport{0, 0, 1200, 800};
  std::vector<editor::SettingsConflict> conflicts{
      {.relative = "config.json", .comparison = editor::Comparison::Text, .current = "{\n \"x\": 5,\n \"y\": 4,\n \"z\": 9\n}\n", .previous = "{\n \"x\": 8,\n \"y\": 4,\n \"z\": 10\n}\n"},
      {.relative = "nested/regions.dat"},
      {.relative = "labels", .comparison = editor::Comparison::Directory, .previousFolder = true}};
  std::vector<editor::SettingsDecision> results(conflicts.size());
  const auto send = [&](editor::MigrationDialog& dialog, glacier::render::InputEvent event) {
    dialog.handle(event, viewport);
    dialog.layout(viewport);
  };

  const auto click = [&](editor::MigrationDialog& dialog, glacier::Rect area) {
    const auto center = glacier::util::rectCenter(area);
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      send(dialog, {.type = type, .x = center.x, .y = center.y, .button = 1});
    }
  };

  const auto hit = [&](editor::MigrationDialog& dialog, std::string_view id) {
    if (auto* control = dialog.control(id)) {
      click(dialog, control->geometry());
    }
  };

  for (auto id : {"cancel", "replace", "merge"}) {
    editor::MigrationDialog dialog(conflicts);
    CHECK(dialog.ready());
    dialog.layout(viewport);
    hit(dialog, id);
    CHECK(!dialog.isOpen());
    if (id == std::string_view("cancel")) {
      CHECK(!dialog.collect(results));
      continue;
    }

    CHECK(dialog.collect(results));
    for (const auto& result : results) {
      const bool replace = id == std::string_view("replace");
      CHECK(result.choice == (replace ? editor::SettingsChoice::UsePrevious : editor::SettingsChoice::UseCurrent) && result.backup != replace);
    }
  }

  editor::MigrationDialog dialog(conflicts);
  dialog.layout(viewport);
  hit(dialog, "manual");
  auto* changes = dynamic_cast<glacier::TableView*>(dialog.control("changes"));
  auto* files = dynamic_cast<glacier::TableView*>(dialog.control("files"));
  auto* diff = dynamic_cast<glacier::DiffView*>(dialog.control("comparison"));
  auto* backup = dynamic_cast<glacier::CheckBox*>(dialog.control("backup"));
  CHECK(changes && files && backup && diff && backup->isChecked() && files->rowCount() == 3 && changes->rowCount() == 2);
  auto* apply = dialog.control("apply");
  CHECK(apply && !apply->isEnabled());
  CHECK(changes->cellText(0, 2) == glacier::tr("Unresolved") && files->cellText(0, 1) == glacier::tr("Unresolved"));
  hit(dialog, "apply");
  CHECK(dialog.isOpen());
  click(dialog, changes->rowRect(1));
  CHECK(diff->currentChange() == 1);
  CHECK(diff->changeActionsVisible() && !diff->resolution(0) && !diff->resolution(1));
  const auto gutter = diff->changeActionRect(1, glacier::LineDiff::Side::Right, true);
  CHECK(gutter.width > 0);
  click(dialog, gutter);
  CHECK(diff->resolution(1) == glacier::LineDiff::Side::Right);
  CHECK(changes->cellText(1, 2) == "editor" && !apply->isEnabled());
  hit(dialog, "backup");
  CHECK(!backup->isChecked());
  click(dialog, files->rowRect(1));
  CHECK(backup->isChecked() && !changes->isEnabled() && diff->changeCount() == 0);
  hit(dialog, "rightFile");
  click(dialog, files->rowRect(0));
  CHECK(!backup->isChecked() && diff->currentChange() == 1);
  diff->setCurrentChange(0);
  CHECK(changes->selectedRow() == 0 && changes->cellText(1, 2) == "editor");
  CHECK(diff->resolution(1) == glacier::LineDiff::Side::Right && !diff->resolution(0));
  click(dialog, diff->changeActionRect(0, glacier::LineDiff::Side::Right, false));
  CHECK(diff->resolution(0) == glacier::LineDiff::Side::Left);
  CHECK(files->cellText(0, 1) == glacier::tr("Mixed") && !apply->isEnabled());
  click(dialog, files->rowRect(2));
  CHECK(!changes->isEnabled());
  hit(dialog, "leftFile");
  CHECK(apply->isEnabled());
  hit(dialog, "apply");
  CHECK(dialog.collect(results));
  CHECK(results[0].choice == editor::SettingsChoice::Combine && !results[0].backup);
  CHECK(results[0].combined == "{\n \"x\": 5,\n \"y\": 4,\n \"z\": 10\n}\n");
  CHECK(results[1].choice == editor::SettingsChoice::UsePrevious && results[1].backup);
  CHECK(results[2].choice == editor::SettingsChoice::UseCurrent && results[2].backup);
  std::vector<editor::SettingsConflict> arrays{{.relative = "brackets.json", .comparison = editor::Comparison::Text, .current = "[\n1\n]\n", .previous = "[[\n1\n]]\n"}};
  editor::MigrationDialog mixed(arrays);
  mixed.layout(viewport);
  hit(mixed, "manual");
  auto* compare = dynamic_cast<glacier::DiffView*>(mixed.control("comparison"));
  CHECK(compare && compare->changeCount() == 2);
  hit(mixed, "rightFile");
  CHECK(mixed.control("apply")->isEnabled() && compare->resolution(0) == glacier::LineDiff::Side::Right && compare->resolution(1) == glacier::LineDiff::Side::Right);
  compare->changeRequested.emit(1, glacier::LineDiff::Side::Left);
  CHECK(!mixed.control("apply")->isEnabled());
  hit(mixed, "leftFile");
  CHECK(mixed.control("apply")->isEnabled());
  editor::MigrationDialog cancel(conflicts);
  cancel.layout(viewport);
  hit(cancel, "manual");
  hit(cancel, "rightFile");
  send(cancel, {.type = KeyEscape});
  CHECK(!cancel.isOpen() && !cancel.collect(results));
  return 0;
}
