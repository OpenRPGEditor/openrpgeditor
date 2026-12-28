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
#include "Database/Skill.hpp"
#include "Database/State.hpp"
#include "Database/Troop.hpp"
#include "Database/TroopPages.hpp"
#include "Database/Weapon.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <nlohmann/json.hpp>
#include <string_view>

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
