#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui_internal.h>
#include <imgui_stacklayout.h>

#include <algorithm>

namespace ImGui {
namespace {
ImGuiID stateKey(const ImGuiID id, const char* name) { return ImHashStr(name, 0, id); }

float alongAxis(const ImVec2& size, const BoxLayout::Direction direction) { return direction == BoxLayout::Direction::Horizontal ? size.x : size.y; }
} // namespace

BoxLayout::BoxLayout(const Direction direction, const char* id, const ImVec2& size, const float align)
: m_direction(direction)
, m_id(GetID(id)) {
  if (m_direction == Direction::Horizontal) {
    BeginHorizontal(id, size, align);
  } else {
    BeginVertical(id, size, align);
  }

  // The minimum size includes stretched widgets at the size they were given, the rest of it is what everything else
  // needs. Whatever is left over is shared between stretched widgets and stretches.
  const ImGuiStorage* storage = GetStateStorage();
  const float extent = storage->GetFloat(stateKey(m_id, "extent"));
  const float previousStretchedSize = storage->GetFloat(stateKey(m_id, "stretchedSize"));
  const float fixedSize = alongAxis(GetLayoutMinimumSize(), m_direction) - previousStretchedSize;
  m_freeSpace = std::max(0.f, extent - fixedSize);
  m_previousTotalStretch = storage->GetFloat(stateKey(m_id, "totalStretch"));
}

BoxLayout::~BoxLayout() {
  if (m_direction == Direction::Horizontal) {
    EndHorizontal();
  } else {
    EndVertical();
  }

  ImGuiStorage* storage = GetStateStorage();
  storage->SetFloat(stateKey(m_id, "extent"), alongAxis(GetItemRectSize(), m_direction));
  storage->SetFloat(stateKey(m_id, "stretchedSize"), m_stretchedSize);
  storage->SetFloat(stateKey(m_id, "totalStretch"), m_totalStretch);
}

float BoxLayout::addWidget(const float stretch) {
  if (stretch <= 0.f) {
    return 0.f;
  }

  m_totalStretch += stretch;
  if (m_previousTotalStretch <= 0.f) {
    // Nothing to go on until the layout has been measured once
    return 0.f;
  }

  const float size = std::floor(m_freeSpace * stretch / m_previousTotalStretch);
  m_stretchedSize += size;
  return size;
}

void BoxLayout::addStretch(const float stretch) {
  m_totalStretch += stretch;
  Spring(stretch);
}

void BoxLayout::addSpacing(const float size) { Spring(0.f, size); }

FormLayout::FormLayout(const char* id)
: m_id(GetID(id))
, m_labelWidth(GetStateStorage()->GetFloat(stateKey(m_id, "labelWidth"))) {
  PushID(id);
  BeginGroup();
}

FormLayout::~FormLayout() {
  EndGroup();
  PopID();
  GetStateStorage()->SetFloat(stateKey(m_id, "labelWidth"), m_currentLabelWidth);
}

void FormLayout::addRow(const char* label) {
  const char* labelEnd = FindRenderedTextEnd(label);
  const float labelWidth = CalcTextSize(label, labelEnd).x;
  m_currentLabelWidth = std::max(m_currentLabelWidth, labelWidth);

  // The field column is placed from where the row starts on screen. SameLine() with an offset counts a group's offset
  // from the window and subtracts the window's scroll on top of it, so in a horizontally scrolled window the field
  // ended up over the label.
  const float rowStart = GetCursorScreenPos().x;
  AlignTextToFramePadding();
  TextUnformatted(label, labelEnd);
  SameLine();
  SetCursorScreenPos({rowStart + std::max(m_labelWidth, labelWidth) + GetStyle().ItemSpacing.x, GetCursorScreenPos().y});
  SetNextItemWidth(-FLT_MIN);
}

void FormLayout::addRow() { SetNextItemWidth(-FLT_MIN); }

} // namespace ImGui
