#pragma once

#include "Editor/CommonUI/DialogLayout.hpp"

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>

#include <Utils/Typename.hpp>

/**
 * A dialog that's opened, drawn every frame while it's open, and closed either confirmed or not.
 *
 * Root level dialogs, the ones opened from the main window rather than from another dialog, are constructed with a
 * size and drawn between beginDialog() and endDialog(). They're not modal, so the rest of the editor can be used while
 * they're open, but are laid out the same way as a ModalDialog: their contents above a row of OK, Cancel and Apply
 * buttons, see DialogLayout.
 */
struct IDialogController {
  // A root level dialog's window: it keeps to the size of its contents and can be docked into the main window, but
  // isn't collapsed or remembered
  static constexpr ImGuiWindowFlags RootFlags = DialogLayout::DefaultFlags | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
  // A root level dialog that can't be docked: one for settings, or for making something new, that's only open briefly
  static constexpr ImGuiWindowFlags UndockableRootFlags = RootFlags | ImGuiWindowFlags_NoDocking;

  IDialogController() = delete;
  explicit IDialogController(const std::string_view id)
  : m_dialogId(id) {}
  /**
   * A root level dialog identified by @p id, at least @p columns characters wide and @p rows lines tall.
   */
  IDialogController(const std::string_view id, const float columns, const float rows, const ImGuiWindowFlags flags = RootFlags)
  : m_dialogId(id)
  , m_dialogLayout(std::in_place, columns, rows, flags) {}
  virtual ~IDialogController() = default;
  virtual std::tuple<bool, bool> draw() = 0;
  [[nodiscard]] virtual bool isOpen() const { return m_open; }
  [[nodiscard]] virtual bool isConfirmed() const { return m_confirmed; }
  virtual void setOpen(const bool open) { m_open = open; }
  virtual void accept() {
    m_open = false;
    m_confirmed = false;
  }

protected:
  /**
   * Begins a root level dialog's window while it's open, titled @p title. The contents and endDialog() should only
   * follow if this returns true. Closing the window with its title bar button closes the dialog.
   */
  bool beginDialog(std::string_view title, ImGuiWindowFlags extraFlags = ImGuiWindowFlags_None);

  /**
   * The layout of a root level dialog, for its buttons and for adding the contents.
   */
  DialogLayout& dialogLayout() { return *m_dialogLayout; }

  /**
   * Adds the buttons and ends a root level dialog's window, returning the button that was clicked. OK and Cancel close
   * the dialog, unless it stays open when docked, see setStaysOpenWhenDocked().
   */
  DialogLayout::Button endDialog();

  /**
   * Keeps the dialog open when OK or Cancel is clicked while it's docked into the main window, for dialogs that are
   * kept docked as a panel. OK is hidden while it's docked, as Apply does the same without closing.
   */
  void setStaysOpenWhenDocked(const bool staysOpen) { m_staysOpenWhenDocked = staysOpen; }

  bool m_confirmed{false};
  bool m_open{false};
  std::string m_dialogId;

private:
  std::optional<DialogLayout> m_dialogLayout;
  bool m_staysOpenWhenDocked{false};
  // Whether the dialog was open last frame, to bring it to the front when it opens
  bool m_wasOpen{false};
};

/**
 * A dialog identified by its type, for dialogs there's only one of at a time. Dialogs that can be opened more than once,
 * like the event editor, pass an @p instance that tells them apart.
 */
template <typename T>
struct ITypedDialogController : IDialogController {
  ITypedDialogController()
  : IDialogController(type_name<T>()) {}
  /**
   * A root level dialog, at least @p columns characters wide and @p rows lines tall.
   */
  ITypedDialogController(const float columns, const float rows, const ImGuiWindowFlags flags = RootFlags, const std::string_view instance = {})
  : IDialogController(instance.empty() ? std::string(type_name<T>()) : std::format("{}_{}", type_name<T>(), instance), columns, rows, flags) {}
};
