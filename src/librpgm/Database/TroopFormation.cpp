#include "Database/TroopFormation.hpp"

#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Database/Troop.hpp"
#include <cstddef>
#include <cstdint>
#include <magic_enum/magic_enum.hpp>
#include <string_view>
#include <utility>
#include <vector>

namespace ProjectFiles {
namespace {
int integer(const TroopFormation::Json& record, std::string_view key) {
  const auto value = record.find(key);
  if (value == record.end() || !value->is_number_integer()) {
    return 0;
  }

  if (value->is_number_unsigned()) {
    const auto number = value->get<std::uint64_t>();
    return std::in_range<int>(number) ? static_cast<int>(number) : 0;
  }

  const auto number = value->get<std::int64_t>();
  return std::in_range<int>(number) ? static_cast<int>(number) : 0;
}

using Json = TroopFormation::Json;

// MZ adds a single ally regardless of whether they are alive.
constexpr int ONE_ALLY_ANY_STATE = 12;

bool targetsTroop(const Json& params, const TroopFormation::SkillLookup& lookup) {
  if (!lookup || params.size() < 4 || !params.at(2).is_number_integer() || params.at(2) <= 0 || !params.at(3).is_number_integer() || params.at(3) < 0) {
    return false;
  }

  const auto skills = lookup();
  if (skills.records == nullptr || !skills.records->is_array() || params.at(2) >= skills.records->size()) {
    return false;
  }

  const int scope = integer(skills.records->at(params.at(2).get<std::size_t>()), "scope");
  if (params.front() == magic_enum::enum_integer(SubjectComparisonSource::Actor)) {
    return scope == magic_enum::enum_integer(Scope::_1_Enemy);
  }

  return params.front() == magic_enum::enum_integer(SubjectComparisonSource::Enemy) &&
         (scope == magic_enum::enum_integer(Scope::_1_Ally) || scope == magic_enum::enum_integer(Scope::_1_Ally_po_Dead_pc) || (skills.mz && scope == ONE_ALLY_ANY_STATE));
}

void visitMembers(Json& command, const TroopFormation::SkillLookup& skills, const auto& visit) {
  const auto params = command.find("parameters");
  if (params == command.end() || !params->is_array() || params->empty()) {
    return;
  }

  switch (static_cast<EventCode>(integer(command, "code"))) {
  case EventCode::Change_Enemy_HP:
  case EventCode::Change_Enemy_MP:
  case EventCode::Change_Enemy_TP:
  case EventCode::Change_Enemy_State:
  case EventCode::Enemy_Recover_All:
  case EventCode::Enemy_Appear:
  case EventCode::Enemy_Transform:
    visit(params->front());
    break;
  case EventCode::Show_Battle_Animation:
    if (params->size() <= 2 || params->at(2) != true) {
      visit(params->front());
    }

    break;
  case EventCode::Conditional_Branch:
    if (params->size() > 1 && params->front() == magic_enum::enum_integer(ConditionType::Enemy)) {
      visit(params->at(1));
    }

    break;
  case EventCode::Control_Variables:
    if (params->size() > 5 && params->at(3) == magic_enum::enum_integer(VariableControlOperand::Game_Data) && params->at(4) == magic_enum::enum_integer(GameDataType::Enemy)) {
      visit(params->at(5));
    }

    break;
  case EventCode::Force_Action:
    if (params->size() > 1 && params->front() == magic_enum::enum_integer(SubjectComparisonSource::Enemy)) {
      visit(params->at(1));
    }

    if (targetsTroop(*params, skills)) {
      visit(params->at(3));
    }

    break;
  default:
    break;
  }
}
} // namespace

bool TroopFormation::removeMember(Json& troop, int index, const SkillLookup& skills) {
  const auto members = troop.find("members");
  if (members == troop.end() || !members->is_array() || index < 0 || std::cmp_greater_equal(index, members->size())) {
    return false;
  }

  members->erase(static_cast<std::size_t>(index));
  const auto pages = troop.find("pages");
  if (pages == troop.end() || !pages->is_array()) {
    return true;
  }

  const auto shift = [index, vacant = members->size()](Json& target) {
    if (!target.is_number_integer() || target < index || target > vacant) {
      return;
    }

    // A negative index means every enemy. Leave deleted targets on the vacant slot.
    target = target == index ? vacant : target.get<std::size_t>() - 1;
  };

  for (auto& page : *pages) {
    const auto conditions = page.find("conditions");
    if (conditions != page.end() && conditions->contains("enemyIndex")) {
      shift(conditions->at("enemyIndex"));
    }

    const auto commands = page.find("list");
    if (commands == page.end() || !commands->is_array()) {
      continue;
    }

    for (auto& command : *commands) {
      visitMembers(command, skills, shift);
    }
  }

  return true;
}

void TroopFormation::load(const Json& troop) {
  clear();
  const auto entries = troop.find("members");
  if (entries == troop.end() || !entries->is_array()) {
    return;
  }

  m_slots.reserve(entries->size());
  for (const auto& entry : *entries) {
    auto& slot = m_slots.emplace_back();
    slot.source = entry;
    // The owning document records one edit when the draft is committed.
    slot.member.disableSignals();
    if (!entry.is_object()) {
      continue;
    }

    slot.member.setEnemyId(integer(entry, "enemyId"));
    slot.member.setX(integer(entry, "x"));
    slot.member.setY(integer(entry, "y"));
    const auto hidden = entry.find("hidden");
    slot.member.setHidden(hidden != entry.end() && *hidden == true);
  }
}

TroopFormation::Json TroopFormation::records() const {
  auto records = Json::array();
  for (const auto& slot : m_slots) {
    auto& entry = records.emplace_back(slot.source);
    if (!entry.is_object()) {
      continue;
    }

    if (slot.member.x() != integer(entry, "x")) {
      entry["x"] = slot.member.x();
    }

    if (slot.member.y() != integer(entry, "y")) {
      entry["y"] = slot.member.y();
    }

    const auto hidden = entry.find("hidden");
    if (slot.member.hidden() != (hidden != entry.end() && *hidden == true)) {
      entry["hidden"] = slot.member.hidden();
    }
  }

  return records;
}

bool TroopFormation::valid(int index) const {
  return index >= 0 && index < size() && m_slots.at(static_cast<std::size_t>(index)).source.is_object();
}

const Troop::Member& TroopFormation::member(int index) const {
  static const Troop::Member empty;
  return valid(index) ? m_slots.at(static_cast<std::size_t>(index)).member : empty;
}

std::vector<int> TroopFormation::enemyIds() const {
  std::vector<int> ids;
  ids.reserve(m_slots.size());
  for (const auto& slot : m_slots) {
    ids.push_back(slot.member.enemyId());
  }

  return ids;
}

void TroopFormation::append(int enemyId) {
  auto& slot = m_slots.emplace_back();
  slot.member.disableSignals();
  slot.member.setEnemyId(enemyId);
  slot.source = slot.member;
}

void TroopFormation::remove(int index) {
  if (index >= 0 && index < size()) {
    m_slots.erase(m_slots.begin() + index);
  }
}

void TroopFormation::place(int index, int horizontal, int vertical) {
  if (valid(index)) {
    auto& entry = m_slots.at(static_cast<std::size_t>(index)).member;
    entry.setX(horizontal);
    entry.setY(vertical);
  }
}

void TroopFormation::setHidden(int index, bool hidden) {
  if (valid(index)) {
    m_slots.at(static_cast<std::size_t>(index)).member.setHidden(hidden);
  }
}
} // namespace ProjectFiles
