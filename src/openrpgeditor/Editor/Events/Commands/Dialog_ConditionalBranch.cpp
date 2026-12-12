#include "Editor/Events/Commands/Dialog_ConditionalBranch.hpp"

#include "Database/Database.hpp"
#include "Editor/App/Utils.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <format>

namespace {
// The tabs, in order, and which conditions are on each
enum Tab { DataTab, ActorTab, EntityTab, MiscTab };

Tab tabOf(const ConditionType type) {
  switch (type) {
  case ConditionType::Actor:
    return ActorTab;
  case ConditionType::Enemy:
  case ConditionType::Character:
  case ConditionType::Vehicle:
    return EntityTab;
  case ConditionType::Gold:
  case ConditionType::Item:
  case ConditionType::Weapon:
  case ConditionType::Armor:
  case ConditionType::Button:
  case ConditionType::Script:
    return MiscTab;
  default:
    return DataTab;
  }
}

constexpr int TabRows = 9;
constexpr int ScriptLines = 8;
constexpr int MaxConstant = 99999999;

void radio(const char* label, int& value, const ConditionType type) { ImGui::RadioButton(label, &value, static_cast<int>(type)); }
bool is(const int value, const ConditionType type) { return value == static_cast<int>(type); }
} // namespace

Dialog_ConditionalBranch::Dialog_ConditionalBranch(const std::string& name, const std::shared_ptr<ConditionalBranchCommand>& cmd, const int troopId)
: EventCommandDialog(name, cmd, "ConditionalBranch", 58, 18)
, m_troopId(troopId) {
  m_enemyBox.setTroopId(m_troopId);
  m_actorBox.setup(1);
  m_actorClassBox.setup(1);
  m_actorSkillBox.setup(1);
  m_actorWeaponBox.setup(1);
  m_actorArmorBox.setup(1);
  m_actorStateBox.setup(1);
  m_enemyStateBox.setup(1);
  m_itemBox.setup(1);
  m_weaponBox.setup(1);
  m_armorBox.setup(1);

  switch (m_command->type) {
  case ConditionType::Switch:
    m_switchId = m_command->globalSwitch.switchIdx;
    m_switchValue = static_cast<int>(m_command->globalSwitch.checkIfOn);
    break;
  case ConditionType::Variable:
    m_variableId = m_command->variable.id;
    m_variableSubSource = static_cast<int>(m_command->variable.source);
    m_variableValue = static_cast<int>(m_command->variable.comparison);
    if (m_command->variable.source == VariableComparisonSource::Constant) {
      m_subConstant = m_command->variable.constant;
    } else {
      m_subVariableId = m_command->variable.otherId;
    }
    break;
  case ConditionType::Self_Switch:
    m_selfSw = m_command->selfSw;
    m_selfSwValue = static_cast<int>(m_command->selfSwitch.checkIfOn);
    break;
  case ConditionType::Timer:
    m_timerMin = m_command->timer.sec / 60;
    m_timerSec = m_command->timer.sec % 60;
    m_timerOperation = static_cast<int>(m_command->timer.comparison);
    break;
  case ConditionType::Actor:
    m_actorBox.setup(m_command->actor.id);
    m_actorSubSelection = static_cast<int>(m_command->actor.type);
    switch (m_command->actor.type) {
    case ActorConditionType::Name:
      m_actorSelectionNameInput = m_command->name;
      break;
    case ActorConditionType::Class:
      m_actorClassBox.setup(m_command->actor.checkId);
      break;
    case ActorConditionType::Skill:
      m_actorSkillBox.setup(m_command->actor.checkId);
      break;
    case ActorConditionType::Weapon:
      m_actorWeaponBox.setup(m_command->actor.checkId);
      break;
    case ActorConditionType::Armor:
      m_actorArmorBox.setup(m_command->actor.checkId);
      break;
    case ActorConditionType::State:
      m_actorStateBox.setup(m_command->actor.checkId);
      break;
    default:
      break;
    }
    break;
  case ConditionType::Enemy:
    m_enemyBox.setup(m_command->enemy.id);
    m_enemySubSelection = static_cast<int>(m_command->enemy.type);
    if (m_command->enemy.type == EnemyConditionType::State) {
      m_enemyStateBox.setup(m_command->enemy.stateId);
    }
    break;
  case ConditionType::Character:
    m_characterSelection = m_command->character.id;
    m_characterDirection = static_cast<int>(m_command->character.facing);
    break;
  case ConditionType::Vehicle:
    m_vehicleSelection = static_cast<int>(m_command->vehicle.id);
    break;
  case ConditionType::Gold:
    m_goldOperation = static_cast<int>(m_command->gold.type);
    m_goldSelection = m_command->gold.value;
    break;
  case ConditionType::Item:
    m_itemBox.setup(m_command->item.id);
    break;
  case ConditionType::Weapon:
    m_weaponBox.setup(m_command->equip.equipId);
    m_weaponInclude = m_command->equip.includeEquipment;
    break;
  case ConditionType::Armor:
    m_armorBox.setup(m_command->equip.equipId);
    m_armorInclude = m_command->equip.includeEquipment;
    break;
  case ConditionType::Button:
    m_buttonSelection = static_cast<int>(m_command->button);
    break;
  case ConditionType::Script:
    m_script.SetText(Utils::joinLines(splitString(m_command->script, '\n')));
    break;
  }
  m_conditionType = static_cast<int>(m_command->type);
  m_selectedTab = tabOf(m_command->type);
  m_script.SetupJavascript();
}

bool Dialog_ConditionalBranch::beginTab(const char* label, const int tab) {
  // Only as the dialog opens, after that the tabs are the user's to choose
  if (!ImGui::BeginTabItem(label, nullptr, m_selectingTabFrames > 0 && m_selectedTab == tab ? ImGuiTabItemFlags_SetSelected : 0)) {
    return false;
  }
  // Every tab is as tall, so the dialog doesn't change size between them
  ImGui::BeginChild("##conditional_branch_tab", {-1, ImGui::GetFrameHeightWithSpacing() * TabRows}, ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
  return true;
}

void Dialog_ConditionalBranch::endTab() {
  ImGui::EndChild();
  ImGui::EndTabItem();
}

void Dialog_ConditionalBranch::drawContents() {
  if (ImGui::BeginTabBar("##conditional_branch_dialog")) {
    drawDataTab();
    drawActorTab();
    drawEntityTab();
    drawMiscTab();
    ImGui::EndTabBar();
    if (m_selectingTabFrames > 0) {
      --m_selectingTabFrames;
    }
  }
  // A script is written below the tabs, whichever is shown
  if (is(m_conditionType, ConditionType::Script)) {
    m_script.SetReadOnlyEnabled(false);
    ImGui::BeginChild("##conditional_branch_script", {-1, ImGui::GetFrameHeightWithSpacing() * (ScriptLines + 1)}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    m_script.DrawPanel("##source_text", false, true);
    ImGui::EndChild();
  }
}

void Dialog_ConditionalBranch::drawDataTab() {
  if (!beginTab(trNOOP("Data"), DataTab)) {
    return;
  }
  {
    ImGui::HBoxLayout mainLayout("##conditional_branch_data_tab_main_layout", {-1, -1}, 0);
    {
      ImGui::VBoxLayout leftLayout("##conditional_branch_data_tab_left", {-1, 0}, 0);
      radio(trNOOP("Switch"), m_conditionType, ConditionType::Switch);
      radio(trNOOP("Variable"), m_conditionType, ConditionType::Variable);
      // Beside the variable's Constant and Variable
      ImGui::Dummy(ImVec2{-1, ImGui::GetFrameHeight()});
      ImGui::Dummy(ImVec2{-1, ImGui::GetFrameHeight()});
      radio(trNOOP("Self Switch"), m_conditionType, ConditionType::Self_Switch);
      radio(trNOOP("Timer"), m_conditionType, ConditionType::Timer);
    }
    ImGui::VBoxLayout rightLayout("##conditional_branch_data_tab_right", {-1, 0}, 0);
    {
      ImGui::HBoxLayout switchLayout("##conditional_branch_data_tab_right_switch", {-1, 0}, 0);
      const bool chosen = is(m_conditionType, ConditionType::Switch);
      ImGui::BeginDisabled(!chosen);
      if (ImGui::EllipsesButton(std::format("{}##conditional_switch", chosen ? Database::instance()->switchNameAndId(m_switchId) : "").c_str(), ImVec2{ImGui::GetContentRegionAvail().x * .7f, 0})) {
        m_pickerTarget = PickerTarget::Switch;
        m_variablePicker.emplace(VariableSwitchPicker::Type::Switch, Database::instance()->system->switches(), m_switchId);
        m_variablePicker->setOpen(true);
      }
      ImGui::TextUnformatted(trNOOP("is"));
      ImGui::SetNextItemWidth(-1);
      ImGui::EnumCombo<ValueControl>("##conditional_switch_sub_selection", m_switchValue, chosen ? nullptr : "");
      ImGui::EndDisabled();
    }
    {
      ImGui::VBoxLayout variableLayout("##conditional_branch_data_tab_right_variable", {-1, 0}, 0);
      const bool chosen = is(m_conditionType, ConditionType::Variable);
      ImGui::BeginDisabled(!chosen);
      {
        ImGui::HBoxLayout variableSelectionLayout("##conditional_branch_data_tab_right_variable_selection", {-1, 0}, 0);
        if (ImGui::EllipsesButton(std::format("{}##conditional_variable_id", chosen ? Database::instance()->variableNameAndId(m_variableId) : "").c_str(),
                                  ImVec2{ImGui::GetContentRegionAvail().x * .7f, 0})) {
          m_pickerTarget = PickerTarget::Variable;
          m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_variableId);
          m_variablePicker->setOpen(true);
        }
        ImGui::SetNextItemWidth(-1);
        ImGui::EnumCombo<VariableComparisonType>("##conditional_variable_sub_selection", m_variableValue, chosen ? nullptr : "");
      }
      {
        ImGui::HBoxLayout variableValueLayout("##conditional_branch_data_tab_right_variable_value", {-1, 0}, 0);
        {
          ImGui::VBoxLayout valueRadiosLayout("##conditional_branch_data_tab_right_variable_value_radios", {-1, 0}, 0);
          ImGui::RadioButton(trNOOP("Constant"), &m_variableSubSource, static_cast<int>(VariableComparisonSource::Constant));
          ImGui::RadioButton(trNOOP("Variable"), &m_variableSubSource, static_cast<int>(VariableComparisonSource::Variable));
        }
        ImGui::VBoxLayout valueInputsLayout("##conditional_branch_data_tab_right_variable_value_inputs", {-1, 0}, 0);
        const bool constant = m_variableSubSource == static_cast<int>(VariableComparisonSource::Constant);
        ImGui::BeginDisabled(!constant);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SpinInt("##conditional_var_sub_constant", &m_subConstant, 1, 100, chosen && constant ? nullptr : "")) {
          m_subConstant = std::clamp(m_subConstant, -MaxConstant, MaxConstant);
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(constant);
        if (ImGui::EllipsesButton(std::format("{}##conditional_var_sub_variable", chosen && !constant ? Database::instance()->variableNameAndId(m_subVariableId) : "").c_str(), ImVec2{-1, 0})) {
          m_pickerTarget = PickerTarget::OtherVariable;
          m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_subVariableId);
          m_variablePicker->setOpen(true);
        }
        ImGui::EndDisabled();
      }
      ImGui::EndDisabled();
    }
    {
      ImGui::HBoxLayout selfSwitchLayout("##conditional_branch_data_tab_right_self_switch", {-1, 0}, 0);
      const bool chosen = is(m_conditionType, ConditionType::Self_Switch);
      ImGui::BeginDisabled(!chosen);
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .33f);
      if (ImGui::BeginCombo("##conditional_branch_data_tab_self_switch_list", chosen ? m_selfSw.c_str() : "")) {
        for (const auto* self : {"A", "B", "C", "D"}) {
          if (ImGui::Selectable(self, self == m_selfSw)) {
            m_selfSw = self;
          }
        }
        ImGui::EndCombo();
      }
      const auto* label = trNOOP("is");
      ImGui::TextUnformatted(label);
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .5f - (ImGui::CalcTextSize(label).x - ImGui::GetStyle().FramePadding.x));
      ImGui::EnumCombo<ValueControl>("##conditional_branch_data_tab_self_switch_sub_selection", m_selfSwValue, chosen ? nullptr : "");
      ImGui::EndDisabled();
    }
    ImGui::BeginChild("##conditional_branch_data_tab_right_timer", {-1, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_NavFlattened,
                      ImGuiWindowFlags_NoBackground);
    {
      const bool chosen = is(m_conditionType, ConditionType::Timer);
      ImGui::BeginDisabled(!chosen);
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .33f);
      ImGui::EnumCombo<TimerComparisonType>("##conditional_branch_timer_comparison", m_timerOperation, chosen ? nullptr : "");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .5f);
      // TL-NOTE: Minutes
      if (ImGui::SpinInt("##conditional_branch_timer_min", &m_timerMin, 1, 5, chosen ? trNOOP("%d min") : "")) {
        m_timerMin = std::clamp(m_timerMin, 0, 99);
      }
      ImGui::SameLine();
      ImGui::SetNextItemWidth(-1);
      // TL-NOTE: Seconds
      if (ImGui::SpinInt("##conditional_branch_timer_sec", &m_timerSec, 1, 5, chosen ? trNOOP("%d sec") : "")) {
        m_timerSec = std::clamp(m_timerSec, 0, 59);
      }
      ImGui::EndDisabled();
    }
    ImGui::EndChild();
  }
  endTab();
}

void Dialog_ConditionalBranch::drawActorTab() {
  if (!beginTab(trNOOP("Actor"), ActorTab)) {
    return;
  }
  {
    ImGui::HBoxLayout mainLayout("##conditional_branch_actor_tab_main_layout", {-1, -1}, 0);
    {
      ImGui::VBoxLayout leftLayout("##conditional_branch_actor_tab_left", {-1, 0}, 0);
      radio(trNOOP("Actor"), m_conditionType, ConditionType::Actor);
    }
    ImGui::VBoxLayout rightLayout("##conditional_branch_actor_tab_right", {-1, 0}, 0);
    ImGui::BeginDisabled(!is(m_conditionType, ConditionType::Actor));
    m_actorBox.draw();
    {
      ImGui::HBoxLayout conditionLayout("##conditional_branch_actor_tab_right_inner", {-1, 0}, 0);
      {
        ImGui::VBoxLayout conditionRadiosLayout("##conditional_branch_actor_tab_right_inner_left", {-1, 0}, 0);
        ImGui::RadioButton(trNOOP("In the party"), &m_actorSubSelection, static_cast<int>(ActorConditionType::In_The_Party));
        ImGui::RadioButton(trNOOP("Name"), &m_actorSubSelection, static_cast<int>(ActorConditionType::Name));
        ImGui::RadioButton(trNOOP("Class"), &m_actorSubSelection, static_cast<int>(ActorConditionType::Class));
        ImGui::RadioButton(trNOOP("Skill"), &m_actorSubSelection, static_cast<int>(ActorConditionType::Skill));
        ImGui::RadioButton(trNOOP("Weapon"), &m_actorSubSelection, static_cast<int>(ActorConditionType::Weapon));
        ImGui::RadioButton(trNOOP("Armor"), &m_actorSubSelection, static_cast<int>(ActorConditionType::Armor));
        ImGui::RadioButton(trNOOP("State"), &m_actorSubSelection, static_cast<int>(ActorConditionType::State));
      }
      ImGui::VBoxLayout conditionInputsLayout("##conditional_branch_actor_tab_right_inner_right", {-1, 0}, 0);
      // Beside In the party, which has nothing to choose
      ImGui::Dummy({-1, ImGui::GetFrameHeight()});
      const auto row = [this](const ActorConditionType type, const auto& draw) {
        ImGui::BeginDisabled(m_actorSubSelection != static_cast<int>(type));
        draw();
        ImGui::EndDisabled();
      };
      row(ActorConditionType::Name, [this] {
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##conditional_branch_actor_tab_nameinput", &m_actorSelectionNameInput);
      });
      row(ActorConditionType::Class, [this] { m_actorClassBox.draw(); });
      row(ActorConditionType::Skill, [this] { m_actorSkillBox.draw(); });
      row(ActorConditionType::Weapon, [this] { m_actorWeaponBox.draw(); });
      row(ActorConditionType::Armor, [this] { m_actorArmorBox.draw(); });
      row(ActorConditionType::State, [this] { m_actorStateBox.draw(); });
    }
    ImGui::EndDisabled();
  }
  endTab();
}

void Dialog_ConditionalBranch::drawEntityTab() {
  if (!beginTab(trNOOP("Entity"), EntityTab)) {
    return;
  }
  {
    ImGui::HBoxLayout mainLayout("##conditional_branch_entity_tab_main_layout", {-1, -1}, 0);
    {
      ImGui::VBoxLayout leftLayout("##conditional_branch_entity_tab_main_left_layout", {-1, 0}, 0);
      radio(trNOOP("Enemy"), m_conditionType, ConditionType::Enemy);
      // Beside the enemy's Appeared and State
      ImGui::Dummy({-1, ImGui::GetFrameHeight()});
      ImGui::Dummy({-1, ImGui::GetFrameHeight()});
      radio(trNOOP("Character"), m_conditionType, ConditionType::Character);
      radio(trNOOP("Vehicle"), m_conditionType, ConditionType::Vehicle);
    }
    ImGui::VBoxLayout rightLayout("##conditional_branch_entity_tab_main_right_layout", {-1, 0}, 0);
    {
      ImGui::VBoxLayout enemyLayout("##conditional_branch_entity_tab_main_right_enemy_layout", {-1, 0}, 0);
      ImGui::BeginDisabled(!is(m_conditionType, ConditionType::Enemy));
      m_enemyBox.draw();
      {
        ImGui::HBoxLayout enemyInnerLayout("##conditional_branch_entity_tab_main_right_enemy_layout_inner", {-1, 0}, 0);
        {
          ImGui::VBoxLayout enemyRadiosLayout("##conditional_branch_entity_tab_main_right_enemy_radios", {-1, 0}, 0);
          ImGui::RadioButton(trNOOP("Appeared"), &m_enemySubSelection, static_cast<int>(EnemyConditionType::Appeared));
          ImGui::RadioButton(trNOOP("State"), &m_enemySubSelection, static_cast<int>(EnemyConditionType::State));
        }
        ImGui::VBoxLayout enemyValuesLayout("##conditional_branch_entity_tab_main_right_enemy_values", {-1, 0}, 0);
        ImGui::Dummy({-1, ImGui::GetFrameHeight()});
        ImGui::BeginDisabled(m_enemySubSelection != static_cast<int>(EnemyConditionType::State));
        m_enemyStateBox.draw();
        ImGui::EndDisabled();
      }
      ImGui::EndDisabled();
    }
    {
      ImGui::HBoxLayout characterLayout("##conditional_branch_entity_tab_main_right_character_layout", {-1, 0}, 0);
      // The map's events are only there with a map open
      MapInfo* mapInfo = Database::instance()->mapInfos->currentMap();
      Map* map = mapInfo ? mapInfo->map() : nullptr;
      const bool chosen = is(m_conditionType, ConditionType::Character);
      ImGui::BeginDisabled(!chosen || !map);
      const auto* label = trNOOP("is facing");
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .5f);
      if (ImGui::BeginCombo("##conditional_branch_entity_tab_main_right_character_list", chosen ? Database::instance()->eventNameOrId(m_characterSelection).c_str() : "")) {
        for (int i = -1; map && i < static_cast<int>(map->events().size()); ++i) {
          if (i > 0 && !map->event(i)) {
            continue;
          }
          const bool selected = m_characterSelection == i;
          if (ImGui::Selectable(Database::instance()->eventNameOrId(i).c_str(), selected)) {
            m_characterSelection = i;
          }
          if (selected) {
            ImGui::SetItemDefaultFocus();
          }
        }
        ImGui::EndCombo();
      }
      ImGui::TextUnformatted(label);
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x));
      ImGui::EnumCombo<Direction>("##conditional_branch_entity_tab_main_right_direction_selection", m_characterDirection, chosen ? nullptr : "", {Direction::Retain});
      ImGui::EndDisabled();
    }
    {
      ImGui::HBoxLayout vehicleLayout("##conditional_branch_entity_tab_main_right_vehicle_layout", {-1, 0}, 0);
      const bool chosen = is(m_conditionType, ConditionType::Vehicle);
      ImGui::BeginDisabled(!chosen);
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .5f);
      ImGui::EnumCombo<VehicleType>("##conditional_branch_entity_tab_main_right_vehicle_location_selection", m_vehicleSelection, chosen ? nullptr : "");
      ImGui::TextUnformatted(trNOOP("is driven"));
      ImGui::EndDisabled();
    }
  }
  endTab();
}

void Dialog_ConditionalBranch::drawMiscTab() {
  if (!beginTab(trNOOP("Misc"), MiscTab)) {
    return;
  }
  {
    ImGui::HBoxLayout columnsLayout("##conditional_branch_misc_tab_main_layout_inner", {-1, -1}, 0);
    {
      ImGui::VBoxLayout leftLayout("##conditional_branch_misc_tab_main_left_layout", {-1, 0}, 0);
      radio(trNOOP("Gold"), m_conditionType, ConditionType::Gold);
      radio(trNOOP("Item"), m_conditionType, ConditionType::Item);
      radio(trNOOP("Weapon"), m_conditionType, ConditionType::Weapon);
      // Beside Include Equipment
      ImGui::Dummy(ImVec2{0, ImGui::GetFrameHeight()});
      radio(trNOOP("Armor"), m_conditionType, ConditionType::Armor);
      ImGui::Dummy(ImVec2{0, ImGui::GetFrameHeight()});
      radio(trNOOP("Button"), m_conditionType, ConditionType::Button);
      radio(trNOOP("Script:"), m_conditionType, ConditionType::Script);
    }
    ImGui::VBoxLayout rightLayout("##conditional_branch_misc_tab_main_right_layout", {-1, 0}, 0);
    {
      ImGui::HBoxLayout goldLayout("##conditional_branch_misc_tab_main_left_gold", {-1, 0}, 0);
      const bool chosen = is(m_conditionType, ConditionType::Gold);
      ImGui::BeginDisabled(!chosen);
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .33f);
      ImGui::EnumCombo<GoldComparisonType>("##conditional_gold_operation", m_goldOperation, chosen ? nullptr : "");
      ImGui::BeginChild("##conditional_gold_value", {-1, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_NavFlattened,
                        ImGuiWindowFlags_NoBackground);
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SpinInt("##conditional_gold_selection", &m_goldSelection, 1, 100, chosen ? std::format("%d {}", Database::instance()->system->currencyUnit()).c_str() : "")) {
        m_goldSelection = std::clamp(m_goldSelection, 0, 9999999);
      }
      ImGui::EndChild();
      ImGui::EndDisabled();
    }
    ImGui::BeginDisabled(!is(m_conditionType, ConditionType::Item));
    m_itemBox.draw();
    ImGui::EndDisabled();

    ImGui::BeginDisabled(!is(m_conditionType, ConditionType::Weapon));
    m_weaponBox.draw();
    ImGui::Checkbox(std::format("{}##conditional_branch_misc_tab_weapon_checkbox", trNOOP("Include Equipment")).c_str(), &m_weaponInclude);
    ImGui::EndDisabled();

    ImGui::BeginDisabled(!is(m_conditionType, ConditionType::Armor));
    m_armorBox.draw();
    ImGui::Checkbox(std::format("{}##conditional_branch_misc_tab_armor_checkbox", trNOOP("Include Equipment")).c_str(), &m_armorInclude);
    ImGui::EndDisabled();
    {
      ImGui::HBoxLayout inputButtonLayout("##conditional_branch_misc_tab_main_left_button", {-1, 0}, 0);
      const bool chosen = is(m_conditionType, ConditionType::Button);
      ImGui::BeginDisabled(!chosen);
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .33f);
      ImGui::EnumCombo<Button>("##conditional_branch_misc_tab_main_left_button_selection", m_buttonSelection, chosen ? nullptr : "");
      ImGui::TextUnformatted(trNOOP("is pressed down"));
      ImGui::EndDisabled();
    }
  }
  endTab();
}

void Dialog_ConditionalBranch::drawPickers() {
  TextEditor::DrawPickers();
  if (!m_variablePicker) {
    return;
  }
  if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
    if (confirmed) {
      switch (m_pickerTarget) {
      case PickerTarget::Switch:
        m_switchId = m_variablePicker->selection();
        break;
      case PickerTarget::Variable:
        m_variableId = m_variablePicker->selection();
        break;
      case PickerTarget::OtherVariable:
        m_subVariableId = m_variablePicker->selection();
        break;
      }
    }
    m_variablePicker.reset();
  }
}

void Dialog_ConditionalBranch::drawButtonBoxAddons(ImGui::HBoxLayout& layout) { ImGui::Checkbox(trNOOP("Create Else Branch"), &m_elseBranch); }

void Dialog_ConditionalBranch::save() {
  m_command->type = static_cast<ConditionType>(m_conditionType);
  switch (m_command->type) {
  case ConditionType::Switch:
    m_command->globalSwitch.switchIdx = m_switchId;
    m_command->globalSwitch.checkIfOn = static_cast<ValueControl>(m_switchValue);
    break;
  case ConditionType::Variable:
    m_command->variable.id = m_variableId;
    m_command->variable.source = static_cast<VariableComparisonSource>(m_variableSubSource);
    m_command->variable.comparison = static_cast<VariableComparisonType>(m_variableValue);
    if (m_command->variable.source == VariableComparisonSource::Constant) {
      m_command->variable.constant = m_subConstant;
    } else {
      m_command->variable.otherId = m_subVariableId;
    }
    break;
  case ConditionType::Self_Switch:
    m_command->selfSw = m_selfSw;
    m_command->selfSwitch.checkIfOn = static_cast<ValueControl>(m_selfSwValue);
    break;
  case ConditionType::Timer:
    m_command->timer.sec = m_timerSec + (m_timerMin * 60);
    m_command->timer.comparison = static_cast<TimerComparisonType>(m_timerOperation);
    break;
  case ConditionType::Actor:
    m_command->actor.id = m_actorBox.id();
    m_command->actor.type = static_cast<ActorConditionType>(m_actorSubSelection);
    switch (m_command->actor.type) {
    case ActorConditionType::In_The_Party:
      m_command->actor.checkId = 0;
      break;
    case ActorConditionType::Name:
      m_command->name = m_actorSelectionNameInput;
      break;
    case ActorConditionType::Class:
      m_command->actor.checkId = m_actorClassBox.id();
      break;
    case ActorConditionType::Skill:
      m_command->actor.checkId = m_actorSkillBox.id();
      break;
    case ActorConditionType::Weapon:
      m_command->actor.checkId = m_actorWeaponBox.id();
      break;
    case ActorConditionType::Armor:
      m_command->actor.checkId = m_actorArmorBox.id();
      break;
    case ActorConditionType::State:
      m_command->actor.checkId = m_actorStateBox.id();
      break;
    }
    break;
  case ConditionType::Enemy:
    m_command->enemy.id = m_enemyBox.member();
    m_command->enemy.type = static_cast<EnemyConditionType>(m_enemySubSelection);
    m_command->enemy.stateId = m_command->enemy.type == EnemyConditionType::State ? m_enemyStateBox.id() : 0;
    break;
  case ConditionType::Character:
    m_command->character.id = m_characterSelection;
    m_command->character.facing = static_cast<Direction>(m_characterDirection);
    break;
  case ConditionType::Vehicle:
    m_command->vehicle.id = static_cast<VehicleType>(m_vehicleSelection);
    break;
  case ConditionType::Gold:
    m_command->gold.type = static_cast<GoldComparisonType>(m_goldOperation);
    m_command->gold.value = m_goldSelection;
    break;
  case ConditionType::Item:
    m_command->item.id = m_itemBox.id();
    break;
  case ConditionType::Weapon:
    m_command->equip.equipId = m_weaponBox.id();
    m_command->equip.includeEquipment = m_weaponInclude;
    break;
  case ConditionType::Armor:
    m_command->equip.equipId = m_armorBox.id();
    m_command->equip.includeEquipment = m_armorInclude;
    break;
  case ConditionType::Button:
    m_command->button = static_cast<Button>(m_buttonSelection);
    break;
  case ConditionType::Script:
    m_command->script = m_script.GetText();
    break;
  }
}
