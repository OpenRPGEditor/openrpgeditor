#ifndef ORE_LOCALE_CONTROLLER_HPP
#define ORE_LOCALE_CONTROLLER_HPP

#include "Editor/Database/DatabasePages.hpp"
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
class LocaleController {
  using Json = DatabasePages::Json;

  struct Language {
    std::string code;
    int mapId{};
    std::weak_ptr<const Json> document;
    std::optional<std::string> original;
    bool replaced{};
  };

public:
  explicit LocaleController(DatabasePages& pages)
  : m_pages(&pages) {}

  bool bind(int side, std::string_view code, int mapId) {
    auto& language = m_languages.at(side);
    const auto previous = language.document.lock();
    language = {};
    if (code.empty()) {
      return false;
    }

    language.code = code;
    language.mapId = mapId;
    language.document = m_pages->watchLocale(code, mapId);
    const auto current = language.document.lock();
    language.replaced = current != previous;
    return current != nullptr;
  }

  [[nodiscard]] auto documents() const {
    return std::array{m_languages.front().document.lock(), m_languages.back().document.lock()};
  }

  [[nodiscard]] bool activate(int side) {
    const auto& language = m_languages.at(side);
    const auto document = language.document.lock();
    if (!document || m_pages->category() != DatabasePages::LOCALES_CATEGORY) {
      return false;
    }

    return &m_pages->document() == document.get() || (m_pages->selectLocale(language.code, language.mapId) && &m_pages->document() == document.get());
  }

  // Equal text can belong to unrelated keys, maps or languages.
  [[nodiscard]] std::array<bool, 2> select(std::string_view key) {
    const bool changed = m_key != key;
    m_key = key;
    std::array<bool, 2> reset{};
    for (std::size_t side = 0; side < m_languages.size(); ++side) {
      auto& language = m_languages.at(side);
      reset.at(side) = changed || language.replaced;
      language.replaced = false;
      const auto document = language.document.lock();
      language.original = document ? value(*document) : std::nullopt;
    }

    return reset;
  }

  [[nodiscard]] bool contains(int side) const {
    return m_languages.at(side).original.has_value();
  }

  [[nodiscard]] bool edit(int side, std::string_view text) {
    if (!current(side)) {
      return false;
    }

    Json::json_pointer path;
    path /= m_key;
    if (!m_pages->set(path.to_string(), text)) {
      return false;
    }

    m_languages.at(side).original = text;
    return true;
  }

  [[nodiscard]] bool remove(int side) {
    if (!current(side) || !contains(side)) {
      return false;
    }

    auto next = m_pages->document();
    next.erase(m_key);
    return m_pages->set("", std::move(next));
  }

  [[nodiscard]] std::string add(int side, std::string key) {
    if (!activate(side)) {
      return {};
    }

    const auto& document = m_pages->document();
    if (key.empty()) {
      const auto other = m_languages.at(1 - side).document.lock();
      for (std::size_t index = 1;; ++index) {
        key = std::to_string(index);
        if (!document.contains(key) && (!other || !other->contains(key))) {
          break;
        }
      }
    }

    if (!document.contains(key)) {
      auto next = document;
      next.emplace(key, "");
      if (!m_pages->set("", std::move(next))) {
        return {};
      }
    }

    return key;
  }

private:
  [[nodiscard]] std::optional<std::string> value(const Json& document) const {
    const auto entry = document.find(m_key);
    if (entry == document.end()) {
      return std::nullopt;
    }

    return entry->get<std::string>();
  }

  [[nodiscard]] bool current(int side) {
    return activate(side) && value(m_pages->document()) == m_languages.at(side).original;
  }

  DatabasePages* m_pages;
  std::array<Language, 2> m_languages{};
  std::string m_key;
};
} // namespace editor
#endif
