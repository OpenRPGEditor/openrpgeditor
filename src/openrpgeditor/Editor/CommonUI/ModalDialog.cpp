#include "Editor/CommonUI/ModalDialog.hpp"

#include <format>

ModalDialog::ModalDialog(const std::string_view id, const float columns, const float rows, const ImGuiWindowFlags flags)
: DialogLayout(columns, rows, flags)
, m_popupId(std::format("###{}", id)) {}

bool ModalDialog::begin(const std::string_view title, bool& open) {
  if (open) {
    ImGui::OpenPopup(m_popupId.c_str());
  }
  setNextWindowGeometry();
  if (!ImGui::BeginPopupModal(std::format("{}{}", title, m_popupId).c_str(), &open, flags())) {
    return false;
  }
  DialogLayout::begin();
  return true;
}

ModalDialog::Button ModalDialog::end() {
  const Button button = DialogLayout::end();
  if (button == Button::Ok || button == Button::Cancel) {
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
  return button;
}
