#ifndef RPGM_EVENT_PAGES_HPP
#define RPGM_EVENT_PAGES_HPP

#include <algorithm>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace rpgm {
// A view of a draft event. Reacquire the array after undo replaces the draft.
// Move complete records so fields supplied by engine plugins survive edits.
class EventPages {
public:
  using Json = nlohmann::ordered_json;

  explicit EventPages(Json& event)
  : m_event(&event) {}

  [[nodiscard]] int count() const {
    const auto* rows = records();
    return rows != nullptr ? static_cast<int>(rows->size()) : 0;
  }

  [[nodiscard]] bool canInsert() const {
    return m_event->is_object() && (!m_event->contains("pages") || records() != nullptr);
  }

  [[nodiscard]] Json* page(int index) const {
    auto* rows = records();
    if (rows == nullptr || index < 0 || static_cast<std::size_t>(index) >= rows->size()) {
      return nullptr;
    }

    auto& row = rows->at(static_cast<std::size_t>(index));
    return row.is_object() ? &row : nullptr;
  }

  [[nodiscard]] std::string name(int index) const {
    const auto* row = page(index);
    if (row == nullptr) {
      return {};
    }

    const auto field = row->find("name");
    return field != row->end() && field->is_string() ? field->get<std::string>() : std::string{};
  }

  [[nodiscard]] bool setName(int index, std::string_view name) const {
    auto* row = page(index);
    if (row == nullptr) {
      return false;
    }

    row->update({{"name", name}});
    return true;
  }

  bool insert(int index, Json row) {
    if (!row.is_object() || !canInsert() || index < 0 || index > count()) {
      return false;
    }

    if (!m_event->contains("pages")) {
      m_event->emplace("pages", Json::array());
    }

    auto& rows = m_event->at("pages");
    rows.insert(rows.begin() + index, std::move(row));
    return true;
  }

  bool remove(int index) {
    auto* rows = records();
    if (rows == nullptr || index < 0 || static_cast<std::size_t>(index) >= rows->size()) {
      return false;
    }

    rows->erase(rows->begin() + index);
    return true;
  }

  bool move(int from, int to) {
    auto* rows = records();
    if (rows == nullptr || from == to || from < 0 || to < 0 || static_cast<std::size_t>(std::max(from, to)) >= rows->size()) {
      return false;
    }

    const auto first = rows->begin();
    if (from < to) {
      std::rotate(first + from, first + from + 1, first + to + 1);
    } else {
      std::rotate(first + to, first + from, first + from + 1);
    }

    return true;
  }

private:
  [[nodiscard]] Json::array_t* records() const {
    const auto rows = m_event->find("pages");
    return rows == m_event->end() ? nullptr : rows->get_ptr<Json::array_t*>();
  }

  Json* m_event;
};
} // namespace rpgm

#endif
