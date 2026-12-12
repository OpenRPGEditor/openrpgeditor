#include "Editor/Database/DBCommonEventsTab.hpp"

#include "Editor/App/Application.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Database/DatabaseEditor.hpp"
#include "Editor/Database/DBWidgets.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/App/Utils.hpp"

#include "Database/CommonEvents.hpp"

#include "imgui.h"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <string>
#include <vector>

bool containsInsensitive(std::string_view pool, std::string_view search) {
  if (search.empty()) {
    return true;
  }

  return !std::ranges::search(pool, search, [](const char a, const char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); }).empty();
}

bool matchesCommonEventFilter(const CommonEvent& commonEvent, std::string_view searchString) {
  if (searchString.empty()) {
    return true;
  }

  const int id = commonEvent.id();
  const std::string idText = std::to_string(id);
  return containsInsensitive(commonEvent.name(), searchString) || containsInsensitive(Database::instance()->commonEventNameAndId(id), searchString) || containsInsensitive(idText, searchString);
}

void DBCommonEventsTab::draw() {
  if (!m_events) {
    return;
  }

  // The pickers come first so what they change shows up in the same frame
  if (picker) {
    if (const auto [closed, confirmed] = picker->draw(); closed) {
      if (confirmed && m_selectedCommonEvent) {
        m_selectedCommonEvent->setSwitchId(picker->selection());
      }
      picker.reset();
    }
  }
  if (preview) {
    if (const auto [closed, confirmed] = preview->draw(); closed) {
      preview.reset();
    }
  }

  if (ImGui::BeginChild("##orpg_commonevents_editor")) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_commonevents_editor_commonevents", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      drawList();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_commonevents_editor_commonevents_commonevent_properties") && m_selectedCommonEvent) {
      drawGeneralSettings();
      GroupBox contentsGroup(trNOOP("Contents"), "##orpg_commonevents_contents", {-FLT_MIN, -FLT_MIN});
      if (contentsGroup.begin()) {
        m_commandEditor.draw();
      }
      contentsGroup.end();
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void DBCommonEventsTab::drawList() {
  // The list is either the events under the category picked in the database editor, or those matching its search
  const bool filteredByCategory = DatabaseEditor::instance()->isFilteredByCategory();
  const std::string& searchString = DatabaseEditor::instance()->filterString();
  if (const std::string filterKey = filteredByCategory ? std::format("header:{}:{}", m_categoryStart, m_categoryEnd) : std::format("search:{}", searchString); filterKey != m_lastListFilterKey) {
    m_lastListFilterKey = filterKey;
    m_eventList.scrollToTop();
  }

  std::vector<int> ids;
  if (filteredByCategory) {
    ids.reserve(std::max(0, m_categoryEnd - m_categoryStart));
    for (int i = std::max(1, m_categoryStart); i < m_categoryEnd && i <= m_events->count(); ++i) {
      if (m_events->events()[i]) {
        ids.push_back(i);
      }
    }
  } else {
    m_categoryStart = 0;
    m_categoryEnd = 0;
    ids.reserve(m_events->count());
    for (int i = 1; i <= m_events->count(); ++i) {
      if (const auto& event = m_events->events()[i]; event && matchesCommonEventFilter(event.value(), searchString)) {
        ids.push_back(i);
      }
    }
  }

  const auto [selected, maximum] = m_eventList.draw(
      ids, m_events->count(), m_selectedCommonEvent ? m_selectedCommonEvent->id() : 0, [](const int id) { return Database::instance()->commonEventNameAndId(id); },
      [this](const int id) {
        // Events whose names use the unicode formatting characters are category headers
        const auto* event = m_events->event(id);
        return event && hasUnicodeFormatting(event->name());
      });
  if (selected) {
    selectCommonEvent(m_events->event(*selected));
  }
  if (maximum) {
    const int id = m_selectedCommonEvent ? m_selectedCommonEvent->id() : 1;
    m_events->resize(*maximum);
    // The selected event may have been removed, the last one takes its place
    m_selectedCommonEvent = nullptr;
    selectCommonEvent(m_events->event(std::min(id, m_events->count())));
  }
}

void DBCommonEventsTab::selectCommonEvent(CommonEvent* commonEvent) {
  if (commonEvent == m_selectedCommonEvent) {
    return;
  }
  m_selectedCommonEvent = commonEvent;
  m_commandEditor.setCommands(commonEvent ? &commonEvent->commands() : nullptr);
}

void DBCommonEventsTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_commonevents_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    // Name, Trigger and Switch side by side like the MV editor, each in a group box titled with what it is
    ImGui::HBoxLayout layout("##orpg_commonevents_general_settings_layout", {ImGui::GetContentRegionAvail().x, 0});
    GroupBox nameGroup(trNOOP("Name"), "##orpg_commonevents_name_group", {layout.addWidget(2.f), 0});
    if (nameGroup.begin()) {
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (std::string name = m_selectedCommonEvent->name(); ImGui::InputText("##orpg_commonevents_editor_commonevents_commonevent_name", &name)) {
        m_selectedCommonEvent->setName(name);
      }
    }
    nameGroup.end();

    GroupBox triggerGroup(trNOOP("Trigger"), "##orpg_commonevents_trigger_group", {layout.addWidget(1.f), 0});
    if (triggerGroup.begin()) {
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (CommonEventTriggerType trigger = m_selectedCommonEvent->trigger(); DBWidgets::EnumCombo("##orpg_commonevents_editor_trigger_combo", trigger)) {
        m_selectedCommonEvent->setTrigger(trigger);
      }
    }
    triggerGroup.end();

    GroupBox switchGroup(trNOOP("Switch"), "##orpg_commonevents_switch_group", {layout.addWidget(1.f), 0});
    if (switchGroup.begin()) {
      // Only events that run automatically wait on a switch
      const bool hasSwitch = m_selectedCommonEvent->trigger() != CommonEventTriggerType::None;
      const std::string text = hasSwitch ? Database::instance()->system->switche(m_selectedCommonEvent->switchId()) : "";
      ImGui::BeginDisabled(!hasSwitch);
      if (ImGui::Button(std::format("{}##commonevent_button", text).c_str(), {-FLT_MIN, 0})) {
        picker.emplace(VariableSwitchPicker::Type::Switch, Database::instance()->system->switches(), m_selectedCommonEvent->switchId());
        picker->setOpen(true);
      }
      ImGui::EndDisabled();
    }
    switchGroup.end();

    layout.addWidget();
    if (ImGui::Button("▶##orpg_commonevents_preview")) {
      preview.emplace(m_selectedCommonEvent->id());
      preview->setOpen(true);
    }
  }
  group.end();
}

std::optional<UndoRecord> DBCommonEventsTab::undoRecord() const {
  if (!m_selectedCommonEvent) {
    return std::nullopt;
  }
  const int id = m_selectedCommonEvent->id();
  return UndoRecord::make<CommonEvent>(std::format("commonEvent:{}", id), trFormat("Common Event {:04}", id), [id] { return Database::instance()->commonEvents->event(id); });
}
