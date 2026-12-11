#pragma once

#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>

#include <optional>
#include <string>
#include <string_view>

/**
 * Modal dialog with its contents above a row of OK and Cancel buttons, modelled on the MV editor's DialogBox.
 *
 * The contents are drawn between begin() and end() in a vertical layout that fills the dialog, and the buttons are
 * kept at the bottom. Like the MV editor's DialogBoxAddon, widgets can be added to the left of the buttons by drawing
 * them after beginButtonBox().
 */
class ModalDialog {
public:
  enum class Button {
    None,
    Ok,
    Cancel,
    // Only shown when the dialog has one, see setHasApplyButton()
    Apply,
  };

  static constexpr ImGuiWindowFlags DefaultFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize;

  /**
   * @p id identifies the dialog's popup. The dialog is at least @p columns characters wide and @p rows lines tall.
   */
  ModalDialog(std::string_view id, float columns, float rows, ImGuiWindowFlags flags = DefaultFlags);

  /**
   * Adds an Apply button after OK and Cancel, like the MV editor's dialogs that change something in place. Clicking it
   * doesn't close the dialog.
   */
  void setHasApplyButton(const bool hasApply) { m_hasApply = hasApply; }

  /**
   * Enables or disables the OK button, for dialogs whose contents can be invalid. Set it before end() each frame.
   */
  void setOkEnabled(const bool enabled) { m_okEnabled = enabled; }

  /**
   * Size of a dialog @p columns characters wide and @p rows lines tall.
   */
  static ImVec2 sizeFor(float columns, float rows);

  /**
   * Opens the dialog while @p open is set and begins it. The contents and end() should only follow if this returns
   * true. Closing the dialog with its title bar button clears @p open.
   */
  bool begin(std::string_view title, bool& open);

  /**
   * Ends the contents and starts the row the buttons are in. Anything drawn after this is added to the row, to the left
   * of the buttons. Calling this is optional, end() starts the row itself otherwise.
   */
  ImGui::HBoxLayout& beginButtonBox();

  /**
   * The layout the contents are in, for adding stretches and spacing between them.
   */
  ImGui::VBoxLayout& layout() { return *m_layout; }

  /**
   * Adds the buttons and ends the dialog, returning the button that was clicked.
   */
  Button end();

private:
  void keepOnScreen();

  std::string m_popupId;
  float m_columns;
  float m_rows;
  ImGuiWindowFlags m_flags;
  bool m_hasApply{false};
  bool m_okEnabled{true};
  ImGuiID m_minimumId{0};
  std::optional<ImGui::VBoxLayout> m_layout;
  std::optional<ImGui::HBoxLayout> m_buttonLayout;
};
