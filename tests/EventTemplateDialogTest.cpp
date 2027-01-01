#include "Editor/Map/EventTemplateDialog.hpp"
#include "Database/Globals.hpp"
#include "Editor/Map/EventDefaults.hpp"
#include "Editor/Map/EventExtensions.hpp"
#include "Editor/Map/EventTemplatePlacement.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <filesystem>
#include <fstream>
#include <magic_enum/magic_enum.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
using Dialog = editor::EventTemplateDialog;
using enum glacier::render::InputEventType;

bool check(glacier::LayoutDirection layout) {
  const glacier::Rect area{.width = 640, .height = 480};
  Dialog dialog;
  dialog.setLayoutDirection(layout);
  const Dialog::Properties defaults{.slot = 47, .name = "EV198", .note = "Original", .direction = Direction::Left};
  int attempts{};
  const std::string retry = "The template list has changed since the dialog opened. Choose another template and try again.";
  Dialog::Properties result;
  const auto insert = [&](const Dialog::Properties& fields) {
    ++attempts;
    result = fields;
    return attempts == 1 ? retry : std::string{};
  };

  if (dialog.open(defaults, 46, insert) || !dialog.open(defaults, 100, insert) || dialog.open(defaults, 100, insert)) {
    return false;
  }

  dialog.handle({.type = KeyUp}, area);
  const auto click = [&](std::string_view key) {
    const auto* control = dynamic_cast<const glacier::Widget*>(dialog.findChild(key));
    if (control == nullptr || !control->isEnabled()) {
      return false;
    }

    const auto point = glacier::util::rectCenter(control->geometry());
    dialog.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, area);
    dialog.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, area);
    return true;
  };

  const auto* facing = dynamic_cast<const glacier::Label*>(dialog.findChild("direction"));
  const auto* status = dynamic_cast<const glacier::MultiLineLabel*>(dialog.findChild("status"));
  if (facing == nullptr || status == nullptr || facing->text() != "←" || !click("down") || facing->text() != "↓" || !click("right") || facing->text() != "→" || !click("left") ||
      facing->text() != "←" || !click("up") || facing->text() != "↑") {
    return false;
  }

  const auto edit = [&](std::string_view key, const std::string& text) {
    if (!click(key)) {
      return false;
    }

    dialog.handle({.type = KeySelectAll, .control = true}, area);
    dialog.handle({.type = TextInput, .text = text}, area);
    return true;
  };

  if (!edit("name", "Gate") || !edit("note", "Locked") || !click("ok") || attempts != 1 || !dialog.isOpen() || status->text() != retry || result.slot != 48 || result.name != "Gate" ||
      result.note != "Locked" || result.direction != Direction::Up) {
    return false;
  }

  dialog.handle({.type = MouseMove}, area);
  const auto* footer = dynamic_cast<const glacier::Widget*>(dialog.findChild("footer"));
  if (footer == nullptr || status->lineCount() < 2 || status->geometry().height < status->sizeHint().height || status->geometry().bottom() > footer->geometry().y ||
      footer->geometry().bottom() > dialog.geometry().bottom()) {
    return false;
  }

  if (!click("ok") || attempts != 2 || dialog.isOpen() || !dialog.open(defaults, 100, insert)) {
    return false;
  }

  dialog.handle({.type = MouseMove}, area);
  const auto* name = dynamic_cast<const glacier::LineEdit*>(dialog.findChild("name"));
  if (name == nullptr || name->text() != defaults.name || name->canUndo() || facing->text() != "←" || !status->text().empty() || !click("cancel") || dialog.isOpen() || attempts != 2 ||
      !dialog.open(defaults, 100, insert)) {
    return false;
  }

  dialog.handle({.type = KeyEscape}, area);
  return !dialog.isOpen() && attempts == 2;
}

bool checkPlacement() {
  namespace fs = std::filesystem;
  using editor::Json;
  const fs::path root = "template-placement-fixture";
  const auto data = root / "data";
  std::error_code error;
  fs::create_directories(data, error);
  fs::create_directories(root / "oreconfig", error);
  std::ofstream(root / "Game.rpgproject") << "RPGMV 1.6.2";
  std::ofstream(data / "System.json") << R"({"gameTitle":"Placement"})";
  std::ofstream(data / "MapInfos.json") << R"([null,{"id":1,"name":"Village"}])";
  std::ofstream(data / "Tilesets.json") << R"([null,{"name":"World","tilesetNames":["","","","","","","","",""],"flags":[]}])";
  const Json map{{"width", 3}, {"height", 2}, {"tilesetId", 1}, {"data", std::vector<int>(36)}, {"events", Json::array({nullptr, editor::defaultEvent(1, 0, 0)})}};
  std::ofstream(data / "Map001.json") << map;
  auto event = editor::defaultEvent(198, 0, 0);
  event.at("note") = "Roaming";
  event.at("pages").front().at("image").at("direction") = magic_enum::enum_integer(Direction::Left);
  event.at("pages").push_back(editor::defaultEventPage());
  editor::Project project;
  editor::MapState state;
  if (project.open(root).hasErrors() || project.maps.empty() || state.load(project, project.maps.front()).hasErrors()) {
    return false;
  }

  editor::EventTemplatePlacement placement;
  int inserted{};
  int failures{};
  placement.inserted.connect([&](int slot, const std::vector<std::string>&) {
    inserted = slot;
  });
  placement.failed.connect([&](const std::string&) {
    ++failures;
  });
  const auto target = [&] {
    return editor::EventExtensions::TemplateTarget{
        .names = {{0, "New"}, {3, "Roaming Butterfly"}, {8, "Chest"}},
        .load =
            [&](int slot) {
              return slot == 3 ? event : Json(nullptr);
            },
    };
  };

  const glacier::Rect area{.width = 800, .height = 600};
  int writes{};
  int saved{};
  placement.saved.connect([&] {
    ++saved;
  });
  const auto save = [&] {
    auto choices = target();
    choices.save = [&](int slot, std::string_view name, const Json& data) -> std::string {
      ++writes;
      if (slot != 3 || name != "Lantern" || data != map.at("events").at(1)) {
        return "Incorrect template";
      }

      return {};
    };

    placement.save(state, state.eventAt(0, 0), std::move(choices), true);
    placement.handle({.type = TextInput, .text = "Butterfly"}, area);
    placement.handle({.type = KeyEnter}, area);
  };

  save();
  placement.handle({.type = KeyEscape}, area);
  if (placement.isOpen() || writes != 0 || saved != 0) {
    return false;
  }

  save();
  auto changed = state.eventData(1);
  changed.at("name") = "Renamed";
  if (!state.editEvent(1, std::move(changed))) {
    return false;
  }

  placement.handle({.type = KeyEnter}, area);
  if (!placement.isOpen() || writes != 0 || saved != 0 || state.eventData(1).at("name") != "Renamed") {
    return false;
  }

  placement.handle({.type = KeyEscape}, area);
  if (placement.isOpen() || state.undoEvent() != 1 || state.isModified()) {
    return false;
  }

  save();
  placement.handle({.type = KeySelectAll}, area);
  placement.handle({.type = TextInput, .text = "Lantern"}, area);
  placement.handle({.type = KeyEnter}, area);
  if (placement.isOpen() || writes != 1 || saved != 1 || state.isModified()) {
    return false;
  }

  placement.open(state, 0, target());
  if (placement.isOpen() || failures != 1) {
    return false;
  }

  placement.open(state, 5, target());
  placement.handle({.type = KeyEscape}, area);
  if (placement.isOpen() || state.isModified()) {
    return false;
  }

  placement.open(state, 5, target());
  placement.handle({.type = KeyEnter}, area);
  event.at("name") = "Changed";
  placement.handle({.type = KeyEnter}, area);
  if (!placement.isOpen() || state.isModified() || inserted != 0) {
    return false;
  }

  placement.handle({.type = KeyEscape}, area);
  event.at("name") = "EV198";
  placement.open(state, 5, target());
  placement.handle({.type = TextInput, .text = "Butterfly"}, area);
  placement.handle({.type = KeyEnter}, area);
  placement.handle({.type = KeyEnter}, area);
  if (placement.isOpen() || failures != 1 || inserted != 2 || state.eventAt(2, 1) < 0) {
    return false;
  }

  const auto& result = state.eventData(2);
  return result.at("name") == "EV198" && result.at("note") == "Roaming" && result.at("pages").back().at("image").at("direction") == magic_enum::enum_integer(Direction::Left) &&
         state.undoEvent() == 2 && state.eventRecords() == map.at("events") && !state.isModified();
}
} // namespace

int main() {
  return checkPlacement() && check(glacier::LayoutDirection::LeftToRight) && check(glacier::LayoutDirection::RightToLeft) ? 0 : 1;
}
