#pragma once

#include "Editor/App/Settings/ISettingsTab.hpp"

#include <string>

namespace ImGui {
class ToolBarManager;
class ToolBar;
} // namespace ImGui

/**
 * The toolbar editor: which buttons each toolbar has, like ImHex's. Every action the editor and its plugins register
 * is listed by category, and can be put on any toolbar by dragging it there or double clicking it. A toolbar's buttons
 * are reordered by dragging them, and removed by dragging them back to the actions or with Remove. Toolbars of the
 * user's own can be made, renamed and deleted, and the editor's own toolbars reset to their default buttons.
 *
 * Changes show on the toolbars straight away, and are saved with where the toolbars are.
 */
class ToolBarSettingsTab final : public ISettingsTab {
public:
  explicit ToolBarSettingsTab(ImGui::ToolBarManager& toolBars)
  : m_toolBars(toolBars) {}

  void draw() override;
  std::string title() const override { return tr("Toolbars"); }
  constexpr std::string_view id() const override { return "settings_tab_toolbars"; }

private:
  void drawActions(ImGui::ToolBar* toolBar);
  void drawToolBarChoice();
  void drawItems(ImGui::ToolBar& toolBar);
  // Puts an action or a separator in the toolbar's buttons at @p index, or at the end
  void insert(ImGui::ToolBar& toolBar, const std::string& item, int index = -1);
  void changed(ImGui::ToolBar& toolBar, std::vector<std::string> items);

  ImGui::ToolBarManager& m_toolBars;
  std::string m_selectedToolBar;
  int m_selectedItem{-1};
  std::string m_search;
  bool m_renaming{false};
  bool m_focusRename{false};
  std::string m_newTitle;
};
