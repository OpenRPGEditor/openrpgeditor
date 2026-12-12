#pragma once
#include "Editor/Dialogs/IDialogController.hpp"
#include "Editor/App/Settings/ISettingsTab.hpp"

#include <memory>
#include <nlohmann/json.hpp>
#include <vector>

class SettingsDialog final : public ITypedDialogController<SettingsDialog> {
public:
  SettingsDialog();

  std::tuple<bool, bool> draw() override;

  void addTab(ISettingsTab* settingsTab) {
    if (!settingsTab) {
      return;
    }
    m_tabs.emplace_back(settingsTab);
    m_tabs.back()->onValueChanged.connect<&SettingsDialog::onValueChanged>(this);
    m_tabs.back()->onUIRefreshRequested.connect<&SettingsDialog::onUIRefreshRequested>(this);
  }

  // Opens the dialog on the tab with this ID
  void showTab(std::string_view id) {
    m_showTab = id;
    setOpen(true);
  }

private:
  void onValueChanged();
  void onUIRefreshRequested();
  // Puts back the settings the dialog was opened with
  void revert();
  nlohmann::ordered_json m_tempSettings;
  std::vector<std::unique_ptr<ISettingsTab>> m_tabs;
  std::string m_showTab;
  bool m_hasChangedSettings{false};
  bool m_uiRefreshRequested{false};
  bool m_wasUIRefreshRequested{false};
};
