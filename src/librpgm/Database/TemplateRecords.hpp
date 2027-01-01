#pragma once

#include "Database/JsonInteger.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Database/Template.hpp"
#include "Database/TemplateColor.hpp"
#include <algorithm>
#include <cstddef>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rpgm {
class TemplateRecords {
  using Json = nlohmann::ordered_json;
  using Type = Template::TemplateType;

public:
  [[nodiscard]] static std::optional<Template> read(const Json& item) {
    if (!validTemplate(item)) {
      return {};
    }

    return item.get<Template>();
  }

  [[nodiscard]] static Json converted(Json item, Type type) {
    if (!validTemplate(item) || (item.contains("type") && item.at("type") == Type::Event) || (type != Type::Command && !TemplateColor::supports(type))) {
      return nullptr;
    }

    item.update(Json{{"type", type}});
    if (TemplateColor::supports(type)) {
      auto values = TemplateColor::parameters(type, item.value("parameters", Json::array()));
      item.update(Json{{"parameters", std::move(values)}});
    }

    return item;
  }

  // Slots are one-based positions in the complete document, independent of imported IDs.
  [[nodiscard]] static std::optional<std::string_view> eventName(const Json& records, int slot);
  [[nodiscard]] static Json readEvent(const Json& records, int slot);
  // Slot zero creates a record. Existing slots keep their metadata and extension fields.
  [[nodiscard]] static Json eventRecord(const Json& records, int slot, std::string_view name, const Json& event);

  [[nodiscard]] static Json create(const Json& records, std::string_view name, Type type = Type::Command, std::string_view commands = {}) {
    if (!records.is_array() || std::cmp_greater_equal(records.size(), std::numeric_limits<int>::max())) {
      return nullptr;
    }

    // Prefer the next one-based slot. Imported IDs can already occupy it.
    std::vector<bool> used(records.size() + 1);
    for (const auto& record : records) {
      const auto field = record.find("id");
      if (field != record.end() && fitsInt(*field)) {
        const int id = field->get<int>();
        if (id > 0 && std::cmp_less_equal(id, used.size())) {
          used.at(static_cast<std::size_t>(id - 1)) = true;
        }
      }
    }

    int id = static_cast<int>(used.size());
    if (used.back()) {
      id = static_cast<int>(std::ranges::find(used, false) - used.begin()) + 1;
    }

    return Template(id, name, "", type, commands, {});
  }

  // Deleting a template restores positional IDs, including imported rows before the deletion.
  [[nodiscard]] static Json without(Json records, std::size_t index) {
    if (!records.is_array() || index >= records.size() || std::cmp_greater(records.size(), std::numeric_limits<int>::max())) {
      return nullptr;
    }

    records.erase(index);
    int id = 0;
    for (auto& record : records) {
      if (!record.is_object()) {
        return nullptr;
      }

      record.update(Json{{"id", ++id}});
    }

    return records;
  }
};
} // namespace rpgm
