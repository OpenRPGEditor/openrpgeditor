#ifndef DATABASE_TROOPFORMATION_HPP
#define DATABASE_TROOPFORMATION_HPP

#include "Database/Troop.hpp"

#include <functional>
#include <nlohmann/json.hpp>
#include <vector>

namespace ProjectFiles {
// Keep the original slots, including nulls and plugin properties. Battle
// commands and troop conditions address members by their position.
class TroopFormation {
public:
  using Json = nlohmann::ordered_json;

  struct Skills {
    const Json* records{};
    bool mz{};
  };

  using SkillLookup = std::function<Skills()>;

  // Remove a member and update the page references in the same troop draft.
  [[nodiscard]] static bool removeMember(Json& troop, int index, const SkillLookup& skills = {});

  void load(const Json& troop);
  [[nodiscard]] Json records() const;

  [[nodiscard]] int size() const {
    return static_cast<int>(m_slots.size());
  }

  [[nodiscard]] bool empty() const {
    return m_slots.empty();
  }

  [[nodiscard]] bool valid(int index) const;
  [[nodiscard]] const Troop::Member& member(int index) const;
  [[nodiscard]] std::vector<int> enemyIds() const;

  void clear() {
    m_slots.clear();
  }

  void append(int enemyId);
  void remove(int index);
  void place(int index, int horizontal, int vertical);
  void setHidden(int index, bool hidden);

private:
  struct Slot {
    Troop::Member member;
    Json source;
  };

  std::vector<Slot> m_slots;
};
} // namespace ProjectFiles

#endif
