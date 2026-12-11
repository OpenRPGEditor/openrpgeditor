#include "Editor/CommonUI/IDialogController.hpp"

#include <imgui_internal.h>

bool IDialogController::beginDialog(const std::string_view title, const ImGuiWindowFlags extraFlags) {
  const bool opened = m_open && !m_wasOpen;
  m_wasOpen = m_open;
  if (!m_open) {
    return false;
  }
  m_dialogLayout->setNextWindowGeometry();
  if (opened) {
    // Not modal, so it could otherwise open behind the window it was opened from
    ImGui::SetNextWindowFocus();
  }
  if (!ImGui::Begin(std::format("{}###{}", title, m_dialogId).c_str(), &m_open, m_dialogLayout->flags() | extraFlags)) {
    // Hidden, as a tab behind another in a dock
    ImGui::End();
    return false;
  }
  m_dialogLayout->begin();
  return true;
}

DialogLayout::Button IDialogController::endDialog() {
  const bool staysOpen = m_staysOpenWhenDocked && ImGui::IsWindowDocked();
  m_dialogLayout->setOkVisible(!staysOpen);
  const DialogLayout::Button button = m_dialogLayout->end();
  if ((button == DialogLayout::Button::Ok || button == DialogLayout::Button::Cancel) && !staysOpen) {
    m_open = false;
  }
  ImGui::End();
  return button;
}
