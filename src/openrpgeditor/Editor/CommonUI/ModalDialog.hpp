#pragma once

#include "Editor/CommonUI/DialogLayout.hpp"

#include <string>
#include <string_view>

/**
 * Modal dialog with its contents above a row of OK and Cancel buttons, laid out by DialogLayout in a modal popup.
 *
 * Root level dialogs, the ones not opened from another dialog, are not modal and use IDialogController instead, which
 * lays them out the same way in a window of their own.
 */
class ModalDialog : public DialogLayout {
public:
  using Button = DialogLayout::Button;

  /**
   * @p id identifies the dialog's popup. The dialog is at least @p columns characters wide and @p rows lines tall.
   */
  ModalDialog(std::string_view id, float columns, float rows, ImGuiWindowFlags flags = DefaultFlags);

  /**
   * Opens the dialog while @p open is set and begins it. The contents and end() should only follow if this returns
   * true. Closing the dialog with its title bar button clears @p open.
   */
  bool begin(std::string_view title, bool& open);

  /**
   * Adds the buttons and ends the dialog, returning the button that was clicked. OK and Cancel close it.
   */
  Button end();

private:
  std::string m_popupId;
};
