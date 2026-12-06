#include "Editor/CommonUI/DialogBox.hpp"

#include "Editor/ImGuiExt/ImGuiUtils.hpp"

#include <imgui_internal.h>
#include <orei18n.hpp>

#include <format>
#include <string>
#include <vector>

DialogBox::DialogBox(const std::string_view id, const float columns, const float rows, const ImGuiWindowFlags flags)
: m_popupId(std::format("###{}", id))
, m_columns(columns)
, m_rows(rows)
, m_flags(flags) {}

ImVec2 DialogBox::sizeFor(const float columns, const float rows) {
  const ImGuiStyle& style = ImGui::GetStyle();
  return {(ImGui::CalcTextSize("#").x * columns) + (style.FramePadding.x * 2), (ImGui::GetFrameHeightWithSpacing() * rows) + (style.FramePadding.y * 2)};
}

bool DialogBox::begin(const std::string_view title, bool& open) {
  if (open) {
    ImGui::OpenPopup(m_popupId.c_str());
  }
  const ImVec2 size = sizeFor(m_columns, m_rows);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
  ImGui::SetNextWindowSize(size, ImGuiCond_Appearing);
  ImGui::SetNextWindowSizeConstraints(size, {FLT_MAX, FLT_MAX});
  if (!ImGui::BeginPopupModal(std::format("{}{}", title, m_popupId).c_str(), &open, m_flags)) {
    return false;
  }
  m_layout.emplace("##dialog_box_layout", ImGui::GetContentRegionAvail(), 0.f);
  return true;
}

ImGui::HBoxLayout& DialogBox::beginButtonBox() {
  // Keeps the buttons at the bottom, unless a widget already stretches to fill the dialog and shouldn't have to share
  // the space with it
  if (!m_layout->hasStretch()) {
    m_layout->addStretch();
  }
  ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, ImGui::GetDPIScaledValue(1.5f));
  return m_buttonLayout.emplace("##dialog_box_buttons_layout", ImVec2{-1, 0}, 0.f);
}

DialogBox::Button DialogBox::end() {
  if (!m_buttonLayout) {
    beginButtonBox();
  }
  m_buttonLayout->addStretch();
  auto button = Button::None;
  std::vector<std::string> buttons{trNOOP("OK"), trNOOP("Cancel")};
  if (m_hasApply) {
    buttons.emplace_back(trNOOP("Apply"));
  }
  if (const auto ret = ImGui::ButtonGroup("##dialog_box_buttons", buttons, false, {}, {!m_okEnabled}); ret == 0) {
    button = Button::Ok;
  } else if (ret == 1) {
    button = Button::Cancel;
  } else if (ret == 2) {
    button = Button::Apply;
  }
  m_buttonLayout.reset();
  m_layout.reset();
  if (button == Button::Ok || button == Button::Cancel) {
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
  return button;
}
