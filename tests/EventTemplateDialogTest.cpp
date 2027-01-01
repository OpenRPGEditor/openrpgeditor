#include "Editor/Map/EventTemplateDialog.hpp"
#include "Database/Globals.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <string>
#include <string_view>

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

} // namespace

int main() {
  return check(glacier::LayoutDirection::LeftToRight) && check(glacier::LayoutDirection::RightToLeft) ? 0 : 1;
}
