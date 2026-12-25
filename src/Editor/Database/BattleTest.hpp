#pragma once

#include "Database/DatabaseDocuments.hpp"
#include <functional>

struct SDL_Process;

namespace editor {
// NW.js runs from a private directory. The editor never writes Test_*.json
// into the open project or changes the database's save point.
class BattleTest final {
public:
  using Overlay = std::function<void(std::string_view, nlohmann::ordered_json&)>;
  BattleTest() = default;
  BattleTest(const BattleTest&) = delete;
  BattleTest& operator=(const BattleTest&) = delete;
  ~BattleTest();

  bool prepare(rpgm::DatabaseDocuments& documents, int troopId, const Overlay& overlay = {});
  bool launch();
  void poll();

  [[nodiscard]] bool running() const {
    return m_process;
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
  SDL_Process* m_process{};
  std::filesystem::path m_directory;
  std::string m_error;
};
} // namespace editor
