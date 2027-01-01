#include "Database/EventCommands/ConditionalBranch.hpp"

#include "Database/Database.hpp"
#include "Database/Globals.hpp"
#include <cstddef>
#include <nlohmann/json.hpp>
#include <string>

const ConditionalBranchCommand::Defaults& ConditionalBranchCommand::defaultParameters() {
  static const Defaults defaults = [] {
    Defaults result;
    ConditionalBranchCommand branch;
    branch.variable.id = 1;
    branch.selfSw = "A";
    branch.selfSwitch.checkIfOn = ValueControl::ON;
    branch.timer.sec = 60;
    branch.actor.id = 1;
    branch.character.id = -1;
    branch.character.facing = Direction::Down;
    branch.item.id = 1;
    branch.equip.equipId = 1;
    for (std::size_t index = 0; index < result.size(); ++index) {
      branch.type = static_cast<ConditionType>(index);
      branch.serializeParameters(result.at(index));
    }

    return result;
  }();

  return defaults;
}

ConditionalBranchCommand::ConditionalBranchCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(type);
  switch (type) {
  case ConditionType::Switch: {
    parameters.at(1).get_to(globalSwitch.switchIdx);
    parameters.at(2).get_to(globalSwitch.checkIfOn);
    break;
  }
  case ConditionType::Variable: {
    parameters.at(1).get_to(variable.id);
    parameters.at(2).get_to(variable.source);
    if (variable.source == VariableComparisonSource::Constant) {
      parameters.at(3).get_to(variable.constant);
    } else {
      parameters.at(3).get_to(variable.otherId);
    }
    parameters.at(4).get_to(variable.comparison);
    break;
  }
  case ConditionType::Self_Switch: {
    parameters.at(1).get_to(selfSw);
    parameters.at(2).get_to(selfSwitch.checkIfOn);
    break;
  }
  case ConditionType::Timer: {
    parameters.at(1).get_to(timer.sec);
    parameters.at(2).get_to(timer.comparison);
    break;
  }
  case ConditionType::Actor: {
    parameters.at(1).get_to(actor.id);
    parameters.at(2).get_to(actor.type);
    switch (actor.type) {
    case ActorConditionType::Name:
    case ActorConditionType::In_The_Party:
      if (parameters.size() > 3 && parameters.at(3).is_string()) {
        parameters.at(3).get_to(name);
      }
      break;
    case ActorConditionType::Class:
    case ActorConditionType::Skill:
    case ActorConditionType::Weapon:
    case ActorConditionType::Armor:
    case ActorConditionType::State:
      parameters.at(3).get_to(actor.checkId);
      break;
    default:
      break;
    }
    break;
  }
  case ConditionType::Enemy: {
    parameters.at(1).get_to(enemy.id);
    parameters.at(2).get_to(enemy.type);
    if (enemy.type == EnemyConditionType::State) {
      parameters.at(3).get_to(enemy.stateId);
    }
    break;
  }
  case ConditionType::Character: {
    parameters.at(1).get_to(character.id);
    parameters.at(2).get_to(character.facing);
    break;
  }
  case ConditionType::Gold: {
    parameters.at(1).get_to(gold.value);
    parameters.at(2).get_to(gold.type);
    break;
  }
  case ConditionType::Item: {
    parameters.at(1).get_to(item.id);
    break;
  }
  case ConditionType::Weapon:
  case ConditionType::Armor: {
    parameters.at(1).get_to(equip.equipId);
    parameters.at(2).get_to(equip.includeEquipment);
    break;
  }
  case ConditionType::Button: {
    std::string buttonText;
    parameters.at(1).get_to(buttonText);
    button = magic_enum::enum_cast<Button>(buttonText, magic_enum::case_insensitive).value_or(Button::OK);
    break;
  }
  case ConditionType::Script: {
    parameters.at(1).get_to(script);
    break;
  }
  case ConditionType::Vehicle: {
    parameters.at(1).get_to(vehicle.id);
    break;
  }
  default:
    break;
  }
}

void ConditionalBranchCommand::visitReferences(CommandReference& ref) {
  switch (type) {
  case ConditionType::Switch:
    ref.field(SearchType::Switch, globalSwitch.switchIdx);
    if (globalSwitch.checkIfOn == ValueControl::OFF) {
      ref.field(SearchType::ConditionSwitchOFF, globalSwitch.switchIdx);
    }
    break;
  case ConditionType::Variable:
    ref.field(SearchType::Variable, variable.id);
    if (variable.source == VariableComparisonSource::Variable) {
      ref.field(SearchType::Variable, variable.otherId);
    }
    break;
  case ConditionType::Character:
    ref.field(SearchType::Event, character.id);
    break;
  case ConditionType::Actor:
    ref.field(SearchType::Actor, actor.id);
    switch (actor.type) {
    case ActorConditionType::Name:
      ref.text(name);
      break;
    case ActorConditionType::Class:
      ref.field(SearchType::Class, actor.checkId);
      break;
    case ActorConditionType::Skill:
      ref.field(SearchType::Skill, actor.checkId);
      break;
    case ActorConditionType::Weapon:
      ref.field(SearchType::Weapons, actor.checkId);
      break;
    case ActorConditionType::Armor:
      ref.field(SearchType::Armors, actor.checkId);
      break;
    case ActorConditionType::State:
      ref.field(SearchType::State, actor.checkId);
      break;
    default:
      break;
    }
    break;
  case ConditionType::Enemy:
    // enemy.id is a troop slot. Only the state is a database reference.
    if (enemy.type == EnemyConditionType::State) {
      ref.field(SearchType::State, enemy.stateId);
    }
    break;
  case ConditionType::Item:
    ref.field(SearchType::Items, item.id);
    break;
  case ConditionType::Weapon:
    ref.field(SearchType::Weapons, equip.equipId);
    break;
  case ConditionType::Armor:
    ref.field(SearchType::Armors, equip.equipId);
    break;
  case ConditionType::Script:
    ref.script(script);
    break;
  default:
    break;
  }
}

void ConditionalBranchCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(type);
  switch (type) {
  case ConditionType::Switch: {
    out.push_back(globalSwitch.switchIdx);
    out.push_back(globalSwitch.checkIfOn);
    break;
  }
  case ConditionType::Variable: {
    out.push_back(variable.id);
    out.push_back(variable.source);
    if (variable.source == VariableComparisonSource::Constant) {
      out.push_back(variable.constant);
    } else {
      out.push_back(variable.otherId);
    }
    out.push_back(variable.comparison);
    break;
  }
  case ConditionType::Self_Switch: {
    out.push_back(selfSw);
    out.push_back(selfSwitch.checkIfOn);
    break;
  }
  case ConditionType::Timer: {
    out.push_back(timer.sec);
    out.push_back(timer.comparison);
    break;
  }
  case ConditionType::Actor: {
    out.push_back(actor.id);
    out.push_back(actor.type);
    switch (actor.type) {
    case ActorConditionType::Name:
    case ActorConditionType::In_The_Party:
      if (actor.type == ActorConditionType::Name || !name.empty()) {
        out.push_back(name);
      }
      break;
    case ActorConditionType::Class:
    case ActorConditionType::Skill:
    case ActorConditionType::Weapon:
    case ActorConditionType::Armor:
    case ActorConditionType::State:
      out.push_back(actor.checkId);
      break;
    default:
      break;
    }
    break;
  }
  case ConditionType::Enemy: {
    out.push_back(enemy.id);
    out.push_back(enemy.type);
    if (enemy.type == EnemyConditionType::State) {
      out.push_back(enemy.stateId);
    }
    break;
  }
  case ConditionType::Character: {
    out.push_back(character.id);
    out.push_back(character.facing);
    break;
  }
  case ConditionType::Gold: {
    out.push_back(gold.value);
    out.push_back(gold.type);
    break;
  }
  case ConditionType::Item: {
    out.push_back(item.id);
    break;
  }
  case ConditionType::Weapon:
  case ConditionType::Armor: {
    out.push_back(equip.equipId);
    out.push_back(equip.includeEquipment);
    break;
  }
  case ConditionType::Button: {
    std::string buttonText = magic_enum::enum_name(button).data();
    std::ranges::transform(buttonText, buttonText.begin(), [](const char c) {
      return std::tolower(c);
    });
    out.push_back(buttonText);
    break;
  }
  case ConditionType::Script: {
    out.push_back(script);
    break;
  }
  case ConditionType::Vehicle: {
    out.push_back(vehicle.id);
    break;
  }
  default:
    break;
  }
}

std::string ConditionalBranchCommand::conditionalFormat(const std::string& text, const bool colored) const {
  return std::format("{}{}{}{}{}{}{}", indentText(indent()), symbol(code()), ColorFormatter::getColorCode(code(), colored), rpgm::i18n::tr("If"), COLON, text, ColorFormatter::popColor(colored));
}

std::string ConditionalBranchCommand::stringRep(const Database& db, const bool colored) const {
  std::string strBuild;
  if (type == ConditionType::Variable) {
    std::string var = db.system ? db.system->variable(variable.id) : std::string{};
    std::string other;
    if (variable.source == VariableComparisonSource::Variable) {
      other = db.variableNameOrId(variable.otherId);
    } else {
      other = std::to_string(variable.constant);
    }
    var = var.empty() ? std::format("#{:04}", variable.id) : var;
    return conditionalFormat(std::format("{} {} {}", var, DecodeEnumName(variable.comparison), other), colored);
  }
  if (type == ConditionType::Switch) {
    // TL-NOTE: Equivalence, a == b
    return conditionalFormat(rpgm::i18n::trFormat("{0} is {1}", db.switchNameOrId(globalSwitch.switchIdx), DecodeEnumName(globalSwitch.checkIfOn)), colored);
  }
  if (type == ConditionType::Self_Switch) {
    // TL-NOTE: Equivalence, a == b
    return conditionalFormat(rpgm::i18n::trFormat("Self Switch {0} is {1}", selfSw, DecodeEnumName(selfSwitch.checkIfOn)), colored);
  }
  if (type == ConditionType::Timer) {
    std::string min;
    std::string sec;

    if (timer.sec > 59) {
      min = std::to_string(timer.sec / 60);
      sec = std::to_string(timer.sec % 60);
    } else {
      min = "0";
      sec = std::to_string(timer.sec);
    }
    // TL-NOTE: Comparison operator, minutes, seconds
    return conditionalFormat(rpgm::i18n::trFormat("Timer {0} {1} min {2} sec", DecodeEnumName(timer.comparison), min, sec), colored);
  }
  if (type == ConditionType::Actor) {
    const auto act = db.actorNameOrId(actor.id);
    switch (actor.type) {
    case ActorConditionType::Name: {
      return conditionalFormat(rpgm::i18n::trFormat("Name of {0} is {1}", act, name), colored);
    }
    case ActorConditionType::Class: {
      return conditionalFormat(rpgm::i18n::trFormat("Class of {0} is {1}", act, db.classNameOrId(actor.checkId)), colored);
    }
    case ActorConditionType::Skill: {
      return conditionalFormat(rpgm::i18n::trFormat("{0} has learned {1}", act, db.skillNameOrId(actor.checkId)), colored);
    }
    case ActorConditionType::Weapon: {
      return conditionalFormat(rpgm::i18n::trFormat("{0} has equipped {1}", act, db.weaponNameOrId(actor.checkId)), colored);
    }
    case ActorConditionType::Armor: {
      return conditionalFormat(rpgm::i18n::trFormat("{0} has equipped {1}", act, db.armorNameOrId(actor.checkId)), colored);
    }
    case ActorConditionType::State: {
      return conditionalFormat(rpgm::i18n::trFormat("{0} is affected by {1}", act, db.stateNameOrId(actor.checkId)), colored);
    }
    case ActorConditionType::In_The_Party: {
      return conditionalFormat(rpgm::i18n::trFormat("{0} is in the party", act), colored);
    }
    }
  }
  if (type == ConditionType::Enemy) {
    auto name = db.troopMemberName(m_troopId, enemy.id);
    if (enemy.id >= 0) {
      name = std::format("#{} {}", enemy.id + 1, name);
    }
    if (enemy.type == EnemyConditionType::State) {
      return conditionalFormat(rpgm::i18n::trFormat("{0} is affected by {1}", name, db.stateNameOrId(enemy.stateId)), colored);
    }
    return conditionalFormat(rpgm::i18n::trFormat("{0} is appeared", name), colored);
  }
  if (type == ConditionType::Character) {
    std::string name = db.eventNameOrId(character.id);
    return conditionalFormat(rpgm::i18n::trFormat("{0} is facing {1}", name, DecodeEnumName(character.facing)), colored);
  }
  if (type == ConditionType::Vehicle) {
    return conditionalFormat(rpgm::i18n::trFormat("{0} is driven", DecodeEnumName(vehicle.id)), colored);
  }
  if (type == ConditionType::Gold) {
    return conditionalFormat(rpgm::i18n::trFormat("Gold {0} {1}", DecodeEnumName(gold.type), gold.value), colored);
  }
  if (type == ConditionType::Item) {
    return conditionalFormat(rpgm::i18n::trFormat("Party has {0}", db.itemNameOrId(item.id)), colored);
  }
  if (type == ConditionType::Weapon) {
    std::string ret = conditionalFormat(rpgm::i18n::trFormat("Party has {0}", db.weaponNameOrId(equip.equipId)), colored);
    if (equip.includeEquipment) {
      ret += ColorFormatter::getColor(FormatColor::Gray, colored) + db.parentheses(trNOOP("Include Equipment")) + ColorFormatter::popColor(colored);
    }
    return ret;
  }
  if (type == ConditionType::Armor) {
    std::string ret = conditionalFormat(rpgm::i18n::trFormat("Party has {0}", db.armorNameOrId(equip.equipId)), colored);
    if (equip.includeEquipment) {
      ret += ColorFormatter::getColor(FormatColor::Gray, colored) + db.parentheses(trNOOP("Include Equipment")) + ColorFormatter::popColor(colored);
    }
    return ret;
  }
  if (type == ConditionType::Button) {
    return conditionalFormat(rpgm::i18n::trFormat("Button [{0}] is pressed down", DecodeEnumName(button)), colored);
  }
  if (type == ConditionType::Script) {
    std::string tmpScript = script;
    std::ranges::replace(tmpScript, '\n', ' ');
    return conditionalFormat(rpgm::i18n::tr("Script") + ": " + tmpScript.substr(0, std::min<size_t>(80, tmpScript.length())) + (tmpScript.length() >= 80 ? "..." : ""), colored);
  }
  return conditionalFormat(rpgm::i18n::tr("Unknown condition"), colored);
}
