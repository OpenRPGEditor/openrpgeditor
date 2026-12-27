#ifndef ORE_BATTLE_TEST_HPP
#define ORE_BATTLE_TEST_HPP

#include "Database/DatabaseDocuments.hpp"
#include "glacier/core/Process.hpp"
#include <filesystem>
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace editor {
// NW.js runs from a private directory. The editor never writes Test_*.json
// into the open project or changes the database's save point.
class BattleTest final {
public:
  using Overlay = std::function<void(std::string_view, nlohmann::ordered_json&)>;
  BattleTest() = default;
  BattleTest(const BattleTest&) = delete;
  BattleTest& operator=(const BattleTest&) = delete;
  BattleTest(BattleTest&&) = delete;
  BattleTest& operator=(BattleTest&&) = delete;
  ~BattleTest();

  bool prepare(rpgm::DatabaseDocuments& documents, int troopId, const Overlay& overlay = {});
  bool launch(std::string_view saved = {});
  void poll();

  [[nodiscard]] bool running() const {
    return m_running;
  }

  [[nodiscard]] const std::filesystem::path& directory() const {
    return m_directory;
  }

  [[nodiscard]] const std::string& error() const {
    return m_error;
  }

private:
  void clear();
  bool fail(std::string reason);
  glacier::Process m_process;
  bool m_running{};
  std::filesystem::path m_directory;
  std::string m_error;
};
} // namespace editor

#endif
