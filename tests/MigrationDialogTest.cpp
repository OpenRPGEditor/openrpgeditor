#include "Editor/Project/MigrationDialog.hpp"
#include "Editor/Project/ProjectMigration.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/LineDiff.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#define CHECK(expr)                                                                                                                                                                                    \
  if (const auto passed = static_cast<bool>(expr); !passed) {                                                                                                                                          \
    std::cerr << "Check failed at line " << __LINE__ << " (" << #expr << ")\n";                                                                                                                        \
    return 1;                                                                                                                                                                                          \
  }

int main() {
  using enum glacier::render::InputEventType;
  const glacier::Application app("Migration test");
  constexpr glacier::Rect viewport{.width = 1200, .height = 800};
  std::vector<editor::SettingsConflict> conflicts{
      {.relative = "config.json", .comparison = editor::Comparison::Text, .current = "{\n \"x\": 5,\n \"y\": 4,\n \"z\": 9\n}\n", .previous = "{\n \"x\": 8,\n \"y\": 4,\n \"z\": 10\n}\n"},
      {.relative = "nested/regions.dat"},
      {.relative = "labels", .comparison = editor::Comparison::Directory, .previousFolder = true},
  };
  std::vector<editor::SettingsDecision> results(conflicts.size());
  const auto send = [&](editor::MigrationDialog& dialog, const glacier::render::InputEvent& event) {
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
    if (const auto* control = dialog.control(id)) {
      click(dialog, control->geometry());
    }
  };

  for (const auto* id : {"cancel", "replace", "merge"}) {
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
  click(dialog, files->rowRect(0));
  send(dialog, {.type = KeyUp});
  CHECK(files->selectedRow() == 0);
  click(dialog, changes->rowRect(0));
  send(dialog, {.type = KeyUp});
  CHECK(changes->selectedRow() == 0 && diff->currentChange() == 0);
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
  click(dialog, diff->navigationButtonRect(false));
  CHECK(changes->selectedRow() == 0 && diff->currentChange() == 0);
  click(dialog, diff->navigationButtonRect(true));
  CHECK(changes->selectedRow() == 1 && diff->currentChange() == 1);
  click(dialog, changes->rowRect(0));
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
  click(mixed, compare->changeActionRect(1, glacier::LineDiff::Side::Left, true));
  CHECK(!mixed.control("apply")->isEnabled());
  hit(mixed, "leftFile");
  CHECK(mixed.control("apply")->isEnabled());
  editor::MigrationDialog cancel(conflicts);
  cancel.layout(viewport);
  hit(cancel, "manual");
  hit(cancel, "rightFile");
  send(cancel, {.type = KeyEscape});
  CHECK(!cancel.isOpen() && !cancel.collect(results));
  namespace fs = std::filesystem;
  std::error_code error;
  const auto temp = fs::temp_directory_path(error);
  CHECK(!error);
  const auto root = temp / std::format("ore-migration-dialog-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto current = root / "oreconfig/config.json";
  const auto previous = root / "editor/config.json";
  CHECK(fs::create_directory(root, error));
  CHECK(fs::create_directory(current.parent_path(), error));
  CHECK(fs::create_directory(previous.parent_path(), error));
  const auto read = [](const fs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(stream), {});
  };

  std::ofstream(current, std::ios::binary) << conflicts.front().current;
  std::ofstream(previous, std::ios::binary) << conflicts.front().previous;
  const auto resolve = [&](bool commit) {
    return editor::mergeProjectSettings(root, [&](auto filesToMerge, auto decisions) {
      editor::MigrationDialog review(filesToMerge);
      review.layout(viewport);
      hit(review, "manual");
      const auto* rows = dynamic_cast<const glacier::TableView*>(review.control("changes"));
      if (rows == nullptr || rows->rowCount() != 2) {
        return false;
      }

      click(review, rows->rowRect(0));
      send(review, {.type = KeyLeft});
      send(review, {.type = KeyDown});
      send(review, {.type = KeyRight});
      hit(review, commit ? "apply" : "cancel");
      return !review.isOpen() && review.collect(decisions);
    });
  };

  CHECK(resolve(false) == editor::MigrationResult::Cancelled);
  CHECK(read(current) == conflicts.front().current && read(previous) == conflicts.front().previous);
  CHECK(resolve(true) == editor::MigrationResult::Completed);
  CHECK(read(current) == results.front().combined);
  CHECK(read(root / "oreconfig/config.json.editor.bak") == conflicts.front().previous);
  CHECK(read(root / "oreconfig/config.json.oreconfig.bak") == conflicts.front().current);
  CHECK(!fs::exists(previous.parent_path(), error) && !error);
  const auto quick = [&](std::string_view action) {
    return editor::mergeProjectSettings(root, [&](auto filesToMerge, auto decisions) {
      editor::MigrationDialog warning(filesToMerge);
      warning.layout(viewport);
      hit(warning, action);
      return !warning.isOpen() && warning.collect(decisions);
    });
  };

  CHECK(fs::create_directory(previous.parent_path(), error));
  std::ofstream(previous, std::ios::binary) << R"({"version":2})";
  CHECK(quick("merge") == editor::MigrationResult::Completed);
  CHECK(read(current) == results.front().combined);
  CHECK(read(root / "oreconfig/config.json.editor.bak") == conflicts.front().previous);
  CHECK(read(root / "oreconfig/config.json.editor.bak.2") == R"({"version":2})");
  CHECK(fs::create_directory(previous.parent_path(), error));
  std::ofstream(previous, std::ios::binary) << conflicts.front().previous;
  CHECK(quick("replace") == editor::MigrationResult::Completed);
  CHECK(read(current) == conflicts.front().previous);
  CHECK(!fs::exists(root / "oreconfig/config.json.oreconfig.bak.2", error) && !error);
  fs::remove_all(root, error);
  CHECK(!error);
  return 0;
}
