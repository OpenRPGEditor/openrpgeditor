#ifndef ORE_EDITOR_DATABASE_RECORD_LIST_CONTROLLER_HPP
#define ORE_EDITOR_DATABASE_RECORD_LIST_CONTROLLER_HPP

#include "Database/DatabaseField.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <format>
#include <map>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
class RecordListController {
public:
  using Json = nlohmann::ordered_json;
  using Path = Json::json_pointer;

  void filter(std::string_view query, bool byName) {
    m_query = folded(std::string(query));
    m_byName = byName;
  }

  [[nodiscard]] const std::string& query() const {
    return m_query;
  }

  [[nodiscard]] bool byName() const {
    return m_byName;
  }

  // Keep the folded text across keystrokes only while the model still
  // owns the same unchanged document. Never retain a copy of the JSON.
  void watchSearchSource(DatabasePages::RecordWatch source) {
    if (!m_source.valid() || m_source.unchanged != source.unchanged) {
      m_text.clear();
      m_bytes = 0;
    }

    m_source = std::move(source);
  }

  void clear() {
    m_paths.clear();
  }

  [[nodiscard]] bool valid(int row) const {
    return row >= 0 && std::cmp_less(row, m_paths.size());
  }

  [[nodiscard]] const Path& path(int row) const {
    return m_paths.at(static_cast<std::size_t>(row));
  }

  // The document can shrink between populating the table and handling a selection.
  [[nodiscard]] const Json* lookup(const Json& document, int row) const {
    if (!valid(row)) {
      return nullptr;
    }

    const auto* record = rpgm::databaseField(document, path(row).to_string());
    if (document.is_array() && (record == nullptr || !record->is_object())) {
      return nullptr;
    }

    return record;
  }

  [[nodiscard]] int count() const {
    return static_cast<int>(m_paths.size());
  }

  [[nodiscard]] int indexOf(const Path& key) const {
    const auto found = std::ranges::find(m_paths, key);
    return found == m_paths.end() ? -1 : static_cast<int>(found - m_paths.begin());
  }

  [[nodiscard]] int restore(const Path& key) const {
    const int row = indexOf(key);
    return row < 0 && !m_paths.empty() ? 0 : row;
  }

  // The slot remains authoritative even when imports omit the ID or filters hide earlier rows.
  [[nodiscard]] static std::string label(const Path& key, const Json& record) {
    const auto name = record.find("name");
    const std::string_view text = name != record.end() && name->is_string() ? name->get_ref<const std::string&>() : std::string_view{};
    return std::format("{:0>4}  {}", key.back(), text);
  }

  bool append(Path key, const Json& value, const std::string& title) {
    if (!m_query.empty() && !folded(title).contains(m_query) && (m_byName || !matches(key, value))) {
      return false;
    }

    m_paths.push_back(std::move(key));
    return true;
  }

  template <class AddRow>
  void loadArray(const Json& data, AddRow addRow) {
    clear();
    if (!data.is_array()) {
      return;
    }

    for (std::size_t slot = 0; slot < data.size(); ++slot) {
      const auto& record = data.at(slot);
      if (!record.is_object()) {
        continue;
      }

      auto key = Path{} / slot;
      auto title = label(key, record);
      if (append(std::move(key), record, title)) {
        addRow(std::move(title));
      }
    }
  }

private:
  bool matches(const Path& key, const Json& value) {
    if (!m_source.valid()) {
      return folded(value.dump()).contains(m_query);
    }

    if (const auto found = m_text.find(key); found != m_text.end()) {
      return found->second.contains(m_query);
    }

    auto text = folded(value.dump());
    const bool matched = text.contains(m_query);
    if (text.capacity() <= MAX_SEARCH_BYTES - m_bytes) {
      m_bytes += text.capacity();
      m_text.emplace(key, std::move(text));
    }

    return matched;
  }

  static std::string folded(std::string text) {
    for (auto& letter : text) {
      letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    }

    return text;
  }

  static constexpr std::size_t MAX_SEARCH_BYTES = 1024UZ * 1024UZ;
  DatabasePages::RecordWatch m_source;
  std::map<Path, std::string> m_text;
  std::size_t m_bytes{};
  std::vector<Path> m_paths;
  std::string m_query;
  bool m_byName{};
};
} // namespace editor

#endif
