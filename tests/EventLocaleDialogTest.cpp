#include "Editor/Map/EventLocaleDialog.hpp"
#include "Database/EventCode.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Map/EventDefaults.hpp"
#include "Editor/Map/EventDialog.hpp"
#include "Editor/Map/EventExtensions.hpp"
#include "Editor/Map/EventTemplateSave.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <utility>

#include <optional>
#include <string>
#include <string_view>

namespace {
using enum glacier::render::InputEventType;
using glacier::DialogCode;
using glacier::Rect;

void click(auto& dialog, const glacier::Widget& widget, Rect viewport) {
  const auto point = glacier::util::rectCenter(widget.geometry());
  dialog.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, viewport);
  dialog.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, viewport);
}

using Json = nlohmann::ordered_json;

Json command(EventCode code, Json args = Json::array(), int indent = 0) {
  return {{"code", magic_enum::enum_integer(code)}, {"indent", indent}, {"parameters", std::move(args)}};
}

bool checkLocaleKeys() {
  using enum EventCode;
  Json page = Json::array({
      command(Show_Text, {"Actor1", 0, 0, 2, "{}"}),
      command(Next_Text, {"Lead {}", 9}),
      command(Next_Text, {"{}!"}),
      command(Show_Choices, {{"{}?", "Fixed", "{}"}, -1, 0}),
      command(When_Selected, {2, "{}", "extra"}),
      command(Show_Choices, {{"{}"}, -1, 0}, 1),
      command(When_Selected, {0, "{}"}, 1),
      command(End_del_ShowChoices, Json::array(), 1),
      command(When_Selected, {0, "old"}),
      command(When_Selected, {1, "Fixed"}),
      command(End_del_ShowChoices),
      command(Comment, {"{}"}),
      command(Show_Scrolling_Text, {1, false}),
      command(Next_Scrolling_Text, {"{}"}),
      command(Event_Dummy),
  });
  page.at(3).emplace("plugin", true);
  const auto before = page;
  const Json names = {{"Hello", "Hi"}, {"Yes", "Yes!"}, {"No", "No!"}, {"1", "One"}, {"内", "Inside"}, {"{}bad", "Invalid"}};
  editor::EventCommandEditor model(page);
  if (model.localeKeyCount() != 4) {
    return false;
  }

  for (const auto* input : {"0\nYes\nNo", "0\nYes\nNo\n内\nYes", "0\nYes\nNo\n6", "0\nYes\nNo\n-1", "0\nYes\n\n内", "0\nYes\nNo\n2x", "0\nYes\nNo\n{}bad", "0\nYes\nNo\n99999999999999999999999"}) {
    if (model.insertLocaleKeys(input, names).empty() || page != before) {
      return false;
    }
  }

  for (const auto& invalid : {Json(-1), Json(0), Json(4), Json("2")}) {
    page.at(4).at("parameters").at(0) = invalid;
    const auto broken = page;
    if (model.localeKeyCount() || model.insertLocaleKeys("0\n1\nNo\n内", names).empty() || page != broken) {
      return false;
    }
  }

  page = before;
  page.at(2).at("parameters") = nullptr;
  if (model.localeKeyCount()) {
    return false;
  }

  page = before;
  if (model.insertLocaleKeys("0\n1\nNo\n内", Json::object()).empty() || page != before || !model.insertLocaleKeys(" 0\r\n1\r\nNo \n内\n", names).empty()) {
    return false;
  }

  auto expected = before;
  expected.at(1).at("parameters").at(0) = "Lead {Hello}";
  expected.at(2).at("parameters").at(0) = "{Hello}!";
  expected.at(3).at("parameters").at(0) = Json::array({"{1}?", "Fixed", "{No}"});
  expected.at(4).at("parameters").at(1) = "{No}";
  expected.at(5).at("parameters").at(0) = Json::array({"{内}"});
  expected.at(6).at("parameters").at(1) = "{内}";
  expected.at(8).at("parameters").at(1) = "{1}?";
  return page == expected && model.localeKeyCount() == 0 && !model.insertLocaleKeys("", names).empty();
}

bool checkTemplateButtons() {
  constexpr Rect viewport{.width = 820, .height = 720};
  editor::EventTemplateSave dialog;
  const auto* ok = dynamic_cast<glacier::PushButton*>(dialog.findChild("ok"));
  const auto* cancel = dynamic_cast<glacier::PushButton*>(dialog.findChild("cancel"));
  const auto* status = dynamic_cast<glacier::MultiLineLabel*>(dialog.findChild("status"));
  if (ok == nullptr || cancel == nullptr || status == nullptr) {
    return false;
  }

  const auto original = editor::defaultEvent(7, 2, 8);
  int attempts{};
  int destination{-1};
  std::string label;
  Json saved;
  const auto save = [&](int slot, std::string_view name, const Json& event) {
    ++attempts;
    if (attempts == 1) {
      return std::string{"Retry save"};
    }

    destination = slot;
    label = name;
    saved = event;
    return std::string{};
  };

  const auto open = [&] {
    auto draft = original;
    if (!dialog.open({.names = {{0, "New template"}, {5, "Gate"}}, .save = save}, draft, false)) {
      return false;
    }

    draft.at("name") = "Later edit";
    dialog.handle({.type = TextInput, .text = "Gate"}, viewport);
    dialog.handle({.type = KeyEnter}, viewport);
    return dialog.isOpen() && status->text().empty();
  };

  const auto dragAway = [&](const glacier::PushButton& button) {
    const auto point = glacier::util::rectCenter(button.geometry());
    dialog.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, viewport);
    if (!button.isPressed() || !dialog.isOpen() || attempts != 0) {
      return false;
    }

    dialog.handle({.type = MouseMove, .x = 1, .y = 1, .leftButtonHeld = true}, viewport);
    dialog.handle({.type = MouseUp, .x = 1, .y = 1, .button = 1}, viewport);
    return !button.isPressed() && dialog.isOpen() && attempts == 0;
  };

  if (!open() || !dragAway(*ok) || !dragAway(*cancel)) {
    return false;
  }

  click(dialog, *cancel, viewport);
  if (dialog.active() || dialog.result() != DialogCode::Rejected || attempts != 0 || !open()) {
    return false;
  }

  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "Garden gate"}, viewport);
  click(dialog, *ok, viewport);
  if (!dialog.isOpen() || attempts != 1 || status->text() != "Retry save") {
    return false;
  }

  dialog.handle({.type = MouseMove}, viewport);
  click(dialog, *ok, viewport);
  return !dialog.active() && dialog.result() == DialogCode::Accepted && attempts == 2 && destination == 5 && label == "Garden gate" && saved == original;
}

bool checkTemplateSave() {
  constexpr Rect viewport{.width = 1440, .height = 1000};
  auto event = editor::defaultEvent(7, 2, 8);
  event.at("pages").push_back(editor::defaultEventPage());
  event.at("pages").at(1).emplace("plugin", "custom");
  editor::EventDialog dialog;
  int writes{};
  int destination{-1};
  Json saved;
  std::string label;
  const auto save = [&](int slot, std::string_view title, const Json& draft) {
    label = title;
    ++writes;
    destination = slot;
    saved = draft;
    return std::string{};
  };

  dialog.configureExtensions({
      .templates =
          [&] {
            return editor::EventExtensions::TemplateTarget{.names = {{0, "New Event Template 6"}, {2, "Chest"}, {5, "Gate"}}, .save = save};
          },
  });
  dialog.open(event, 20, 20);
  const auto* button = dynamic_cast<glacier::PushButton*>(dialog.findChild("saveEventTemplate"));
  if (button == nullptr || button->isVisible() || button->isEnabled()) {
    return false;
  }

  dialog.open(event, 20, 20, true);
  dialog.handle({.type = MouseMove}, viewport);
  const auto* name = dynamic_cast<glacier::Widget*>(dialog.findChild("name"));
  if (!button->isVisible() || !button->isEnabled() || name == nullptr) {
    return false;
  }

  click(dialog, *name, viewport);
  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "Draft"}, viewport);
  const auto draft = dialog.event();
  if (draft.at("name") != "Draft") {
    return false;
  }

  click(dialog, *button, viewport);
  if (dialog.selectReference(1, -1)) {
    return false;
  }

  dialog.handle({.type = KeyEscape}, viewport);
  if (writes != 0 || !dialog.isOpen() || dialog.event() != draft) {
    return false;
  }

  click(dialog, *button, viewport);
  dialog.handle({.type = TextInput, .text = "Gate"}, viewport);
  dialog.handle({.type = KeyEnter}, viewport);
  if (writes != 0 || !dialog.isOpen()) {
    return false;
  }

  dialog.handle({.type = KeyEnter}, viewport);
  if (writes != 1 || destination != 5 || label != "Gate" || saved != draft || !dialog.isOpen()) {
    return false;
  }

  click(dialog, *button, viewport);
  dialog.handle({.type = KeyEnter}, viewport);
  dialog.handle({.type = KeyEscape}, viewport);
  if (writes != 1 || dialog.event() != draft) {
    return false;
  }

  click(dialog, *button, viewport);
  dialog.handle({.type = KeyEnter}, viewport);
  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "Garden gate"}, viewport);
  dialog.handle({.type = KeyEnter}, viewport);
  if (writes != 2 || destination != 0 || label != "Garden gate" || saved != draft || dialog.event() != draft) {
    return false;
  }

  dialog.handle({.type = KeyUndo}, viewport);
  return dialog.event() == event && saved == draft;
}

bool checkLocaleInsertion() {
  constexpr glacier::Rect viewport{.width = 1440, .height = 1000};
  auto event = editor::defaultEvent(7, 2, 8);
  event.at("pages").at(0).at("list") = Json::array({command(EventCode::Show_Text, {"", 0, 0, 2}), command(EventCode::Next_Text, {"{}!"}), command(EventCode::Event_Dummy)});
  event.at("pages").push_back(editor::defaultEventPage());
  const Json locale = {{"greeting", "Hello"}};
  int reads{};
  editor::EventDialog dialog;
  dialog.configureExtensions({
      .locale =
          [&] {
            ++reads;
            return &locale;
          },
  });
  dialog.open(event, 20, 20);
  const auto* insert = dynamic_cast<glacier::PushButton*>(dialog.findChild("insertLocaleKeys"));
  if (insert == nullptr || insert->isVisible() || insert->isEnabled()) {
    return false;
  }

  dialog.open(event, 20, 20, true);
  if (!insert->isVisible() || !insert->isEnabled()) {
    return false;
  }

  dialog.handle({.type = MouseMove}, viewport);
  click(dialog, *insert, viewport);
  dialog.handle({.type = TextInput, .text = "greeting"}, viewport);
  dialog.handle({.type = KeyEscape}, viewport);
  if (!dialog.isOpen() || reads != 0 || dialog.event() != event) {
    return false;
  }

  dialog.handle({.type = MouseMove}, viewport);
  click(dialog, *insert, viewport);
  dialog.handle({.type = TextInput, .text = "absent"}, viewport);
  if (dialog.selectReference(1, -1)) {
    return false;
  }

  dialog.handle({.type = KeyEnter, .control = true}, viewport);
  if (reads != 1 || dialog.event() != event) {
    return false;
  }

  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "greeting"}, viewport);
  dialog.handle({.type = KeyEnter, .control = true}, viewport);
  auto edited = event;
  edited.at("pages").at(0).at("list").at(1).at("parameters").at(0) = "{greeting}!";
  if (!dialog.isOpen() || reads != 2 || dialog.event() != edited) {
    return false;
  }

  dialog.handle({.type = KeyUndo}, viewport);
  if (dialog.event() != event) {
    return false;
  }

  dialog.handle({.type = KeyRedo}, viewport);
  return dialog.event() == edited && reads == 2;
}

} // namespace

int main() {
  const glacier::Application application("Event locale test");
  if (!checkLocaleKeys()) {
    return 14;
  }

  if (!checkTemplateSave() || !checkTemplateButtons()) {
    return 20;
  }

  if (!checkLocaleInsertion()) {
    return 15;
  }

  constexpr Rect viewport{.width = 820, .height = 720};
  int attempts{};
  const auto insert = [&](std::string_view keys) {
    ++attempts;
    return keys == "one\ntwo" ? std::string{} : std::string{"invalid"};
  };

  editor::EventLocaleDialog dialog;
  if (dialog.open(2, {}) || !dialog.open(2, insert) || dialog.open(2, insert)) {
    return 1;
  }

  const auto* keys = dynamic_cast<glacier::TextEdit*>(dialog.findChild("localeKeys"));
  const auto* status = dynamic_cast<glacier::Label*>(dialog.findChild("localeStatus"));
  const auto* ok = dynamic_cast<glacier::PushButton*>(dialog.findChild("insertKeys"));
  const auto* cancel = dynamic_cast<glacier::PushButton*>(dialog.findChild("cancelKeys"));
  if (keys == nullptr || status == nullptr || ok == nullptr || cancel == nullptr || !keys->isFocused() || keys->wordWrap() || ok->isEnabled()) {
    return 2;
  }

  for (const auto* input : {"one\n   ", "one\n\n", "one\n{two}", "one\ntw}o"}) {
    dialog.handle({.type = KeySelectAll}, viewport);
    dialog.handle({.type = TextInput, .text = input}, viewport);
    if (keys->text() != input || ok->isEnabled() || status->text() != glacier::trFormat("Invalid locale key on line {}.", 2)) {
      return 16;
    }

    dialog.handle({.type = KeyEnter, .control = true}, viewport);
    click(dialog, *ok, viewport);
    click(dialog, *keys, viewport);
    if (attempts != 0 || !dialog.isOpen()) {
      return 17;
    }
  }

  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = " 0 \r\n内\r\n"}, viewport);
  if (!ok->isEnabled()) {
    return 18;
  }

  click(dialog, *cancel, viewport);
  if (dialog.isOpen() || attempts != 0 || dialog.result() != DialogCode::Rejected || !dialog.open(2, insert) || !keys->text().empty() || keys->canUndo()) {
    return 19;
  }

  dialog.handle({.type = TextInput, .text = "one"}, viewport);
  dialog.handle({.type = KeyEnter}, viewport);
  if (ok->isEnabled() || keys->text() != "one\n" || attempts != 0) {
    return 3;
  }

  dialog.handle({.type = TextInput, .text = "bad"}, viewport);
  if (!ok->isEnabled() || status->geometry().bottom() > keys->geometry().y || keys->geometry().bottom() > ok->geometry().y) {
    return 4;
  }

  click(dialog, *ok, viewport);
  if (!dialog.isOpen() || !keys->isFocused() || keys->text() != "one\nbad" || status->text() != "invalid" || attempts != 1) {
    return 5;
  }

  dialog.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  constexpr Rect compact{.x = 7, .y = 11, .width = 450, .height = 320};
  dialog.handle({.type = KeySelectAll}, compact);
  dialog.handle({.type = TextInput, .text = "one\ntwo"}, compact);
  if (keys->text() != "one\ntwo" || ok->geometry().bottom() > compact.bottom() || cancel->geometry().bottom() > compact.bottom() || !ok->isEnabled()) {
    return 6;
  }

  click(dialog, *ok, compact);
  if (dialog.isOpen() || attempts != 2 || dialog.result() != DialogCode::Accepted) {
    return 7;
  }

  if (!dialog.open(0, insert) || !keys->text().empty() || keys->canUndo() || keys->isEnabled() || ok->isEnabled() || !cancel->isFocused()) {
    return 8;
  }

  dialog.handle({.type = MouseMove}, viewport);
  click(dialog, *ok, viewport);
  if (!dialog.isOpen() || attempts != 2) {
    return 9;
  }

  click(dialog, *cancel, viewport);
  if (dialog.isOpen() || dialog.result() != DialogCode::Rejected || attempts != 2) {
    return 10;
  }

  if (!dialog.open(std::nullopt, insert) || keys->isEnabled() || ok->isEnabled() || status->text().empty()) {
    return 11;
  }

  dialog.handle({.type = KeyEscape}, viewport);
  if (dialog.isOpen() || dialog.result() != DialogCode::Rejected || !dialog.open(2, insert)) {
    return 12;
  }

  dialog.handle({.type = TextInput, .text = "one\ntwo"}, viewport);
  dialog.handle({.type = KeyEnter, .control = true}, viewport);
  if (dialog.isOpen() || dialog.result() != DialogCode::Accepted || attempts != 3) {
    return 13;
  }

  return 0;
}
