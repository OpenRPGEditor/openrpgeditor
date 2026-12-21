#include "Database/Actor.hpp"
#include "Database/Animation.hpp"
#include "Database/Armor.hpp"
#include "Database/Audio.hpp"
#include "Database/Battler.hpp"
#include "Database/Class.hpp"
#include "Database/Damage.hpp"
#include "Database/Effect.hpp"
#include "Database/Enemy.hpp"
#include "Database/Item.hpp"
#include "Database/Messages.hpp"
#include "Database/Skill.hpp"
#include "Database/State.hpp"
#include "Database/System.hpp"
#include "Database/Template.hpp"
#include "Database/Terms.hpp"
#include "Database/Trait.hpp"
#include "Database/Troop.hpp"
#include "Database/Vehicle.hpp"
#include "Database/Weapon.hpp"
#include <concepts>
#include <nlohmann/json.hpp>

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

  return 0;
}
