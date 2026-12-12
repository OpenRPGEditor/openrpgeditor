#include "Editor/App/Settings/SettingsDialog.hpp"

#include "Editor/App/Application.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/App/Managers/SettingsManager.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include "orei18n.hpp"

SettingsDialog::SettingsDialog()
: ITypedDialogController(72, 21, UndockableRootFlags) {
  dialogLayout().setHasApplyButton(true);
}

std::tuple<bool, bool> SettingsDialog::draw() {
  if (m_uiRefreshRequested) {
    App::APP->requestScaleUpdate();
    m_uiRefreshRequested = false;
    m_wasUIRefreshRequested = true;
  }

  if (!isOpen()) {
    return {!m_open, m_confirmed};
  }
  if (m_tempSettings.empty()) {
    m_tempSettings = SettingsManager::instance().getJson();
    m_confirmed = false;
  }

  if (beginDialog(trNOOP("Settings"))) {
    if (ImGui::BeginTabBar("##settings_tabbar")) {
      for (const auto& tab : m_tabs) {
        const ImGuiTabItemFlags flags = m_showTab == tab->id() ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        if (ImGui::BeginTabItem(std::format("{}###{}", tab->title(), tab->id()).c_str(), nullptr, flags)) {
          ImVec2 tmpSize = {-1, ImGui::GetDPIScaledValue(1.5f)};
          ImGui::ItemSize(tmpSize);
          // Drawn in the dialog itself, which grows to fit a tab's contents. In a child sized to its contents, widgets as wide as
          // the space available could only be as wide as the contents already were, so group boxes and fields shrank.
          ImGui::PushID(tab->id().data(), tab->id().data() + tab->id().size());
          tab->draw();
          ImGui::PopID();
          ImGui::EndTabItem();
        }
      }
      m_showTab.clear();
      ImGui::EndTabBar();
    }

    dialogLayout().setApplyEnabled(m_hasChangedSettings);
    if (const auto button = endDialog(); button == DialogLayout::Button::Ok) {
      m_confirmed = true;
      m_wasUIRefreshRequested = false;
      m_uiRefreshRequested = false;
      m_tempSettings.clear();
      if (m_hasChangedSettings) {
        App::APP->serializeSettings();
        m_hasChangedSettings = false;
      }
    } else if (button == DialogLayout::Button::Apply) {
      // What's applied is what Cancel goes back to from now on
      m_tempSettings = SettingsManager::instance().getJson();
      if (m_wasUIRefreshRequested) {
        App::APP->requestScaleUpdate();
        m_wasUIRefreshRequested = false;
      }
      App::APP->serializeSettings();
      m_hasChangedSettings = false;
    }
  }

  // Cancelled, or closed with the title bar's button
  if (!m_open && !m_confirmed) {
    revert();
  }
  return {!m_open, m_confirmed};
}

void SettingsDialog::revert() {
  if (m_tempSettings.empty()) {
    return;
  }
  SettingsManager::instance().merge(m_tempSettings);
  m_tempSettings.clear();
  m_hasChangedSettings = false;
  if (m_wasUIRefreshRequested) {
    App::APP->requestScaleUpdate();
    m_wasUIRefreshRequested = false;
  }
}

void SettingsDialog::onValueChanged() { m_hasChangedSettings = true; }
void SettingsDialog::onUIRefreshRequested() { m_uiRefreshRequested = true; }
