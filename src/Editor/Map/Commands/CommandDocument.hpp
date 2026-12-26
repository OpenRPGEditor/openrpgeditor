#pragma once
#include "Database/ColorFormatter.hpp"
class CommandRows;
#include <memory>
#include <nlohmann/json_fwd.hpp>

namespace editor {
class CommandDocument {
public:
  CommandDocument();
  ~CommandDocument();
  [[nodiscard]] const CommandRows& rows() const;

  void load(const nlohmann::ordered_json& list);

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
