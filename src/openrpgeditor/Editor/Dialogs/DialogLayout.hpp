#pragma once

#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

#include <optional>

/**
 * How every dialog is laid out, modal or not: its contents above a separator and a row of OK, Cancel and Apply buttons,
 * modeled on the MV editor's DialogBox.
 *
 * The contents are drawn between begin() and end() in a vertical layout that fills the dialog, and the buttons are
 * kept at the bottom. Like the MV editor's DialogBoxAddon, widgets can be added to the left of the buttons by drawing
 * them after beginButtonBox(). The window the dialog is in is up to the dialog: ModalDialog puts it in a modal popup,
 * IDialogController in a window of its own.
 */
class DialogLayout {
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
   * The dialog is at least @p columns characters wide and @p rows lines tall, in a window with @p flags.
   */
  DialogLayout(float columns, float rows, ImGuiWindowFlags flags = DefaultFlags);
  // The layouts only exist between begin() and end(), so a copy only takes the dialog's settings
  DialogLayout(const DialogLayout& other);
  DialogLayout& operator=(const DialogLayout& other);

  /**
   * Size of a dialog @p columns characters wide and @p rows lines tall.
   */
  static ImVec2 sizeFor(float columns, float rows);

  [[nodiscard]] ImVec2 size() const { return sizeFor(m_columns, m_rows); }
  [[nodiscard]] ImGuiWindowFlags flags() const { return m_flags; }

  /**
   * Adds an Apply button after OK and Cancel, like the MV editor's dialogs that change something in place. Clicking it
   * doesn't close the dialog.
   */
  void setHasApplyButton(const bool hasApply) { m_hasApply = hasApply; }
  /**
   * Leaves out the Cancel button, for dialogs with nothing to cancel.
   */
  void setHasCancelButton(const bool hasCancel) { m_hasCancel = hasCancel; }
  /**
   * Enables or disables the OK button, for dialogs whose contents can be invalid. Set it before end() each frame.
   */
  void setOkEnabled(const bool enabled) { m_okEnabled = enabled; }
  /**
   * Shows or hides the OK button, for dialogs that can't be closed, like one docked into the main window.
   */
  void setOkVisible(const bool visible) { m_okVisible = visible; }
  /**
   * Enables or disables the Apply button, for dialogs with nothing to apply yet. Set it before end() each frame.
   */
  void setApplyEnabled(const bool enabled) { m_applyEnabled = enabled; }
  /**
   * Has end() return OK as if it was clicked, for contents that confirm the dialog themselves, like a list's double
   * click.
   */
  void accept() { m_accepted = true; }

  /**
   * Centers the next window on the screen when it appears, at the dialog's size and no smaller. It stays centered for
   * the first few frames, while it grows to fit its contents.
   */
  void setNextWindowGeometry();

  /**
   * Begins the contents in the current window, which is the dialog's.
   */
  void begin();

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
   * Adds the buttons and ends the contents, returning the button that was clicked. The window is left to the dialog
   * to end.
   */
  Button end();

private:
  void keepOnScreen();
  // The size of the screen the current window is on: the monitor's work area, or the editor's window it's in
  [[nodiscard]] static ImVec2 screenSize();

  float m_columns;
  float m_rows;
  ImGuiWindowFlags m_flags;
  bool m_hasApply{false};
  bool m_hasCancel{true};
  bool m_okEnabled{true};
  bool m_okVisible{true};
  bool m_applyEnabled{true};
  bool m_accepted{false};
  ImGuiID m_minimumId{0};
  // The dialog's size as worked out in its own window, see setNextWindowGeometry()
  ImVec2 m_size{0.f, 0.f};
  // The screen the dialog was on last frame, see screenSize()
  ImVec2 m_screenSize{0.f, 0.f};
  // The window's size when it was last kept on screen, to only move it back on when it grows
  ImVec2 m_windowSize{0.f, 0.f};
  // Frames left to keep the dialog centered for, while it grows to fit its contents
  int m_centeringFrames{0};
  std::optional<ImGui::VBoxLayout> m_layout;
  std::optional<ImGui::HBoxLayout> m_buttonLayout;
};
