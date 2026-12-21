#pragma once

#include "Editor/Map/Commands/EventCommands.hpp"
#include <optional>
#include <string_view>

namespace editor {
// A saved preset is a complete command list. Only its outer end marker
// belongs to the source page. Keep branch ends and plugin fields intact.
inline std::optional<EventCommandEditor::Json> commandPreset(std::string_view source) {
  using Json = EventCommandEditor::Json;
  auto rows = Json::parse(source, nullptr, false);
  if (!rows.is_array() || rows.empty()) {
    return std::nullopt;
  }

  for (const auto& row : rows) {
    const auto parameters = row.find("parameters");
    if (parameters == row.end() || !parameters->is_array()) {
      return std::nullopt;
    }
  }

  if (rows.back().contains("code") && rows.back()["code"] == 0 && (!rows.back().contains("indent") || rows.back()["indent"] == 0)) {
    rows.erase(rows.end() - 1);
  }

  auto probe = Json::array();
  if (EventCommandEditor(probe).insert(0, rows) < 0) {
    return std::nullopt;
  }

  return rows;
}
} // namespace editor
