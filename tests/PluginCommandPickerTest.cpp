#include "Database/EventCode.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Object.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {
using Json = nlohmann::ordered_json;
using ore::script::CommandEngine;
using ore::script::PluginUi;

constexpr auto COMMANDS = R"(
  void buildUi() {
    ui::registerCommand(ui::CommandEngine::MV, "", "Chime", "Play chime", "form", "save");
    ui::registerCommand(ui::CommandEngine::Both, "Weather", "Wind", "Set wind", "form", "save");
    ui::registerCommand(ui::CommandEngine::MZ, "Weather", "Fog", "Add fog", "form", "save");
    ui::registerCommand(ui::CommandEngine::MZ, "Lighting", "Glow", "Set glow", "form", "save");
  }

  void form() {
    ui::label("title", "Wind direction");
    const bool mv = ui::commandEngine() == ui::CommandEngine::MV;
    ui::lineEdit("direction", ui::argument(mv ? "" : "direction"));
  }

  bool save() {
    const string direction = ui::value("direction");
    if (direction == "") {
      return false;
    }

    if (ui::commandEngine() == ui::CommandEngine::MV) {
      return ui::finishCommand("Wind " + direction);
    }

    dictionary values;
    values.set("direction", direction);
    return ui::finishCommand(values);
  }
)";

bool exercise(glacier::render::Renderer& renderer, PluginUi& plugin, bool mz) {
  using enum glacier::render::InputEventType;
  editor::EventCommandDialog dialog;
  const auto theme = glacier::Theme::glacier();
  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{.x = 0, .y = 0, .width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  const auto frame = [&] {
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  const auto click = [&](glacier::Object* item) {
    const auto* control = dynamic_cast<glacier::Widget*>(item);
    if (control == nullptr || !control->isVisible() || !control->isEnabled()) {
      return false;
    }

    const auto rect = control->geometry();
    if (rect.width <= 0 || rect.height <= 0) {
      return false;
    }

    const auto center = glacier::util::rectCenter(rect);
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      dialog.handle({.type = type, .x = center.x, .y = center.y, .button = 1}, viewport);
    }

    frame();
    return true;
  };
  const auto next = [&](glacier::ComboBox* combo) {
    if (!click(combo) || !combo->isPopupVisible()) {
      return false;
    }

    dialog.handle({.type = KeyDown}, viewport);
    dialog.handle({.type = KeyEnter}, viewport);
    frame();
    return !combo->isPopupVisible() && combo->currentIndex() == 1;
  };

  PluginUi* form = nullptr;
  dialog.setMZ(mz);
  dialog.setPluginEditors({
      .open =
          [&](const Json& item, PluginUi& target) {
            const bool opened = plugin.openCommandEditor(item, target);
            form = opened ? &target : nullptr;
            return opened;
          },
      .list =
          [&](CommandEngine engine) {
            return plugin.commandEditors(engine);
          },
  });

  dialog.open(Json::object());
  const auto& picker = dialog.commandPicker();
  dialog.handle({.type = KeyTab, .control = true}, viewport);
  dialog.handle({.type = KeyTab, .control = true}, viewport);
  frame();
  if (!click(picker.findChild(mz ? "command357" : "command356")) || picker.isOpen() || form != nullptr) {
    return false;
  }

  const auto blank = [&](std::string_view name) {
    const auto* field = dynamic_cast<const glacier::ScriptEditor*>(dialog.findChild(name));
    return field != nullptr && field->text().empty() && !field->lineNumbersVisible();
  };

  if (mz ? !blank("field0") || !blank("field1") || !blank("field2") : !blank("parameters")) {
    return false;
  }

  auto* plugins = dynamic_cast<glacier::ComboBox*>(dialog.findChild("registeredPlugin"));
  auto* registered = dynamic_cast<glacier::ComboBox*>(dialog.findChild("registeredCommand"));
  auto* launch = dialog.findChild("openRegistered");
  const auto* group = dynamic_cast<glacier::Widget*>(dialog.findChild("registeredPluginGroup"));
  if (group == nullptr || group->isVisible() != mz || plugins == nullptr || registered == nullptr || (mz && (plugins->items() != std::vector<std::string>{"Lighting", "Weather"} || !next(plugins)))) {
    return false;
  }

  if (registered->items().size() != 2 || !next(registered) || registered->currentText() != "Set wind (Wind)") {
    return false;
  }

  const auto original = dialog.command();
  if (!click(launch) || form == nullptr) {
    return false;
  }

  dialog.handle({.type = TextInput, .text = "south"}, viewport);
  dialog.handle({.type = KeyEscape}, viewport);
  frame();
  if (!dialog.isOpen() || dialog.command() != original || !click(launch) || form == nullptr || !form->view().value("direction").empty()) {
    return false;
  }

  auto* shell = dynamic_cast<glacier::Dialog*>(form->parentWidget());
  auto* input = form->view().widget("direction");
  if (shell == nullptr || input == nullptr || !input->isFocused()) {
    return false;
  }

  const auto part = [shell](std::string_view id) {
    return dynamic_cast<glacier::Widget*>(shell->findChild(id));
  };
  const auto* content = part("commandContent");
  const auto* footer = part("commandFooter");
  const auto* status = dynamic_cast<glacier::Label*>(part("commandValidation"));
  auto* standard = dynamic_cast<glacier::PushButton*>(part("standardEditor"));
  auto* apply = part("applyCommand");
  auto* cancel = part("cancelCommand");
  if (content == nullptr || footer == nullptr || status == nullptr || status->isVisible() || standard == nullptr || apply == nullptr || cancel == nullptr || content->geometry() != form->geometry()) {
    return false;
  }

  for (const auto* target : {apply, cancel, static_cast<glacier::Widget*>(standard), input}) {
    dialog.handle({.type = KeyTab}, viewport);
    if (!target->isFocused()) {
      return false;
    }
  }

  const auto leading = [&] {
    const auto first = standard->geometry();
    const auto separated = [&](const glacier::Widget* button) {
      const auto bounds = button->geometry();
      return shell->isRightToLeft() ? first.x >= bounds.right() : first.right() <= bounds.x;
    };

    return separated(apply) && separated(cancel);
  };
  shell->setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  frame();
  if (!leading()) {
    return false;
  }

  shell->setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  frame();
  if (!leading() || !click(apply) || !dialog.isOpen() || dialog.command() != original || !status->isVisible() || status->text().empty()) {
    return false;
  }

  const auto bounds = shell->geometry();
  if (bounds.bottom() > viewport.bottom() || form->geometry().bottom() > status->geometry().y || status->geometry().bottom() > footer->geometry().y || footer->geometry().bottom() > bounds.bottom()) {
    return false;
  }

  // The old editor kept growing while idle. Validation must add just one row.
  frame();
  frame();
  if (shell->geometry() != bounds || content->geometry() != form->geometry()) {
    return false;
  }

  auto& translations = glacier::translations();
  const bool pseudo = translations.pseudoTranslationEnabled();
  const std::string title(standard->text());
  translations.setPseudoTranslationEnabled(!pseudo);
  frame();
  const bool translated = standard->text() != title && status->isVisible() && leading();
  translations.setPseudoTranslationEnabled(pseudo);
  shell->setLayoutDirection(glacier::LayoutDirection::Auto);
  frame();
  if (!translated || !click(cancel) || !dialog.isOpen() || dialog.command() != original || !click(launch) || form == nullptr || status->isVisible() || !form->view().value("direction").empty()) {
    return false;
  }

  form->view().setValue("direction", "north");
  frame();
  if (!click(apply) || dialog.isOpen() || dialog.result() != glacier::DialogCode::Accepted) {
    return false;
  }

  const auto saved = dialog.command();
  const auto expected = mz ? Json::array({"Weather", "Wind", "Set wind", {{"direction", "north"}}}) : Json::array({"Wind north"});
  if (saved.at("parameters") != expected || saved.at("code") != magic_enum::enum_integer(mz ? EventCode::Plugin_Command_del_MZ : EventCode::Plugin_Command_del_MV)) {
    return false;
  }

  auto list = Json::array({{{"code", 0}, {"indent", 0}, {"parameters", Json::array()}}});
  editor::EventCommandEditor model(list);
  if (model.insert(0, saved) != 0 ||
      (mz && (list.size() != 3 || list.at(1).at("code") != magic_enum::enum_integer(EventCode::Next_PluginMZ_Command) || list.at(1).at("parameters").at(0) != "direction = north"))) {
    return false;
  }

  form = nullptr;
  dialog.open(model.merged(mz ? 1 : 0));
  frame();
  if (form == nullptr || form->view().value("direction") != "north" || !click(form->parentWidget()->findChild("standardEditor")) || !dialog.isOpen() ||
      registered->currentText() != "Set wind (Wind)" || (mz && plugins->currentText() != "Weather")) {
    return false;
  }

  // Reloading the same IDs still changes the owner of this displayed row.
  const auto displayed = dialog.command();
  form = nullptr;
  if (!plugin.loadScript(COMMANDS) || !click(launch) || form != nullptr || !dialog.isOpen() || dialog.command() != displayed) {
    return false;
  }

  if (!click(launch) || form == nullptr || form->view().value("direction") != "north") {
    return false;
  }

  dialog.handle({.type = KeyEscape}, viewport);
  dialog.handle({.type = KeyEscape}, viewport);
  return !dialog.isOpen() && dialog.result() == glacier::DialogCode::Rejected;
}
} // namespace

int main() {
  const glacier::Application application("Plugin commands");
  glacier::render::Renderer renderer({.vsync = false, .initialWidth = 1024, .initialHeight = 768});
  PluginUi plugin;
  if (!plugin.loadScript(COMMANDS)) {
    return 1;
  }

  if (!exercise(renderer, plugin, false)) {
    return 2;
  }

  return exercise(renderer, plugin, true) ? 0 : 3;
}
