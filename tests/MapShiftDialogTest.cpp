#include "Editor/Map/MapShiftDialog.hpp"

int main() {
  using enum glacier::render::InputEventType;
  const glacier::Rect area{0, 0, 640, 480};
  editor::MapShiftDialog dialog;
  int accepted = 0;
  dialog.accepted.connect([&] {
    ++accepted;
  });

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

  const auto* x = dynamic_cast<glacier::SpinBox*>(controls[0]);
  const auto* y = dynamic_cast<glacier::SpinBox*>(controls[1]);
  if (!x || !y) {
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

  click(x->plusButtonRect());
  click(y->minusButtonRect());
  if (dialog.dx() != 1 || dialog.dy() != -1) {
    return 9;
  }

  click(controls[2]->geometry());
  if (accepted != 2 || dialog.isOpen()) {
    return 10;
  }

  return 0;
}
