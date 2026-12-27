#ifndef RPGM_TROOP_PAGES_HPP
#define RPGM_TROOP_PAGES_HPP

#include "Database/EventCode.hpp"
#include "Database/Troop.hpp"
#include <cstddef>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <utility>

namespace rpgm {
class TroopPages {
public:
  using Json = nlohmann::ordered_json;

  explicit TroopPages(const Json& troop)
  : m_troop(&troop) {}

  TroopPages(Json&&) = delete;

  [[nodiscard]] static Json blank() {
    Json page = Troop::Page{};
    page.at("list").push_back({{"code", std::to_underlying(EventCode::Event_Dummy)}, {"indent", 0}, {"parameters", Json::array()}});
    return page;
  }

  [[nodiscard]] int count() const {
    const auto& list = pages();
    return list.is_array() ? static_cast<int>(list.size()) : 0;
  }

  [[nodiscard]] const Json& at(int index) const {
    static const Json empty;
    return valid(index) ? pages().at(index) : empty;
  }

  [[nodiscard]] std::optional<Json> inserted(int index, const Json& page) const {
    const auto& source = pages();
    if (!m_troop->is_object() || !page.is_object() || (!source.is_null() && !source.is_array()) || index < 0 || index > count()) {
      return std::nullopt;
    }

    auto list = source.is_null() ? Json::array() : source;
    list.insert(list.begin() + index, page);
    return list;
  }

  [[nodiscard]] std::optional<Json> moved(int source, int target) const {
    if (!valid(source) || !valid(target)) {
      return std::nullopt;
    }

    auto list = pages();
    const auto page = std::move(list.at(source));
    list.erase(static_cast<std::size_t>(source));
    list.insert(list.begin() + target, page);
    return list;
  }

  [[nodiscard]] std::optional<Json> removed(int index) const {
    if (!valid(index) || count() <= 1) {
      return std::nullopt;
    }

    auto list = pages();
    list.erase(static_cast<std::size_t>(index));
    return list;
  }

  [[nodiscard]] std::optional<Json> cleared(int index) const {
    if (!at(index).is_object()) {
      return std::nullopt;
    }

    auto list = pages();
    auto& page = list.at(index);
    if (page.contains("conditions") && !page.at("conditions").is_object()) {
      page.at("conditions") = Json::object();
    }

    page.update(blank(), true);
    return list;
  }

  // Decode only known fields. Preserve sparse and plugin-owned values in the original page.
  [[nodiscard]] static Json conditions(const Json& source) {
    Json values = Troop::Conditions{};
    for (auto entry = values.begin(); entry != values.end(); ++entry) {
      auto& value = entry.value();
      const auto item = source.find(entry.key());
      if (item == source.end()) {
        continue;
      }

      if ((value.is_boolean() && item->is_boolean()) ||
          (value.is_number_integer() && item->is_number_integer() && *item >= std::numeric_limits<int>::min() && *item <= std::numeric_limits<int>::max())) {
        value = *item;
      }
    }

    return values;
  }

private:
  [[nodiscard]] const Json& pages() const {
    static const Json empty;
    const auto list = m_troop->find("pages");
    return list != m_troop->end() ? *list : empty;
  }

  [[nodiscard]] bool valid(int index) const {
    return index >= 0 && index < count();
  }

  const Json* m_troop;
};
} // namespace rpgm

#endif
