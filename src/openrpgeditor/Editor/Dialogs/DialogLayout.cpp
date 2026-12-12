#include "Editor/Dialogs/DialogLayout.hpp"

#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui_internal.h>
#include <imgui_stacklayout.h>
#include "orei18n.hpp"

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
, m_centeringFrames(other.m_centeringFrames)
, m_size(other.m_size)
, m_screenSize(other.m_screenSize) {}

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
    m_size = other.m_size;
    m_screenSize = other.m_screenSize;
    m_windowSize = {};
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
  // The size the dialog worked out in its own window last frame, as fonts are scaled for the monitor a window is on and
  // the window this is called from can be on another. Before then, the best guess is the one from here.
  // No bigger than the screen it was on last frame, so a dialog asking for more rows than fit, at a large UI scale, keeps
  // its buttons on it. The screen is only known inside the window, until then it's the editor's window.
  const ImVec2 dialogSize = ImMin(m_size.x > 0.f ? m_size : size(), m_screenSize.x > 0.f ? m_screenSize : ImGui::GetMainViewport()->WorkSize);
  // A dialog sized to its contents only knows how big they are a frame after it's drawn them, so it grows after it
  // appears and would grow down from the center. It's kept centered until it has.
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), m_centeringFrames > 0 ? ImGuiCond_Always : ImGuiCond_Appearing, {0.5f, 0.5f});
  ImGui::SetNextWindowSize(dialogSize, ImGuiCond_Appearing);
  ImGui::SetNextWindowSizeConstraints(dialogSize, {FLT_MAX, FLT_MAX});
}

ImVec2 DialogLayout::screenSize() {
  // A dialog in a viewport of its own, outside the editor's window, is as big as that viewport, so it's the monitor's
  // work area that limits it. One in the editor's window is limited by the window.
  const auto* viewport = static_cast<ImGuiViewportP*>(ImGui::GetWindowViewport());
  if (viewport->Window == ImGui::GetCurrentWindow()->RootWindow) {
    const ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    if (viewport->PlatformMonitor >= 0 && viewport->PlatformMonitor < platform.Monitors.Size) {
      return platform.Monitors[viewport->PlatformMonitor].WorkSize;
    }
    return ImGui::GetMainViewport()->WorkSize;
  }
  return viewport->WorkSize;
}

void DialogLayout::begin() {
  // Taken outside the layout, which pushes an ID of its own, so end() stores the size where this reads it
  m_minimumId = ImGui::GetID("##dialog_box_minimum");
  if (ImGui::IsWindowAppearing()) {
    m_centeringFrames = 3;
  } else if (m_centeringFrames > 0) {
    --m_centeringFrames;
  }
  // Whole pixels, so the window's size doesn't change with how a fraction rounds from one frame to the next
  const ImVec2 dialogSize = size();
  m_size = {ImCeil(dialogSize.x), ImCeil(dialogSize.y)};
  m_screenSize = screenSize();
  ImVec2 layoutSize = ImGui::GetContentRegionAvail();
  if ((m_flags & ImGuiWindowFlags_AlwaysAutoResize) && !ImGui::IsWindowDocked()) {
    // An auto-resizing dialog is as big as its layout, so a layout as big as the dialog could never grow past the size
    // the dialog started at and anything below that was cut off, the buttons included. The layout is as big as the
    // dialog was asked to be, or as big as its contents were last frame if they need more.
    const ImGuiStyle& style = ImGui::GetStyle();
    // No bigger than the screen the dialog is on, or the buttons would be laid out past its bottom edge
    const ImVec2 requested = ImMin(m_size, m_screenSize) - style.WindowPadding * 2 - ImVec2{0.f, ImGui::GetCurrentWindow()->TitleBarHeight};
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
  // past the bottom of the screen with its buttons. It's moved back on when it grows, up to the top if it's taller than
  // the screen. It's left alone otherwise, so it can be moved anywhere, other monitors included.
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImVec2 previousSize = m_windowSize;
  m_windowSize = window->Size;
  if (window->DockIsActive || (window->Size.x <= previousSize.x && window->Size.y <= previousSize.y)) {
    return;
  }

  // The monitor the dialog is mostly on, with more than one viewport, or the main window otherwise
  ImVec2 min = ImGui::GetMainViewport()->WorkPos;
  ImVec2 max = min + ImGui::GetMainViewport()->WorkSize;
  if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
    const ImRect rect = window->Rect();
    float largestOverlap = -1.f;
    for (const ImGuiPlatformMonitor& monitor : ImGui::GetPlatformIO().Monitors) {
      ImRect overlap(monitor.WorkPos, monitor.WorkPos + monitor.WorkSize);
      overlap.ClipWithFull(rect);
      if (const float area = overlap.GetArea(); area > largestOverlap) {
        largestOverlap = area;
        min = monitor.WorkPos;
        max = monitor.WorkPos + monitor.WorkSize;
      }
    }
  }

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
  if (m_accepted) {
    m_accepted = false;
    button = Button::Ok;
  }
  m_buttonLayout.reset();

  // What the contents need without their stretches, for sizing the layout next frame
  const ImVec2 minimum = ImGui::GetLayoutMinimumSize();
  ImGuiStorage* storage = ImGui::GetStateStorage();
  storage->SetFloat(m_minimumId, ImCeil(minimum.x));
  storage->SetFloat(m_minimumId + 1, ImCeil(minimum.y));
  m_layout.reset();
  keepOnScreen();
  return button;
}
