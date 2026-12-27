#ifndef RPGM_DATABASE_CLASS_LEARNINGS_HPP
#define RPGM_DATABASE_CLASS_LEARNINGS_HPP

#include "Database/Class.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string_view>

namespace rpgm {
class ClassLearnings {
public:
  using Json = nlohmann::ordered_json;

  explicit ClassLearnings(const Json& record)
  : m_record(&record) {}

  ClassLearnings(Json&&) = delete;

  [[nodiscard]] std::size_t size() const {
    const auto* list = rows();
    return list != nullptr ? list->size() : 0;
  }

  [[nodiscard]] Class::Learning at(std::size_t index) const {
    const auto* list = rows();
    Class::Learning result;
    if (list != nullptr && index < list->size()) {
      from_json(list->at(index), result);
    }

    return result;
  }

  // Return a replacement for just the learnings field. Leave other rows and
  // plugin keys on the edited row intact, including their original key order.
  [[nodiscard]] std::optional<Json> withLearning(int index, const Class::Learning& entry, int* position = nullptr) const {
    const auto* source = rows();
    if (!m_record->is_object() || (source == nullptr && m_record->contains("learnings") && !m_record->at("learnings").is_null())) {
      return std::nullopt;
    }

    if (index < -1 || (index >= 0 && (source == nullptr || static_cast<std::size_t>(index) >= source->size() || !source->at(index).is_object()))) {
      return std::nullopt;
    }

    auto list = source != nullptr ? *source : Json::array();
    if (index == -1) {
      list.push_back(entry);
    } else {
      const auto previous = at(static_cast<std::size_t>(index));
      auto& row = list.at(index);
      if (entry.skillId() != previous.skillId()) {
        row.update(Json{{"skillId", entry.skillId()}});
      }

      if (entry.note() != previous.note()) {
        row.update(Json{{"note", entry.note()}});
      }

      if (entry.level() == previous.level()) {
        if (position != nullptr) {
          *position = index;
        }

        return list;
      }

      row.update(Json{{"level", entry.level()}});
    }

    // Track the edited row across the stable sort, even for identical learnings.
    if (position != nullptr) {
      const auto slot = index < 0 ? list.size() - 1 : static_cast<std::size_t>(index);
      int rank = 0;
      for (std::size_t row = 0; row < list.size(); ++row) {
        const int level = number(list.at(row), "level");
        if (level < entry.level() || (level == entry.level() && row < slot)) {
          ++rank;
        }
      }

      *position = rank;
    }

    std::ranges::stable_sort(list.get_ref<Json::array_t&>(), [](const Json& left, const Json& right) {
      return number(left, "level") < number(right, "level");
    });
    return list;
  }

  [[nodiscard]] std::optional<Json> withoutLearning(int index) const {
    const auto* source = rows();
    if (source == nullptr || index < 0 || static_cast<std::size_t>(index) >= source->size()) {
      return std::nullopt;
    }

    auto list = *source;
    list.erase(static_cast<std::size_t>(index));
    return list;
  }

  [[nodiscard]] static int number(const Json& entry, std::string_view key, int fallback = 0) {
    const auto value = entry.find(key);
    return value != entry.end() && value->is_number_integer() && *value >= std::numeric_limits<int>::min() && *value <= std::numeric_limits<int>::max() ? value->get<int>() : fallback;
  }

private:
  [[nodiscard]] const Json* rows() const {
    const auto list = m_record->find("learnings");
    return list != m_record->end() && list->is_array() ? &*list : nullptr;
  }

  const Json* m_record;
};
} // namespace rpgm

#endif
