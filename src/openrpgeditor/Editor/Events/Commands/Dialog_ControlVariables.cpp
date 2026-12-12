#include "Editor/Events/Commands/Dialog_ControlVariables.hpp"

#include "Database/Database.hpp"
#include "Editor/App/Utils.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

#include <algorithm>
#include <format>

namespace {
// The operand radio buttons, in VariableControlOperand's order
enum Operand { Constant, Variable, Random, GameData, Script };
constexpr int ScriptLines = 6;
} // namespace

Dialog_ControlVariables::Dialog_ControlVariables(const std::string& name, const std::shared_ptr<ControlVariables>& cmd, const int troopId)
: EventCommandDialog(name, cmd, "ControlVariables", 48, 19, ImGuiWindowFlags_NoResize)
, m_troopId(troopId) {
  m_rangeGroup.setup(m_command->start, m_command->end);
  m_operation = static_cast<int>(m_command->operation);
  m_operandType = static_cast<int>(m_command->operand);
  switch (m_command->operand) {
  case VariableControlOperand::Constant:
    m_constant = m_command->constant;
    break;
  case VariableControlOperand::Variable:
    m_variableOperand = m_command->variable;
    break;
  case VariableControlOperand::Random:
    m_randMin = m_command->random.min;
    m_randMax = m_command->random.max;
    break;
  case VariableControlOperand::Script:
    m_script.SetText(Utils::joinLines(splitString(m_command->script, '\n')));
    break;
  case VariableControlOperand::Game_Data:
    m_gameDataType = static_cast<int>(m_command->gameData.type);
    m_gameDataRawSource = m_command->gameData.rawSource;
    m_gameDataValue = m_command->gameData.value;
    break;
  }
  m_script.SetupJavascript();
}

void Dialog_ControlVariables::drawPickers() {
  TextEditor::DrawPickers();
  m_rangeGroup.drawPicker();
  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_variableOperand = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }
  if (m_gameDataDialog) {
    if (const auto [closed, confirmed] = m_gameDataDialog->draw(); closed) {
      if (confirmed) {
        const auto& gameData = m_gameDataDialog->getData().gameData;
        m_gameDataType = static_cast<int>(gameData.type);
        m_gameDataRawSource = gameData.rawSource;
        m_gameDataValue = gameData.value;
      }
      m_gameDataDialog.reset();
    }
  }
}

void Dialog_ControlVariables::drawContents() {
  m_rangeGroup.draw();

  GroupBox operationGroupBox(trNOOP("Operation"), "##control_variables_operation_groupbox", {-1, 0});
  if (operationGroupBox.begin()) {
    ImGui::HBoxLayout operationLayout("##control_variables_operation_group_layout", {ImGui::GetContentRegionAvail().x, -1}, 0);
    const auto weight = 1.f / magic_enum::enum_count<VariableControlOperation>();
    operationLayout.addStretch(0.5f);
    for (const auto& op : magic_enum::enum_values<VariableControlOperation>()) {
      ImGui::RadioButton(UndectorateEnumName(op).c_str(), &m_operation, static_cast<int>(op));
      operationLayout.addStretch(weight);
    }
    operationLayout.addStretch(0.5f);
  }
  operationGroupBox.end();

  GroupBox operandGroupBox(trNOOP("Operand"), "##control_variables_operand_groupbox", {-1, 0});
  if (operandGroupBox.begin()) {
    {
      ImGui::HBoxLayout operandLayout("##control_variables_operand_group_layout", {-1, 0}, 0);
      {
        ImGui::VBoxLayout operandRadiosLayout("##control_variables_operand_group_radios", {-1, -1}, 0);
        ImGui::RadioButton(trNOOP("Constant"), &m_operandType, Constant);
        ImGui::RadioButton(trNOOP("Variable"), &m_operandType, Variable);
        ImGui::RadioButton(trNOOP("Random"), &m_operandType, Random);
        ImGui::RadioButton(trNOOP("Game Data"), &m_operandType, GameData);
        ImGui::RadioButton(trNOOP("Script:"), &m_operandType, Script);
      }
      ImGui::VBoxLayout operandValuesLayout("##control_variables_operand_group_values", {-1, -1}, 0);

      ImGui::BeginDisabled(m_operandType != Constant);
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SpinInt("##control_variables_operand_constant", &m_constant, 1, 100, m_operandType == Constant ? nullptr : "")) {
        m_constant = std::clamp(m_constant, -99999999, 99999999);
      }
      ImGui::EndDisabled();

      ImGui::BeginDisabled(m_operandType != Variable);
      if (ImGui::EllipsesButton(std::format("{}##control_variables_operand_variable", m_operandType != Variable ? "" : Database::instance()->variableNameAndId(m_variableOperand)).c_str(),
                                ImVec2{-1, 0})) {
        m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_variableOperand);
        m_variablePicker->setOpen(true);
      }
      ImGui::EndDisabled();

      ImGui::BeginChild("##control_variables_operand_rand", {-1, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_NavFlattened,
                        ImGuiWindowFlags_NoBackground);
      ImGui::BeginDisabled(m_operandType != Random);
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .5f - (ImGui::CalcTextSize("~").x / 2));
      if (ImGui::SpinInt("##control_variables_operand_rand_min", &m_randMin, 1, 100, m_operandType == Random ? nullptr : "")) {
        m_randMin = std::clamp(m_randMin, -99999999, 99999999);
      }
      ImGui::SameLine();
      ImGui::TextUnformatted("~");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SpinInt("##control_variables_operand_rand_max", &m_randMax, 1, 100, m_operandType == Random ? nullptr : "")) {
        m_randMax = std::clamp(m_randMax, -99999999, 99999999);
      }
      ImGui::EndDisabled();
      ImGui::EndChild();

      ImGui::BeginDisabled(m_operandType != GameData);
      if (ImGui::EllipsesButton(std::format("{}##control_variables_game_data", m_operandType != GameData ? "" : gameDataText()).c_str(), ImVec2{-1, 0})) {
        // Opened afresh each time, so what was cancelled before isn't shown again
        m_gameDataDialog.emplace(trNOOP("Game Data"), m_gameDataType, m_gameDataRawSource, m_gameDataValue, m_troopId);
        m_gameDataDialog->setOpen(true);
      }
      ImGui::EndDisabled();
    }
    const bool scriptReadOnly = m_operandType != Script;
    m_script.SetReadOnlyEnabled(scriptReadOnly);
    ImGui::BeginChild("##control_variables_script", {-1, ImGui::GetFrameHeightWithSpacing() * (ScriptLines + 1)}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    m_script.DrawPanel("##source_text", scriptReadOnly);
    ImGui::EndChild();
  }
  operandGroupBox.end();
}

void Dialog_ControlVariables::save() {
  m_command->start = m_rangeGroup.start();
  m_command->end = m_rangeGroup.end();
  m_command->operation = static_cast<VariableControlOperation>(m_operation);
  m_command->operand = static_cast<VariableControlOperand>(m_operandType);
  switch (m_command->operand) {
  case VariableControlOperand::Constant:
    m_command->constant = m_constant;
    break;
  case VariableControlOperand::Variable:
    m_command->variable = m_variableOperand;
    break;
  case VariableControlOperand::Random:
    m_command->random.min = m_randMin;
    m_command->random.max = m_randMax;
    break;
  case VariableControlOperand::Script:
    m_command->script = m_script.GetText();
    break;
  case VariableControlOperand::Game_Data:
    m_command->gameData.type = static_cast<GameDataType>(m_gameDataType);
    m_command->gameData.rawSource = m_gameDataRawSource;
    m_command->gameData.value = m_gameDataValue;
    break;
  }
}

std::string Dialog_ControlVariables::gameDataText() const {
  switch (static_cast<GameDataType>(m_gameDataType)) {
  case GameDataType::Item:
    return Database::theNumberOf(Database::instance()->itemNameOrId(m_gameDataValue));
  case GameDataType::Weapon:
    return Database::theNumberOf(Database::instance()->weaponNameOrId(m_gameDataValue));
  case GameDataType::Armor:
    return Database::theNumberOf(Database::instance()->armorNameOrId(m_gameDataValue));
  case GameDataType::Actor:
    return Database::AOfB(DecodeEnumName(static_cast<ActorDataSource>(m_gameDataRawSource)), Database::instance()->actorNameOrId(m_gameDataValue));
  case GameDataType::Enemy: {
    const std::string enemyName = m_troopId == 0 ? std::format("#{}", m_gameDataValue + 1) : Database::instance()->troopMemberName(m_troopId, m_gameDataValue);
    return Database::AOfB(DecodeEnumName(static_cast<EnemyDataSource>(m_gameDataRawSource)), enemyName);
  }
  case GameDataType::Character:
    return Database::AOfB(DecodeEnumName(static_cast<CharacterDataSource>(m_gameDataRawSource)), Database::instance()->eventNameOrId(m_gameDataValue));
  case GameDataType::Party:
    return trFormat("Actor ID of the party member #{0}", m_gameDataValue + 1);
  case GameDataType::Other:
    return DecodeEnumName(static_cast<OtherDataSource>(m_gameDataValue));
  }
  return "???";
}
