#include "Editor/Events/Commands/Groups/LocationGroup.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include "orei18n.hpp"

#include <format>

namespace {
int currentMapId() { return Database::instance()->mapInfos->currentMap()->id(); }
} // namespace

LocationGroup::LocationGroup(const bool needMapSelection, const bool needExchange)
: m_needMapSelection(needMapSelection)
, m_needExchange(needExchange) {}

void LocationGroup::setup(const int type, const int mapId, const int x, const int y) {
  m_type = type;
  switch (static_cast<Type>(type)) {
  case Type::Direct:
    m_mapId = mapId;
    m_x = x;
    m_y = y;
    break;
  case Type::Variable:
    m_mapIdVariableBox.setup(mapId);
    m_xVariableBox.setup(x);
    m_yVariableBox.setup(y);
    break;
  case Type::Exchange:
    m_otherEvent = x;
    break;
  }
}

int LocationGroup::mapId() const {
  switch (static_cast<Type>(m_type)) {
  case Type::Direct:
    return m_mapId;
  case Type::Variable:
    return m_mapIdVariableBox.id();
  case Type::Exchange:
    break;
  }
  return 0;
}

int LocationGroup::x() const {
  switch (static_cast<Type>(m_type)) {
  case Type::Direct:
    return m_x;
  case Type::Variable:
    return m_xVariableBox.id();
  case Type::Exchange:
    break;
  }
  return m_otherEvent;
}

int LocationGroup::y() const {
  switch (static_cast<Type>(m_type)) {
  case Type::Direct:
    return m_y;
  case Type::Variable:
    return m_yVariableBox.id();
  case Type::Exchange:
    break;
  }
  return 0;
}

void LocationGroup::draw() {
  ImGui::PushID(this);
  GroupBox group(trNOOP("Location"), "##location_group", {-1, 0});
  if (group.begin()) {
    ImGui::RadioButton(trNOOP("Direct Designation"), &m_type, static_cast<int>(Type::Direct));
    {
      ImGui::HBoxLayout directLayout("##direct_layout", {-1, 0}, 0);
      ImGui::Dummy({ImGui::GetFrameHeight(), ImGui::GetFrameHeight()});
      ImGui::BeginDisabled(m_type != static_cast<int>(Type::Direct));
      const int mapId = m_needMapSelection ? m_mapId : currentMapId();
      const std::string text = m_type == static_cast<int>(Type::Direct) ? std::format("{} ({},{})", Database::instance()->mapNameOrId(mapId), m_x, m_y) : "";
      if (ImGui::EllipsesButton(std::format("{}##direct", text).c_str(), {-1, 0})) {
        m_tilePicker.emplace(m_needMapSelection && m_mapId > 0 ? m_mapId : currentMapId(), m_needMapSelection);
        m_tilePicker->setSelectedTile({m_x, m_y});
        m_tilePicker->setOpen(true);
      }
      ImGui::EndDisabled();
    }

    ImGui::RadioButton(trNOOP("Designation with variables"), &m_type, static_cast<int>(Type::Variable));
    {
      ImGui::HBoxLayout variablesLayout("##variables_layout", {-1, 0}, 0);
      ImGui::Dummy({ImGui::GetFrameHeight(), ImGui::GetFrameHeight()});
      ImGui::BeginDisabled(m_type != static_cast<int>(Type::Variable));
      {
        ImGui::VBoxLayout variablesInnerLayout("##variables_inner_layout", {-1, 0}, 0);
        if (m_needMapSelection) {
          GroupBox mapIdGroup(trNOOP("Map ID"), "##map_id_group", {-1, 0});
          if (mapIdGroup.begin()) {
            m_mapIdVariableBox.draw();
          }
          mapIdGroup.end();
        }
        GroupBox xGroup(trNOOP("X"), "##x_group", {-1, 0});
        if (xGroup.begin()) {
          m_xVariableBox.draw();
        }
        xGroup.end();
        GroupBox yGroup(trNOOP("Y"), "##y_group", {-1, 0});
        if (yGroup.begin()) {
          m_yVariableBox.draw();
        }
        yGroup.end();
      }
      ImGui::EndDisabled();
    }

    if (m_needExchange) {
      ImGui::RadioButton(trNOOP("Exchange with another event"), &m_type, static_cast<int>(Type::Exchange));
      ImGui::HBoxLayout exchangeLayout("##exchange_layout", {-1, 0}, 0);
      ImGui::Dummy({ImGui::GetFrameHeight(), ImGui::GetFrameHeight()});
      ImGui::BeginDisabled(m_type != static_cast<int>(Type::Exchange));
      ImGui::SetNextItemWidth(-1);
      if (ImGui::BeginCombo("##other_event", m_type == static_cast<int>(Type::Exchange) ? Database::instance()->eventNameOrId(m_otherEvent).c_str() : "")) {
        auto* map = Database::instance()->mapInfos->currentMap()->map();
        for (int i = 0; i < map->events().size(); ++i) {
          if (i > 0 && !map->event(i)) {
            continue;
          }
          if (ImGui::Selectable(Database::instance()->eventNameOrId(i).c_str(), i == m_otherEvent)) {
            m_otherEvent = i;
          }
          if (i == m_otherEvent) {
            ImGui::SetItemDefaultFocus();
          }
        }
        ImGui::EndCombo();
      }
      ImGui::EndDisabled();
    }
  }
  group.end();

  if (m_tilePicker) {
    if (const auto [closed, confirmed] = m_tilePicker->draw(); closed) {
      if (confirmed) {
        if (m_needMapSelection) {
          m_mapId = m_tilePicker->selectedMap();
        }
        m_x = m_tilePicker->selectedTile().x();
        m_y = m_tilePicker->selectedTile().y();
      }
      m_tilePicker.reset();
    }
  }
  ImGui::PopID();
}
