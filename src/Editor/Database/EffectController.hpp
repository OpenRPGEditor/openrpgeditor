#ifndef ORE_EFFECT_CONTROLLER_HPP
#define ORE_EFFECT_CONTROLLER_HPP

#include "Database/ReferenceCatalogue.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor::record {
class EffectController {
public:
  [[nodiscard]] static const rpgm::references::Catalogue* catalogue(const DatabasePages& pages) {
    return rpgm::references::findCatalogue(pages.file().filename().string(), &rpgm::references::Catalogue::file);
  }

  // A different record can have identical entries, including an empty list.
  [[nodiscard]] bool bind(const Selection& selected) {
    const auto watch = selected.pages.watchRecord(selected.path);
    const auto& object = selected.value();
    const auto* source = watch.valid() && object.is_object() ? catalogue(selected.pages) : nullptr;
    if (source == nullptr) {
      *this = {};
      return true;
    }

    const bool reset = !matches(selected, watch) || m_catalogue != source;
    m_path = selected.path;
    m_catalogue = source;
    m_id = integer(object, "id");
    readList(selected);
    return reset;
  }

  [[nodiscard]] bool hasList() const {
    return m_original.is_array();
  }

  [[nodiscard]] std::string_view fieldName() const {
    return m_catalogue != nullptr ? m_catalogue->field() : std::string_view{};
  }

  [[nodiscard]] bool traits() const {
    return m_catalogue != nullptr && !m_catalogue->effects();
  }

  [[nodiscard]] const Json& entries() const {
    return m_original;
  }

  [[nodiscard]] bool apply(const Selection& selected, Json entries, std::optional<DatabasePages::RowHistory> rows) {
    // Only this array is replaced. Edits to other fields can safely coexist.
    if (m_catalogue == nullptr || !entries.is_array() || !matches(selected, selected.pages.watchRecord(selected.path)) || field(selected.value(), fieldName()) != m_original) {
      return false;
    }

    if (!selected.set(fieldName(), std::move(entries), rows)) {
      return false;
    }

    readList(selected);
    return true;
  }

private:
  void readList(const Selection& selected) {
    m_original = field(selected.value(), fieldName());
    m_watch = hasList() ? selected.pages.watchList(std::format("{}/{}", selected.path, fieldName())) : selected.pages.watchRecord(selected.path);
  }

  [[nodiscard]] bool matches(const Selection& selected, const DatabasePages::RecordWatch& watch) const {
    return m_watch.valid() && watch.valid() && watch.document.lock() == m_watch.document.lock() && m_path == selected.path && selected.value().is_object() && integer(selected.value(), "id") == m_id;
  }

  DatabasePages::RecordWatch m_watch;
  std::string m_path;
  const rpgm::references::Catalogue* m_catalogue{};
  int m_id{};
  Json m_original;
};
} // namespace editor::record

#endif
