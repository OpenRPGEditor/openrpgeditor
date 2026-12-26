#ifndef RPGM_DATABASE_ITEM_FIELDS_HPP
#define RPGM_DATABASE_ITEM_FIELDS_HPP

#include "Database/Globals.hpp"
#include "Database/ItemDocument.hpp"
#include <cstddef>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace rpgm {
// Borrows one record until the document is edited.
class ItemFields {
public:
  using Json = ItemDocument::Json;

  ItemFields(const ItemDocument& document, int slot)
  : m_row(slot > 0 && slot <= document.maximum() ? &document.rows().at(static_cast<std::size_t>(slot)) : nullptr) {}

  [[nodiscard]] bool valid() const {
    return m_row != nullptr && m_row->is_object();
  }

  [[nodiscard]] ItemFields damage() const {
    return ItemFields(field("damage"));
  }

  [[nodiscard]] bool acceptsDamageField(std::string_view key) const {
    const auto details = damage();
    if (!details.valid()) {
      return field("damage").is_null();
    }

    // Older partial records can have a formula without a type.
    return key == "type" || details.field("type") != std::to_underlying(DamageType::None);
  }

  [[nodiscard]] Json withDamageField(const std::string& key, Json value) const {
    if (!valid() || !acceptsDamageField(key)) {
      return {};
    }

    auto result = field("damage");
    if (result.is_null()) {
      result = Json::object();
    }

    result.update(Json{{key, std::move(value)}});
    return result;
  }

  [[nodiscard]] int number(std::string_view key, int fallback = 0) const {
    const auto& value = field(key);
    return value.is_number_integer() && value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max() ? value.get<int>() : fallback;
  }

  [[nodiscard]] std::string_view text(std::string_view key) const {
    const auto& value = field(key);
    return value.is_string() ? std::string_view(value.get_ref<const std::string&>()) : std::string_view{};
  }

  [[nodiscard]] bool flag(std::string_view key) const {
    return field(key) == true;
  }

  [[nodiscard]] const Json& effects() const {
    return field("effects");
  }

private:
  explicit ItemFields(const Json& row)
  : m_row(&row) {}

  [[nodiscard]] const Json& field(std::string_view key) const {
    static const Json missing;
    if (!valid()) {
      return missing;
    }

    const auto entry = m_row->find(key);
    return entry == m_row->end() ? missing : *entry;
  }

  const Json* m_row;
};
} // namespace rpgm

#endif
