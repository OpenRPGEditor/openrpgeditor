#include "Database/DatabaseRecord.hpp"
#include "Database/Animation.hpp"
#include "Database/Armor.hpp"
#include "Database/Class.hpp"
#include "Database/CommonEvent.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EditStamp.hpp"
#include "Database/Enemy.hpp"
#include "Database/EventCommands/EventDummy.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/Skill.hpp"
#include "Database/State.hpp"
#include "Database/Troop.hpp"
#include "Database/TroopPages.hpp"
#include "Database/Weapon.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace rpgm {
bool validRecord(const DatabaseDocuments::Json& record, std::size_t slot) {
  if (record.is_null()) {
    return true;
  }

  if (slot == 0 || !record.is_object()) {
    return false;
  }

  const auto id = record.find("id");
  if (id != record.end() && (!id->is_number_integer() || *id != slot)) {
    return false;
  }

  constexpr std::array fields{"name", "note", "description"};
  return std::ranges::all_of(fields, [&record](const char* key) {
    const auto field = record.find(key);
    return field == record.end() || field->is_string();
  });
}

bool validRecords(const DatabaseDocuments::Json& rows) {
  if (!rows.is_array() || rows.empty()) {
    return false;
  }

  for (std::size_t slot = 0; slot < rows.size(); ++slot) {
    if (!validRecord(rows.at(slot), slot)) {
      return false;
    }
  }

  return true;
}

int catalogueId(const DatabaseDocuments::Json& row, std::size_t slot) {
  if (!row.is_object()) {
    return 0;
  }

  const auto field = row.find("id");
  if (field == row.end()) {
    return std::in_range<int>(slot) ? static_cast<int>(slot) : 0;
  }

  return fitsInt(*field) && *field > 0 ? field->get<int>() : 0;
}

namespace {
std::map<int, std::string> collectNames(const DatabaseDocuments::Json& rows, auto identify) {
  std::map<int, std::string> names;
  if (!rows.is_array()) {
    return names;
  }

  for (std::size_t slot = 0; slot < rows.size(); ++slot) {
    const auto& row = rows.at(slot);
    const int id = identify(row, slot);
    if (id > 0) {
      const auto name = row.find("name");
      names.try_emplace(id, name != row.end() && name->is_string() ? name->get<std::string>() : std::string{});
    }
  }

  return names;
}
} // namespace

std::map<int, std::string> catalogueNames(const DatabaseDocuments::Json& rows) {
  return collectNames(rows, catalogueId);
}

std::map<int, std::string> slotNames(const DatabaseDocuments::Json& rows) {
  return collectNames(rows, [](const DatabaseDocuments::Json& row, std::size_t slot) {
    return row.is_object() && std::in_range<int>(slot) ? static_cast<int>(slot) : 0;
  });
}

bool validSystem(const DatabaseDocuments::Json& system) {
  if (!system.is_object()) {
    return false;
  }

  for (const auto* key : {"elements", "weaponTypes", "armorTypes", "skillTypes", "equipTypes", "variables", "switches"}) {
    const auto names = system.find(key);
    if (names == system.end()) {
      continue;
    }

    if (!names->is_array() || !std::ranges::all_of(*names, [](const auto& name) {
          return name.is_string();
        })) {
      return false;
    }
  }

  const auto terms = system.find("terms");
  const auto title = system.find("gameTitle");
  return (terms == system.end() || terms->is_object()) && (title == system.end() || title->is_string());
}

namespace {
const DatabaseDocuments::Json* systemNameList(const DatabaseDocuments::Json& system, std::string_view key) {
  if (key != "switches" && key != "variables") {
    return nullptr;
  }

  const auto names = system.find(key);
  if (names == system.end() || !names->is_array() || names->empty() || !names->front().is_string() || !std::in_range<int>(names->size() - 1)) {
    return nullptr;
  }

  return &*names;
}
} // namespace

bool readSystemNames(const DatabaseDocuments::Json& system, std::string_view key, SystemNames& labels) {
  const auto* names = systemNameList(system, key);
  if (names == nullptr) {
    return false;
  }

  SystemNames result;
  for (std::size_t slot = 1; slot < names->size(); ++slot) {
    const auto* name = names->at(slot).get_ptr<const std::string*>();
    if (name == nullptr) {
      return false;
    }

    result.emplace_hint(result.end(), static_cast<int>(slot), *name);
  }

  labels.swap(result);
  return true;
}

std::optional<DatabaseDocuments::Json> replaceSystemNames(const DatabaseDocuments::Json& system, std::string_view key, const SystemNames& before, const SystemNames& after) {
  if (after.empty() || after.begin()->first != 1 || !std::cmp_equal(after.rbegin()->first, after.size())) {
    return std::nullopt;
  }

  const auto* names = systemNameList(system, key);
  if (names == nullptr || names->size() != before.size() + 1) {
    return std::nullopt;
  }

  for (const auto& [id, name] : before) {
    if (id <= 0 || std::cmp_greater_equal(id, names->size()) || names->at(static_cast<std::size_t>(id)) != name) {
      return std::nullopt;
    }
  }

  auto updated = DatabaseDocuments::Json::array({names->front()});
  for (const auto& [id, name] : after) {
    updated.push_back(name);
  }

  return updated;
}

DatabaseDocuments::Json blankRecord(std::string_view file, bool mz) {
  using Json = DatabaseDocuments::Json;
  const EditStamp::Loading loading;

  if (file == files::CLASSES) {
    Class job;
    job.setExpParams({30, 20, 30, 30});
    return job;
  }

  if (file == files::SKILLS) {
    Skill skill;
    skill.damage().setFormula("0");
    skill.damage().setVariance(20);
    skill.setRepeats(1);
    skill.setScope(Scope::_1_Enemy);
    skill.setStypeId(1);
    skill.setSuccessRate(100);
    Json row = skill;
    if (mz) {
      row.update(Json{{"messageType", 1}});
    }

    return row;
  }

  if (file == files::WEAPONS) {
    Weapon weapon;
    weapon.setEtypeId(1);
    return weapon;
  }

  if (file == files::ARMORS) {
    Armor armor;
    armor.setEtypeId(2);
    return armor;
  }

  if (file == files::ENEMIES) {
    Enemy enemy;
    enemy.setParams({100, 0, 10, 10, 10, 10, 10, 10});
    Json row = enemy;
    const Json drop{{"kind", 0}, {"dataId", 1}, {"denominator", 1}};
    row.at("dropItems") = {drop, drop, drop};
    return row;
  }

  if (file == files::STATES) {
    State state;
    state.setChanceByDamage(100);
    state.setMaxTurns(1);
    state.setMinTurns(1);
    state.setPriority(50);
    state.setStepsToRemove(100);
    Json row = state;
    if (mz) {
      row.update(Json{{"messageType", 1}});
    }

    return row;
  }

  if (file == files::ANIMATIONS) {
    Animation animation;
    if (mz) {
      animation.setEffect(Animation::Effect{});
    } else {
      animation.setPosition(Position::Center);
      animation.setFrames({{}});
    }

    return animation;
  }

  if (file == files::TROOPS) {
    Json row = Troop{};
    row.at("pages") = Json::array({TroopPages::blank()});
    return row;
  }

  if (file == files::COMMON_EVENTS) {
    CommonEvent event;
    event.commands().emplace_back(std::make_shared<EventDummy>(0));
    event.setSwitchId(1);
    return event;
  }

  return nullptr;
}
} // namespace rpgm
