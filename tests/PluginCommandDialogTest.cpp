#include "Editor/Map/Commands/PluginCommandDialog.hpp"
#include "Database/EventCode.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/Label.hpp"
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace {
namespace render = glacier::render;
using Json = nlohmann::ordered_json;
using ore::script::PluginUi;
constexpr std::string_view COMMANDS = R"(
void buildUi() {
  ui::registerMvCommand("Wind", "openWind", "applyWind");
  ui::registerMzCommand("Weather", "Wind", "openWeather", "applyWeather");
}

void openWind() {
  ui::lineEdit("direction", ui::argument(""));
}

void openWeather() {
  ui::lineEdit("direction", ui::argument("direction"));
}

bool applyWind() {
  const string value = ui::value("direction");
  return ui::setArgument("", value) && value != "invalid";
}

bool applyWeather() {
  const string value = ui::value("direction");
  return ui::setArgument("direction", value) && value != "invalid";
}
)";

Json command(bool mz, const std::string& direction) {
  const auto code = mz ? EventCode::Plugin_Command_del_MZ : EventCode::Plugin_Command_del_MV;
  const auto parameters = mz ? Json::array({"Weather", "Wind", "Wind direction", {{"direction", direction}, {"other", "keep"}}}) : Json::array({"Wind " + direction, "keep"});
  return {{"code", magic_enum::enum_integer(code)}, {"indent", 2}, {"parameters", parameters}};
}

int exercise(render::Renderer& renderer, PluginUi& plugin, bool mz) {
  using enum render::InputEventType;
  const auto original = command(mz, "west");
  const auto theme = glacier::Theme::glacier();
  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  int fallback{};
  PluginUi* form{};
  editor::PluginCommandDialog dialog;
  dialog.standardRequested.connect([&] {
    ++fallback;
  });

  const auto open = [&](const Json& item, PluginUi& panel) {
    if (!plugin.openCommandEditor(item, panel)) {
      return false;
    }

    form = &panel;
    return true;
  };

  const auto frame = [&] {
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  const auto click = [&](const glacier::Widget& widget) {
    const auto point = glacier::util::rectCenter(widget.geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      dialog.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, viewport);
    }

    frame();
  };

  auto unknown = original;
  unknown.at("parameters").at(0) = "Other";
  if (dialog.open(unknown, open) || dialog.isOpen() || !dialog.open(original, open) || form == nullptr) {
    return 1;
  }

  frame();
  const auto part = [&](std::string_view id) {
    return dynamic_cast<const glacier::Widget*>(dialog.findChild(id));
  };

  const auto* body = part("commandContent");
  const auto* footer = part("commandFooter");
  const auto* validation = dynamic_cast<const glacier::Label*>(part("commandValidation"));
  const auto* standard = dynamic_cast<const glacier::PushButton*>(part("standardEditor"));
  const auto* apply = part("applyCommand");
  const auto* cancel = part("cancelCommand");
  const auto* field = form->view().widget("direction");
  if (body == nullptr || footer == nullptr || validation == nullptr || standard == nullptr || apply == nullptr || cancel == nullptr || field == nullptr) {
    return 2;
  }

  if (validation->isVisible() || !field->isFocused() || form->view().value("direction") != "west" || body->geometry() != form->geometry()) {
    return 3;
  }

  for (const auto* target : {apply, cancel, static_cast<const glacier::Widget*>(standard), field}) {
    dialog.handle({.type = KeyTab}, viewport);
    if (!target->isFocused()) {
      return 4;
    }
  }

  for (const auto direction : {glacier::LayoutDirection::LeftToRight, glacier::LayoutDirection::RightToLeft}) {
    dialog.setLayoutDirection(direction);
    frame();
    const auto first = standard->geometry();
    for (const auto* action : {apply, cancel}) {
      const auto bounds = action->geometry();
      if (dialog.isRightToLeft() ? first.x < bounds.right() : first.right() > bounds.x) {
        return 5;
      }
    }
  }

  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "invalid"}, viewport);
  frame();
  if (!dialog.title().ends_with(" *")) {
    return 6;
  }

  click(*apply);
  if (!dialog.isOpen() || !validation->isVisible() || validation->text().empty() || dialog.command() != original || fallback != 0) {
    return 7;
  }

  if (!field->isFocused() || apply->isFocused()) {
    return 15;
  }

  const auto bounds = dialog.geometry();
  frame();
  frame();
  if (dialog.geometry() != bounds || body->geometry() != form->geometry() || body->geometry().bottom() > validation->geometry().y || validation->geometry().bottom() > footer->geometry().y ||
      footer->geometry().bottom() > bounds.bottom()) {
    return 8;
  }

  auto& catalog = glacier::translations();
  const auto pseudo = catalog.pseudoTranslationEnabled();
  const std::string caption(standard->text());
  catalog.setPseudoTranslationEnabled(!pseudo);
  frame();
  const bool translated = standard->text() != caption && validation->isVisible();
  catalog.setPseudoTranslationEnabled(pseudo);
  frame();
  if (!translated) {
    return 9;
  }

  auto discarded = original;
  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "valid"}, viewport);
  if (form->view().value("direction") != "valid" || dialog.command() != original) {
    return 16;
  }

  for (const auto* action : {apply, cancel, static_cast<const glacier::Widget*>(standard)}) {
    const auto point = glacier::util::rectCenter(action->geometry());
    dialog.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, viewport);
    dialog.handle({.type = MouseMove, .x = 1, .y = 1, .leftButtonHeld = true}, viewport);
    dialog.handle({.type = MouseUp, .x = 1, .y = 1, .button = 1}, viewport);
    frame();
    if (!dialog.isOpen() || dialog.command() != original || fallback != 0 || form->view().value("direction") != "valid") {
      return 17;
    }
  }

  click(*cancel);
  if (form->applyCommandEditor(discarded) || discarded != original || dialog.isOpen() || dialog.command() != original || fallback != 0 || !dialog.open(original, open)) {
    return 10;
  }

  frame();
  if (validation->isVisible() || form->view().value("direction") != "west" || dialog.title().ends_with(" *")) {
    return 11;
  }

  dialog.handle({.type = TextInput, .text = "ward"}, viewport);
  click(*standard);
  if (form->applyCommandEditor(discarded) || discarded != original || dialog.isOpen() || dialog.command() != original || fallback != 1 || !dialog.open(original, open)) {
    return 12;
  }

  frame();
  dialog.handle({.type = KeyEscape}, viewport);
  if (dialog.isOpen() || dialog.result() != glacier::DialogCode::Rejected || !dialog.open(original, open)) {
    return 13;
  }

  frame();
  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "north"}, viewport);
  if (mz) {
    click(*apply);
  } else {
    dialog.handle({.type = KeyEnter}, viewport);
  }

  if (dialog.isOpen() || dialog.result() != glacier::DialogCode::Accepted || dialog.command() != command(mz, "north") || fallback != 1) {
    return 14;
  }

  if (!dialog.open(original, open)) {
    return 18;
  }

  frame();
  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "invalid"}, viewport);
  click(*apply);
  dialog.handle({.type = KeySelectAll}, viewport);
  dialog.handle({.type = TextInput, .text = "south"}, viewport);
  dialog.handle({.type = KeyEnter}, viewport);
  if (dialog.isOpen() || dialog.result() != glacier::DialogCode::Accepted || dialog.command() != command(mz, "south") || fallback != 1) {
    return 19;
  }

  return 0;
}
} // namespace

int main() {
  const glacier::Application application("Plugin commands");
  render::Renderer renderer({.vsync = false, .initialWidth = 1024, .initialHeight = 768});
  PluginUi plugin;
  if (!plugin.loadScript(COMMANDS)) {
    return 1;
  }

  glacier::DialogButtonBox::setUserAlignment(glacier::DialogAlignment::Right);
  if (const int status = exercise(renderer, plugin, false); status != 0) {
    return 10 + status;
  }

  if (const int status = exercise(renderer, plugin, true); status != 0) {
    return 30 + status;
  }

  return 0;
}
