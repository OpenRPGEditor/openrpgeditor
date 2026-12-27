#ifndef ORE_RECORD_BINDING_PRIV_HPP
#define ORE_RECORD_BINDING_PRIV_HPP

#include "Editor/Database/RecordSelection.hpp"
#include <memory>
#include <string>

namespace editor::record {
// Keep a draft tied to the document that opened it. The controller checks the
// edited field separately so unrelated changes to the record can coexist.
class RecordBinding {
public:
  RecordBinding() = default;

  explicit RecordBinding(const Selection& selected)
  : m_document(selected.pages.watchRecord(selected.path).document)
  , m_path(selected.path)
  , m_id(integer(selected.value(), "id")) {}

  [[nodiscard]] bool matches(const Selection& selected) const {
    const auto document = m_document.lock();
    if (!document || selected.path != m_path) {
      return false;
    }

    const auto& object = selected.value();
    return object.is_object() && integer(object, "id") == m_id && document == selected.pages.watchRecord(m_path).document.lock();
  }

private:
  std::weak_ptr<const void> m_document;
  std::string m_path;
  int m_id{};
};
} // namespace editor::record

#endif
