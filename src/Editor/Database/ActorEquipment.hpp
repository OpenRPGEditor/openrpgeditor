#ifndef ORE_ACTOR_EQUIPMENT_HPP
#define ORE_ACTOR_EQUIPMENT_HPP

#include "Database/ActorDocument.hpp"
#include "Database/Globals.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <cstddef>
#include <unordered_set>
#include <utility>

namespace editor {
// Resolve actor and class traits once, even when a picker lists thousands of items.
class ActorEquipment {
public:
  ActorEquipment(const ProjectFiles::ActorDocument::Record& actor, const record::Json& classes) {
    collect(actor.traits());
    const auto& job = record::at(classes, static_cast<std::size_t>(actor.classId));
    collect(record::field(job, "traits"));
  }

  [[nodiscard]] int type(int slot) const {
    constexpr int offHand = 1;
    return slot == offHand && m_dual ? WEAPON : slot + 1;
  }

  [[nodiscard]] bool allows(int type, const record::Json& item) const {
    if (m_sealed.contains(type) || !item.is_object()) {
      return false;
    }

    if (type == WEAPON) {
      return m_weapons.contains(record::integer(item, "wtypeId"));
    }

    return record::integer(item, "etypeId") == type && m_armors.contains(record::integer(item, "atypeId"));
  }

  static constexpr int WEAPON = 1;

private:
  void collect(const record::Json& traits) {
    if (!traits.is_array()) {
      return;
    }

    for (const auto& trait : traits) {
      const int id = record::integer(trait, "dataId");
      if (id <= 0) {
        continue;
      }

      const int code = record::integer(trait, "code");
      if (code == std::to_underlying(TraitCode::Equip_Weapon)) {
        m_weapons.insert(id);
      } else if (code == std::to_underlying(TraitCode::Equip_Armor)) {
        m_armors.insert(id);
      } else if (code == std::to_underlying(TraitCode::Seal_Equip)) {
        m_sealed.insert(id);
      } else if (code == std::to_underlying(TraitCode::Slot_Type) && id == 1) {
        m_dual = true;
      }
    }
  }

  std::unordered_set<int> m_weapons;
  std::unordered_set<int> m_armors;
  std::unordered_set<int> m_sealed;
  bool m_dual{};
};
} // namespace editor

#endif
