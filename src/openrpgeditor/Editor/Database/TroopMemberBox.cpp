#include "Editor/Database/TroopMemberBox.hpp"

#include "Database/Database.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <format>
#include <string>

namespace {
std::string memberText(const int troopId, const int member) {
  const std::string name = Database::instance()->troopMemberName(troopId, member);
  return member < 0 ? name : std::format("#{} {}", member + 1, name);
}
} // namespace

TroopMemberBox::TroopMemberBox(const bool includeEntireTroop)
: m_includeEntireTroop(includeEntireTroop)
, m_member(includeEntireTroop ? -1 : 0) {}

bool TroopMemberBox::draw(const float width) {
  ImGui::PushID(this);
  const bool disabled = (ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
  bool changed = false;
  ImGui::SetNextItemWidth(width);
  if (ImGui::BeginCombo("##troop_member_box", disabled ? "" : memberText(m_troopId, m_member).c_str())) {
    for (int i = m_includeEntireTroop ? -1 : 0; i < MaxMembers; ++i) {
      const bool selected = i == m_member;
      if (ImGui::Selectable(memberText(m_troopId, i).c_str(), selected)) {
        changed = i != m_member;
        m_member = i;
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  ImGui::PopID();
  return changed;
}
