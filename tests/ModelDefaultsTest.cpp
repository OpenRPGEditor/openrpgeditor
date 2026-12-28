#include "Database/Actor.hpp"
#include "Database/Animation.hpp"
#include "Database/Armor.hpp"
#include "Database/Audio.hpp"
#include "Database/Battler.hpp"
#include "Database/Class.hpp"
#include "Database/Damage.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseRecord.hpp"
#include "Database/EditStamp.hpp"
#include "Database/Effect.hpp"
#include "Database/Enemy.hpp"
#include "Database/Item.hpp"
#include "Database/ItemDocument.hpp"
#include "Database/ItemFields.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/Messages.hpp"
#include "Database/Skill.hpp"
#include "Database/State.hpp"
#include "Database/System.hpp"
#include "Database/Template.hpp"
#include "Database/Terms.hpp"
#include "Database/Trait.hpp"
#include "Database/Troop.hpp"
#include "Database/TroopPages.hpp"
#include "Database/Vehicle.hpp"
#include "Database/Weapon.hpp"
#include <concepts>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <string>

namespace {
using Json = nlohmann::ordered_json;

static_assert(std::default_initializable<Actor>);
static_assert(std::default_initializable<Animation>);
static_assert(std::default_initializable<Animation::Color>);
static_assert(std::default_initializable<Animation::FramePart>);
static_assert(std::default_initializable<Animation::Timing>);
static_assert(std::default_initializable<Armor>);
static_assert(std::default_initializable<Audio>);
static_assert(std::default_initializable<Battler>);
static_assert(std::default_initializable<Class>);
static_assert(std::default_initializable<Class::Learning>);
static_assert(std::default_initializable<Damage>);
static_assert(std::default_initializable<Effect>);
static_assert(std::default_initializable<Enemy>);
static_assert(std::default_initializable<Enemy::Action>);
static_assert(std::default_initializable<Enemy::DropItem>);
static_assert(std::default_initializable<Item>);
static_assert(std::default_initializable<Messages>);
static_assert(std::default_initializable<Skill>);
static_assert(std::default_initializable<State>);
static_assert(std::default_initializable<System>);
static_assert(std::default_initializable<System::Motion>);
static_assert(std::default_initializable<Template>);
static_assert(std::default_initializable<Terms>);
static_assert(std::default_initializable<Trait>);
static_assert(std::default_initializable<Troop>);
static_assert(std::default_initializable<Troop::Conditions>);
static_assert(std::default_initializable<Troop::Member>);
static_assert(std::default_initializable<Troop::Page>);
static_assert(std::default_initializable<Vehicle>);
static_assert(std::default_initializable<Weapon>);

struct MessageObserver {
  int changes{};
  bool stored{};

  void changed(Messages* messages, const std::string& text) {
    ++changes;
    stored = messages->actionFailure() == text;
  }
};

bool checkMessages() {
  const Json source{{"touchUI", "Touch"}, {"actionFailure", "Missed %1!"}, {"custom", {{"text", "%2"}}}, {"autosave", "Auto"}, {"actorDamage", "%1 lost %2"}};
  auto messages = source.get<Messages>();
  MessageObserver observer;
  messages.actionFailureModified().connect<&MessageObserver::changed>(&observer);
  const bool roundTrip = Json(messages) == source;
  messages.setActionFailure("No effect on %1");
  messages.setActionFailure("No effect on %1");
  const bool edited = observer.stored && observer.changes == 1 && messages.hasPendingChanges() && messages.isModified();
  if (!roundTrip || !edited) {
    std::println(stderr, "Round trip {}, stored before notification {}, notifications {}", roundTrip, observer.stored, observer.changes);
    return false;
  }

  messages.restoreOriginal();
  if (messages.isModified() || Json(messages) != source) {
    return false;
  }

  messages.setActionFailure("%1 escaped!");
  messages.acceptChanges();
  messages.setActionFailure("Again");
  messages.restoreOriginal();
  auto expected = source;
  expected.at("actionFailure") = "%1 escaped!";
  if (messages.hasPendingChanges() || !messages.isModified() || Json(messages) != expected) {
    return false;
  }

  messages.markSaved();
  if (messages.isModified() || Json(expected.get<Messages>()) != expected || messages.touchUI() != "Touch" || messages.autosave() != "Auto") {
    return false;
  }

  messages.setTouchUI("Tap");
  messages.setAutosave("Quick save");
  if (Json(messages).at("touchUI") != "Tap" || Json(messages).at("autosave") != "Quick save") {
    return false;
  }

  messages.restoreOriginal();
  if (Json(messages) != expected) {
    return false;
  }

  const Json mv{{"actionFailure", "Miss"}, {"bgmVolume", ""}, {"victory", nullptr}};
  mv.get_to(messages);
  if (Json(messages) != mv || !messages.touchUI().empty() || !messages.autosave().empty()) {
    return false;
  }

  messages.setAutosave("Save");
  messages.restoreOriginal();
  const Json fresh = Messages{};
  return Json(messages) == mv && fresh.size() == 51 && !fresh.contains("touchUI") && !fresh.contains("autosave");
}

bool checkOversizedFields() {
  const auto overflow = std::numeric_limits<Json::number_unsigned_t>::max();
  const auto rows = Json::array({nullptr, {{"id", overflow}, {"iconIndex", overflow}}});
  rpgm::ItemDocument items;
  if (!items.load(std::make_shared<rpgm::JsonTransaction>(rows, rows.dump())) || items.id(1) != 1 || rpgm::ItemFields(items, 1).number("iconIndex", 17) != 17 || items.rows() != rows) {
    return false;
  }

  const auto conditions = rpgm::TroopPages::conditions({{"turnA", overflow}, {"turnValid", true}});
  if (conditions.at("turnA") != 0 || conditions.at("turnValid") != true) {
    return false;
  }

  Animation animation;
  const auto cell = Json::array({0, overflow, 0, 100, 0, 0, 255, 0});
  return !animation.read({{"frames", Json::array({Json::array({cell})})}}) && !animation.read({{"rotation", {{"x", overflow}}}}) && animation.read({{"rotation", {{"x", 0.25}}}});
}

bool checkBlankRecords() {
  const auto stamp = EditStamp::current();
  for (const bool mz : {false, true}) {
    const auto skill = rpgm::blankRecord(rpgm::files::SKILLS, mz);
    const auto state = rpgm::blankRecord(rpgm::files::STATES, mz);
    if (skill.at("damage").at("formula") != "0" || skill.at("damage").at("variance") != 20 || skill.contains("messageType") != mz || state.contains("messageType") != mz) {
      return false;
    }

    const auto animation = rpgm::blankRecord(rpgm::files::ANIMATIONS, mz);
    if (animation.contains("effectName") != mz || animation.contains("frames") == mz) {
      return false;
    }
  }

  return rpgm::blankRecord({}, false).is_null() && EditStamp::current() == stamp && !EditStamp::loading();
}

template <typename T>
bool sparseRecord() {
  // A local record and a value-initialized serializer row must supply the same defaults.
  T local;
  const Json expected = T{};
  Json::object().get_to(local);
  const Json written = local;
  return written == expected && Json(written.get<T>()) == written && !local.isModified();
}
} // namespace

int main() {
  if (!sparseRecord<Item>() || !sparseRecord<Skill>() || !sparseRecord<Damage>() || !sparseRecord<Weapon>()) {
    return 1;
  }

  if (!sparseRecord<Actor>() || !sparseRecord<Enemy>() || !sparseRecord<Enemy::DropItem>() || !sparseRecord<Troop>() || !sparseRecord<State>()) {
    return 2;
  }

  if (!sparseRecord<Vehicle>() || !sparseRecord<Audio>() || !sparseRecord<Template>()) {
    return 3;
  }

  Skill skill;
  Json{{"id", 12}, {"damage", {{"elementId", 2}}}}.get_to(skill);
  if (skill.id() != 12 || skill.damage().elementId() != 2 || skill.damage().critical() || skill.damage().variance() != 0) {
    return 4;
  }

  const Troop::Page page{};
  if (page.span() != 0) {
    return 5;
  }

  if (!checkMessages()) {
    return 6;
  }

  if (!checkBlankRecords()) {
    return 7;
  }

  if (!checkOversizedFields()) {
    return 8;
  }

  return 0;
}
