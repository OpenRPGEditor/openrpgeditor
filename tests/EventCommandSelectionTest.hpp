#pragma once
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/EventDialog.hpp"
#include "glacier/core/Keyboard.hpp"

inline bool testCommandSelection(editor::EventDialog& dialog, editor::CommandView& table, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  const auto before = dialog.event();
  auto click = [&](int row, bool shift, bool control, bool alt, int count = 1) {
    const auto area = table.rowRect(row);
    for (auto type : {MouseDown, MouseUp}) {
      dialog.handle({.type = type, .x = area.x + 135, .y = area.y + 11, .button = 1, .clicks = count, .shift = shift, .control = control, .alt = alt}, viewport);
    }
  };

  auto selected = [&](int first, int last) {
    for (int i = 0; i < table.rowCount(); ++i) {
      if (table.isRowSelected(i) != (i >= first && i <= last)) {
        return false;
      }
    }

    return true;
  };

  const auto target = table.rowRect(1);
  dialog.handle({.type = MouseDown, .x = target.x + 135, .y = target.y + 11, .button = 3}, viewport);
  dialog.handle({.type = KeyEscape}, viewport);
  if (!dialog.isOpen() || table.selectedRow() != 1 || !table.isFocused()) {
    return false;
  }

  dialog.handle({.type = KeyMenu}, viewport);
  dialog.handle({.type = KeyEnter}, viewport);
  dialog.handle({.type = KeyEscape}, viewport);
  if (!dialog.isOpen() || dialog.event() != before) {
    return false;
  }

  click(1, false, false, false);
  dialog.handle({.type = KeyInput, .key = glacier::Key::Insert}, viewport);
  dialog.handle({.type = KeyEscape}, viewport);
  if (!dialog.isOpen() || dialog.event() != before) {
    return false;
  }

  dialog.handle({.type = KeySelectAll, .control = true}, viewport);
  if (!selected(0, 6) || dialog.event() != before) {
    return false;
  }

  click(1, false, false, false);
  click(3, true, false, true);
  if (!selected(0, 3)) {
    return false;
  }

  dialog.handle({.type = KeyDelete}, viewport);
  if (table.rowCount() != 7 || dialog.event() == before) {
    return false;
  }

  dialog.handle({.type = KeyUndo}, viewport);
  if (!selected(0, 3) || dialog.event() != before) {
    return false;
  }

  click(3, true, false, true);
  if (!selected(3, 6)) {
    return false;
  }

  // The second Alt+Shift gesture must not replace the initial anchor.
  click(1, true, false, false);
  if (!selected(1, 1)) {
    return false;
  }

  click(3, false, false, true);
  if (!selected(0, 3)) {
    return false;
  }

  click(3, false, false, true);
  if (!selected(3, 6)) {
    return false;
  }

  click(3, false, true, false);
  if (!selected(0, 6)) {
    return false;
  }

  click(1, false, false, false);
  click(2, true, false, false);
  if (!selected(1, 1)) {
    return false;
  }

  click(4, true, false, false);
  if (!selected(4, 4)) {
    return false;
  }

  click(1, false, false, true, 2);
  click(6, false, false, false);
  return selected(3, 6) && dialog.event() == before;
}
