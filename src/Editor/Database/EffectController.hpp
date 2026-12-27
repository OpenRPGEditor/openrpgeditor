#ifndef ORE_EFFECT_CONTROLLER_HPP
#define ORE_EFFECT_CONTROLLER_HPP

#include "Editor/Database/RecordSelection.hpp"
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace editor::record {
class EffectController {
public:
  // A different record can have identical entries, including an empty list.
  [[nodiscard]] bool bind(const Selection& selected, std::string_view key) {
    const auto watch = selected.pages.watchRecord(selected.path);
    const auto& object = selected.value();
    const bool reset = !matches(selected, watch) || m_key != key;
    m_document = watch.document;
    m_path = selected.path;
    m_key = key;
    m_id = integer(object, "id");
    m_original = field(object, key);
    return reset;
  }

  [[nodiscard]] const Json& entries() const {
    return m_original;
  }

  [[nodiscard]] bool apply(const Selection& selected, Json entries) {
    // Only this array is replaced. Edits to other fields can safely coexist.
    if (!entries.is_array() || !matches(selected, selected.pages.watchRecord(selected.path)) || field(selected.value(), m_key) != m_original) {
      return false;
    }

    if (!selected.set(m_key, std::move(entries))) {
      return false;
    }

    m_original = field(selected.value(), m_key);
    return true;
  }

private:
  [[nodiscard]] bool matches(const Selection& selected, const DatabasePages::RecordWatch& watch) const {
    return watch.valid() && watch.document.lock() == m_document.lock() && m_path == selected.path && selected.value().is_object() && integer(selected.value(), "id") == m_id;
  }

  std::weak_ptr<const void> m_document;
  std::string m_path;
  std::string m_key;
  int m_id{};
  Json m_original;
};
} // namespace editor::record

#endif
