#ifndef ORE_LOCALE_CONTROLLER_HPP
#define ORE_LOCALE_CONTROLLER_HPP

#include "Editor/Database/DatabasePages.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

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

  struct Row {
    std::string key;
    bool missing{};
  };

public:
  struct Filter {
    std::string_view text;
    std::string_view search;
    bool byName{};
    bool missing{};
  };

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

  // Join in primary order, then append comparison-only keys. Views into
  // ordered_json are local to this pass because editing can move its entries.
  template <typename Append>
  [[nodiscard]] int filter(Filter filter, std::string_view added, Append append) {
    struct Pair {
      std::string_view key;
      std::array<std::string_view, 2> values{};
    };

    const auto sources = documents();
    std::unordered_map<std::string_view, std::size_t> positions;
    std::vector<Pair> pairs;
    for (std::size_t side = 0; side < sources.size(); ++side) {
      const auto& source = sources.at(side);
      if (!source) {
        continue;
      }

      pairs.reserve(pairs.size() + source->size());
      positions.reserve(pairs.size() + source->size());
      for (const auto& [key, value] : source->items()) {
        const auto [entry, inserted] = positions.try_emplace(key, pairs.size());
        if (inserted) {
          pairs.push_back({key});
        }

        pairs.at(entry->second).values.at(side) = value.get_ref<const std::string&>();
      }
    }

    m_rows.clear();
    const auto target = added.empty() ? std::string_view(m_key) : added;
    int selected = added.empty() ? 0 : -1;
    for (const auto& [key, values] : pairs) {
      const auto [left, right] = values;
      const bool missing = left.empty() || right.empty();
      if (filter.missing && !missing) {
        continue;
      }

      const auto matches = [&](std::string_view query, bool byName) {
        return query.empty() || containsText(key, query) || (!byName && (containsText(left, query) || containsText(right, query)));
      };

      if (!matches(filter.text, filter.byName) || !matches(filter.search, false)) {
        continue;
      }

      if (key == target) {
        selected = static_cast<int>(m_rows.size());
      }

      m_rows.push_back({.key = std::string(key), .missing = missing});
      append(left, right);
    }

    return m_rows.empty() ? -1 : selected;
  }

  [[nodiscard]] int nextMissing(int direction) const {
    const int count = static_cast<int>(m_rows.size());
    int row = m_row;
    for (int step = 0; step < count; ++step) {
      if (direction > 0) {
        row = row + 1 == count ? 0 : row + 1;
      } else {
        row = row <= 0 ? count - 1 : row - 1;
      }

      if (m_rows.at(row).missing) {
        return row;
      }
    }

    return -1;
  }

  [[nodiscard]] const std::string& key() const {
    return m_key;
  }

  [[nodiscard]] std::string_view text(int side) const {
    const auto& original = m_languages.at(side).original;
    return original ? std::string_view(*original) : std::string_view{};
  }

  // Equal text can belong to unrelated keys, maps or languages.
  [[nodiscard]] std::array<bool, 2> select(int row) {
    m_row = row;
    const bool changed = row < 0 || m_key != m_rows.at(row).key;
    m_key = row < 0 ? "" : m_rows.at(row).key;
    std::array<bool, 2> reset{};
    for (std::size_t side = 0; side < m_languages.size(); ++side) {
      auto& language = m_languages.at(side);
      reset.at(side) = changed || language.replaced;
      language.replaced = false;
      const auto document = language.document.lock();
      language.original = row >= 0 && document ? value(*document) : std::nullopt;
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
    m_rows.at(m_row).missing = text.empty() || this->text(1 - side).empty();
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
  static bool containsText(std::string_view value, std::string_view query) {
    return std::ranges::search(value, query, {}, [](unsigned char letter) {
             return static_cast<char>(std::tolower(letter));
           }).begin() != value.end();
  }

  [[nodiscard]] std::optional<std::string> value(const Json& document) const {
    const auto entry = document.find(m_key);
    if (entry == document.end()) {
      return std::nullopt;
    }

    return entry->get<std::string>();
  }

  [[nodiscard]] bool current(int side) {
    return m_row >= 0 && activate(side) && value(m_pages->document()) == m_languages.at(side).original;
  }

  DatabasePages* m_pages;
  std::array<Language, 2> m_languages{};
  std::vector<Row> m_rows;
  int m_row{-1};
  std::string m_key;
};
} // namespace editor
#endif
