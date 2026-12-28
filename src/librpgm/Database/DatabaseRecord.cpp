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
#include <memory>
#include <nlohmann/json.hpp>
#include <string_view>

namespace rpgm {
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
