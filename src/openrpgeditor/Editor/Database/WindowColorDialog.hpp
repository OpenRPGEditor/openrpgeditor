#pragma once

#include "Editor/Dialogs/IDialogController.hpp"
#include "Editor/Widgets/GameWindowColorPicker.hpp"

#include <array>
#include <tuple>

class System;

/**
 * The System tab's Window Color dialog: the red, green and blue the game's windows are tinted with, each from -255 to
 * 255, with a preview of a window in that color. OK and Apply set the system's window tone.
 */
class WindowColorDialog final : public ITypedDialogController<WindowColorDialog> {
public:
  WindowColorDialog();

  /**
   * Opens the dialog for @p system, starting from its window tone.
   */
  void open(System* system);

  std::tuple<bool, bool> draw() override;

  [[nodiscard]] std::array<int, 3> tone() const { return {m_picker.r(), m_picker.g(), m_picker.b()}; }

private:
  void apply() const;

  System* m_system{};
  GameWindowColorPicker m_picker;
};
