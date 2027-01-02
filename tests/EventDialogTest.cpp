#include "Editor/Map/EventDialog.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Editor/App/EventWindow.hpp"
#include "Editor/Map/Commands/CommandPicker.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/ConditionalForm.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Map/Commands/EventFieldController.hpp"
#include "Editor/Map/Commands/MovementRoutePreview.hpp"
#include "Editor/Map/Commands/MoveRouteDialog.hpp"
#include "Editor/Map/EventDefaults.hpp"
#include "Editor/Map/EventImageBox.hpp"
#include "Editor/Map/EventMapInput.hpp"
#include "Editor/Map/EventPageController.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/MapViewport.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "EventCommandFormTest.hpp"
#include "EventCommandSelectionTest.hpp"
#include "glacier/core/ClipboardManager.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/dock/WindowManager.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/containers/Splitter.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/containers/Viewport.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <SDL3/SDL_stdinc.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "CommandReferenceTest.hpp"
#include "Database/Database.hpp"
#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"

namespace {
bool checkRouteScroll(const editor::MapState& map) {
  using enum glacier::render::InputEventType;
  using glacier::Key;
  using glacier::Vec2;
  editor::MovementRoutePreview preview;
  preview.setMap(&map, 1);
  preview.setCharacter(10, 10, editor::defaultEventPage());
  constexpr glacier::Rect area{.x = 37, .y = 21, .width = 360, .height = 280};
  preview.setGeometry(area);
  const auto visible = preview.visibleArea();
  const auto send = [&](glacier::render::InputEventType type, Vec2 point, int button = 1) {
    return preview.handle({.type = type, .x = point.x, .y = point.y, .button = button});
  };

  const auto at = [&](float column, float row) {
    const auto tile = preview.centerTile();
    return std::abs(tile.x - column) < .001F && std::abs(tile.y - row) < .001F;
  };

  const auto key = [&](Key code) {
    return preview.handle({.type = KeyInput, .control = true, .key = code});
  };
  const auto center = glacier::util::rectCenter(area) + Vec2{.x = 0, .y = 4.5F};
  const auto anchor = center + Vec2{.x = 96, .y = 48};
  send(MouseMove, anchor);
  if (!at(10, 10) || !preview.handle({.type = MouseWheel, .y = -1}) || !at(10, 11) || !preview.handle({.type = MouseWheel, .y = -1, .shift = true}) || !at(11, 11) ||
      !preview.handle({.type = MouseWheel, .x = 1}) || !at(10, 11)) {
    return false;
  }

  // With the camera one row lower, a click at its center adds one down step.
  std::vector<int> moves;
  preview.movesRequested.connect([&moves](std::vector<int> codes) {
    moves = std::move(codes);
  });
  if (!send(MouseDown, center) || !send(MouseUp, center) || moves != std::vector<int>{1}) {
    return false;
  }

  send(MouseMove, anchor);
  // The tile beneath the pointer stays fixed for both wheel and keyboard zoom.
  constexpr float zoomed = 60;
  const auto anchored = [&] {
    return at(12 - (96 / zoomed), 12 - (48 / zoomed));
  };
  if (!preview.handle({.type = MouseWheel, .y = 1, .control = true}) || !anchored() || !key(Key::Minus) || !at(10, 11) || !key(Key::Equal) || !anchored() || !key(Key::Digit0) || !at(10, 11)) {
    return false;
  }

  const Vec2 bottom{.x = center.x, .y = visible.bottom() + 5};
  const Vec2 right{.x = visible.right() + 5, .y = center.y};
  if (!send(MouseDown, bottom) || !send(MouseMove, {.x = visible.right(), .y = bottom.y}) || !send(MouseUp, center) || !at(19, 11) || !send(MouseDown, right) ||
      !send(MouseMove, {.x = right.x, .y = visible.y}) || !send(MouseUp, center) || !at(19, 0)) {
    return false;
  }

  preview.setCharacter(10, 10, editor::defaultEventPage());
  const auto drag = center + Vec2{.x = 48, .y = -48};
  if (!at(10, 10) || !send(MouseDown, center, 2) || !send(MouseMove, drag, 2) || !send(MouseUp, drag, 2) || !at(9, 11)) {
    return false;
  }

  // Leave enough space to keep the existing camera when the rails disappear.
  constexpr float roomy = 1200;
  preview.setGeometry({.x = area.x, .y = area.y, .width = area.width, .height = roomy});
  if (preview.visibleArea().width <= visible.width || !preview.handle({.type = MouseWheel, .y = 1}) || !at(9, 11) || !preview.handle({.type = MouseWheel, .x = 1}) || !at(8, 11)) {
    return false;
  }

  // The horizontal rail takes space away from the fitted vertical axis.
  preview.setCharacter(0, 0, editor::defaultEventPage());
  const auto strip = preview.visibleArea();
  constexpr float tileSize = 48;
  const float pivot = area.y + (roomy * .5F) + 4.5F;
  const float bottomAligned = 19.5F - ((strip.bottom() - pivot) / tileSize);
  if (!at(0, bottomAligned) || !preview.handle({.type = MouseWheel, .x = -1}) || !at(1, bottomAligned)) {
    return false;
  }

  preview.setCharacter(0, 19, editor::defaultEventPage());
  const float topAligned = ((pivot - strip.y) / tileSize) - .5F;
  if (!at(0, topAligned)) {
    return false;
  }

  preview.setCharacter(8, 11, editor::defaultEventPage());
  preview.setGeometry({.x = area.x, .y = area.y, .width = roomy, .height = roomy});
  if (!preview.handle({.type = MouseWheel, .x = 1, .y = 1}) || !at(8, 11)) {
    return false;
  }

  // At an exact fit all four map corners must be reachable without scrolling.
  const auto large = preview.visibleArea();
  constexpr float mapSize = 20 * tileSize;
  preview.setGeometry({.x = area.x, .y = area.y, .width = roomy - large.width + mapSize, .height = roomy - large.height + mapSize});
  const auto fitted = preview.visibleArea();
  for (const int corner : {0, 19}) {
    preview.setCharacter(corner, corner, editor::defaultEventPage());
    if (!at(9.5F, 9.5F)) {
      return false;
    }
  }

  send(MouseMove, glacier::util::rectCenter(fitted));
  return key(Key::Equal) && preview.visibleArea().width < fitted.width && preview.handle({.type = MouseWheel, .y = -1}) && at(9.5F, 10.5F) && key(Key::Minus) && at(9.5F, 9.5F);
}

bool checkTransferOptions() {
  using Json = nlohmann::ordered_json;
  const auto code = magic_enum::enum_integer(EventCode::Transfer_Player);
  const auto retain = magic_enum::enum_integer(Direction::Retain);
  const auto down = magic_enum::enum_integer(Direction::Down);
  const auto white = magic_enum::enum_integer(Fade::White);
  const auto none = magic_enum::enum_integer(Fade::None);
  for (const bool mz : {false, true}) {
    for (const auto mode : {TransferMode::Direct, TransferMode::Variable_Designation}) {
      const auto source = magic_enum::enum_integer(mode);
      Json row{{"code", code}, {"parameters", {source, 7, 1, 2}}};
      const auto before = row.dump();
      editor::EventFieldController fields(row);
      fields.load(code, mz);
      if (fields.fields().size() != 6 || fields.fieldValue(fields.fields().at(4)) != retain || fields.fieldValue(fields.fields().at(5)) != none) {
        return false;
      }

      fields.select(4, 0);
      fields.select(5, none);
      if (row.dump() != before) {
        return false;
      }

      fields.select(5, white);
      if (row.at("parameters") != Json{source, 7, 1, 2, retain, white}) {
        return false;
      }

      row.at("parameters") = Json{source, 7, 1, 2};
      fields.load(code, mz);
      fields.select(4, 1);
      if (row.at("parameters") != Json{source, 7, 1, 2, down}) {
        return false;
      }

      fields.select(5, white);
      if (row.at("parameters") != Json{source, 7, 1, 2, down, white}) {
        return false;
      }
    }
  }

  return true;
}

bool checkDestinationDrafts() {
  using Json = nlohmann::ordered_json;
  const auto code = magic_enum::enum_integer(EventCode::Set_Event_Location);
  const auto direct = magic_enum::enum_integer(TransferMode::Direct);
  const auto variables = magic_enum::enum_integer(TransferMode::Variable_Designation);
  const auto exchange = magic_enum::enum_integer(TransferMode::Exchange_With_Another_Event);
  const auto down = magic_enum::enum_integer(Direction::Down);
  for (const bool mz : {false, true}) {
    Json row;
    editor::EventFieldController fields(row);
    for (const auto& original : {Json{2, exchange, 3}, Json{2, exchange, 3, nullptr}, Json{2, static_cast<double>(exchange), 3.0, nullptr, down, "extra"}}) {
      row = Json{{"code", code}, {"parameters", original}, {"plugin", true}};
      const auto before = row.dump();
      fields.reset();
      fields.load(code, mz);
      auto& args = row.at("parameters");
      if (fields.fields().size() != 4 || row.dump() != before) {
        return false;
      }

      fields.select(1, direct);
      if (fields.fields().size() != 5 || args.at(3) != 0 || !fields.edit(2, "0") || !fields.edit(3, "8")) {
        return false;
      }

      fields.select(1, variables);
      if (args.at(2) != 1 || args.at(3) != 8 || !fields.edit(2, "7") || !fields.edit(3, "9")) {
        return false;
      }

      fields.select(1, exchange);
      if (row.dump() != before) {
        return false;
      }

      fields.select(1, variables);
      if (args.at(2) != 7 || args.at(3) != 9) {
        return false;
      }

      fields.select(1, direct);
      if (args.at(2) != 0 || args.at(3) != 8 || !fields.edit(0, "6")) {
        return false;
      }

      fields.select(4, 1);
      fields.select(1, exchange);
      if (args.at(0) != 6 || args.at(2) != 3 || args.at(4) != down || (original.size() == 3 ? args.at(3) != 0 : !args.at(3).is_null()) || (original.size() > 5 && args.back() != "extra")) {
        return false;
      }
    }
  }

  return true;
}

bool checkImportedFields() {
  using Json = nlohmann::ordered_json;
  constexpr auto balloon = magic_enum::enum_integer(EventCode::Show_Balloon_Icon);
  constexpr auto location = magic_enum::enum_integer(EventCode::Get_Location_Info);
  for (const bool mz : {false, true}) {
    Json row{{"code", balloon}, {"parameters", {1.0, 4.0, false, "extra"}}};
    editor::EventFieldController fields(row);
    fields.load(balloon, mz);
    const auto original = row.dump();
    if (fields.fields().size() != 3 || !fields.edit(0, "1") || row.dump() != original || !fields.edit(0, "2") || row.at("parameters").dump() != Json::array({2, 4.0, false, "extra"}).dump()) {
      return false;
    }

    row = Json{{"code", location}, {"parameters", {3.0, 6.0, 0.0, 1.0, 2.0, "extra"}}};
    fields.load(location, mz);
    if (fields.fields().size() != 5) {
      return false;
    }

    fields.select(2, 1);
    if (row.at("parameters").at(2) != magic_enum::enum_integer(LocationSource::Designation_with_variables) || row.at("parameters").back() != "extra") {
      return false;
    }
  }

  return true;
}

bool checkImportedConditions() {
  editor::ConditionalForm form;
  for (const auto& defaults : ConditionalBranchCommand::defaultParameters()) {
    for (std::size_t slot = 0; slot < defaults.size(); ++slot) {
      if (!defaults.at(slot).is_number_integer()) {
        continue;
      }

      for (const bool mz : {false, true}) {
        auto args = defaults;
        const double value = defaults.at(slot).get<double>();
        args.at(slot) = value;
        if (!form.load(args, nullptr, mz) || form.parameters().dump() != args.dump()) {
          return false;
        }

        args.at(slot) = value + 0.5;
        if (form.load(args, nullptr, mz)) {
          return false;
        }
      }
    }
  }

  return true;
}

bool checkRouteActions(const editor::MapState& map, glacier::render::Renderer& renderer, const glacier::Theme& theme, bool compact) {
  using enum glacier::render::InputEventType;
  using Json = nlohmann::ordered_json;
  editor::MoveRouteDialog route;
  route.setContext(&map, {{"id", 1}, {"x", 10}, {"y", 10}}, editor::defaultEventPage());
  const glacier::Rect area{.width = compact ? 820.F : 1280.F, .height = 700};
  const auto draw = [&] {
    renderer.beginFrame(theme);
    renderer.pushClipRect(area);
    route.render(renderer, theme);
    renderer.popClipRect();
    renderer.endFrame(false);
  };

  const auto click = [&](std::string_view name) {
    draw();
    const auto* button = dynamic_cast<const glacier::AbstractButton*>(route.findChild(name));
    if (!button || !button->isVisible() || !button->isEnabled()) {
      return false;
    }

    const auto point = glacier::util::rectCenter(button->geometry());
    const auto before = route.route();
    const glacier::render::InputEvent press{.type = MouseDown, .x = point.x, .y = point.y, .button = 1};
    route.handle(press, area);
    if (!button->isPressed() || !route.isOpen() || route.route() != before) {
      return false;
    }

    route.handle({.type = MouseMove, .x = 1, .y = 1, .leftButtonHeld = true}, area);
    route.handle({.type = MouseUp, .x = 1, .y = 1, .button = 1}, area);
    if (button->isPressed() || !route.isOpen() || route.route() != before) {
      return false;
    }

    route.handle(press, area);
    route.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, area);
    return !button->isPressed();
  };

  route.open({{"list", Json::array({{{"code", 2}, {"parameters", Json::array()}}})}}, 0);
  const auto original = route.route();
  if (compact && !click("toggleRoutePreview")) {
    return false;
  }

  draw();
  const auto* canvas = dynamic_cast<const editor::MovementRoutePreview*>(route.findChild("routePreview"));
  if (canvas == nullptr || !canvas->isVisible() || !click("setRouteStart")) {
    return false;
  }

  const auto origin = canvas->centerTile();
  auto point = glacier::util::rectCenter(canvas->geometry());
  point.x += 48;
  point.y += 4.5F;
  route.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, area);
  route.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, area);
  draw();
  const auto placed = canvas->centerTile();
  if (placed == origin || !click("undo") || canvas->centerTile() != origin || !click("redo") || canvas->centerTile() != placed) {
    return false;
  }

  if (!click("resetRoute") || canvas->centerTile() != origin) {
    return false;
  }

  route.handle({.type = KeyUndo}, area);
  if (canvas->centerTile() != placed) {
    return false;
  }

  route.handle({.type = KeyRedo}, area);
  if (canvas->centerTile() != origin || route.route() != original || (compact && !click("toggleRoutePreview"))) {
    return false;
  }

  if (!click("insertStep") || route.route().at("list").size() != 3 || route.route().at("list").at(0).at("code") != 1) {
    return false;
  }

  const auto inserted = route.route();
  if (!click("moveDown") || route.route().at("list").at(1).at("code") != 1 || !click("moveUp") || route.route() != inserted) {
    return false;
  }

  if (!click("deleteStep") || route.route() != original || !click("undo") || route.route() != inserted || !click("redo") || route.route() != original) {
    return false;
  }

  for (const auto* flag : {"repeat", "skippable", "wait"}) {
    if (!click(flag) || route.route().at(flag) == original.at(flag)) {
      return false;
    }
  }

  if (compact) {
    const auto* preview = dynamic_cast<const editor::MovementRoutePreview*>(route.findChild("routePreview"));
    if (preview == nullptr || preview->isVisible() || !click("toggleRoutePreview")) {
      return false;
    }

    draw();
    if (!preview->isVisible() || !click("toggleRoutePreview")) {
      return false;
    }

    draw();
    if (preview->isVisible()) {
      return false;
    }
  }

  if (!click("ok") || route.isOpen() || route.result() != glacier::DialogCode::Accepted) {
    return false;
  }

  const auto* ok = dynamic_cast<const glacier::AbstractButton*>(route.findChild("ok"));
  if (ok == nullptr) {
    return false;
  }

  const auto confirm = glacier::util::rectCenter(ok->geometry());
  for (const bool mz : {false, true}) {
    auto page = editor::defaultEventPage();
    auto& movement = page.at("moveRoute");
    auto& steps = movement.at("list");
    steps.insert(steps.begin(), Json{{"code", magic_enum::enum_integer(EventCode::Move_Down)}});
    Json expected{{"code", magic_enum::enum_integer(EventCode::Set_Movement_Route)}, {"parameters", {1.0, movement, "extension"}}};
    editor::EventCommandDialog form;
    form.setMZ(mz);
    form.setRouteContext(&map, {{"id", 1}, {"x", 10}, {"y", 10}}, page);
    form.open(expected);
    renderer.beginFrame(theme);
    renderer.pushClipRect(area);
    form.render(renderer, theme);
    renderer.popClipRect();
    renderer.endFrame(false);

    form.handle({.type = KeyDelete}, area);
    form.handle({.type = MouseDown, .x = confirm.x, .y = confirm.y, .button = 1}, area);
    form.handle({.type = MouseUp, .x = confirm.x, .y = confirm.y, .button = 1}, area);
    auto& saved = expected.at("parameters").at(1).at("list");
    saved.erase(saved.begin());
    if (form.isOpen() || form.result() != glacier::DialogCode::Accepted || form.command().dump() != expected.dump()) {
      return false;
    }
  }

  for (const bool child : {false, true}) {
    auto event = editor::defaultEvent(1, 2, 3);
    auto& page = event.at("pages").front();
    auto movement = page.at("moveRoute");
    auto& moves = movement.at("list");
    const Json right{{"code", magic_enum::enum_integer(EventCode::Move_Right)}};

    moves.insert(moves.begin(), right);
    moves.insert(moves.begin(), right);
    const auto display = magic_enum::enum_integer(EventCode::Movement_Route_Step);
    auto& list = page.at("list");
    list = Json::array({
        Json{{"code", magic_enum::enum_integer(EventCode::Set_Movement_Route)}, {"indent", 0}, {"parameters", {0, movement}}},
        Json{{"code", display}, {"indent", 0}, {"parameters", {right, "first"}}},
        Json{{"code", display}, {"indent", 0}, {"parameters", {right, "second"}}},
        list.back(),
    });

    editor::EventDialog dialog;
    dialog.setRouteMap(&map);
    dialog.open(event, 20, 20);
    auto* edit = dynamic_cast<glacier::PushButton*>(dialog.findChild("cmdEdit"));
    if (!dialog.selectReference(0, child ? 2 : 0) || edit == nullptr || !edit->isEnabled()) {
      return false;
    }

    for (int attempt = 0; attempt < 2; ++attempt) {
      edit->click();
      renderer.beginFrame(theme);
      renderer.pushClipRect(area);
      dialog.render(renderer, theme);
      renderer.popClipRect();
      renderer.endFrame(false);

      dialog.handle({.type = KeyDelete}, area);
      dialog.handle({.type = MouseDown, .x = confirm.x, .y = confirm.y, .button = 1}, area);
      dialog.handle({.type = MouseUp, .x = confirm.x, .y = confirm.y, .button = 1}, area);
      const auto result = dialog.event();
      const auto& saved = result.at("pages").front().at("list");
      if (saved.size() != 3 || saved.front().at("parameters").at(1).at("list").front() != right || saved.at(1) != list.at(child ? 1 : 2)) {
        return false;
      }

      dialog.handle({.type = KeyUndo}, area);
      if (dialog.event() != event) {
        return false;
      }
    }
  }

  route.open({{"list", Json::array({{{"code", 44}, {"parameters", Json::array({{{"name", "Bell"}, {"volume", 90}, {"pitch", 100}, {"pan", 0}}})}}})}});
  const auto audio = route.route();
  if (!click("chooseAudio")) {
    return false;
  }

  route.handle({.type = KeyEscape}, area);
  return route.isOpen() && route.route() == audio && click("cancel") && !route.isOpen() && route.result() == glacier::DialogCode::Rejected;
}

bool checkWaitMarkers(const editor::MapState& map, glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  using Json = nlohmann::ordered_json;
  editor::MovementRoutePreview preview;
  preview.setMap(&map, 1);
  preview.setCharacter(10, 10, editor::defaultEventPage());
  preview.setGeometry({.x = 37, .y = 21, .width = 300, .height = 230});
  const auto setWaits = [&](int count) {
    const Json wait{{"code", magic_enum::enum_integer(EventCode::Wait_del_Movement)}, {"parameters", Json::array({1})}};
    Json steps = Json::array();
    for (int row = 0; row < count; ++row) {
      steps.push_back(wait);
    }

    steps.push_back(Json{{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}});
    preview.setRoute(Json{{"list", std::move(steps)}}, 0, 0, 0);
  };

  const auto vertices = [&] {
    renderer.beginFrame(theme);
    preview.render(renderer, theme);
    const auto count = renderer.drawList().vertices.size();
    renderer.endFrame(false);
    return count;
  };

  setWaits(512);
  vertices();
  const auto saturated = vertices();
  setWaits(2048);
  const auto extended = vertices();
  preview.setSelection(1024, 1024, 1024);
  const auto split = vertices();
  preview.setSelection(0, 0, 0);
  return saturated > 0 && extended == saturated && split > extended && vertices() == saturated;
}

bool checkRouteControls(const editor::MapState& map) {
  using enum glacier::render::InputEventType;
  using Json = nlohmann::ordered_json;
  constexpr int moveRight = magic_enum::enum_integer(EventCode::Move_Right);
  constexpr int moveLeft = magic_enum::enum_integer(EventCode::Move_Left);
  editor::MovementRoutePreview preview;
  preview.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  preview.setMap(&map, 1);
  preview.setCharacter(10, 10, editor::defaultEventPage());
  preview.setRoute(Json{{"list", Json::array({Json{{"code", moveRight}, {"parameters", Json::array()}}, Json{{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}}})}}, 0, 0, 0);
  constexpr glacier::Rect area{.x = 37, .y = 21, .width = 300, .height = 230};
  preview.setGeometry(area);
  const auto tool = [&](std::string_view name) {
    return dynamic_cast<const glacier::PushButton*>(preview.findChild(name));
  };

  const auto* play = tool("playRoute");
  const auto* start = tool("setRouteStart");
  const auto* reset = tool("resetRoute");
  const auto* out = tool("zoomRouteOut");
  const auto* in = tool("zoomRouteIn");

  if (play == nullptr || start == nullptr || reset == nullptr || out == nullptr || in == nullptr || play->geometry().x >= in->geometry().x) {
    return false;
  }

  const auto send = [&](glacier::render::InputEventType type, glacier::Vec2 at) {
    return preview.handle({.type = type, .x = at.x, .y = at.y, .button = 1});
  };

  const auto click = [&](const glacier::Widget& button) {
    const auto point = glacier::util::rectCenter(button.geometry());
    return send(MouseDown, point) && send(MouseUp, point);
  };

  const auto oldPlay = glacier::util::rectCenter(play->geometry());
  if (!send(MouseDown, oldPlay) || !play->isPressed()) {
    return false;
  }

  preview.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  send(MouseUp, oldPlay);
  if (play->isPressed() || preview.activeStep() >= 0 || in->geometry().right() > out->geometry().x || out->geometry().right() > reset->geometry().x ||
      reset->geometry().right() > start->geometry().x || start->geometry().right() > play->geometry().x) {
    return false;
  }

  if (!click(*play) || preview.activeStep() != 0 || !click(*reset) || preview.activeStep() >= 0 || !click(*start) || !preview.handle({.type = KeyEscape})) {
    return false;
  }

  const auto center = glacier::util::rectCenter(area);
  const glacier::Vec2 tile{.x = center.x + 48, .y = center.y + 4.5F};
  const glacier::Vec2 origin{.x = 10, .y = 10};
  const auto idle = [&] {
    return play->text() == glacier::tr("Play") && start->text() == glacier::tr("Set start");
  };

  if (!idle() || !click(*start) || start->text() != glacier::tr("Cancel") || !click(*start) || !idle() || preview.centerTile() != origin) {
    return false;
  }

  if (!click(*start) || !send(MouseDown, tile) || preview.centerTile() != origin || !send(MouseUp, tile) || preview.centerTile() != glacier::Vec2{.x = 11, .y = 10} || !idle()) {
    return false;
  }

  if (!click(*in) || preview.zoomPercent() != 125 || !click(*reset) || preview.centerTile() != origin || preview.zoomPercent() != 100) {
    return false;
  }

  if (!click(*start) || !click(*play) || start->text() != glacier::tr("Set start") || play->text() != glacier::tr("Pause") || preview.activeStep() != 0 || !click(*play) || !idle()) {
    return false;
  }

  int placements = 0;
  preview.placementRequested.connect([&](int, const std::vector<int>&, glacier::Vec2) {
    if (idle()) {
      ++placements;
    }
  });

  const auto place = [&] {
    return preview.handle({.type = MouseDown, .x = tile.x, .y = tile.y, .button = 3}) && preview.handle({.type = MouseUp, .x = tile.x, .y = tile.y, .button = 3});
  };

  if (!click(*play) || !place() || placements != 1 || !click(*start) || !place() || placements != 2 || preview.centerTile() != origin) {
    return false;
  }

  preview.setRoute(Json{{"list", Json::array()}}, 0, 0, 0);
  if (play->isEnabled() || !click(*in) || preview.zoomPercent() != 125) {
    return false;
  }

  const auto scroll = [&](float delta, bool horizontal) {
    return preview.handle({.type = MouseWheel, .y = delta, .shift = horizontal});
  };

  // Ordinary wheel motion and Shift+wheel must still scroll one tile at 125%.
  send(MouseMove, center);
  if (!scroll(-1, false) || !scroll(-1, true) || preview.centerTile() != glacier::Vec2{.x = 11, .y = 11} || preview.zoomPercent() != 125 || !scroll(1, false) || !scroll(1, true) ||
      preview.centerTile() != glacier::Vec2{.x = 10, .y = 10}) {
    return false;
  }

  // At 60 px per tile, a 132 px displacement rounds to two cells. At 48 it rounds to three.
  std::vector<int> moves;
  preview.movesRequested.connect([&moves](std::vector<int> codes) {
    moves = std::move(codes);
  });

  const glacier::Vec2 right{.x = center.x + 132, .y = center.y + 4.5F};
  if (!send(MouseDown, right) || !send(MouseUp, right) || moves != std::vector<int>{moveRight, moveRight} || !click(*out)) {
    return false;
  }

  const glacier::Vec2 left{.x = center.x - 132, .y = center.y + 4.5F};
  if (!send(MouseDown, left) || !send(MouseUp, left) || moves != std::vector<int>{moveLeft, moveLeft, moveLeft} || preview.zoomPercent() != 100) {
    return false;
  }

  const auto wheel = [&](float delta) {
    return preview.handle({.type = MouseWheel, .y = delta, .control = true});
  };

  if (!wheel(.25f) || !wheel(.5f) || preview.zoomPercent() != 100 || !wheel(.25f) || preview.zoomPercent() != 125) {
    return false;
  }

  if (!wheel(100) || preview.zoomPercent() != 400 || in->isEnabled() || !wheel(-100) || preview.zoomPercent() != 25 || out->isEnabled()) {
    return false;
  }

  if (!preview.handle({.type = KeyInput, .control = true, .key = glacier::Key::Digit0}) || preview.zoomPercent() != 100 || !in->isEnabled() || !out->isEnabled()) {
    return false;
  }

  // At 100% the project tile size determines distance, including MZ's smaller tiles.
  editor::MapState small{};
  small.tiles.tileSize = 24;
  small.document.reset(24, 24, editor::MapDocument::Layer(24UZ * 24UZ));

  for (auto& layer : small.layers) {
    layer.reset(24, 24, editor::MapDocument::Layer(24UZ * 24UZ));
  }

  small.tiles.flags = {0};
  preview.setMap(&small, 0);
  preview.setCharacter(10, 10, editor::defaultEventPage());
  const glacier::Vec2 smallRight{.x = center.x + 72, .y = center.y + 4.5F};
  return send(MouseDown, smallRight) && send(MouseUp, smallRight) && moves == std::vector<int>{moveRight, moveRight, moveRight};
}

bool checkCommandPages(editor::EventCommandDialog& dialog, glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  using enum glacier::render::InputEventType;
  auto& picker = dialog.commandPicker();
  const auto* tabs = dynamic_cast<const glacier::TabWidget*>(picker.findChild("commandTabs"));
  if (tabs == nullptr || tabs->count() != 6 || tabs->scrollButtonsVisible()) {
    return false;
  }

  const auto button = [&](std::string_view id) {
    return dynamic_cast<const glacier::PushButton*>(picker.findChild(id));
  };
  const auto* hp = button("command311");
  const auto* gold = button("command125");
  const auto* mv = button("command356");
  const auto* mz = button("command357");
  if (hp == nullptr || gold == nullptr || mv == nullptr || mz == nullptr) {
    return false;
  }

  constexpr glacier::Rect dock{.x = 180, .y = 40, .width = 920, .height = 610};
  const auto render = [&] {
    renderer.beginFrame(theme);
    renderer.pushClipRect(dock);
    picker.render(renderer, theme);
    renderer.popClipRect();
    renderer.endFrame(false);
  };

  constexpr glacier::Rect viewport{.width = 1440, .height = 1000};
  const auto key = [&](glacier::render::InputEventType type) {
    picker.handle({.type = type}, viewport);
  };

  // Keep this list independent of the layouts so omitted or misplaced commands fail the test.
  using enum EventCode;
  const std::vector<std::vector<EventCode>> pages{
      {
          Change_HP,        Change_MP,         Change_TP,    Change_EXP,      Change_Level,    Change_Skill,    Change_Gold,         Change_State,       Change_Equipment,
          Change_Name,      Change_Class,      Recover_All,  Change_Items,    Change_Weapons,  Change_Armors,   Change_Party_Member, Change_Nickname,    Change_Profile,
          Change_Parameter, Enemy_Recover_All, Enemy_Appear, Enemy_Transform, Change_Enemy_HP, Change_Enemy_MP, Change_Enemy_TP,     Change_Enemy_State,
      },
      {
          Play_BGM,
          Save_BGM,
          Fadeout_BGM,
          Resume_BGM,
          Play_BGS,
          Fadeout_BGS,
          Play_Movie,
          Play_ME,
          Play_SE,
          Stop_SE,
      },
      {
          Comment,
          Conditional_Branch,
          Loop,
          Label,
          Jump_To_Label,
          Break_Loop,
          Wait,
          Control_Switches,
          Control_Self_Switch,
          Control_Variables,
          Common_Event,
          Control_Timer,
          Erase_Event,
          Exit_Event_Processing,
          Transfer_Player,
          Set_Event_Location,
          Set_Vehicle_Location,
          Script,
          Plugin_Command_del_MV,
          Plugin_Command_del_MZ,
          Game_Over,
          Return_To_Title_Screen,
      },
      {
          Show_Text,
          Show_Choices,
          Show_Scrolling_Text,
          Input_Number,
          Select_Item,
          Set_Movement_Route,
          Show_Animation,
          Show_Battle_Animation,
          Show_Balloon_Icon,
          Shop_Processing,
          Battle_Processing,
          Name_Input_Processing,
          Change_Transparency,
          Get_on_fwsl_off_Vehicle,
          Force_Action,
          Abort_Battle,
          Gather_Followers,
      },
      {
          Show_Picture,
          Move_Picture,
          Rotate_Picture,
          Tint_Picture,
          Erase_Picture,
          Tint_Screen,
          Flash_Screen,
          Shake_Screen,
          Fadeout_Screen,
          Fadein_Screen,
          Set_Weather_Effect,
          Scroll_Map,
      },
      {
          Open_Menu_Screen,    Open_Save_Screen,   Change_Menu_Access, Change_Save_Access,   Change_Formation_Access, Change_Encounter,
          Change_Battle_BGM,   Change_Vehicle_BGM, Change_Victory_ME,  Change_Defeat_ME,     Change_Map_Display_Name, Change_Parallax,
          Get_Location_Info, // Last row of the middle column.
          Change_Actor_Images, Change_Tileset,     Change_Battle_Back, Change_Vehicle_Image, Change_Player_Followers, Change_Window_Color,
      },

  };

  const auto click = [&](glacier::Rect bounds) {
    const auto point = glacier::util::rectCenter(bounds);
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      picker.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, viewport);
    }
  };

  const auto* cancel = button("cancel");
  if (cancel == nullptr) {
    return false;
  }

  for (const auto direction : {glacier::LayoutDirection::LeftToRight, glacier::LayoutDirection::RightToLeft}) {
    picker.setLayoutDirection(direction);
    picker.open(false, magic_enum::enum_integer(Change_HP));
    render();
    const int count = tabs->count();
    for (int index = 1; index <= count; ++index) {
      render();
      click(tabs->tabRect(index % count));
      if (tabs->currentIndex() != index % count) {
        return false;
      }

      picker.handle({.type = KeyTab, .shift = true, .control = true}, viewport);
      if (tabs->currentIndex() != index - 1) {
        return false;
      }

      picker.handle({.type = KeyTab, .control = true}, viewport);
      if (tabs->currentIndex() != index % count) {
        return false;
      }
    }

    render();
    click(cancel->geometry());
    if (picker.isOpen() || picker.result() != glacier::DialogCode::Rejected || picker.selection() != 0) {
      return false;
    }
  }

  picker.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  int tab = 0;
  for (const auto& page : pages) {
    for (const bool useMz : {false, true}) {
      picker.open(useMz, magic_enum::enum_integer(page.front()));
      render();
      if (picker.geometry().x < dock.x || picker.geometry().y < dock.y || picker.geometry().right() > dock.right() || picker.geometry().bottom() > dock.bottom()) {
        return false;
      }

      const auto count = std::ranges::count_if(glacier::FocusChain(picker).tabStops(), [](const auto* item) {
        return dynamic_cast<const glacier::PushButton*>(item) != nullptr && item->objectName().starts_with("command");
      });
      const auto hidden = useMz ? Plugin_Command_del_MV : Plugin_Command_del_MZ;
      if (tabs->currentIndex() != tab || dynamic_cast<const glacier::JsonLayout*>(tabs->page(tab)) == nullptr || count != std::ranges::count_if(page, [hidden](EventCode code) {
                                                                                                                   return code != hidden;
                                                                                                                 })) {
        return false;
      }

      key(KeyEscape);
      for (const auto command : page) {
        if (command == hidden) {
          continue;
        }

        const int code = magic_enum::enum_integer(command);
        dialog.setMZ(useMz);
        dialog.open(nlohmann::ordered_json::object());
        picker.open(useMz, code);
        const auto* item = button("command" + std::to_string(code));
        if (item == nullptr || tabs->currentIndex() != tab || !item->isFocused() || !item->isVisible() || !item->isEnabled()) {
          return false;
        }

        const auto center = glacier::util::rectCenter(item->geometry());
        const auto press = [&] {
          dialog.handle({.type = MouseDown, .x = center.x, .y = center.y, .button = 1, .leftButtonHeld = true}, viewport);
        };

        const auto release = [&] {
          dialog.handle({.type = MouseUp, .x = center.x, .y = center.y, .button = 1, .leftButtonHeld = false}, viewport);
        };

        for (const auto interruption : {MouseMove, MouseLeave, FocusLost}) {
          press();
          if (!item->isPressed()) {
            return false;
          }

          dialog.handle({.type = interruption, .x = center.x, .y = center.y, .leftButtonHeld = false}, viewport);
          release();
          if (!picker.isOpen() || item->isPressed() || picker.selection() != 0) {
            return false;
          }
        }

        press();
        dialog.handle({.type = MouseMove, .x = center.x + 1, .y = center.y, .leftButtonHeld = true}, viewport);
        // Some providers cannot report held buttons on every motion event.
        dialog.handle({.type = MouseMove, .x = center.x, .y = center.y}, viewport);
        if (!item->isPressed() || !picker.isOpen()) {
          return false;
        }

        release();

        if (command == Show_Text) {
          const auto& parameters = dialog.command().at("parameters");
          if (parameters.size() != (useMz ? 5U : 4U) || (useMz && (!parameters.back().is_string() || !parameters.back().get_ref<const std::string&>().empty()))) {
            return false;
          }
        }

        if (picker.isOpen() || picker.selection() != code || dialog.command().value("code", -1) != code || !dialog.command().contains("parameters")) {
          return false;
        }
      }
    }

    ++tab;
  }

  for (const auto direction : {glacier::LayoutDirection::LeftToRight, glacier::LayoutDirection::RightToLeft}) {
    const bool rtl = direction == glacier::LayoutDirection::RightToLeft;
    picker.setLayoutDirection(direction);
    picker.open(false, magic_enum::enum_integer(Change_HP));
    render();
    if (!hp->isFocused() || (rtl ? hp->geometry().x <= gold->geometry().right() : hp->geometry().right() >= gold->geometry().x)) {
      return false;
    }

    key(rtl ? KeyLeft : KeyRight);
    if (!gold->isFocused()) {
      return false;
    }

    key(rtl ? KeyRight : KeyLeft);
    key(KeyEnter);
    if (picker.isOpen() || picker.selection() != magic_enum::enum_integer(Change_HP)) {
      return false;
    }

    picker.open(false, magic_enum::enum_integer(Plugin_Command_del_MV));
    render();
    if (!mv->isVisible() || mz->isVisible() || !mv->isFocused()) {
      return false;
    }

    const auto slot = mv->geometry();
    key(KeyEscape);
    picker.open(true, magic_enum::enum_integer(Plugin_Command_del_MZ));
    render();
    if (mv->isVisible() || !mz->isVisible() || !mz->isFocused() || mz->geometry() != slot) {
      return false;
    }

    const auto point = glacier::util::rectCenter(slot);
    picker.handle({.type = MouseMove, .x = point.x, .y = point.y}, viewport);
    if (!mz->isHovered()) {
      return false;
    }

    key(MouseLeave);
    if (mz->isHovered()) {
      return false;
    }

    picker.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, viewport);
    picker.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, viewport);
    if (picker.isOpen() || picker.selection() != magic_enum::enum_integer(Plugin_Command_del_MZ)) {
      return false;
    }
  }

  return true;
}

template <class T>
T* firstChild(glacier::Widget& parent) {
  for (auto& child : parent.children()) {
    if (auto* widget = dynamic_cast<T*>(child.get())) {
      return widget;
    }
  }

  return nullptr;
}

bool checkEventFrame(editor::EventDialog& dialog) {
  const auto* shell = firstChild<glacier::JsonLayout>(dialog);
  if (shell == nullptr) {
    return false;
  }

  const auto* area = shell->widget("eventArea");
  const auto* status = dynamic_cast<const glacier::Label*>(shell->widget("eventStatus"));
  const auto* row = shell->widget("eventFooter");
  if (area == nullptr || status == nullptr || row == nullptr || area->findChild("eventView") == nullptr || area->findChild("eventHorizontal") != nullptr ||
      area->findChild("eventVertical") != nullptr) {
    return false;
  }

  const auto body = area->geometry();
  const auto line = status->geometry();
  const auto footer = row->geometry();
  if (body.height <= 0 || line.height <= 0 || body.bottom() > line.y || line.bottom() > footer.y || footer.bottom() > dialog.contentsRect().bottom() || body.x != footer.x ||
      body.width != footer.width) {
    return false;
  }

  std::vector<glacier::Rect> placed;
  for (const auto* id : {"resetPage", "detachEvent", "acceptEvent", "applyEvent", "cancelEvent"}) {
    const auto* button = dynamic_cast<const glacier::PushButton*>(shell->widget(id));
    if (button == nullptr || button->text().empty()) {
      return false;
    }

    const auto bounds = button->geometry();
    if (bounds.width <= 0 || bounds.height <= 0 || !footer.contains(bounds.pos()) || !footer.contains({.x = bounds.right(), .y = bounds.bottom()})) {
      return false;
    }

    for (const auto& previous : placed) {
      if (previous.right() > bounds.x && previous.x < bounds.right()) {
        return false;
      }
    }

    placed.push_back(bounds);
  }

  return true;
}

bool checkEventNames(glacier::dock::WindowManager& windows) {
  using Json = nlohmann::ordered_json;
  editor::MapState map;
  map.document.reset(20, 20, editor::MapDocument::Layer(400));
  auto harbor = editor::defaultEvent(1, 2, 3);
  auto beacon = editor::defaultEvent(2, 4, 5);
  harbor.at("name") = "Harbor";
  beacon.at("name") = "Beacon";
  const auto balloon = [](int target) {
    return Json{{"code", magic_enum::enum_integer(EventCode::Show_Balloon_Icon)}, {"indent", 0}, {"parameters", {target, magic_enum::enum_integer(BalloonIcon::Heart), false}}};
  };
  auto& list = harbor.at("pages").at(0).at("list");
  list.insert(list.begin(), {balloon(1), balloon(2), balloon(30)});
  beacon.at("pages").at(0).at("list") = list;
  if (!map.editEvent(1, harbor) || !map.editEvent(2, beacon)) {
    return false;
  }

  editor::EventEditors editors;
  auto* first = editors.create(windows, 1, map, false);
  auto* second = editors.create(windows, 2, map, false);
  if (first == nullptr || second == nullptr) {
    return false;
  }

  first->dialog.open(harbor, 20, 20);
  second->dialog.open(beacon, 20, 20);
  const auto* left = dynamic_cast<editor::CommandView*>(first->dialog.findChild("commands"));
  auto* right = dynamic_cast<editor::CommandView*>(second->dialog.findChild("commands"));
  auto* name = dynamic_cast<glacier::LineEdit*>(first->dialog.findChild("name"));
  if (left == nullptr || right == nullptr || name == nullptr || !left->cellText(1, 1).contains("Beacon, Heart") || !right->cellText(0, 1).contains("Harbor, Heart") ||
      !left->cellText(2, 1).contains("?, Heart")) {
    return false;
  }

  right->setSelectionRange(0, 1);
  name->setText("Pier");
  if (!left->cellText(0, 1).contains("Pier, Heart") || !right->cellText(0, 1).contains("Harbor, Heart") || !map.previewEvent(1, first->dialog.event())) {
    return false;
  }

  editors.refreshEventName(1);
  if (!right->cellText(0, 1).contains("Pier, Heart") || !right->isRowSelected(0) || !right->isRowSelected(1) || !map.finishEventPreview(1, false)) {
    return false;
  }

  first->dialog.reject();
  editors.refreshEventName(1);
  return right->cellText(0, 1).contains("Harbor, Heart") && second->dialog.event() == beacon;
}

bool checkEventSessions(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  glacier::dock::WindowManager windows(renderer.device());
  editor::MapState map;
  editor::EventEditors editors;
  if (!checkEventNames(windows)) {
    return false;
  }

  auto* first = editors.create(windows, 1, map, false);
  if (first == nullptr) {
    return false;
  }

  auto original = editor::defaultEvent(1, 2, 3);
  original.at("name") = "Harbor";
  first->dialog.open(original, 20, 20);
  first->dialog.setDetached(true);
  map.document.reset(20, 20, editor::MapDocument::Layer(400));
  map.actors.push_back({.id = 1, .x = 2, .y = 3});
  editor::MapViewport viewport;
  constexpr float tile = 24.F;
  viewport.layout({.x = 20, .y = 40, .width = 300, .height = 300}, tile * static_cast<float>(map.document.width), tile * static_cast<float>(map.document.height));
  viewport.scrollTo(tile, tile);
  editor::EventMapInput input;
  int selectedRow = -1;
  input.eventSelected.connect([&](int row) {
    selectedRow = row;
  });

  editor::EventEditors::Session* second = nullptr;
  input.editRequested.connect([&] {
    if (input.selected >= 0 || input.cursorCell < 0) {
      return;
    }

    second = editors.create(windows, 2, map, false);
    if (second != nullptr) {
      auto draft = editor::defaultEvent(2, input.cursorCell % map.document.width, input.cursorCell / map.document.width);
      draft.at("name") = "Beacon";
      second->dialog.open(draft, map.document.width, map.document.height);
      second->dialog.setDetached(true);
    }
  });

  const auto press = [&](int column, int row, int clicks, bool allowDrag = false) {
    const auto origin = viewport.origin();
    const glacier::render::InputEvent event{
        .type = glacier::render::InputEventType::MouseDown,
        .x = origin.x + ((static_cast<float>(column) + .5F) * tile),
        .y = origin.y + ((static_cast<float>(row) + .5F) * tile),
        .button = 1,
        .clicks = clicks,
    };
    return input.pressEventTile(event, map, viewport, tile, allowDrag);
  };

  if (!press(2, 3, 1, true) || input.dragRow != 0) {
    return false;
  }

  if (!press(2, 3, 1) || selectedRow != 0 || input.dragRow != -1 || press(0, 0, 2) || selectedRow != 0) {
    return false;
  }

  if (!press(4, 5, 1) || selectedRow != -1 || input.selected != -1 || input.cursorCell != (5 * map.document.width) + 4 || second != nullptr) {
    return false;
  }

  if (!press(4, 5, 2) || second == nullptr) {
    return false;
  }

  auto other = editor::defaultEvent(2, 4, 5);
  other.at("name") = "Beacon";
  editors.update(renderer, theme, false);
  if (windows.windowCount() != 2 || editors.embedded() != nullptr || editors.create(windows, 1, map, false) != nullptr) {
    return false;
  }

  if (editors.find(1) != first || editors.find(2) != second || editors.find(3) != nullptr || !editors.find(2)->dialog.selectReference(0, -1)) {
    return false;
  }

  editors.update(renderer, theme, true);
  editors.update(renderer, theme, false);
  if (windows.windowCount() != 2 || first->dialog.event() != original || second->dialog.event() != other) {
    return false;
  }

  second->dialog.reject();
  editors.update(renderer, theme, false);
  if (map.actors.size() != 1 || map.eventAt(4, 5) != -1 || windows.windowCount() != 1 || editors.find(2) != nullptr || editors.find(1) != first || first->dialog.event() != original) {
    return false;
  }

  second = nullptr;
  input.activateEventTile();
  if (second == nullptr || second->dialog.event() != other) {
    return false;
  }

  second->dialog.reject();
  editors.update(renderer, theme, false);

  first->dialog.setDetached(false);
  editors.update(renderer, theme, false);
  if (windows.windowCount() != 0 || editors.embedded() != first || first->dialog.event() != original) {
    return false;
  }

  first->dialog.accept();
  editors.update(renderer, theme, false);
  return !editors.isOpen();
}

bool checkEventImage() {
  using enum glacier::render::InputEventType;
  constexpr glacier::Rect viewport{.width = 1440, .height = 1000};
  auto original = editor::defaultEvent(1, 4, 5);
  auto& pages = original.at("pages");
  pages.at(0).at("image").at("characterName") = "Missing character";
  pages.at(0).at("image").emplace("custom", "keep");
  pages.push_back(editor::defaultEventPage());

  editor::EventDialog dialog;
  dialog.open(original, 20, 20);
  dialog.handle({.type = MouseMove}, viewport);
  const auto* image = dynamic_cast<const editor::EventImageBox*>(dialog.findChild("image"));
  const auto* button = dynamic_cast<const glacier::PushButton*>(dialog.findChild("imageButton"));
  if (image == nullptr || button == nullptr) {
    return false;
  }

  const auto chooseNone = [&] {
    const auto center = glacier::util::rectCenter(button->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      dialog.handle({.type = type, .x = center.x, .y = center.y, .button = 1}, viewport);
    }

    if (!image->pickerOpen()) {
      return false;
    }

    dialog.handle({.type = KeyHome}, viewport);
    return !dialog.selectReference(1, -1) && image->pickerOpen() && dialog.event() == original;
  };

  if (!chooseNone()) {
    return false;
  }

  dialog.handle({.type = KeyEscape}, viewport);
  if (!dialog.isOpen() || image->pickerOpen() || dialog.event() != original || !chooseNone()) {
    return false;
  }

  dialog.handle({.type = KeyEnter}, viewport);
  auto edited = original;
  auto& graphic = edited.at("pages").at(0).at("image");
  graphic.at("characterName") = "";
  graphic.at("pattern") = 0;
  if (image->pickerOpen() || dialog.event() != edited || !dialog.modified()) {
    return false;
  }

  dialog.handle({.type = KeyUndo}, viewport);
  if (dialog.event() != original || dialog.modified()) {
    return false;
  }

  dialog.handle({.type = KeyRedo}, viewport);
  return dialog.event() == edited && dialog.selectReference(1, -1) && dialog.event() == edited;
}

bool checkEventFooter() {
  using enum glacier::render::InputEventType;
  constexpr glacier::Rect viewport{.width = 1100, .height = 850};
  editor::MapState map;
  map.document.reset(20, 20, editor::MapDocument::Layer(400));
  auto original = editor::defaultEvent(1, 4, 5);
  original.at("name") = "Gate";
  original.at("pages").at(0).at("through") = true;
  if (!map.editEvent(1, original)) {
    return false;
  }

  editor::EventDialog dialog;
  int applications = 0;
  dialog.applied.connect([&] {
    if (map.previewEvent(1, dialog.event())) {
      ++applications;
    }
  });
  dialog.rejected.connect([&] {
    map.finishEventPreview(1, false);
  });
  dialog.accepted.connect([&] {
    if (map.previewEvent(1, dialog.event())) {
      map.finishEventPreview(1, true);
    }
  });

  const auto open = [&] {
    dialog.open(map.eventData(1), 20, 20);
    dialog.handle({.type = MouseMove}, viewport);
  };

  const auto point = [&](glacier::render::InputEventType type, glacier::Vec2 position) {
    dialog.handle({.type = type, .x = position.x, .y = position.y, .button = 1}, viewport);
  };

  const auto click = [&](std::string_view id) {
    dialog.handle({.type = MouseMove}, viewport);
    const auto* target = dynamic_cast<const glacier::Widget*>(dialog.findChild(id));
    if (target == nullptr || !target->isVisible() || !target->isEnabled()) {
      return false;
    }

    const auto center = glacier::util::rectCenter(target->geometry());
    point(MouseDown, center);
    point(MouseUp, center);
    return true;
  };

  for (const auto* id : {"resetPage", "detachEvent", "acceptEvent", "applyEvent", "cancelEvent"}) {
    open();
    const auto* button = dynamic_cast<const glacier::PushButton*>(dialog.findChild(id));
    if (button == nullptr) {
      return false;
    }

    const auto center = glacier::util::rectCenter(button->geometry());
    point(MouseDown, center);
    if (!button->isPressed()) {
      return false;
    }

    dialog.handle({.type = KeyEscape}, viewport);
    if (dialog.isOpen() || button->isPressed()) {
      return false;
    }

    open();
    point(MouseUp, center);
    if (!dialog.isOpen() || dialog.detached() || applications != 0 || !click("cancelEvent") || dialog.isOpen()) {
      return false;
    }
  }

  open();
  if (!click("resetPage")) {
    return false;
  }

  dialog.handle({.type = KeyEnter}, viewport);
  auto reset = original;
  reset.at("pages").at(0) = editor::defaultEventPage();
  if (!dialog.modified() || dialog.event() != reset || !click("applyEvent") || applications != 1 || !dialog.isOpen() || map.eventData(1) != reset) {
    return false;
  }

  if (!click("detachEvent") || !dialog.detached() || !click("detachEvent") || dialog.detached() || dialog.event() != reset || !click("name")) {
    return false;
  }

  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "Lantern"}, viewport);
  reset.at("name") = "Lantern";
  if (dialog.event() != reset || !click("applyEvent") || applications != 2 || map.eventData(1) != reset || !click("cancelEvent") || dialog.isOpen() || map.eventData(1) != original) {
    return false;
  }

  open();
  if (dialog.modified() || !click("resetPage")) {
    return false;
  }

  dialog.handle({.type = KeyEnter}, viewport);
  reset.at("name") = "Gate";
  return click("applyEvent") && applications == 3 && click("acceptEvent") && !dialog.isOpen() && dialog.result() == glacier::DialogCode::Accepted && map.eventData(1) == reset &&
         map.undoEvent() == 1 && map.eventData(1) == original && map.undoEvent(true) == 1 && map.eventData(1) == reset;
}

bool checkEventResize() {
  using enum glacier::render::InputEventType;
  editor::EventDialog dialog;
  const auto original = editor::defaultEvent(3, 4, 5);
  dialog.open(original, 20, 20);
  constexpr glacier::Rect frame{.width = 1440, .height = 960};
  dialog.handle({.type = MouseMove}, frame);
  const auto drag = [&](float width, float height) {
    const auto bounds = dialog.geometry();
    const float targetX = bounds.x + width - 2;
    const float targetY = bounds.y + height - 2;
    dialog.handle({.type = MouseDown, .x = bounds.right() - 2, .y = bounds.bottom() - 2, .button = 1}, frame);
    dialog.handle({.type = MouseMove, .x = targetX, .y = targetY, .leftButtonHeld = true}, frame);
    const auto moved = dialog.geometry();
    dialog.handle({.type = MouseUp, .x = targetX, .y = targetY, .button = 1}, frame);
    return moved == dialog.geometry() && moved.pos() == bounds.pos() && checkEventFrame(dialog);
  };

  constexpr glacier::Size compact{.width = 850, .height = 600};
  if (!drag(compact.width, compact.height) || dialog.geometry().size() != compact) {
    return false;
  }

  dialog.handle({.type = MouseMove}, {.width = 720, .height = 560});
  dialog.handle({.type = MouseMove}, frame);
  if (dialog.geometry().size() != compact || !checkEventFrame(dialog)) {
    return false;
  }

  auto* detach = dynamic_cast<glacier::PushButton*>(dialog.findChild("detachEvent"));
  const auto* shell = firstChild<glacier::JsonLayout>(dialog);
  if (detach == nullptr || shell == nullptr || dialog.detached()) {
    return false;
  }

  detach->click();
  dialog.handle({.type = MouseMove}, frame);
  if (!dialog.detached() || shell->geometry() != frame || dialog.event() != original) {
    return false;
  }

  detach->click();
  dialog.handle({.type = MouseMove}, frame);
  if (dialog.detached() || dialog.geometry().size() != compact || !checkEventFrame(dialog)) {
    return false;
  }

  return drag(300, 200) && dialog.geometry().size() == dialog.minimumSize() && dialog.event() == original;
}

bool checkEventViewport(editor::EventDialog& dialog) {
  using enum glacier::render::InputEventType;
  glacier::Rect frame{.x = 33, .y = 47, .width = 850, .height = 600};
  auto* view = dynamic_cast<glacier::Viewport*>(dialog.findChild("eventView"));
  const auto* settings = dynamic_cast<const glacier::ScrollArea*>(dialog.findChild("settingsScroll"));
  const auto* split = dynamic_cast<const glacier::Splitter*>(dialog.findChild("eventSplit"));
  const auto* reset = dynamic_cast<const glacier::PushButton*>(dialog.findChild("resetPage"));
  const auto* name = dynamic_cast<const glacier::LineEdit*>(dialog.findChild("name"));
  const auto* note = dynamic_cast<const glacier::LineEdit*>(dialog.findChild("note"));
  if (view == nullptr || settings == nullptr || split == nullptr || reset == nullptr || name == nullptr || note == nullptr) {
    return false;
  }

  const auto* form = firstChild<glacier::JsonLayout>(*view);
  if (form == nullptr) {
    return false;
  }

  const auto send = [&](const glacier::render::InputEvent& event) {
    dialog.handle(event, frame);
  };

  dialog.handle({.type = MouseMove, .x = 1, .y = 1}, {.width = 1440, .height = 900});
  if (!checkEventFrame(dialog) || settings->maxScrollY() > 0) {
    return false;
  }

  for (const auto direction : {glacier::LayoutDirection::LeftToRight, glacier::LayoutDirection::RightToLeft}) {
    dialog.setLayoutDirection(direction);
    send({.type = MouseMove, .x = 1, .y = 1});
    const bool rtl = direction == glacier::LayoutDirection::RightToLeft;
    const auto visible = view->geometry();
    const auto original = settings->geometry();
    const auto heading = name->geometry();
    const auto commands = form->widget("commands")->geometry();
    const auto footer = reset->geometry();
    if (!checkEventFrame(dialog) || settings->maxScrollY() <= 0 || form->geometry() != visible || rtl != (heading.x > note->geometry().x) || rtl != (original.x > commands.x) ||
        rtl != (footer.x > visible.x + (visible.width / 2))) {
      return false;
    }

    for (const auto* id : {"name", "note", "pages", "commands", "cmdInsert", "cmdEdit", "cmdCopy", "cmdPaste", "cmdUp", "cmdDown", "cmdDelete"}) {
      const auto field = form->widget(id)->geometry();
      if (field.width <= 0 || field.height <= 0 || !visible.contains(field.pos()) || !visible.contains({.x = field.right(), .y = field.bottom()})) {
        return false;
      }
    }

    send({.type = MouseMove, .x = heading.x + 4, .y = heading.y + 4});
    send({.type = MouseWheel, .y = -1});
    if (settings->scrollOffsetY() != 0) {
      return false;
    }

    send({.type = MouseMove, .x = original.x + 20, .y = original.y + 5});
    send({.type = MouseWheel, .y = -30});
    if (settings->scrollOffsetY() != settings->maxScrollY() || !original.contains(glacier::util::rectCenter(form->widget("trigger")->geometry())) || name->geometry() != heading ||
        form->widget("commands")->geometry() != commands || reset->geometry() != footer) {
      return false;
    }

    const auto thumb = glacier::util::rectCenter(settings->scrollbarThumbRect());
    send({.type = MouseDown, .x = thumb.x, .y = thumb.y, .button = 1});
    send({.type = MouseMove, .x = thumb.x, .y = original.y, .leftButtonHeld = true});
    send({.type = MouseUp, .x = thumb.x, .y = original.y, .button = 1});
    if (settings->isPressed() || settings->scrollOffsetY() > .01F) {
      return false;
    }

    const auto handle = glacier::util::rectCenter(split->handleRect());
    const float moved = handle.x + (rtl ? 32.F : -32.F);
    send({.type = MouseDown, .x = handle.x, .y = handle.y, .button = 1});
    send({.type = MouseMove, .x = moved, .y = handle.y, .leftButtonHeld = true});
    send({.type = MouseUp, .x = moved, .y = handle.y, .button = 1});
    if (split->isDragging() || settings->geometry().width >= original.width || form->widget("commands")->geometry().width <= commands.width || name->geometry() != heading ||
        reset->geometry() != footer) {
      return false;
    }
  }

  frame = {.x = 33, .y = 47, .width = 640, .height = 520};
  send({.type = MouseMove, .x = 1, .y = 1});
  if (!checkEventFrame(dialog) || form->geometry() != view->geometry() || !view->geometry().contains(glacier::util::rectCenter(form->widget("cmdDelete")->geometry()))) {
    return false;
  }

  const auto* button = dynamic_cast<const glacier::PushButton*>(dialog.findChild("applyEvent"));
  if (button == nullptr) {
    return false;
  }

  int applied = 0;
  const auto connection = dialog.applied.connectScoped([&applied] {
    ++applied;
  });

  const auto apply = glacier::util::rectCenter(button->geometry());
  send({.type = MouseDown, .x = apply.x, .y = apply.y, .button = 1});
  send({.type = MouseUp, .x = apply.x, .y = apply.y, .button = 1});
  if (applied != 1 || !dialog.isOpen() || !checkEventFrame(dialog)) {
    return false;
  }

  dialog.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  send({.type = MouseMove, .x = 1, .y = 1});
  return checkEventFrame(dialog) && form->geometry() == view->geometry() && settings->geometry().x < split->handleRect().x && name->geometry().x < note->geometry().x;
}
} // namespace

namespace {
bool pageControllerTest() {
  auto draft = editor::defaultEvent(1, 0, 0);
  editor::EventPageController pages(draft, true);
  if (pages.remove(0, 0) != -1 || pages.page(-1) != nullptr || pages.page(1) != nullptr || !pages.rename(0, "Start")) {
    return false;
  }

  auto next = editor::defaultEventPage();
  next.update({{"custom", "keep"}, {"name", "End"}});
  if (pages.insertAfter(0, next) != 1 || pages.insertAfter(0, editor::defaultEventPage()) != 1 || pages.title(2) != "3  End") {
    return false;
  }

  const auto before = draft;
  if (pages.move(0, 3) || pages.move(-1, 1) || pages.remove(0, 3) != -1 || draft != before) {
    return false;
  }

  if (!pages.move(2, 0) || pages.page(0) == nullptr || *pages.page(0) != next || pages.remove(1, 2) != 1 || pages.remove(1, 1) != 0 || pages.title(0) != "1  End") {
    return false;
  }

  draft = before;
  editor::EventPageController stock(draft, false);
  if (pages.count() != 3 || stock.rename(0, "Hidden") || stock.insertAfter(0, next) != 1 || stock.page(1) == nullptr || stock.page(1)->contains("name") || pages.name(0) != "Start") {
    return false;
  }

  draft.at("pages") = false;
  return !pages.canInsert() && !pages.canRemove() && pages.page(0) == nullptr && !pages.move(0, 1);
}

bool clickCommandButton(editor::EventCommandDialog& dialog, glacier::Rect viewport, std::string_view name) {
  using enum glacier::render::InputEventType;
  dialog.layout(viewport);
  const auto* button = dynamic_cast<const glacier::AbstractButton*>(dialog.findChild(name));
  if (button == nullptr || !button->isVisible() || !button->isEnabled()) {
    return false;
  }

  const auto center = glacier::util::rectCenter(button->geometry());
  const auto before = dialog.command();
  const glacier::render::InputEvent press{.type = MouseDown, .x = center.x, .y = center.y, .button = 1};
  dialog.handle({.type = MouseMove, .x = center.x, .y = center.y}, viewport);
  dialog.handle(press, viewport);
  if (!button->isPressed() || dialog.command() != before || !dialog.isOpen()) {
    return false;
  }

  dialog.handle({.type = MouseMove, .x = 1, .y = 1, .leftButtonHeld = true}, viewport);
  dialog.handle({.type = MouseUp, .x = 1, .y = 1, .button = 1}, viewport);
  if (button->isPressed() || dialog.command() != before || !dialog.isOpen()) {
    return false;
  }

  dialog.handle(press, viewport);
  dialog.handle({.type = MouseUp, .x = center.x, .y = center.y, .button = 1}, viewport);
  return !button->isPressed();
}

bool checkCommandActions(glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  using Json = nlohmann::ordered_json;
  editor::EventCommandDialog dialog;
  const auto click = [&](std::string_view name) {
    return clickCommandButton(dialog, viewport, name);
  };

  const Json audio{{"name", "Bell"}, {"volume", 80}, {"pitch", 110}, {"pan", -20}};
  for (const int code : {132, 133, 139, 140, 241, 245, 249, 250}) {
    const bool vehicle = code == 140;
    Json command{{"code", code}, {"parameters", vehicle ? Json::array({2, audio}) : Json::array({audio})}};
    dialog.open(command);
    if (!click("chooseAudio") || !dialog.audioPicker().isOpen()) {
      return false;
    }

    dialog.handle({.type = KeyHome}, viewport);
    dialog.handle({.type = KeyEscape}, viewport);
    if (dialog.audioPicker().isOpen() || dialog.command() != command || !click("chooseAudio") || !dialog.audioPicker().isOpen()) {
      return false;
    }

    dialog.handle({.type = KeyHome}, viewport);
    dialog.handle({.type = KeyEnter}, viewport);
    command.at("parameters").at(vehicle ? 1 : 0).at("name") = "";
    if (dialog.audioPicker().isOpen() || dialog.command() != command) {
      return false;
    }
  }

  int commits = 0;
  bool withElse = false;
  bool batch = false;
  std::string message;
  dialog.setCommitHandler([&](const auto&, const auto& edit) {
    ++commits;
    withElse = edit.withElse;
    batch = edit.batch;
    message = edit.message.value_or("");
    return editor::EventCommandDialog::CommitResult::Applied;
  });

  const Json condition{{"code", 111}, {"parameters", {0, 1, 0}}};
  dialog.open(condition);
  if (!click("changeCommand") || !dialog.commandPicker().isOpen()) {
    return false;
  }

  dialog.handle({.type = KeyEscape}, viewport);
  if (dialog.commandPicker().isOpen() || !dialog.isOpen() || dialog.command() != condition || !click("createElseBranch") || !dialog.wantsElseBranch()) {
    return false;
  }

  if (!click("cancel") || dialog.isOpen() || dialog.result() != glacier::DialogCode::Rejected || commits != 0) {
    return false;
  }

  dialog.open(condition);
  if (dialog.wantsElseBranch() || !click("createElseBranch") || !click("ok") || dialog.isOpen() || commits != 1 || !withElse || batch) {
    return false;
  }

  const std::string lines = "First\nSecond\nThird\nFourth\nFifth";
  for (const bool mz : {false, true}) {
    dialog.setMZ(mz);
    auto args = Json::array({"Actor", 6, 0, 2});
    if (mz) {
      args.push_back("Rin");
    }

    const Json original{{"code", 101}, {"parameters", args}};
    dialog.open(original, false, lines);
    const auto* stage = dynamic_cast<const glacier::Widget*>(dialog.findChild("stage"));
    const auto* preview = dynamic_cast<const glacier::PushButton*>(dialog.findChild("preview"));
    const auto* input = dynamic_cast<const glacier::ScriptEditor*>(dialog.findChild("dialogue"));
    if (stage == nullptr || preview == nullptr || input == nullptr || !click("face")) {
      return false;
    }

    dialog.handle({.type = KeyHome}, viewport);
    dialog.handle({.type = KeyEscape}, viewport);
    if (!dialog.isOpen() || dialog.command() != original || !click("preview") || !stage->isVisible() || input->isVisible() || preview->text() != glacier::tr("Next Page")) {
      return false;
    }

    if (!click("preview") || !stage->isVisible() || preview->text() != glacier::tr("Edit") || !click("preview") || stage->isVisible() || !input->isVisible() || dialog.dialogue() != lines ||
        dialog.command() != original || !click("face")) {
      return false;
    }

    dialog.handle({.type = KeyHome}, viewport);
    dialog.handle({.type = KeyEnter}, viewport);
    args.at(0) = "";
    args.at(1) = 0;
    if (dialog.command().at("parameters") != args || dialog.dialogue() != lines || !click("cancel") || commits != 1) {
      return false;
    }
  }

  dialog.setMZ(false);
  dialog.open({{"code", 101}, {"parameters", {"Actor", 0, 0, 2}}});
  dialog.layout(viewport);
  const auto* text = dynamic_cast<const glacier::ScriptEditor*>(dialog.findChild("dialogue"));
  if (text == nullptr || !text->isVisible()) {
    return false;
  }

  const auto point = glacier::util::rectCenter(text->geometry());
  for (const auto type : {MouseMove, MouseDown, MouseUp}) {
    dialog.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, viewport);
  }

  dialog.handle({.type = TextInput, .text = lines}, viewport);
  const auto* ok = dynamic_cast<const glacier::PushButton*>(dialog.findChild("ok"));
  if (dialog.dialogue() != lines || dialog.batchEntry() || ok == nullptr || ok->isEnabled() || !click("batch") || !dialog.batchEntry() || !ok->isEnabled() || commits != 1) {
    return false;
  }

  return click("ok") && !dialog.isOpen() && dialog.result() == glacier::DialogCode::Accepted && commits == 2 && !withElse && batch && message == lines;
}

bool checkPageConditions(glacier::render::Renderer& renderer, const glacier::Theme& theme, bool grouped) {
  using enum glacier::render::InputEventType;
  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  editor::EventDialog dialog;
  auto original = editor::defaultEvent(3, 4, 5);
  original.at("pages").push_back(editor::defaultEventPage());
  dialog.open(original, 20, 20);
  auto* extras = dynamic_cast<editor::EventPageExtras*>(dialog.findChild("extras"));
  if (extras == nullptr) {
    return false;
  }

  extras->refreshObjects();
  extras->setGroupedObjects(grouped);
  dialog.setHideDisabledValues(true);
  const auto draw = [&] {
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  const auto click = [&](const glacier::Widget& widget) {
    const auto point = glacier::util::rectCenter(widget.geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      dialog.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, viewport);
    }
  };

  auto expected = original;
  auto& conditions = expected.at("pages").at(0).at("conditions");

  struct Field {
    const char* flag;
    const char* id;
    const char* name;
    int selection;
  };

  for (const auto& field : {
           Field{.flag = "switch1Valid", .id = "switch1Id", .name = "Gate", .selection = 47},
           Field{.flag = "switch2Valid", .id = "switch2Id", .name = "Bridge", .selection = 98},
           Field{.flag = "variableValid", .id = "variableId", .name = "Score", .selection = 2},
           Field{.flag = "itemValid", .id = "itemId", .name = "Elixir", .selection = 2},
           Field{.flag = "actorValid", .id = "actorId", .name = "Mina", .selection = 2},
       }) {
    draw();
    auto* group = dynamic_cast<glacier::HeaderedGroupBox*>(extras->findChild(field.flag));
    const auto* value = dynamic_cast<const glacier::PushButton*>(extras->findChild(field.id));
    if (group == nullptr || value == nullptr || group->isChecked() || value->isVisible()) {
      return false;
    }

    const auto* toggle = firstChild<glacier::CheckBox>(*group);
    if (toggle == nullptr) {
      return false;
    }

    click(*toggle);
    draw();
    conditions.at(field.flag) = true;
    if (!value->isVisible() || !value->isEnabled() || dialog.event() != expected) {
      return false;
    }

    click(*value);
    draw();
    if (!extras->pickerOpen() || dialog.selectReference(0, -1)) {
      return false;
    }

    dialog.handle({.type = TextInput, .text = field.name}, viewport);
    dialog.handle({.type = KeyEscape}, viewport);
    if (extras->pickerOpen() || dialog.event() != expected) {
      return false;
    }

    click(*value);
    draw();
    dialog.handle({.type = TextInput, .text = field.name}, viewport);
    dialog.handle({.type = KeyEnter}, viewport);
    const int previous = conditions.at(field.id).get<int>();
    conditions.at(field.id) = field.selection;
    if (extras->pickerOpen() || !value->text().contains(field.name) || dialog.event() != expected) {
      return false;
    }

    dialog.handle({.type = KeyUndo}, viewport);
    conditions.at(field.id) = previous;
    if (dialog.event() != expected || value->text().contains(field.name)) {
      return false;
    }

    dialog.handle({.type = KeyRedo}, viewport);
    conditions.at(field.id) = field.selection;
    draw();
    if (dialog.event() != expected || !value->text().contains(field.name)) {
      return false;
    }

    click(*toggle);
    draw();
    conditions.at(field.flag) = false;
    if (value->isVisible() || dialog.event() != expected) {
      return false;
    }

    click(*toggle);
    conditions.at(field.flag) = true;
    if (!value->isVisible() || !value->text().contains(field.name) || dialog.event() != expected) {
      return false;
    }
  }

  auto* group = dynamic_cast<glacier::HeaderedGroupBox*>(extras->findChild("selfSwitchValid"));
  const auto* letter = dynamic_cast<const glacier::ComboBox*>(extras->findChild("selfSwitchCh"));
  if (group == nullptr || letter == nullptr || letter->isVisible()) {
    return false;
  }

  const auto* toggle = firstChild<glacier::CheckBox>(*group);
  if (toggle == nullptr) {
    return false;
  }

  click(*toggle);
  draw();
  conditions.at("selfSwitchValid") = true;
  if (!letter->isVisible() || !letter->isEnabled() || dialog.event() != expected) {
    return false;
  }

  click(*letter);
  draw();
  dialog.handle({.type = KeyDown}, viewport);
  dialog.handle({.type = KeyEnter}, viewport);
  conditions.at("selfSwitchCh") = "B";
  return dialog.event() == expected && letter->currentText() == "B";
}

bool checkPageActions(glacier::render::Renderer& renderer, const glacier::Theme& theme, const nlohmann::ordered_json& waits) {
  using enum glacier::render::InputEventType;
  using Json = nlohmann::ordered_json;
  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  editor::EventDialog dialog;
  const auto draw = [&] {
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  const auto click = [&](glacier::Rect bounds) {
    const auto point = glacier::util::rectCenter(bounds);
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      dialog.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, viewport);
    }
  };

  const auto send = [&](glacier::render::InputEventType key) {
    dialog.handle({.type = key}, viewport);
  };

  const auto* tabs = dynamic_cast<const glacier::TabWidget*>(dialog.findChild("pages"));
  const auto* settings = dynamic_cast<const glacier::ScrollArea*>(dialog.findChild("settingsScroll"));
  const auto* route = dynamic_cast<const glacier::PushButton*>(dialog.findChild("route"));
  if (tabs == nullptr || settings == nullptr || route == nullptr) {
    return false;
  }

  auto overflow = waits;
  auto& pages = overflow.at("pages");
  while (pages.size() < 24) {
    pages.push_back(editor::defaultEventPage());
  }

  for (const auto direction : {glacier::LayoutDirection::LeftToRight, glacier::LayoutDirection::RightToLeft}) {
    const bool rtl = direction == glacier::LayoutDirection::RightToLeft;
    dialog.setLayoutDirection(direction);
    dialog.open(overflow, 20, 20);
    draw();
    const float start = tabs->tabRect(0).x;
    click(tabs->scrollButtonRect(!rtl));
    draw();
    if (tabs->currentIndex() != 0 || (rtl ? tabs->tabRect(0).x <= start : tabs->tabRect(0).x >= start)) {
      return false;
    }

    click(tabs->scrollButtonRect(rtl));
    draw();
    if (std::abs(tabs->tabRect(0).x - start) > .5F) {
      return false;
    }

    click(tabs->tabRect(0));
    for (int index = 1; index < tabs->count(); ++index) {
      send(rtl ? KeyLeft : KeyRight);
      if (tabs->currentIndex() != index) {
        return false;
      }

      click(tabs->tabRect(index - 1));
      if (tabs->currentIndex() != index - 1) {
        return false;
      }

      click(tabs->tabRect(index));
      if (tabs->currentIndex() != index || dialog.event() != overflow) {
        return false;
      }
    }
  }

  dialog.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  auto custom = waits;
  custom.at("pages").at(1).at("moveType") = 3;
  dialog.open(custom, 20, 20);
  draw();
  int requests = 0;
  dialog.routeRequested.connect([&](const Json* target) {
    if (target == &dialog.event().at("pages").at(1)) {
      ++requests;
    }
  });

  click(route->geometry());
  if (route->isEnabled() || requests != 0) {
    return false;
  }

  click(tabs->tabRect(1));
  draw();
  click(route->geometry());
  if (!route->isEnabled() || requests != 1 || dialog.event() != custom) {
    return false;
  }

  const auto pointer = glacier::util::rectCenter(settings->geometry());
  dialog.handle({.type = MouseMove, .x = pointer.x, .y = pointer.y}, viewport);
  dialog.handle({.type = MouseWheel, .y = -12}, viewport);
  draw();
  for (const auto* id : {"walkAnime", "stepAnime", "directionFix", "through"}) {
    const auto* box = dynamic_cast<const glacier::CheckBox*>(dialog.findChild(id));
    if (box == nullptr || !settings->geometry().contains(glacier::util::rectCenter(box->geometry()))) {
      return false;
    }

    auto changed = custom;
    auto& value = changed.at("pages").at(1).at(id);
    value = !value.get<bool>();
    click(box->geometry());
    if (dialog.event() != changed || box->isChecked() != value.get<bool>()) {
      return false;
    }

    send(KeyUndo);
    if (dialog.event() != custom || tabs->currentIndex() != 1 || box->isChecked() == value.get<bool>()) {
      return false;
    }

    send(KeyRedo);
    if (dialog.event() != changed || tabs->currentIndex() != 1) {
      return false;
    }

    send(KeyUndo);
    draw();
  }

  dialog.open(waits, 20, 20);
  draw();
  const auto command = [&](std::string_view id) {
    const auto* button = dynamic_cast<const glacier::PushButton*>(dialog.findChild(id));
    if (button == nullptr || !button->isEnabled() || !button->isVisible()) {
      return false;
    }

    click(button->geometry());
    return true;
  };

  auto imported = waits;
  auto& source = imported.at("pages").front().at("list");
  const Json header{{"code", magic_enum::enum_integer(EventCode::Show_Text)}, {"indent", 0}, {"parameters", {"", 0, 0, 2}}};
  const Json line{{"code", magic_enum::enum_integer(EventCode::Next_Text)}, {"indent", nullptr}, {"parameters", {"Door"}}, {"marker", true}};
  source.insert(source.begin() + 1, {header, line});
  auto moved = imported;
  auto& target = moved.at("pages").front().at("list");
  std::rotate(target.begin(), target.begin() + 1, target.begin() + 3);
  dialog.open(imported, 20, 20);
  draw();
  if (!dialog.selectReference(0, 2) || !command("cmdUp") || dialog.event() != moved) {
    return false;
  }

  send(KeyUndo);
  const auto* commandsView = dynamic_cast<const editor::CommandView*>(dialog.findChild("commands"));
  if (dialog.event() != imported || commandsView == nullptr || commandsView->selectedRow() != 1 || !commandsView->isRowSelected(2) || commandsView->isRowSelected(0)) {
    return false;
  }

  if (!command("cmdCopy") || glacier::ClipboardManager::instance().getJson({"application/rpgmv-EventCommand"}) != Json::array({header, line})) {
    return false;
  }

  send(KeyRedo);
  draw();
  if (dialog.event() != moved || commandsView->selectedRow() != 0 || !commandsView->isRowSelected(1) || !command("cmdDown") || dialog.event() != imported) {
    return false;
  }

  draw();
  click(commandsView->rowRect(0));
  dialog.handle({.type = KeyEnd, .shift = true}, viewport);
  if (commandsView->selectedRow() != 1 || !commandsView->isRowSelected(0) || !commandsView->isRowSelected(2) || commandsView->isRowSelected(3)) {
    return false;
  }

  send(KeyCopy);
  if (glacier::ClipboardManager::instance().getJson({"application/rpgmv-EventCommand"}) != Json::array({source.front(), header, line}) || dialog.event() != imported) {
    return false;
  }

  send(KeyEnd);
  if (commandsView->selectedRow() != 3 || commandsView->isRowSelected(2)) {
    return false;
  }

  click(commandsView->rowRect(0));
  dialog.handle({.type = KeyInput, .shift = true, .key = glacier::Key::PageDown}, viewport);
  if (commandsView->selectedRow() != 1 || !commandsView->isRowSelected(0) || !commandsView->isRowSelected(2) || commandsView->isRowSelected(3)) {
    return false;
  }

  send(KeyCopy);
  if (glacier::ClipboardManager::instance().getJson({"application/rpgmv-EventCommand"}) != Json::array({source.front(), header, line}) || dialog.event() != imported) {
    return false;
  }

  dialog.handle({.type = KeyInput, .key = glacier::Key::PageUp}, viewport);
  if (commandsView->selectedRow() != 0 || commandsView->isRowSelected(1)) {
    return false;
  }

  dialog.open(waits, 20, 20);
  draw();
  for (const auto* id : {"cmdInsert", "cmdEdit"}) {
    if (!dialog.selectReference(0, 0) || !command(id) || dialog.selectReference(1, 0)) {
      return false;
    }

    send(KeyEscape);
    if (!dialog.isOpen() || dialog.event() != waits || !dialog.selectReference(0, 0)) {
      return false;
    }

    draw();
  }

  if (!command("cmdEdit")) {
    return false;
  }

  draw();
  send(KeyUp);
  send(KeyEnter);
  auto edited = waits;
  edited.at("pages").front().at("list").front().at("parameters").front() = 16;
  if (dialog.event() != edited) {
    return false;
  }

  send(KeyUndo);
  draw();
  if (dialog.event() != waits || !dialog.selectReference(0, 0) || !command("cmdInsert")) {
    return false;
  }

  // Open Menu Screen is the first command on the System tab and needs no parameters.
  draw();
  dialog.handle({.type = KeyTab, .shift = true, .control = true}, viewport);
  draw();
  send(KeyDown);
  send(KeyEnter);
  auto inserted = waits;
  auto& commands = inserted.at("pages").front().at("list");
  const Json menu{{"indent", 0}, {"code", magic_enum::enum_integer(EventCode::Open_Menu_Screen)}, {"parameters", Json::array()}};
  commands.insert(commands.begin(), menu);
  if (dialog.event() != inserted) {
    return false;
  }

  send(KeyUndo);
  draw();
  if (dialog.event() != waits || !dialog.selectReference(0, 0)) {
    return false;
  }

  const auto& first = waits.at("pages").front().at("list").front();
  if (!command("cmdCopy") || glacier::ClipboardManager::instance().getJson({"application/rpgmv-EventCommand"}) != Json::array({first})) {
    return false;
  }

  draw();
  auto pasted = waits;
  auto& list = pasted.at("pages").at(1).at("list");
  list.insert(list.begin(), first);
  if (!dialog.selectReference(1, 0) || !command("cmdPaste") || dialog.event() != pasted) {
    return false;
  }

  draw();
  if (!dialog.selectReference(1, 0) || !command("cmdDelete") || dialog.event() != waits) {
    return false;
  }

  send(KeyUndo);
  if (dialog.event() != pasted) {
    return false;
  }

  send(KeyUndo);
  return dialog.event() == waits;
}
} // namespace

int main() {
  const bool testWindows = SDL_getenv("ORE_TEST_EVENT_WINDOWS") != nullptr;
#ifdef __linux__
  if (testWindows && SDL_getenv("DISPLAY") == nullptr && SDL_getenv("WAYLAND_DISPLAY") == nullptr) {
    return 77;
  }
#endif

  if (!pageControllerTest()) {
    return 519;
  }

  using enum glacier::render::InputEventType;
  glacier::Application application("Event editor test");
  const bool compact = SDL_getenv("ORE_TEST_COMPACT") != nullptr;
  glacier::render::Renderer renderer({.vsync = false, .initialWidth = 1440, .initialHeight = compact ? 720U : 1000U});
  auto theme = glacier::Theme::glacier();
  if (testWindows) {
    return checkEventSessions(renderer, theme) ? 0 : 1;
  }

  if (!testEventCommandForm() || !testCommandReferences()) {
    return 249;
  }

  editor::CommandView probe;
  if (editor::CommandTheme::operation(111) != "CommandConditionalBranch" || editor::CommandTheme::operation(357) != "CommandPluginCommandMZ" ||
      editor::CommandTheme::operation(657) != "CommandNextPluginMZCommand" || editor::CommandTheme::operation(999) != "CommandUnknown") {
    return 246;
  }

  if (!theme.setStyleSheet("CommandFlow { color: #aabbcc; } CommandConditionalBranch { color: #d48df2; } CommandScripts { color: #f0d789; }")) {
    return 227;
  }

  const auto resolve = [&](int code, std::optional<std::uint32_t> rgb) {
    return editor::CommandTheme::resolve(probe, theme, editor::CommandTheme::operation(code), code, rgb);
  };

  if (resolve(111, 0x268bd2) != glacier::Color::fromHex(0xd48df2) || resolve(411, 0x268bd2) != glacier::Color::fromHex(0xaabbcc) || resolve(108, 0x008000) != glacier::Color::fromHex(0x86d59c) ||
      resolve(355, 0x8d66c6) != glacier::Color::fromHex(0xf0d789) || resolve(111, 0x808080) != glacier::Color::fromHex(0xb2bbc8) || resolve(111, std::nullopt)) {
    return 228;
  }

  if (!probe.setStyleSheet("CommandConditionalBranch { color: #bb4411; }") || resolve(111, 0x268bd2) != glacier::Color::fromHex(0xbb4411)) {
    return 243;
  }

  theme = glacier::Theme::glacier();
  if (!checkEventImage()) {
    return 523;
  }

  if (!checkEventFooter()) {
    return 522;
  }

  if (!checkEventResize()) {
    return 521;
  }

  editor::EventDialog dialog;
  auto original = editor::defaultEvent(3, 4, 5);
  auto& first = original["pages"][0];
  first["conditions"]["switch1Id"] = 47;
  first["image"]["pattern"] = 2;
  first["custom"] = "first";
  first["list"].insert(first["list"].begin(), nlohmann::ordered_json{{"code", 108}, {"indent", 0}, {"parameters", {"First page"}}});
  auto second = editor::defaultEventPage();
  second["custom"] = "second";
  original["pages"].push_back(second);
  auto named = original;
  named["pages"][0]["name"] = "West";
  named.at("pages").at(1).update({{"name", "North"}});
  dialog.open(named, 20, 20);
  auto* pageName = dynamic_cast<glacier::LineEdit*>(dialog.findChild("pageName"));
  auto* pageTabs = dynamic_cast<glacier::TabWidget*>(dialog.findChild("pages"));
  if (!pageName || !pageTabs || pageName->isVisible() || pageName->isEnabled() || pageTabs->tabText(0) != "1") {
    return 501;
  }

  auto waits = named;
  const auto wait = [](int frames) {
    auto list = nlohmann::ordered_json::array();
    list.push_back({{"code", magic_enum::enum_integer(EventCode::Wait)}, {"indent", 0}, {"parameters", {frames}}});
    list.push_back({{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"indent", 0}, {"parameters", nlohmann::ordered_json::array()}});
    return list;
  };

  waits.at("pages").at(0).at("list") = wait(15);
  waits.at("pages").at(1).at("list") = wait(90);
  if (!checkPageActions(renderer, theme, waits)) {
    return 565;
  }

  dialog.open(waits, 20, 20);
  auto* editCommand = dynamic_cast<glacier::PushButton*>(dialog.findChild("cmdEdit"));
  if (editCommand == nullptr || !dialog.selectReference(0, 0)) {
    return 540;
  }

  editCommand->click();
  const bool jumped = dialog.selectReference(1, 0);
  dialog.handle({.type = KeyEnter}, {.x = 0, .y = 0, .width = 960, .height = 665});
  if (jumped || pageTabs->currentIndex() != 0 || dialog.event() != waits || !dialog.selectReference(1, 0)) {
    return 541;
  }

  auto linked = named;
  linked.at("pages").at(1).at("list") = nlohmann::ordered_json::parse(
      R"([{"code":108,"indent":0,"parameters":["note"]},{"code":408,"indent":0,"parameters":["more"]},{"code":408,"indent":0,"parameters":["last"]},{"code":230,"indent":0,"parameters":[5]},{"code":0,"indent":0,"parameters":[]}])",
      nullptr, false);
  dialog.open(linked, 20, 20);
  const auto* linkedRows = dynamic_cast<const editor::CommandView*>(dialog.findChild("commands"));
  if (linkedRows == nullptr || !dialog.selectReference(1, 2) || pageTabs->currentIndex() != 1 || linkedRows->selectedRow() != 0 || !linkedRows->isFocused() || dialog.event() != linked) {
    return 505;
  }

  if (!linkedRows->isRowSelected(1) || !linkedRows->isRowSelected(2) || linkedRows->isRowSelected(3) || !dialog.selectReference(1, 3) || linkedRows->selectedRow() != 3) {
    return 507;
  }

  if (dialog.selectReference(3, 1) || dialog.selectReference(0, 99) || pageTabs->currentIndex() != 1 || linkedRows->selectedRow() != 3 || dialog.event() != linked) {
    return 506;
  }

  if (!dialog.selectReference(0, -1) || pageTabs->currentIndex() != 0 || !pageTabs->isFocused() || linkedRows->isFocused() || dialog.event() != linked) {
    return 508;
  }

  dialog.open(named, 20, 20);
  pageName->setText("Not allowed");
  if (dialog.event() != named) {
    return 502;
  }

  auto reordered = named;
  auto& pagesToMove = reordered.at("pages");
  pagesToMove.at(0).swap(pagesToMove.at(1));
  const auto numbered = [&] {
    return pageTabs->tabText(0) == "1" && pageTabs->tabText(1) == "2" && !pageName->isVisible();
  };
  pageTabs->moveTab(0, 1);
  if (!numbered() || dialog.event() != reordered || pageTabs->currentIndex() != 1) {
    return 515;
  }

  constexpr glacier::Rect pageViewport{.width = 1280, .height = 720};
  dialog.handle({.type = KeyUndo}, pageViewport);
  if (!numbered() || dialog.event() != named || pageTabs->currentIndex() != 0) {
    return 516;
  }

  dialog.handle({.type = KeyRedo}, pageViewport);
  if (!numbered() || dialog.event() != reordered || pageTabs->currentIndex() != 1) {
    return 517;
  }

  dialog.open(named, 20, 20, true);
  if (!pageName->isVisible() || !pageName->isEnabled() || pageName->text() != "West" || !pageTabs->tabText(0).contains("West")) {
    return 503;
  }

  pageTabs->moveTab(0, 1);
  if (pageTabs->tabText(0) != "1  North" || pageTabs->tabText(1) != "2  West" || dialog.event() != reordered || pageName->text() != "West") {
    return 518;
  }

  pageTabs->moveTab(1, 0);
  pageName->setText("East");
  if (dialog.event()["pages"][0]["name"] != "East" || !pageTabs->tabText(0).contains("East")) {
    return 504;
  }

  dialog.setHideDisabledValues(true);
  dialog.open(original, 20, 20);
  if (!checkEventViewport(dialog) || dialog.event() != original) {
    return 520;
  }

  dialog.setLayoutDirection(glacier::LayoutDirection::Auto);
  dialog.open(original, 20, 20);
  if (!dialog.isOpen()) {
    return 1;
  }

  auto frame = [&] {
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  frame();
  auto* tabs = dynamic_cast<glacier::TabWidget*>(dialog.findChild("pages"));
  auto* extras = dynamic_cast<editor::EventPageExtras*>(dialog.findChild("extras"));
  if (!tabs || !extras || tabs->count() != 2 || !tabs->isTabClosable(0)) {
    return 2;
  }

  Database project("", "", "", false, Database::Purpose::CommandFormatting);
  auto& system = project.system.emplace();
  std::vector<std::string> switches(99);
  switches[47] = "Gate";
  switches[98] = "Bridge";
  system.setSwitches(switches);
  system.setVariables({"", "Counter", "Score"});
  auto& actor = project.actors.emplace().actorList().emplace_back();
  actor.setValid(true);
  actor.setId(1);
  actor.setName("Rin");
  auto& item = project.items.emplace().items().emplace_back();
  item.setValid(true);
  item.setId(1);
  item.setName("Potion");
  extras->refreshObjects();
  extras->setGroupedObjects(true);
  actor.setName("Rin (edited)");
  auto& secondActor = project.actors->actorList().emplace_back();
  secondActor.setValid(true);
  secondActor.setId(2);
  secondActor.setName("Mina");
  auto& secondItem = project.items->items().emplace_back();
  secondItem.setValid(true);
  secondItem.setId(2);
  secondItem.setName("Elixir");

  if (!checkPageConditions(renderer, theme, compact)) {
    return 521;
  }

  extras->refreshObjects();
  for (auto [id, name] : {std::pair{"variableId", "Counter"}, {"actorId", "Rin (edited)"}, {"itemId", "Potion"}}) {
    auto* button = dynamic_cast<glacier::PushButton*>(extras->findChild(id));
    if (!button || !button->text().contains(name)) {
      return 31;
    }
  }

  auto* group = dynamic_cast<glacier::HeaderedGroupBox*>(extras->findChild("switch1Valid"));
  if (!group) {
    return 3;
  }

  auto* toggle = firstChild<glacier::CheckBox>(*group);
  auto* value = firstChild<glacier::PushButton>(*group);
  auto* blank = firstChild<glacier::LineEdit>(*group);
  if (!toggle || !value || !blank || value->isVisible() || !blank->isVisible() || !value->text().contains("Gate")) {
    return 4;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  const auto wheelWithTextFocus = [&](auto& editor) {
    renderer.beginFrame(theme);
    editor.render(renderer, theme);
    renderer.endFrame(false);
    glacier::SpinBox* spin = nullptr;
    glacier::ScriptEditor* text = nullptr;
    for (auto* widget : glacier::FocusChain(editor).tabStops()) {
      if (auto* number = dynamic_cast<glacier::SpinBox*>(widget); number && !spin) {
        spin = number;
      }

      if (auto* script = dynamic_cast<glacier::ScriptEditor*>(widget)) {
        text = script;
      }
    }

    if (!spin || !text) {
      return false;
    }

    const auto body = glacier::util::rectCenter(text->geometry());
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      editor.handle({.type = type, .x = body.x, .y = body.y, .button = 1}, viewport);
    }

    if (!text->isFocused()) {
      return false;
    }

    const auto point = glacier::util::rectCenter(spin->geometry());
    editor.handle({.type = MouseMove, .x = point.x, .y = point.y}, viewport);
    editor.handle({.type = MouseWheel, .y = 1}, viewport);
    return text->isFocused();
  };

  if (!checkCommandActions(viewport)) {
    return 522;
  }

  editor::EventCommandDialog message;
  message.open({{"code", 101}, {"parameters", {"Hero", 0, 0, 2}}});
  message.layout(viewport);
  if (!wheelWithTextFocus(message) || message.command()["parameters"][1] != 1) {
    return 210;
  }

  message.open({{"code", 283}, {"parameters", {"Floor", "Wall"}}});
  auto* chooseImage = dynamic_cast<glacier::PushButton*>(message.findChild("chooseImage"));
  if (!chooseImage || !chooseImage->isVisible()) {
    return 224;
  }

  if (!clickCommandButton(message, viewport, "chooseImage")) {
    return 523;
  }

  message.handle({.type = KeyHome}, viewport);
  message.handle({.type = KeyEscape}, viewport);
  if (!message.isOpen() || message.command()["parameters"] != nlohmann::ordered_json::array({"Floor", "Wall"})) {
    return 225;
  }

  if (!clickCommandButton(message, viewport, "chooseImage")) {
    return 523;
  }

  message.handle({.type = KeyHome}, viewport);
  message.handle({.type = KeyEnter}, viewport);
  if (message.command()["parameters"] != nlohmann::ordered_json::array({"", "Wall"})) {
    return 226;
  }

  message.open({{"code", 284}, {"parameters", {"Forest", true, false, 1, 0}}});
  if (!clickCommandButton(message, viewport, "chooseImage")) {
    return 523;
  }

  message.handle({.type = KeyHome}, viewport);
  message.handle({.type = KeyEnter}, viewport);
  if (message.command()["parameters"] != nlohmann::ordered_json::array({"", true, false, 1, 0})) {
    return 227;
  }

  editor::MoveRouteDialog route;
  route.open({{"list", nlohmann::ordered_json::array({{{"code", 41}, {"parameters", {"Hero", 0}}}})}});
  if (!wheelWithTextFocus(route) || route.route()["list"][0]["parameters"][1] != 1) {
    return 211;
  }

  auto* characterButton = dynamic_cast<editor::CheckerboardButton*>(route.findChild("chooseCharacter"));
  if (!characterButton || !characterButton->isVisible()) {
    return 216;
  }

  const auto beforePicker = route.route();
  const auto chooseCharacter = [&] {
    const auto point = glacier::util::rectCenter(characterButton->geometry());
    route.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, viewport);
    route.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, viewport);
  };

  chooseCharacter();
  route.handle({.type = KeyEscape}, viewport);
  if (!route.isOpen() || route.route() != beforePicker) {
    return 217;
  }

  chooseCharacter();
  route.handle({.type = KeyHome}, viewport);
  route.handle({.type = KeyEnter}, viewport);
  if (route.route()["list"][0]["parameters"] != nlohmann::ordered_json::array({"", 0})) {
    return 218;
  }

  auto* steps = dynamic_cast<glacier::ListWidget*>(route.findChild("routeSteps"));
  auto* movements = dynamic_cast<glacier::ListWidget*>(route.findChild("movementCommands"));
  auto* moveDown = dynamic_cast<glacier::PushButton*>(route.findChild("moveDown"));
  if (!steps || !movements || !moveDown || movements->count() != 45 || !steps->cellIcon(0, 0).isScalable()) {
    return 212;
  }

  for (int row = 0; row < movements->count(); ++row) {
    if (!movements->cellIcon(row, 0).isScalable()) {
      return 213;
    }
  }

  const auto firstMove = glacier::util::rectCenter(movements->rowRect(0));
  const auto dragCommand = [&](glacier::Vec2 point, bool cancel) {
    route.handle({.type = MouseDown, .x = firstMove.x, .y = firstMove.y, .button = 1}, viewport);
    route.handle({.type = MouseMove, .x = point.x, .y = point.y, .leftButtonHeld = true}, viewport);
    renderer.beginFrame(theme);
    route.render(renderer, theme);
    renderer.endFrame(false);
    if (cancel) {
      route.handle({.type = KeyEscape}, viewport);
    }

    route.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, viewport);
  };

  const auto originalRoute = route.route();
  const auto routeEnd = glacier::util::rectCenter(steps->rowRect(1));
  dragCommand(routeEnd, true);
  dragCommand({.x = -1, .y = -1}, false);
  dragCommand(firstMove, false);
  if (!route.isOpen() || route.route() != originalRoute) {
    return 253;
  }

  dragCommand(routeEnd, false);
  const auto& appended = route.route();
  if (steps->count() != 3 || appended.at("list").at(0).at("code") != 41 || appended.at("list").at(1).at("code") != 1 || appended.at("list").at(2).at("code") != 0) {
    return 254;
  }

  route.handle({.type = KeyUndo}, viewport);
  if (route.route() != originalRoute) {
    return 255;
  }

  const auto action = steps->rowRect(0);
  dragCommand({.x = routeEnd.x, .y = action.y + (action.height * .25F)}, false);
  if (steps->count() != 3 || route.route().at("list").at(0).at("code") != 1 || route.route().at("list").at(1).at("code") != 41) {
    return 88;
  }

  route.handle({.type = KeyUndo}, viewport);

  route.handle({.type = MouseDown, .x = firstMove.x, .y = firstMove.y, .button = 1, .clicks = 2}, viewport);
  route.handle({.type = MouseUp, .x = firstMove.x, .y = firstMove.y, .button = 1}, viewport);
  if (steps->count() != 3 || steps->cellIcon(0, 0) != movements->cellIcon(0, 0)) {
    return 214;
  }

  moveDown->click();
  if (route.route()["list"][1]["code"] != 1 || steps->cellIcon(1, 0) != movements->cellIcon(0, 0) || steps->cellIcon(0, 0) != movements->cellIcon(40, 0)) {
    return 215;
  }

  const auto movedRoute = route.route();
  route.handle({.type = KeyUndo}, viewport);
  if (route.route()["list"][0]["code"] != 1) {
    return 219;
  }

  route.handle({.type = KeyRedo}, viewport);
  if (route.route() != movedRoute) {
    return 220;
  }

  const auto stepPoint = glacier::util::rectCenter(steps->rowRect(0));
  route.handle({.type = MouseDown, .x = stepPoint.x, .y = stepPoint.y, .button = 1}, viewport);
  route.handle({.type = MouseUp, .x = stepPoint.x, .y = stepPoint.y, .button = 1}, viewport);
  route.handle({.type = KeyEnd, .shift = true}, viewport);
  route.handle({.type = KeyCut}, viewport);
  if (steps->count() != 1 || route.route()["list"][0]["code"] != 0) {
    return 221;
  }

  route.handle({.type = KeyPaste}, viewport);
  if (route.route() != movedRoute) {
    return 222;
  }

  route.handle({.type = KeyEnd}, viewport);
  route.handle({.type = KeyDelete}, viewport);
  if (route.route() != movedRoute) {
    return 223;
  }

  {
    using Json = nlohmann::ordered_json;
    constexpr int pluginCode = 700;
    const Json plugin{{"code", pluginCode}, {"parameters", {"custom"}}};
    const Json mixed{{"list", Json::array({movedRoute.at("list").front(), plugin})}};
    route.open(mixed);
    const auto unchanged = route.route();
    route.handle({.type = KeyEnd, .shift = true}, viewport);
    route.handle({.type = KeyCut}, viewport);
    if (route.route() != unchanged) {
      return 524;
    }

    // A rejected cut must leave the earlier valid clipboard available.
    route.open({{"list", Json::array()}});
    route.handle({.type = KeyPaste}, viewport);
    if (route.route().at("list") != movedRoute.at("list")) {
      return 525;
    }
  }

  editor::MapState map;
  map.document.reset(20, 20, editor::MapDocument::Layer(400));
  for (auto& layer : map.layers) {
    layer.reset(20, 20, editor::MapDocument::Layer(400));
  }

  map.tiles.flags = {0};
  if (!checkTransferOptions()) {
    std::println(stderr, "Transfer Player changed an omitted option");
    return EXIT_FAILURE;
  }

  if (!checkDestinationDrafts()) {
    std::println(stderr, "Set Event Location lost a destination draft");
    return EXIT_FAILURE;
  }

  if (!checkImportedFields()) {
    std::println(stderr, "Imported command fields lost their values or extensions");
    return EXIT_FAILURE;
  }

  if (!checkImportedConditions()) {
    std::println(stderr, "Imported conditional fields did not round-trip");
    return EXIT_FAILURE;
  }

  if (!checkWaitMarkers(map, renderer, theme) || !checkRouteActions(map, renderer, theme, compact) || !checkRouteControls(map) || !checkRouteScroll(map)) {
    return 252;
  }

  route.setContext(&map, {{"id", 1}, {"x", 10}, {"y", 10}}, editor::defaultEventPage());
  auto* preview = dynamic_cast<editor::MovementRoutePreview*>(route.findChild("routePreview"));
  auto* popup = dynamic_cast<glacier::ListWidget*>(route.findChild("placeMovement"));
  if (!preview || !popup || popup->count() != 45) {
    return 229;
  }

  const nlohmann::ordered_json emptyRoute = {{"list", nlohmann::ordered_json::array()}};
  route.open(emptyRoute);
  renderer.beginFrame(theme);
  route.render(renderer, theme);
  renderer.endFrame(false);
  const auto origin = glacier::util::rectCenter(preview->geometry());
  auto routeClick = [&](glacier::Vec2 pos, int button, int clicks) {
    route.handle({.type = MouseDown, .x = pos.x, .y = pos.y, .button = button, .clicks = clicks}, viewport);
    route.handle({.type = MouseUp, .x = pos.x, .y = pos.y, .button = button, .clicks = clicks}, viewport);
  };

  for (int row = 0; row < 45; ++row) {
    route.open(emptyRoute);
    movements->scrollToRow(row);
    routeClick(glacier::util::rectCenter(movements->rowRect(row)), 1, 2);
    const auto expected = route.route();
    if (expected["list"].size() != 2 || expected["list"][0]["code"] != row + 1) {
      return 230;
    }

    route.open(emptyRoute);
    routeClick(origin, 3, 1);
    if (!popup->isVisible()) {
      return 231;
    }

    popup->scrollToRow(row);
    routeClick(glacier::util::rectCenter(popup->rowRect(row)), 1, 1);
    if (popup->isVisible() || route.route() != expected) {
      return 232;
    }

    route.handle({.type = KeyUndo}, viewport);
    if (steps->count() != 1) {
      return 233;
    }
  }

  routeClick(origin, 3, 1);
  route.handle({.type = KeyEscape}, viewport);
  if (!route.isOpen() || popup->isVisible() || steps->count() != 1) {
    return 234;
  }

  const glacier::Vec2 start{origin.x, origin.y + 4.5f};
  const auto dragRoute = [&](bool cancel) {
    route.handle({.type = MouseDown, .x = start.x, .y = start.y, .button = 1}, viewport);
    route.handle({.type = MouseMove, .x = start.x + 144, .y = start.y, .leftButtonHeld = true}, viewport);
    route.handle({.type = MouseMove, .x = start.x + 144, .y = start.y + 96, .leftButtonHeld = true}, viewport);
    if (cancel) {
      route.handle({.type = KeyEscape}, viewport);
    }

    route.handle({.type = MouseUp, .x = start.x + 144, .y = start.y + 96, .button = 1}, viewport);
  };

  dragRoute(true);
  if (!route.isOpen() || steps->count() != 1) {
    return 235;
  }

  dragRoute(false);
  const auto drawn = route.route();
  if (steps->count() != 6) {
    return 236;
  }

  for (int i = 0; i < 6; ++i) {
    if (drawn["list"][i]["code"] != (i < 3 ? 3 : i < 5 ? 1 : 0)) {
      return 237;
    }
  }

  routeClick({start.x + 84, start.y}, 3, 1);
  if (!popup->isVisible()) {
    return 238;
  }

  popup->scrollToRow(14);
  routeClick(glacier::util::rectCenter(popup->rowRect(14)), 1, 1);
  if (steps->count() != 7 || route.route()["list"][2]["code"] != 15 || route.route()["list"][2]["parameters"][0] != 60) {
    return 239;
  }

  route.handle({.type = KeyUndo}, viewport);
  if (route.route() != drawn) {
    return 240;
  }

  route.handle({.type = KeyUndo}, viewport);
  if (steps->count() != 1) {
    return 241;
  }

  route.handle({.type = KeyRedo}, viewport);
  if (route.route() != drawn) {
    return 242;
  }

  auto& clipboard = glacier::ClipboardManager::instance();
  auto* reset = dynamic_cast<glacier::PushButton*>(dialog.findChild("resetPage"));
  auto* name = dynamic_cast<glacier::LineEdit*>(dialog.findChild("name"));
  if (!reset || !name || dialog.findChild("copy") || dialog.findChild("clear")) {
    return 40;
  }

  const std::string initialName(name->text());
  name->setText("Modified name");
  frame();
  if (!dialog.title().ends_with(" *")) {
    return 204;
  }

  name->setText(initialName);
  frame();
  if (dialog.title().ends_with(" *")) {
    return 205;
  }

  auto click = [&](glacier::Rect rect) {
    const auto p = glacier::util::rectCenter(rect);
    for (auto type : {MouseDown, MouseUp}) {
      dialog.handle({.type = type, .x = p.x, .y = p.y, .button = 1}, viewport);
    }
  };

  auto* condition = dynamic_cast<glacier::HeaderedGroupBox*>(extras->findChild("variableId")->parent());
  if (!condition) {
    return 206;
  }

  auto* variable = dynamic_cast<glacier::SpinBox*>(condition->findChild("variableValue"));
  auto* enableVariable = firstChild<glacier::CheckBox>(*condition);
  if (!variable || !enableVariable) {
    return 207;
  }

  auto* comparison = dynamic_cast<glacier::Label*>(condition->findChild("variableComparison"));
  auto* emptyThreshold = dynamic_cast<glacier::LineEdit*>(condition->findChild("thresholdBlank"));
  if (!comparison || comparison->text() != "≥" || !comparison->isVisible() || !emptyThreshold || !emptyThreshold->isVisible() || variable->isVisible()) {
    return 211;
  }

  const auto operatorBounds = comparison->geometry();
  if (operatorBounds.width <= 0 || operatorBounds.right() > emptyThreshold->geometry().x) {
    return 212;
  }

  click(enableVariable->geometry());
  frame();
  if (!comparison->isVisible() || comparison->geometry().x != operatorBounds.x || emptyThreshold->isVisible() || !variable->isVisible() || operatorBounds.right() > variable->geometry().x) {
    return 213;
  }

  const auto editCondition = [&](std::string text, glacier::render::InputEventType finish) {
    click(variable->geometry());
    dialog.handle({.type = KeySelectAll, .control = true}, viewport);
    dialog.handle({.type = TextInput, .text = std::move(text)}, viewport);
    dialog.handle({.type = finish}, viewport);
  };

  editCondition("35", KeyEscape);
  if (!dialog.isOpen() || variable->value() != 0) {
    return 250;
  }

  editCondition("35", KeyEnter);
  if (!dialog.isOpen() || dialog.event()["pages"][0]["conditions"]["variableValue"] != 35) {
    return 251;
  }

  editCondition("0", KeyEnter);
  click(variable->plusButtonRect());
  if (dialog.event()["pages"][0]["conditions"]["variableValue"] != 1) {
    return 247;
  }

  click(variable->minusButtonRect());
  const auto center = glacier::util::rectCenter(variable->geometry());
  dialog.handle({.type = MouseMove, .x = center.x, .y = center.y}, viewport);
  dialog.handle({.type = MouseWheel, .y = 1}, viewport);
  if (dialog.event()["pages"][0]["conditions"]["variableValue"] != 1) {
    return 208;
  }

  dialog.handle({.type = MouseWheel, .y = -1}, viewport);
  click(enableVariable->geometry());
  if (dialog.event() != original) {
    return 209;
  }

  click(tabs->tabRect(0));
  auto send = [&](glacier::render::InputEventType key) {
    dialog.handle({.type = key}, viewport);
  };

  send(KeyCopy);
  if (clipboard.getJson({"application/rpgmv-EventPage"}) != original["pages"][0] || clipboard.getJson({"application/rpgmz-EventPage"}) != original["pages"][0]) {
    return 41;
  }

  click(tabs->tabRect(1));
  send(KeyPaste);
  frame();
  if (!dialog.title().ends_with(" *")) {
    return 201;
  }

  if (tabs->currentIndex() != 2 || dialog.event()["pages"][2] != original["pages"][0]) {
    return 42;
  }

  send(KeyUndo);
  frame();
  if (dialog.title().ends_with(" *")) {
    return 202;
  }

  if (dialog.event() != original || !tabs->isFocused() || tabs->currentIndex() != 1) {
    return 43;
  }

  send(KeyRedo);
  send(KeyCut);
  if (dialog.event() != original || tabs->currentIndex() != 1) {
    return 44;
  }

  send(KeyUndo);
  if (tabs->count() != 3) {
    return 45;
  }

  send(KeyRedo);
  click(name->geometry());
  send(KeyPaste);
  send(KeyDelete);
  if (!name->isFocused() || dialog.event() != original) {
    return 46;
  }

  click(tabs->tabRect(0));
  send(KeyDelete);
  if (dialog.event() != original) {
    return 301;
  }

  send(KeyEnter);
  if (dialog.event()["pages"][0] != editor::defaultEventPage()) {
    return 47;
  }

  send(KeyUndo);
  click(reset->geometry());
  if (dialog.selectReference(1, -1) || dialog.event() != original) {
    return 304;
  }

  send(KeyEscape);
  if (!dialog.isOpen() || dialog.event() != original) {
    return 302;
  }

  click(reset->geometry());
  send(KeyEnter);
  if (dialog.event()["pages"][0] != editor::defaultEventPage()) {
    return 48;
  }

  send(KeyUndo);
  if (dialog.event() != original) {
    return 49;
  }

  const auto target = glacier::util::rectCenter(tabs->tabRect(1));
  dialog.handle({.type = MouseDown, .x = target.x, .y = target.y, .button = 3}, viewport);
  frame();
  send(KeyEscape);
  if (!dialog.isOpen() || tabs->currentIndex() != 1 || !tabs->isFocused()) {
    return 50;
  }

  send(KeyMenu);
  send(KeyUp);
  send(KeyEnter);
  if (dialog.event() != original) {
    return 303;
  }

  send(KeyEnter);
  if (dialog.event()["pages"][1] != editor::defaultEventPage()) {
    return 51;
  }

  send(KeyUndo);
  if (dialog.event() != original) {
    return 52;
  }

  click(tabs->tabRect(0));
  dialog.setHideDisabledValues(false);
  if (!value->isVisible() || value->isEnabled() || blank->isVisible() || dialog.event() != original) {
    return 5;
  }

  dialog.setHideDisabledValues(true);
  click(toggle->geometry());
  if (!value->isVisible() || !value->isEnabled() || !group->isChecked() || blank->isVisible() || !value->text().contains("Gate")) {
    return 6;
  }

  click(value->geometry());
  if (!extras->pickerOpen()) {
    return 32;
  }

  frame();
  dialog.handle({.type = TextInput, .text = "brIDge"}, viewport);
  send(KeyEnter);
  if (extras->pickerOpen() || !value->text().contains("Bridge")) {
    return 33;
  }

  extras->setGroupedObjects(false);
  click(value->geometry());
  frame();
  dialog.handle({.type = TextInput, .text = "0047"}, viewport);
  send(KeyEscape);
  if (!dialog.isOpen() || extras->pickerOpen() || !value->text().contains("Bridge")) {
    return 34;
  }

  frame();
  click(toggle->geometry());
  if (value->isVisible() || !blank->isVisible() || dialog.event()["pages"][0]["conditions"]["switch1Id"] != 98) {
    return 7;
  }

  send(KeyUndo);
  if (!group->isChecked() || !value->text().contains("Bridge")) {
    return 8;
  }

  send(KeyUndo);
  if (!value->text().contains("Gate")) {
    return 9;
  }

  send(KeyRedo);
  if (!value->text().contains("Bridge")) {
    return 10;
  }

  send(KeyUndo);
  send(KeyUndo);
  if (dialog.event() != original || value->isVisible()) {
    return 11;
  }

  frame();
  const auto from = glacier::util::rectCenter(tabs->tabRect(0));
  const auto to = glacier::util::rectCenter(tabs->tabRect(1));
  dialog.handle({.type = MouseDown, .x = from.x, .y = from.y, .button = 1}, viewport);
  dialog.handle({.type = MouseMove, .x = to.x, .y = to.y, .leftButtonHeld = true}, viewport);
  dialog.handle({.type = MouseUp, .x = to.x, .y = to.y, .button = 1}, viewport);
  if (tabs->currentIndex() != 1 || dialog.event()["pages"][1] != original["pages"][0] || dialog.event()["pages"][0] != second) {
    return 12;
  }

  send(KeyUndo);
  if (dialog.event() != original || tabs->currentIndex() != 0) {
    return 13;
  }

  send(KeyRedo);
  if (tabs->currentIndex() != 1 || dialog.event()["pages"][0] != second) {
    return 14;
  }

  click(tabs->tabCloseRect(0));
  if (tabs->count() != 1 || tabs->isTabClosable(0)) {
    return 15;
  }

  tabs->tabCloseRequested.emit(0);
  if (dialog.event()["pages"].size() != 1 || dialog.event()["pages"][0] != original["pages"][0]) {
    return 16;
  }

  click(tabs->addButtonRect());
  if (tabs->count() != 2 || tabs->currentIndex() != 1) {
    return 17;
  }

  send(KeyEscape);
  if (dialog.isOpen()) {
    return 18;
  }

  dialog.open(original, 20, 20);
  send(KeyUndo);
  if (dialog.event() != original) {
    return 19;
  }

  dialog.reject();
  auto command = [](int code, int indent) {
    return nlohmann::ordered_json{{"code", code}, {"indent", indent}, {"parameters", nlohmann::ordered_json::array()}};
  };

  const auto branches = nlohmann::ordered_json::array({command(111, 0), command(121, 1), command(0, 1), command(411, 0), command(122, 1), command(0, 1), command(412, 0), command(0, 0)});
  original["pages"][0]["list"] = branches;
  dialog.open(original, 20, 20);
  frame();
  auto* table = dynamic_cast<editor::CommandView*>(dialog.findChild("commands"));
  if (!table || table->rowCount() != 8) {
    return 20;
  }

  const auto selection = table->selectedRow();
  if (!theme.setStyleSheet("CommandConditionalBranch { color: #e6ab39; }")) {
    return 244;
  }

  frame();
  if (table->selectedRow() != selection || table->rowCount() != 8) {
    return 245;
  }

  theme = glacier::Theme::glacier();
  frame();
  editor::EventCommandDialog commandDialog;

  if (!checkCommandPages(commandDialog, renderer, theme)) {
    return 509;
  }

  const auto* messageButton = dynamic_cast<const glacier::PushButton*>(commandDialog.commandPicker().findChild("command101"));
  if (!messageButton || !messageButton->icon().isScalable() || !table->commandIcon(0).isScalable()) {
    return 96;
  }

  const auto guide = glacier::util::rectCenter(table->rowRect(1));
  const auto axis = glacier::util::rectCenter(table->buttonRect(0)).x;
  dialog.handle({.type = MouseMove, .x = axis, .y = guide.y}, viewport);
  dialog.handle({.type = MouseDown, .x = axis, .y = guide.y, .button = 1, .clicks = 2}, viewport);
  if (table->rowCount() != 6) {
    return 41;
  }

  auto select = [&](int row, bool fold = false, bool shift = false, bool control = false) {
    const auto point = glacier::util::rectCenter(fold ? table->buttonRect(row) : table->rowRect(row));
    for (auto kind : {MouseDown, MouseUp}) {
      dialog.handle({.type = kind, .x = point.x, .y = point.y, .button = 1, .shift = shift, .control = control}, viewport);
    }
  };

  select(0, true);
  select(0, true);
  if (table->rowCount() != 6 || dialog.event() != original) {
    return 21;
  }

  select(1, true);
  if (table->rowCount() != 4) {
    return 22;
  }

  select(0, true);
  select(3, true);
  if (table->rowCount() != 8) {
    return 23;
  }

  if (!testCommandSelection(dialog, *table, viewport)) {
    return 248;
  }

  select(6);
  if (!table->isRowSelected(3) || !table->isRowSelected(6) || table->isRowSelected(2)) {
    return 24;
  }

  select(4, false, false, true);
  if (table->isRowSelected(0)) {
    return 25;
  }

  select(3, false, false, true);
  if (!table->isRowSelected(0) || !table->isRowSelected(6) || table->isRowSelected(7)) {
    return 26;
  }

  select(4);
  select(1, false, true);
  if (table->isRowSelected(4) || !table->isRowSelected(1)) {
    return 65;
  }

  select(0, false, false, true);
  if (!table->isRowSelected(0) || !table->isRowSelected(6) || table->isRowSelected(7)) {
    return 27;
  }

  send(KeyCopy);
  auto copied = branches;
  copied.erase(copied.end() - 1);
  if (clipboard.getJson({"application/rpgmv-EventCommand"}) != copied || clipboard.getJson({"application/rpgmz-EventCommand"}) != copied) {
    return 53;
  }

  click(tabs->tabRect(0));
  send(KeyPaste);
  if (dialog.event() != original) {
    return 54;
  }

  select(0);
  send(KeyCut);
  if (table->rowCount() != 1 || !table->isFocused()) {
    return 55;
  }

  send(KeyPaste);
  if (dialog.event() != original || !table->isFocused()) {
    return 56;
  }

  send(KeyUndo);
  if (table->rowCount() != 1 || !table->isFocused()) {
    return 57;
  }

  send(KeyRedo);
  if (dialog.event() != original || !table->isFocused()) {
    return 58;
  }

  for (int marker : {3, 6}) {
    select(marker);
    send(KeyEnter);
    send(KeyEscape);
    if (dialog.isOpen()) {
      return 66;
    }

    dialog.open(original, 20, 20);
    frame();
  }

  select(0);
  send(KeyDelete);
  if (table->rowCount() != 1 || dialog.event()["pages"][0]["list"][0]["code"] != 0) {
    return 28;
  }

  send(KeyUndo);
  if (dialog.event() != original) {
    return 29;
  }

  // The engine stores shop goods and text lines at the same depth as their
  // header. Moving from an attached row must move the entire command.
  using Json = nlohmann::ordered_json;
  auto* up = dynamic_cast<glacier::PushButton*>(dialog.findChild("cmdUp"));
  const auto* panel = dynamic_cast<const glacier::Viewport*>(dialog.findChild("eventView"));
  if (up == nullptr || panel == nullptr) {
    return 59;
  }

  for (const bool shop : {false, true}) {
    const int header = shop ? 302 : 101;
    const int continuation = shop ? 605 : 401;
    auto list = Json::array({command(112, 0), command(header, 1), command(continuation, 1), command(continuation, 1), command(0, 1), command(413, 0), command(0, 0)});
    list[1]["parameters"] = shop ? Json::array({0, 1, 0, 0, false}) : Json::array({"", 0, 0, 2});
    list[2]["parameters"] = shop ? Json::array({1, 2, 1, 75}) : Json::array({"First line"});
    list[3]["parameters"] = shop ? Json::array({2, 3, 0, 0}) : Json::array({"Second line"});
    list[3]["extension"] = "preserved";
    original["pages"][0]["list"] = list;
    auto moved = original;
    auto& expected = moved["pages"][0]["list"];
    expected = Json::array({list[1], list[2], list[3], list[0], list[4], list[5], list[6]});
    for (int i = 0; i < 3; ++i) {
      expected[i]["indent"] = 0;
    }

    auto restored = expected;
    editor::EventCommandEditor commands(restored);
    if (commands.move(2, 4) != 1 || restored != list) {
      return 64;
    }

    for (int row : {1, 3}) {
      dialog.open(original, 20, 20);
      frame();
      select(row);
      if (table->selectedRow() != 1) {
        return 141;
      }

      send(KeyDown);
      if (table->selectedRow() != 4) {
        return 142;
      }

      send(KeyUp);
      if (table->selectedRow() != 1) {
        return 143;
      }

      if (!panel->geometry().contains(glacier::util::rectCenter(up->geometry()))) {
        return 509;
      }

      click(up->geometry());
      if (dialog.event() != moved) {
        return shop ? 60 : 61;
      }

      send(KeyUndo);
      if (dialog.event() != original) {
        return 62;
      }

      send(KeyRedo);
      if (dialog.event() != moved) {
        return 63;
      }
    }
  }

  const auto* down = dynamic_cast<const glacier::PushButton*>(dialog.findChild("cmdDown"));
  if (down == nullptr) {
    return 551;
  }

  for (const bool reverse : {false, true}) {
    auto event = original;
    auto& rows = event.at("pages").front().at("list");
    rows = Json::array({command(230, 0), command(101, 0), command(401, 0), command(230, 0), command(0, 0)});
    rows.at(0).at("parameters") = {10};
    rows.at(1).at("parameters") = {"", 0, 0, 2};
    rows.at(2).at("parameters") = {"Open the gate."};
    rows.at(3).at("parameters") = {20};
    auto moved = event;
    moved.at("pages").front().at("list") = Json::array({rows.at(1), rows.at(2), rows.at(3), rows.at(0), rows.at(4)});
    dialog.open(event, 20, 20);
    frame();
    if (!reverse) {
      select(1, true);
      if (table->rowCount() != 4) {
        return 556;
      }

      select(1);
      select(2, false, true);
      click(up->geometry());
      if (dialog.event() != moved || table->rowCount() != 4 || !table->isRowSelected(0) || !table->isRowSelected(1) || table->isRowSelected(2)) {
        return 557;
      }

      click(down->geometry());
      if (dialog.event() != event || table->rowCount() != 4) {
        return 558;
      }

      select(1, true);
      if (table->rowCount() != 5) {
        return 559;
      }
    }

    select(reverse ? 3 : 1);
    select(reverse ? 1 : 3, false, true);
    click(up->geometry());
    if (dialog.event() != moved || !table->isRowSelected(0) || !table->isRowSelected(1) || !table->isRowSelected(2) || table->isRowSelected(3)) {
      return 552;
    }

    click(up->geometry());
    click(down->geometry());
    if (dialog.event() != event || !table->isRowSelected(3) || table->isRowSelected(0)) {
      return 553;
    }

    click(down->geometry());
    send(KeyUndo);
    if (dialog.event() != moved) {
      return 554;
    }

    send(KeyUndo);
    if (dialog.event() != event) {
      return 555;
    }
  }

  ore::script::PluginUi plugin;
  if (!plugin.loadScript(R"(
    void buildUi(){
      ui::registerMvCommand("Wind","mvForm","saveMv");
      ui::registerMzCommand("Weather","Wind","mzForm","saveMz");
    }
    void mvForm(){ ui::lineEdit("text",ui::argument("")); }
    void mzForm(){ ui::lineEdit("text",ui::argument("direction")); }
    bool saveMv(){return ui::setArgument("",ui::value("text"));}
    bool saveMz(){return ui::setArgument("direction",ui::value("text")) && ui::value("text")!="invalid";}
  )")) {
    return 70;
  }

  ore::script::PluginUi* form = nullptr;
  dialog.setPluginEditors([&](const Json& item, ore::script::PluginUi& target) {
    const bool found = plugin.openCommandEditor(item, target);
    form = found ? &target : nullptr;
    return found;
  });

  auto plugins = Json::array({command(356, 0), command(357, 0), command(657, 0), command(356, 0), command(0, 0)});
  plugins[0]["parameters"] = {"Wind west"};
  plugins[1]["parameters"] = Json::array({"Weather", "Wind", "Direction", {{"direction", "north"}}});
  plugins[2]["parameters"] = {"Direction = north"};
  plugins[2]["private"] = 17;
  plugins[3]["parameters"] = {"Other foo"};
  original["pages"][0]["list"] = plugins;
  dialog.open(original, 20, 20);
  frame();
  auto edit = [&](int row) {
    select(row);
    send(KeyEnter);
    frame();
  };

  edit(0);
  if (!form || form->view().value("text") != "west") {
    return 71;
  }

  dialog.handle({.type = TextInput, .text = "ward"}, viewport);
  frame();
  const auto* pluginDialog = dynamic_cast<glacier::Dialog*>(form->parentWidget());
  if (!pluginDialog || !pluginDialog->title().ends_with(" *")) {
    return 203;
  }

  if (form->view().value("text") != "westward") {
    return 72;
  }

  send(KeyEscape);
  if (dialog.event() != original || !dialog.isOpen()) {
    return 73;
  }

  edit(0);
  if (!form || form->view().value("text") != "west") {
    return 74;
  }

  auto* standard = dynamic_cast<glacier::PushButton*>(form->parentWidget()->findChild("standardEditor"));
  auto* apply = dynamic_cast<glacier::PushButton*>(form->parentWidget()->findChild("applyCommand"));
  if (!standard || !apply) {
    return 75;
  }

  form->view().setValue("text", "east");
  click(standard->geometry());
  frame();
  send(KeyEscape);
  if (!dialog.isOpen() || dialog.event() != original) {
    return 76;
  }

  edit(2);
  if (!form || form->view().value("text") != "north") {
    return 77;
  }

  form->view().setValue("text", "invalid");
  send(KeyEnter);
  frame();
  if (dialog.event() != original) {
    return 78;
  }

  form->view().setValue("text", "south");
  click(apply->geometry());
  auto expectedPlugin = original;
  auto& changed = expectedPlugin["pages"][0]["list"];
  changed[1]["parameters"][3]["direction"] = "south";
  changed[2]["parameters"][0] = "Direction = south";
  if (dialog.event() != expectedPlugin) {
    return 79;
  }

  send(KeyUndo);
  if (dialog.event() != original) {
    return 80;
  }

  send(KeyRedo);
  if (dialog.event() != expectedPlugin) {
    return 81;
  }

  edit(3);
  send(KeyEscape);
  if (form || !dialog.isOpen() || dialog.event() != expectedPlugin) {
    return 82;
  }

  dialog.setPluginEditors({});
  editor::ObjectPicker picker;
  const editor::ObjectPicker::Objects entries{{1, "first"}, {20, "second"}, {21, "third"}, {41, "last"}};
  picker.open("Test", entries, 20, true);
  // A floating dock can be smaller than the main application window.
  constexpr glacier::Rect dock{.x = 12, .y = 28, .width = 470, .height = 420};
  renderer.beginFrame(theme);
  renderer.pushClipRect(dock);
  picker.render(renderer, theme);
  const auto clip = renderer.currentClipRect();
  const auto bounds = picker.geometry();
  renderer.popClipRect();
  renderer.endFrame(false);
  if (bounds.x != clip.x || bounds.y != clip.y || bounds.width != clip.width || bounds.height != clip.height) {
    return 171;
  }

  auto* groups = dynamic_cast<glacier::TableView*>(picker.findChild("ranges"));
  auto* results = dynamic_cast<glacier::TableView*>(picker.findChild("objects"));
  if (!groups || !results || !groups->isVisible() || groups->rowCount() != 3 || results->rowCount() != 2) {
    return 35;
  }

  picker.handle({.type = KeyDown});
  if (picker.selectedId() != 21 || groups->selectedRow() != 1) {
    return 36;
  }

  picker.handle({.type = KeyUp});
  if (picker.selectedId() != 20 || groups->selectedRow() != 0) {
    return 37;
  }

  picker.open("Test", entries, 41, false);
  if (groups->isVisible() || results->rowCount() != 4) {
    return 38;
  }

  picker.handle({.type = TextInput, .text = "not found"});
  picker.handle({.type = KeyEnter});
  if (!picker.isOpen() || results->rowCount()) {
    return 39;
  }

  return 0;
}
