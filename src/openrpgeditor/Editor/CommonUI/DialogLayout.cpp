#include "Editor/CommonUI/DialogLayout.hpp"

#include "Editor/ImGuiExt/ImGuiUtils.hpp"

#include <imgui_internal.h>
#include <imgui_stacklayout.h>
#include <orei18n.hpp>

#include <algorithm>
#include <string>
#include <vector>

DialogLayout::DialogLayout(const float columns, const float rows, const ImGuiWindowFlags flags)
: m_columns(columns)
, m_rows(rows)
, m_flags(flags) {}

DialogLayout::DialogLayout(const DialogLayout& other)
: m_columns(other.m_columns)
, m_rows(other.m_rows)
, m_flags(other.m_flags)
, m_hasApply(other.m_hasApply)
, m_hasCancel(other.m_hasCancel)
, m_okEnabled(other.m_okEnabled)
, m_okVisible(other.m_okVisible)
, m_applyEnabled(other.m_applyEnabled)
, m_centeringFrames(other.m_centeringFrames) {}

DialogLayout& DialogLayout::operator=(const DialogLayout& other) {
  if (this != &other) {
    m_columns = other.m_columns;
    m_rows = other.m_rows;
    m_flags = other.m_flags;
    m_hasApply = other.m_hasApply;
    m_hasCancel = other.m_hasCancel;
    m_okEnabled = other.m_okEnabled;
    m_okVisible = other.m_okVisible;
    m_applyEnabled = other.m_applyEnabled;
    m_centeringFrames = other.m_centeringFrames;
    m_minimumId = 0;
    m_layout.reset();
    m_buttonLayout.reset();
  }
  return *this;
}

ImVec2 DialogLayout::sizeFor(const float columns, const float rows) {
  const ImGuiStyle& style = ImGui::GetStyle();
  return {(ImGui::CalcTextSize("#").x * columns) + (style.FramePadding.x * 2), (ImGui::GetFrameHeightWithSpacing() * rows) + (style.FramePadding.y * 2)};
}

void DialogLayout::setNextWindowGeometry() {
  const ImVec2 dialogSize = size();
  // A dialog sized to its contents only knows how big they are a frame after it's drawn them, so it grows after it
  // appears and would grow down from the center. It's kept centered until it has.
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), m_centeringFrames > 0 ? ImGuiCond_Always : ImGuiCond_Appearing, {0.5f, 0.5f});
  ImGui::SetNextWindowSize(dialogSize, ImGuiCond_Appearing);
  ImGui::SetNextWindowSizeConstraints(dialogSize, {FLT_MAX, FLT_MAX});
}

void DialogLayout::begin() {
  // Taken outside the layout, which pushes an ID of its own, so end() stores the size where this reads it
  m_minimumId = ImGui::GetID("##dialog_box_minimum");
  if (ImGui::IsWindowAppearing()) {
    m_centeringFrames = 3;
  } else if (m_centeringFrames > 0) {
    --m_centeringFrames;
  }
  ImVec2 layoutSize = ImGui::GetContentRegionAvail();
  if ((m_flags & ImGuiWindowFlags_AlwaysAutoResize) && !ImGui::IsWindowDocked()) {
    // An auto-resizing dialog is as big as its layout, so a layout as big as the dialog could never grow past the size
    // the dialog started at and anything below that was cut off, the buttons included. The layout is as big as the
    // dialog was asked to be, or as big as its contents were last frame if they need more.
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec2 requested = size() - style.WindowPadding * 2 - ImVec2{0.f, ImGui::GetFrameHeight()};
    const ImGuiStorage* storage = ImGui::GetStateStorage();
    layoutSize = ImMax(requested, ImVec2{storage->GetFloat(m_minimumId), storage->GetFloat(m_minimumId + 1)});
  }
  m_layout.emplace("##dialog_box_layout", layoutSize, 0.f);
}

ImGui::HBoxLayout& DialogLayout::beginButtonBox() {
  // Keeps the buttons at the bottom, unless a widget already stretches to fill the dialog and shouldn't have to share
  // the space with it
  if (!m_layout->hasStretch()) {
    m_layout->addStretch();
  }
  ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, ImGui::GetDPIScaledValue(1.5f));
  return m_buttonLayout.emplace("##dialog_box_buttons_layout", ImVec2{-1, 0}, 0.f);
}

void DialogLayout::keepOnScreen() {
  // A dialog is centered when it opens, but one that grows to fit its contents grows down from there and could end up
  // past the bottom of the screen with its buttons. It's moved back on, up to the top if it's taller than the screen.
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->DockIsActive) {
    return;
  }
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  const ImVec2 min = viewport->WorkPos;
  const ImVec2 max = viewport->WorkPos + viewport->WorkSize;
  ImVec2 pos = window->Pos;
  pos.x = std::max(min.x, std::min(pos.x, max.x - window->Size.x));
  pos.y = std::max(min.y, std::min(pos.y, max.y - window->Size.y));
  if (pos.x != window->Pos.x || pos.y != window->Pos.y) {
    ImGui::SetWindowPos(window, pos);
  }
}

DialogLayout::Button DialogLayout::end() {
  if (!m_buttonLayout) {
    beginButtonBox();
  }
  m_buttonLayout->addStretch();

  // OK, Cancel and Apply, in the MV editor's order, with the ones the dialog doesn't have left out
  std::vector<std::string> labels{trNOOP("OK")};
  std::vector<Button> buttons{Button::Ok};
  std::vector<bool> disabled{!m_okEnabled};
  std::vector<bool> visible{m_okVisible};
  if (m_hasCancel) {
    labels.emplace_back(trNOOP("Cancel"));
    buttons.push_back(Button::Cancel);
    disabled.push_back(false);
    visible.push_back(true);
  }
  if (m_hasApply) {
    labels.emplace_back(trNOOP("Apply"));
    buttons.push_back(Button::Apply);
    disabled.push_back(!m_applyEnabled);
    visible.push_back(true);
  }
  auto button = Button::None;
  if (const auto ret = ImGui::ButtonGroup("##dialog_box_buttons", labels, false, {}, disabled, visible); ret >= 0 && ret < static_cast<int>(buttons.size())) {
    button = buttons[ret];
  }
  m_buttonLayout.reset();

  // What the contents need without their stretches, for sizing the layout next frame
  const ImVec2 minimum = ImGui::GetLayoutMinimumSize();
  ImGuiStorage* storage = ImGui::GetStateStorage();
  storage->SetFloat(m_minimumId, minimum.x);
  storage->SetFloat(m_minimumId + 1, minimum.y);
  m_layout.reset();
  keepOnScreen();
  return button;
}
