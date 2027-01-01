#pragma once

#include <span>
#include <string>

struct Database;

namespace rpgm {
// Like Database::EventNameScope, keep unsaved names local to one formatting pass.
class TroopNameScope final {
public:
  TroopNameScope(const Database& database, std::span<const std::string> names);
  ~TroopNameScope();
  TroopNameScope(const TroopNameScope&) = delete;
  TroopNameScope& operator=(const TroopNameScope&) = delete;
  TroopNameScope(TroopNameScope&&) = delete;
  TroopNameScope& operator=(TroopNameScope&&) = delete;

  [[nodiscard]] static std::string label(const Database& database, int troopId, int slot);

private:
  static thread_local const TroopNameScope* current;
  const Database& m_database;
  std::span<const std::string> m_names;
  const TroopNameScope* m_previous;
};
} // namespace rpgm
