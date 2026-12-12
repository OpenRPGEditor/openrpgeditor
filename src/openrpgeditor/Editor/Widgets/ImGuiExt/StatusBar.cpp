#include "Editor/Widgets/ImGuiExt/StatusBar.hpp"

#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <ranges>

namespace ImGui {

StatusBar::StatusBar(const char* id)
: m_id(id) {}

void StatusBar::showMessage(std::string message, const float timeout) {
  m_message = std::move(message);
  m_messageExpires = timeout > 0.f ? GetTime() + timeout : -1.0;
}

void StatusBar::clearMessage() {
  m_message.clear();
  m_messageExpires = -1.0;
}

void StatusBar::addWidget(const char* id, std::function<void(float width)> draw, const float stretch, std::function<bool()> visible) {
  // Normal widgets go before the permanent ones, which keeps them in the order they're drawn in
  const auto it = std::ranges::find_if(m_widgets, &Widget::permanent);
  m_widgets.insert(it, {.id = id, .draw = std::move(draw), .stretch = stretch, .visible = std::move(visible)});
}

void StatusBar::addPermanentWidget(const char* id, std::function<void(float width)> draw, std::function<bool()> visible) {
  m_widgets.push_back({.id = id, .draw = std::move(draw), .permanent = true, .visible = std::move(visible)});
}

void StatusBar::removeWidget(const std::string_view id) {
  std::erase_if(m_widgets, [id](const Widget& widget) { return widget.id == id; });
}

void StatusBar::draw() {
  if (!m_visible) {
    return;
  }
  if (m_messageExpires >= 0.0 && GetTime() >= m_messageExpires) {
    clearMessage();
  }

  const ImGuiStyle& style = GetStyle();
  const float height = GetFrameHeight() + style.WindowPadding.y;
  PushStyleVar(ImGuiStyleVar_WindowPadding, {style.WindowPadding.x, style.WindowPadding.y * .5f});
  const bool open = BeginViewportSideBar(("##statusbar_" + m_id).c_str(), GetMainViewport(), ImGuiDir_Down, height,
                                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
  PopStyleVar();
  if (open) {
    // Separate the status bar from what's above it
    const ImGuiWindow* window = GetCurrentWindow();
    window->DrawList->AddLine(window->Pos, {window->Pos.x + window->Size.x, window->Pos.y}, GetColorU32(ImGuiCol_Separator));

    HBoxLayout layout(("##statusbar_layout_" + m_id).c_str(), GetContentRegionAvail(), .5f);
    bool stretched = false;
    if (!m_message.empty()) {
      layout.addWidget();
      AlignTextToFramePadding();
      TextUnformatted(m_message.c_str());
    } else {
      for (const auto& widget : m_widgets | std::views::filter([](const Widget& w) { return !w.permanent && w.isVisible(); })) {
        PushID(widget.id.c_str());
        const float width = layout.addWidget(widget.stretch);
        stretched |= widget.stretch > 0.f;
        widget.draw(width);
        PopID();
      }
    }
    if (!stretched) {
      layout.addStretch();
    }
    bool first = true;
    for (const auto& widget : m_widgets | std::views::filter([](const Widget& w) { return w.permanent && w.isVisible(); })) {
      if (!first) {
        layout.addWidget();
        SeparatorEx(ImGuiSeparatorFlags_Vertical);
      }
      first = false;
      PushID(widget.id.c_str());
      widget.draw(layout.addWidget());
      PopID();
    }
  }
  End();
}

} // namespace ImGui
