#pragma once
#include "Database/ColorFormatter.hpp"
#include <filesystem>
#include <memory>
#include <nlohmann/json_fwd.hpp>

namespace editor {
class CommandDocument {
public:
  CommandDocument();
  ~CommandDocument();
  void prepareProject(const std::filesystem::path& data, bool mz, const nlohmann::ordered_json* tilesetsIndex = nullptr, const nlohmann::ordered_json* eventsIndex = nullptr);
  void setProject(const std::filesystem::path& data, bool mz);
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
