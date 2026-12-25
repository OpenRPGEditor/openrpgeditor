#pragma once
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
// Only the literal name arrays are data. No QML interpreter, imports,
// expressions, or references to external files are supported here.
class MapSampleNames {
public:
  struct Name {
    std::string label;
    bool child{};
  };

  [[nodiscard]] static std::vector<Name> read(const std::filesystem::path& source) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(source, ec))) {
      return {};
    }

    const auto size = fs::file_size(source, ec);
    if (ec || size == 0 || size > 256 * 1024) {
      return {};
    }

    std::ifstream input(source, std::ios::binary);
    std::string bytes(size, '\0');
    if (!input.read(bytes.data(), size)) {
      return {};
    }

    return MapSampleNames(bytes).parse();
  }

private:
  explicit MapSampleNames(std::string_view bytes)
  : m_data(bytes) {}

  bool take(std::string_view token) {
    const auto p = m_data.find_first_not_of(" \t\r\n");
    if (p == m_data.npos) {
      return false;
    }

    m_data.remove_prefix(p);
    if (!m_data.starts_with(token)) {
      return false;
    }

    m_data.remove_prefix(token.size());
    return true;
  }

  bool quoted(std::string& text) {
    if (!take("\"")) {
      return false;
    }

    for (size_t i = 0; i < m_data.size(); ++i) {
      if (m_data[i] == '\\') {
        ++i;
        continue;
      }

      if (m_data[i] != '"') {
        continue;
      }

      auto value = nlohmann::json::parse(m_data.data() - 1, m_data.data() + i + 1, nullptr, false);
      if (!value.is_string()) {
        return false;
      }

      text = std::move(value.get_ref<std::string&>());
      m_data.remove_prefix(i + 1);
      return text.size() <= 512 && text.find_first_of("\r\n\t") == text.npos && !text.contains('\0');
    }

    return false;
  }

  std::vector<Name> parse() {
    const auto name = m_data.find("property var mapNames");
    const auto data = m_data.find("property var sampleMapData");
    if ((name == m_data.npos) == (data == m_data.npos)) {
      return {};
    }

    const bool nested = data != m_data.npos;
    m_data.remove_prefix(nested ? data : name);
    if (!take(nested ? "property var sampleMapData" : "property var mapNames") || !take(":") || !take("[")) {
      return {};
    }

    std::vector<Name> rows;
    while (!take("]")) {
      Name row;
      if (rows.size() == 999) {
        return {};
      }

      if (nested) {
        if (!take("[")) {
          return {};
        }

        row.child = take("1");
        if ((!row.child && !take("0")) || !take(",")) {
          return {};
        }
      }

      std::string context;
      if (!take("qsTr") || !take("(") || !quoted(row.label) || row.label.empty() || (take(",") && !quoted(context)) || !take(")") || (nested && !take("]"))) {
        return {};
      }

      rows.push_back(std::move(row));
      if (!take(",")) {
        if (!take("]")) {
          return {};
        }

        break;
      }
    }

    return rows;
  }

  std::string_view m_data;
};
} // namespace editor
