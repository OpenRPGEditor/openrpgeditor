#pragma once
#include "Database/ColorFormatter.hpp"
class CommandRows;
#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace editor {
class CommandDocument {
public:
  CommandDocument();
  ~CommandDocument();
  [[nodiscard]] const CommandRows& rows() const;

  void setTroopMembers(std::vector<std::string> names);
  void setEventContext(const nlohmann::ordered_json* events, const nlohmann::ordered_json& draft);
  void load(const nlohmann::ordered_json& list);
  void refreshEventName(int id);
  void onLineChanged(std::function<void(int)> update);

  struct Line {
    int step{};
    std::vector<ColorFormatter::Run> runs;
  };

  [[nodiscard]] const Line& line(int index) const;

private:
  struct State;
  std::unique_ptr<State> m_state;
};
} // namespace editor
