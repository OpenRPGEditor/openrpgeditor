#include "Editor/Map/MapShiftDialog.hpp"

#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/SpinBox.hpp"

int main() {
  using enum glacier::render::InputEventType;
  const glacier::Rect area{0, 0, 640, 480};
  editor::MapShiftDialog dialog;
  int accepted = 0;
  dialog.accepted.connect([&] {
    ++accepted;
  });

  dialog.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  dialog.open(17, 13);
  dialog.layout(area);
  if (!dialog.isOpen() || dialog.dx() != 0 || dialog.dy() != 0) {
    return 1;
  }

  dialog.handle({.type = KeySelectAll, .control = true}, area);
  dialog.handle({.type = TextInput, .text = "4"}, area);
  dialog.handle({.type = KeyEscape}, area);
  if (!dialog.isOpen() || dialog.dx() != 0 || accepted != 0) {
    return 20;
  }

  dialog.handle({.type = KeyUp}, area);
  dialog.handle({.type = KeyTab}, area);
  dialog.handle({.type = KeyDown}, area);
  if (dialog.dx() != 1 || dialog.dy() != -1) {
    return 2;
  }

  dialog.handle({.type = KeyEnter}, area);
  if (dialog.isOpen() || accepted != 1) {
    return 3;
  }

  dialog.open(2, 1);
  dialog.layout(area);
  if (dialog.dx() != 0 || dialog.dy() != 0) {
    return 4;
  }

  dialog.handle({.type = KeyDown}, area);
  dialog.handle({.type = KeyDown}, area);
  if (dialog.dx() != -1) {
    return 5;
  }

  dialog.handle({.type = KeyEscape}, area);
  if (dialog.isOpen() || accepted != 1) {
    return 6;
  }

  dialog.open(17, 13);
  dialog.layout(area);
  const auto controls = glacier::FocusChain(dialog).tabStops();
  if (controls.size() != 4) {
    return 7;
  }

  const auto* xField = dynamic_cast<glacier::SpinBox*>(controls.at(0));
  const auto* yField = dynamic_cast<glacier::SpinBox*>(controls.at(1));
  if (xField == nullptr || yField == nullptr) {
    return 8;
  }

  auto click = [&](glacier::Rect button) {
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      glacier::render::InputEvent event{.type = type};
      event.x = button.x + button.width * .5f;
      event.y = button.y + button.height * .5f;
      event.button = 1;
      dialog.handle(event, area);
    }
  };

  click(xField->plusButtonRect());
  click(yField->minusButtonRect());
  if (dialog.dx() != 1 || dialog.dy() != -1) {
    return 9;
  }

  click(controls.at(2)->geometry());
  if (accepted != 2 || dialog.isOpen()) {
    return 10;
  }

  const auto* xLabel = dynamic_cast<glacier::Widget*>(dialog.findChild("xLabel"));
  const auto* yLabel = dynamic_cast<glacier::Widget*>(dialog.findChild("yLabel"));
  const auto* footer = dynamic_cast<glacier::Widget*>(dialog.findChild("footer"));

  if (xLabel == nullptr || yLabel == nullptr || footer == nullptr || xField->geometry().right() > yField->geometry().x) {
    return 11;
  }

  dialog.open(17, 13);
  dialog.layout(area);
  dialog.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  dialog.handle({.type = MouseMove}, area);

  if (yField->geometry().right() > xField->geometry().x || xLabel->geometry().x != xField->geometry().x || yLabel->geometry().x != yField->geometry().x ||
      xField->geometry().bottom() > footer->geometry().y || !footer->geometry().contains(glacier::util::rectCenter(controls.at(2)->geometry()))) {
    return 12;
  }

  click(yLabel->geometry());
  dialog.handle({.type = KeyUp}, area);
  click(xField->minusButtonRect());

  if (dialog.dx() != -1 || dialog.dy() != 1) {
    return 13;
  }

  dialog.layout({.x = 35, .y = 25, .width = 214, .height = 164});

  if (xField->geometry().right() > dialog.geometry().right() || yField->geometry().x < dialog.geometry().x || yField->geometry().right() > xField->geometry().x ||
      controls.at(2)->geometry().bottom() > dialog.geometry().bottom()) {
    return 14;
  }

  click(controls.at(3)->geometry());

  if (dialog.isOpen() || accepted != 2) {
    return 15;
  }

  return 0;
}
