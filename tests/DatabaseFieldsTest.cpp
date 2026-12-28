#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Database/AnimationTimelineController.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabaseFieldController.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/SystemController.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

namespace {
namespace fs = std::filesystem;

struct Project {
  explicit Project(const fs::path& folder)
  : root(folder / std::format("ore-fields-{}", std::chrono::steady_clock::now().time_since_epoch().count())) {}

  Project(const Project&) = delete;
  Project(Project&&) = delete;
  Project& operator=(const Project&) = delete;
  Project& operator=(Project&&) = delete;

  fs::path root;

  ~Project() {
    std::error_code error;
    fs::remove_all(root, error);
  }
};

bool exerciseTree(editor::DatabasePageEditor& panel, const glacier::LineEdit& value, const glacier::TableView& records) {
  auto* fields = dynamic_cast<glacier::TreeView*>(panel.findChild("fields"));
  if (fields == nullptr) {
    return false;
  }

  const int selected = fields->selectedRow();
  panel.filter("no-such-entry", false);
  if (records.rowCount() != 0 || fields->rowCount() != 0 || !value.text().empty()) {
    return false;
  }

  panel.filter("", false);
  if (fields->selectedRow() != selected || value.text() != "Newer title") {
    return false;
  }

  panel.filter("newer title", false);
  auto& pages = panel.pages();
  if (records.rowCount() != 2 || !pages.set("/docs/0/names/0", "Replacement")) {
    return false;
  }

  panel.refresh();
  if (records.rowCount() != 0 || !pages.undo()) {
    return false;
  }

  panel.refresh();
  if (records.rowCount() != 2 || value.text() != "Newer title") {
    return false;
  }

  panel.filter("", false);
  // A literal key with the old section prefix must remain independently expandable.
  const int property = fields->rowCount() - 1;
  if (property <= 0 || !fields->rowLabel(property).starts_with('#')) {
    return false;
  }

  fields->setExpanded(property, true);
  if (fields->rowCount() != property + 2 || fields->selectedRow() != property) {
    return false;
  }

  fields->setSelectedRow(property + 1);
  if (value.text() != "saved") {
    return false;
  }

  fields->setExpanded(0, false);
  if (fields->rowCount() != 4 || fields->selectedRow() != 0 || value.isEnabled()) {
    return false;
  }

  fields->setSelectedRow(3);
  return value.text() == "saved";
}

bool exerciseFields(editor::DatabasePages& pages) {
  using Controller = editor::DatabaseFieldController;
  using enum Controller::Result;
  using enum Controller::Action;
  using Path = editor::DatabasePages::Json::json_pointer;
  Controller fields(pages);
  const Path number("/1/level");
  const Path flag("/1/enabled");
  const Path member("/1/learnings/0");
  if (!pages.select(1) || !fields.select(&number).editable || fields.apply("1.5") != InvalidNumber || fields.apply("2") != Applied) {
    return false;
  }

  if (pages.document().at(number) != 2 || !fields.select(&flag).toggle || fields.apply("") != Applied || pages.document().at(flag) != false) {
    return false;
  }

  const auto original = pages.document().at(member);
  for (const auto& invalid : {Path("/1/learnings/"), Path("/1/learnings/99999999999999999999999/level")}) {
    if (fields.select(&invalid).editable || fields.apply("5") != Stale || fields.change(Remove) != Stale || pages.document().at(member) != original) {
      return false;
    }
  }

  // Invalidate the captured record even when the replacement has an identical path.
  if (!fields.select(&member).member || !pages.set("/1/learnings/0/level", 9) || fields.change(Remove) != Stale) {
    return false;
  }

  if (!fields.select(&member).member || !pages.set("/2/level", 6) || fields.change(Duplicate) != Applied) {
    return false;
  }

  const auto& list = pages.document().at(1).at("learnings");
  const Path duplicate("/1/learnings/1");
  if (fields.selected() != duplicate || !fields.select(&duplicate).member || fields.change(Remove) != Applied || fields.selected() != member || !pages.undo()) {
    return false;
  }

  if (list.size() != 2 || list.front() != list.back() || list.back().at("level") != 9 || !fields.select(&member).member || fields.change(Remove) != Applied) {
    return false;
  }

  if (list.size() != 1 || !pages.undo() || list.size() != 2 || !pages.undo() || list.size() != 1) {
    return false;
  }

  if (!fields.select(&number).editable || fields.change(Remove) != Rejected || !pages.select(editor::DatabasePages::LOCALES_CATEGORY) || fields.apply("5") != Stale) {
    return false;
  }

  constexpr std::string_view key = "key/with~escapes";
  const Path escaped("/key~1with~0escapes");
  static_cast<void>(fields.select(nullptr));
  return fields.create("") == DuplicateKey && fields.create(key) == Applied && fields.create(key) == DuplicateKey && fields.select(&escaped).editable && fields.apply("translation") == Applied &&
         pages.document().at(escaped) == "translation";
}

bool exerciseReload(const fs::path& data) {
  using Pages = editor::DatabasePages;
  using Path = Pages::Json::json_pointer;
  using enum editor::DatabaseFieldController::Result;
  Pages pages;
  pages.setDirectory(data);
  if (!pages.selectLocale("en", 2)) {
    return false;
  }

  const auto file = pages.file();
  std::ofstream(file) << R"({"hero":"First"})";
  if (!pages.reload()) {
    return false;
  }

  const Path key("/hero");
  Pages::RecordWatch closed;
  std::shared_ptr<const Pages::Json> snapshot;
  {
    Pages reader;
    reader.setDirectory(data);
    if (!reader.selectLocale("en", 2)) {
      return false;
    }

    snapshot = reader.watchLocale("en", 2).lock();
    closed = reader.watchField(key);
    if (!closed.valid()) {
      return false;
    }
  }

  if (!snapshot || snapshot->at(key) != "First" || closed.valid()) {
    return false;
  }

  editor::DatabaseFieldController fields(pages);
  const auto pinned = pages.watchLocale("en", 2).lock();
  if (!pinned || !fields.select(&key).editable) {
    return false;
  }

  std::ofstream(file) << R"({"hero":"Second"})";
  if (!pages.reload() || fields.apply("Stale") != Stale || fields.create("extra") != Stale || pages.isModified() || pages.canUndo() || pages.document().at(key) != "Second" ||
      pinned->at(key) != "First") {
    return false;
  }

  static_cast<void>(fields.select(nullptr));
  if (!pages.reload() || fields.create("extra") != Stale || pages.isModified()) {
    return false;
  }

  const auto previous = pages.watchLocale("en", 2).lock();
  static_cast<void>(fields.select(&key));
  pages.setDirectory(data);
  if (!previous || !pages.selectLocale("en", 2) || fields.apply("Stale") != Stale || pages.isModified() || pages.document().at(key) != "Second") {
    return false;
  }

  static_cast<void>(fields.select(&key));
  std::ofstream(file) << "{";
  if (pages.reload() || fields.apply("Draft") != Applied || pages.document().at(key) != "Draft") {
    return false;
  }

  static_cast<void>(fields.select(nullptr));
  pages.discard();
  if (fields.create("extra") != Stale || pages.isModified()) {
    return false;
  }

  static_cast<void>(fields.select(nullptr));
  return fields.create("extra") == Applied && fields.create("extra") == DuplicateKey && fields.create("another") == Applied && fields.apply("New") == Applied &&
         pages.document().at("another") == "New" && pages.document().at("hero") == "Second";
}

bool exerciseImages(editor::DatabasePages& pages) {
  using Path = editor::DatabasePages::Json::json_pointer;
  editor::DatabaseFieldController fields(pages);
  const Path title("/title1Name");
  const Path background("/battleback2Name");
  if (!pages.select(editor::SystemController::SYSTEM) || fields.select(&title).titleImages != true || !fields.requestImages() || !pages.set("/title2Name", "Revised") ||
      fields.acceptImages("Stale", "Pair")) {
    return false;
  }

  if (fields.select(&background).titleImages != false) {
    return false;
  }

  const auto pending = fields.requestImages();
  if (!pending || pending->first != "Beach" || pending->second != "Sky" || !fields.acceptImages("Cave", "Fog") || fields.acceptImages("Repeat", "Callback")) {
    return false;
  }

  const auto& system = pages.document();
  return system.at("battleback1Name") == "Cave" && system.at(background) == "Fog" && pages.undo() && system.at("battleback1Name") == "Beach" && system.at(background) == "Sky" &&
         system.at("title2Name") == "Revised";
}

bool exerciseExtensions(editor::DatabasePages& pages) {
  using Controller = editor::DatabaseFieldController;
  using enum Controller::Result;
  using Path = editor::DatabasePages::Json::json_pointer;
  Controller fields(pages);
  const Path variables("/variables");
  if (!pages.select(editor::DatabasePages::CONSTANTS_CATEGORY) || !fields.select(&variables).constants || fields.change(Controller::Action::AddConstant, "New constant") != Applied) {
    return false;
  }

  const auto& entries = pages.document().at(variables);
  if (fields.selected() != Path("/variables/0/1") || entries.size() != 1 || entries.front().at(0) != 0 || entries.front().at(1) != "New constant" || !pages.undo() || !entries.empty()) {
    return false;
  }

  if (!pages.select(editor::DatabasePages::TEMPLATES_CATEGORY)) {
    return false;
  }

  static_cast<void>(fields.select(nullptr));
  const auto& templates = pages.document().at("templates");
  return fields.create("New template") == Applied && fields.selected() == Path("/templates/0/name") && templates.size() == 1 && templates.front().at("id") == 1 &&
         templates.front().at("name") == "New template" && templates.front().at("parameters").is_array() && pages.undo() && templates.empty();
}
} // namespace

int main() {
  std::error_code error;
  const auto folder = fs::temp_directory_path(error);
  if (error) {
    return 1;
  }
  const Project project(folder);
  if (!fs::create_directories(project.root / "data", error) || !fs::create_directory(project.root / "oreconfig", error)) {
    return 2;
  }

  std::ofstream(project.root / "oreconfig/Documentation.json") << R"({"docs":[],"custom":true,"#Documentation":{"marker":"saved"}})";
  std::ofstream(project.root / "Game.rmmzproject") << "RPGMZ 1.0.0";
  std::ofstream(project.root / "data/Animations.json")
      << R"([null,{"id":1,"name":"Spark","flashTimings":[{"frame":7,"duration":3,"color":[1,2,3,4]}],"soundTimings":[]},{"id":2,"name":"Cells","frames":[[]],"timings":[{"frame":0}]}])";
  std::ofstream(project.root / "data/Classes.json") << R"([null,{"id":1,"level":1,"enabled":true,"learnings":[{"level":4}]},{"id":2,"level":1}])";
  if (!fs::create_directories(project.root / "locales/en", error)) {
    return 7;
  }

  std::ofstream(project.root / "locales/en/Map0001.json") << "{}";
  std::ofstream(project.root / "data/System.json") << R"({"title1Name":"Clouds","title2Name":"Castle","battleback1Name":"Beach","battleback2Name":"Sky"})";
  if (!exerciseReload(project.root / "data")) {
    return 37;
  }

  const glacier::Application app("Advanced database fields");
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null, .initialWidth = 1000, .initialHeight = 680});
  const auto theme = glacier::Theme::glacier();
  editor::DatabasePageEditor panel;
  auto& pages = panel.pages();
  pages.setDirectory(project.root / "data");
  panel.setGeometry({.x = 0, .y = 0, .width = 1000, .height = 680});
  panel.open(editor::DatabasePages::DOCUMENTATION_CATEGORY);
  const auto draw = [&] {
    renderer.beginFrame(theme);
    panel.render(renderer, theme);
    renderer.endFrame(false);
  };

  const auto cancelPress = [&](const glacier::AbstractButton& button) {
    using enum glacier::render::InputEventType;
    const auto center = glacier::util::rectCenter(button.geometry());
    panel.handle({.type = MouseMove, .x = center.x, .y = center.y}, center);
    panel.handle({.type = MouseDown, .x = center.x, .y = center.y, .button = 1}, center);
    const bool pressed = button.isPressed();
    panel.handle({.type = MouseUp, .x = 1, .y = 1, .button = 1}, {.x = 1, .y = 1});
    draw();
    return pressed && !button.isPressed();
  };

  const auto click = [&](glacier::Rect rect) {
    const auto point = glacier::util::rectCenter(rect);
    using enum glacier::render::InputEventType;
    for (const auto type : {MouseDown, MouseUp}) {
      panel.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, point);
    }
    draw();
  };
  draw();
  const auto* advanced = dynamic_cast<glacier::CheckBox*>(panel.findChild("advanced"));
  const auto* records = dynamic_cast<glacier::TableView*>(panel.findChild("records"));
  if (advanced == nullptr || records == nullptr || !advanced->isVisible()) {
    return 3;
  }

  if (!cancelPress(*advanced) || advanced->isChecked()) {
    return 30;
  }

  click(advanced->geometry());
  if (!advanced->isChecked() || !records->isVisible() || records->displayRowCount() != records->rowCount() + 1) {
    return 4;
  }

  click(records->rowRect(records->rowCount()));
  const auto& document = pages.document();
  const auto& docs = document.at("docs");
  if (docs.size() != 1 || docs.front().at("names").size() != 1 || docs.front().at("texts").size() != 1 || document.at("custom") != true) {
    return 5;
  }

  if (!pages.undo() || !docs.empty() || pages.currentModified() || !pages.undo(true) || docs.size() != 1) {
    return 6;
  }

  panel.refresh();
  draw();
  auto* value = dynamic_cast<glacier::LineEdit*>(panel.findChild("value"));
  const auto* apply = dynamic_cast<glacier::PushButton*>(panel.findChild("apply"));
  const auto* clear = dynamic_cast<glacier::PushButton*>(panel.findChild("clear"));
  if (value == nullptr || apply == nullptr || clear == nullptr || !apply->isEnabled() || value->text().empty()) {
    return 8;
  }

  const auto title = std::string(value->text());
  if (!cancelPress(*clear) || value->text() != title) {
    return 31;
  }

  click(clear->geometry());
  if (!value->text().empty()) {
    return 9;
  }

  value->setText("New title");
  if (!cancelPress(*apply) || docs.front().at("names").front() != title || value->text() != "New title") {
    return 32;
  }

  click(apply->geometry());
  if (docs.front().at("names").front() != "New title" || !pages.set("/docs/0/names/0", "Newer title")) {
    return 10;
  }

  value->setText("Stale edit");
  click(apply->geometry());
  if (docs.front().at("names").front() != "Newer title" || value->text() != "Newer title") {
    return 11;
  }

  if (!exerciseTree(panel, *value, *records)) {
    return 15;
  }

  // A plugin can use the same key as an engine field on a different record type.
  const auto troops = project.root / "data" / rpgm::files::TROOPS;
  std::ofstream(troops) << R"([null,{"id":1,"name":"Guard patrol","members":[],"pages":[],"traits":[{"plugin":"keep"}]}])";
  panel.open(editor::categoryId(editor::DatabaseCategory::Troop));
  draw();
  click(advanced->geometry());
  auto* properties = dynamic_cast<glacier::TreeView*>(panel.findChild("fields"));
  if (!advanced->isChecked() || properties == nullptr || properties->rowCount() == 0) {
    return 63;
  }

  const int plugin = properties->rowCount() - 1;
  properties->setExpanded(plugin, true);
  properties->setExpanded(plugin + 1, true);
  properties->setSelectedRow(plugin + 2);
  if (value->text() != "keep") {
    return 64;
  }

  for (const auto& child : panel.children()) {
    if (const auto* list = dynamic_cast<editor::EffectList*>(child.get())) {
      list->changed.emit(editor::DatabasePages::Json::array());
      if (list->isVisible() || pages.currentModified()) {
        return 65;
      }
    }
  }

  panel.open(1);
  draw();
  click(advanced->geometry());
  auto* tree = dynamic_cast<glacier::TreeView*>(panel.findChild("fields"));
  const auto* duplicate = dynamic_cast<glacier::PushButton*>(panel.findChild("add"));
  const auto* remove = dynamic_cast<glacier::PushButton*>(panel.findChild("remove"));
  if (tree == nullptr || duplicate == nullptr || remove == nullptr || !advanced->isChecked()) {
    return 33;
  }

  // A pending click can target a row removed by another editor action.
  if (!pages.setMaximum(1, false)) {
    return 60;
  }

  draw();
  click(records->rowRect(1));
  if (records->rowCount() != 1 || records->selectedRow() != 0 || !panel.name().starts_with("0001") || !pages.undo()) {
    return 61;
  }

  panel.refresh();
  draw();
  if (records->rowCount() != 2 || tree->rowCount() == 0) {
    return 62;
  }

  for (int row = 0; row < tree->rowCount(); ++row) {
    if (tree->rowLabel(row) == "Learnings") {
      tree->setExpanded(row, true);
      draw();
      click(tree->rowRect(row + 1));
      break;
    }
  }

  const auto& skills = pages.document().at(1).at("learnings");
  if (!duplicate->isEnabled() || !remove->isEnabled() || !cancelPress(*duplicate) || skills.size() != 1) {
    return 34;
  }

  click(duplicate->geometry());
  if (skills.size() != 2 || skills.front() != skills.back() || !cancelPress(*remove) || skills.size() != 2) {
    return 35;
  }

  click(remove->geometry());
  if (skills.size() != 1 || !pages.undo() || skills.size() != 2 || !pages.undo() || skills.size() != 1) {
    return 36;
  }

  if (!exerciseFields(pages)) {
    return 12;
  }

  if (!exerciseImages(pages)) {
    return 13;
  }

  if (!exerciseExtensions(pages)) {
    return 14;
  }

  panel.open(editor::DatabasePages::TEMPLATES_CATEGORY);
  if (!advanced->isChecked()) {
    click(advanced->geometry());
  }

  draw();
  auto* fields = dynamic_cast<glacier::TreeView*>(panel.findChild("fields"));
  if (fields == nullptr || fields->rowCount() < 2) {
    return 16;
  }

  fields->setExpanded(0, false);
  click(records->rowRect(records->rowCount()));
  if (!value->isEnabled() || value->text() != "New template" || fields->rowLabel(fields->selectedRow()) != "Name") {
    return 17;
  }

  value->setFocused(true);
  value->selectAll();
  if (!value->handleEvent({.type = glacier::render::InputEventType::TextInput, .text = "First"}) || !value->canUndo()) {
    return 18;
  }

  click(apply->geometry());
  const auto& templates = pages.document().at("templates");
  if (templates.size() != 1 || templates.front().at("name") != "First" || value->canUndo()) {
    return 19;
  }

  click(records->rowRect(records->rowCount()));
  value->setText("Second");
  click(apply->geometry());
  if (templates.size() != 2 || templates.front().at("name") != "First" || templates.back().at("name") != "Second") {
    return 20;
  }

  panel.open(editor::AnimationTimelineController::CATEGORY);
  if (!advanced->isChecked()) {
    click(advanced->geometry());
  }

  draw();
  auto* timeline = dynamic_cast<editor::AnimationTimeline*>(panel.findChild("animationTimeline"));
  if (timeline == nullptr || !timeline->isVisible() || records->rowCount() != 2) {
    return 21;
  }

  const auto reveal = [&](const std::string& track, std::string_view frame) {
    fields->setExpanded(fields->rowCount() - 2, false);
    timeline->keySelected.emit(track, 0);
    return fields->rowLabel(fields->selectedRow()) == "Frame" && value->text() == frame;
  };

  if (!reveal("flashTimings", "7")) {
    return 22;
  }

  click(records->rowRect(1));
  return reveal("timings", "0") ? 0 : 23;
}
