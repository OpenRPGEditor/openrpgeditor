#ifndef ORE_LCF_PROJECT_HPP
#define ORE_LCF_PROJECT_HPP

#include <filesystem>
#include <map>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace editor {
// The source folder is read-only. Only the editor's bundled conversion hooks
// are used, even when the source project contains a similarly named script.
class LcfProject {
public:
  using Names = std::map<int, std::string>;
  using Json = nlohmann::ordered_json;

  bool open(const std::filesystem::path& directory, bool is2003, std::string_view encoding = {});
  bool selectMap(int id);
  bool selectCommon(int id);

  [[nodiscard]] const Names& maps() const {
    return m_maps;
  }

  [[nodiscard]] const Names& commonEvents() const {
    return m_names;
  }

  [[nodiscard]] const Json& events() const {
    return m_events;
  }

  [[nodiscard]] const Json& common() const {
    return m_common;
  }

  [[nodiscard]] const std::string& encoding() const {
    return m_encoding;
  }

  [[nodiscard]] const std::string& error() const {
    return m_error;
  }

private:
  bool load(const std::filesystem::path& directory, bool is2003, std::string_view encoding);
  bool fail(std::string reason);
  Names m_maps;
  Names m_names;
  std::map<int, std::filesystem::path> m_files;
  std::map<int, nlohmann::json> m_records;
  std::string m_encoding;
  std::string m_script;
  std::string m_error;
  Json m_events;
  Json m_common;
  bool m_is2003{};
};
} // namespace editor

#endif // ORE_LCF_PROJECT_HPP
