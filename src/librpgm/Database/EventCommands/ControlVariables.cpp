#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/CommandReference.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Database/TroopNameScope.hpp"
#include "Utils/Translation.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace {
template <typename Source>
std::string sourceName(int id) {
  const auto source = magic_enum::enum_cast<Source>(id);
  return source ? DecodeEnumName(*source) : std::format("#{}", id);
}
} // namespace

ControlVariables::ControlVariables(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(start);
  parameters.at(1).get_to(end);
  parameters.at(2).get_to(operation);
  parameters.at(3).get_to(operand);
  switch (operand) {
  case VariableControlOperand::Constant:
    parameters.at(4).get_to(constant);
    break;
  case VariableControlOperand::Variable:
    parameters.at(4).get_to(variable);
    break;
  case VariableControlOperand::Random:
    parameters.at(4).get_to(random.min);
    parameters.at(5).get_to(random.max);
    break;
  case VariableControlOperand::Game_Data:
    parameters.at(4).get_to(gameData.type);
    parameters.at(5).get_to(gameData.value);
    parameters.at(6).get_to(gameData.rawSource);
    break;
  case VariableControlOperand::Script:
    parameters.at(4).get_to(script);
    break;
  }
}

void ControlVariables::visitReferences(CommandReference& ref) {
  ref.range(SearchType::Variable, start, end);
  if (operand == VariableControlOperand::Variable) {
    ref.field(SearchType::Variable, variable);
  } else if (operand == VariableControlOperand::Script) {
    ref.script(script);
  } else if (operand == VariableControlOperand::Game_Data) {
    switch (gameData.type) {
    case GameDataType::Character:
      ref.field(SearchType::Event, gameData.value);
      break;
    case GameDataType::Item:
      ref.field(SearchType::Items, gameData.value);
      break;
    case GameDataType::Weapon:
      ref.field(SearchType::Weapons, gameData.value);
      break;
    case GameDataType::Armor:
      ref.field(SearchType::Armors, gameData.value);
      break;
    case GameDataType::Actor:
      ref.field(SearchType::Actor, gameData.value);
      break;
    default:
      break;
    }
  }
}

void ControlVariables::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(start);
  out.push_back(end);
  out.push_back(operation);
  out.push_back(operand);
  switch (operand) {
  case VariableControlOperand::Constant:
    out.push_back(constant);
    break;
  case VariableControlOperand::Variable:
    out.push_back(variable);
    break;
  case VariableControlOperand::Random:
    out.push_back(random.min);
    out.push_back(random.max);
    break;
  case VariableControlOperand::Game_Data:
    out.push_back(gameData.type);
    out.push_back(gameData.value);
    out.push_back(gameData.rawSource);
    break;
  case VariableControlOperand::Script:
    out.push_back(script);
    break;
  }
}

std::string ControlVariables::variableFormat(const std::string& text, const bool colored) const {
  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + DecodeEnumName(code()) + COLON.data() + text + ColorFormatter::popColor(colored);
}

std::string ControlVariables::stringRep(const Database& db, const bool colored) const {
  std::string varText;
  if (start != end) {
    varText = std::format("#{:04}..#{:04} {}", start, end, DecodeEnumName(operation));
  } else {
    varText = std::format("{} {}", db.variableNameAndId(start), DecodeEnumName(operation));
  }

  switch (operand) {
  case VariableControlOperand::Constant:
    return variableFormat(std::format("{} {}", varText, constant), colored);
  case VariableControlOperand::Random: {
    return variableFormat(varText + " " + trNOOP("Random") + std::format(" {}..{}", random.min, random.max), colored);
  }
  case VariableControlOperand::Variable: {
    return variableFormat(varText + " " + db.variableNameOrId(variable), colored);
  }
  case VariableControlOperand::Game_Data: {
    switch (gameData.type) {
    case GameDataType::Item: {
      return variableFormat(varText + " " + Database::theNumberOf(db.itemNameOrId(gameData.value)), colored);
    }
    case GameDataType::Weapon: {
      return variableFormat(varText + " " + Database::theNumberOf(db.weaponNameOrId(gameData.value)), colored);
    }
    case GameDataType::Armor: {
      return variableFormat(varText + " " + Database::theNumberOf(db.armorNameOrId(gameData.value)), colored);
    }
    case GameDataType::Actor: {
      return variableFormat(varText + " " + Database::AOfB(sourceName<ActorDataSource>(gameData.rawSource), db.actorNameOrId(gameData.value)), colored);
    }
    case GameDataType::Enemy: {
      std::string enemyName;
      if (m_troopId == 0) {
        enemyName = rpgm::TroopNameScope::label(db, m_troopId, gameData.value);
      } else {
        enemyName = db.troopMemberName(m_troopId, gameData.value);
      }
      return variableFormat(varText + " " + Database::AOfB(sourceName<EnemyDataSource>(gameData.rawSource), enemyName), colored);
    }
    case GameDataType::Character: {
      return variableFormat(varText + " " + Database::AOfB(sourceName<CharacterDataSource>(gameData.rawSource), db.eventNameOrId(gameData.value)), colored);
    }
    case GameDataType::Party: {
      return variableFormat(varText + " " + rpgm::i18n::trFormat("Actor ID of the party member #{0}", gameData.value + 1), colored);
    }
    case GameDataType::Other: {
      return variableFormat(varText + " " + sourceName<OtherDataSource>(gameData.value), colored);
    }
    case GameDataType::Last: {
      const auto selector = magic_enum::enum_cast<LastDataSource>(gameData.value);
      const auto name = selector ? DecodeEnumName(*selector) : rpgm::i18n::trFormat("Last #{0}", gameData.value);
      return variableFormat(varText + " " + name, colored);
    }
    }

    return variableFormat(varText + " " + rpgm::i18n::trFormat("Game Data #{0}", magic_enum::enum_integer(gameData.type)), colored);
  }
  case VariableControlOperand::Script:
    std::string tmpScript = script;
    std::ranges::replace(tmpScript, '\n', ' ');
    return variableFormat(varText + " " + tmpScript.substr(0, std::min<size_t>(80, tmpScript.length())) + (tmpScript.length() >= 80 ? "..." : ""), colored);
  }

  return rpgm::i18n::tr("ERROR!");
}