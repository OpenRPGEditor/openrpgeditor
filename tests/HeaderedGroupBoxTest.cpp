#include "Editor/Widgets/HeaderedGroupBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/FocusChain.hpp"

int main() {
  using namespace glacier;
  using enum render::InputEventType;
  editor::HeaderedGroupBox group("Filter");
  group.setGeometry({20, 40, 260, 120});
  auto* nested = group.emplaceChild<Widget>();
  auto* field = nested->emplaceChild<PushButton>("Active");
  auto* disabled = group.emplaceChild<PushButton>("Inactive");
  disabled->setEnabled(false);
  FocusChain focus(group);
  const auto body = group.contentsRect();
  if (group.isCheckable() || !field->isEnabled() || focus.tabStops().size() != 1)
    return 1;
  group.setCheckable(true);
  if (!group.isChecked() || body.pos() != group.contentsRect().pos() || body.size() != group.contentsRect().size())
    return 2;
  auto* toggle = dynamic_cast<CheckBox*>(focus.tabStops().front());
  if (!toggle || toggle->text() != "Filter")
    return 3;
  int clicks = 0;
  group.clicked.connect([&](bool) { ++clicks; });
  int changes = 0;
  group.toggled.connect([&](bool) { ++changes; });
  const auto mouse = [&](render::InputEventType type, float x) { return group.handleEvent({.type = type, .x = x, .y = 50, .button = 1}); };
  if (!mouse(MouseDown, 36) || !mouse(MouseUp, 200) || !group.isChecked() || clicks)
    return 4;
  if (!mouse(MouseDown, 65) || !mouse(MouseUp, 65) || group.isChecked() || field->isEnabled() || !toggle->isEnabled() || clicks != 1 || changes != 1)
    return 5;
  if (focus.tabStops().size() != 1 || !focus.handleEvent({.type = KeySpace}) || !field->isEnabled() || disabled->isEnabled() || clicks != 2)
    return 6;
  if (!focus.handleEvent({.type = KeyTab}) || !field->isFocused())
    return 7;
  group.setChecked(false);
  group.setChecked(false);
  if (field->isFocused() || changes != 3 || clicks != 2 || nested->emplaceChild<PushButton>()->isEnabled())
    return 8;
  group.setEnabled(false);
  if (toggle->isEnabled() || mouse(MouseDown, 36) || focus.handleEvent({.type = KeyTab}))
    return 9;
  group.setEnabled(true);
  if (!focus.handleEvent({.type = KeyTab}) || !group.handleEvent({.type = KeyEnter}) || !group.isChecked())
    return 10;
  group.setTitle("Search");
  group.setChecked(false);
  group.setCheckable(false);
  if (toggle->text() != "Search" || !field->isEnabled() || disabled->isEnabled() || toggle->isFocused())
    return 11;
}
