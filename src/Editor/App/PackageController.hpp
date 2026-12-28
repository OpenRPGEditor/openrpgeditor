#ifndef ORE_PACKAGE_CONTROLLER_HPP
#define ORE_PACKAGE_CONTROLLER_HPP

#include "Database/PackageManifest.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace editor {
class PackageController {
public:
  enum class Kind : std::uint8_t {
    Text,
    Number,
    Toggle,
  };

  struct Field {
    std::size_t page;
    const char* key;
    Kind kind;
    const char* fallback;
  };

  static constexpr std::array FIELDS{
      Field{.page = 0, .key = "name", .kind = Kind::Text, .fallback = ""},
      Field{.page = 0, .key = "version", .kind = Kind::Text, .fallback = ""},
      Field{.page = 0, .key = "description", .kind = Kind::Text, .fallback = ""},
      Field{.page = 0, .key = "main", .kind = Kind::Text, .fallback = ""},
      Field{.page = 0, .key = "title", .kind = Kind::Text, .fallback = ""},
      Field{.page = 0, .key = "icon", .kind = Kind::Text, .fallback = ""},
      Field{.page = 1, .key = "width", .kind = Kind::Number, .fallback = ""},
      Field{.page = 1, .key = "height", .kind = Kind::Number, .fallback = ""},
      Field{.page = 1, .key = "min_width", .kind = Kind::Number, .fallback = ""},
      Field{.page = 1, .key = "min_height", .kind = Kind::Number, .fallback = ""},
      Field{.page = 1, .key = "position", .kind = Kind::Text, .fallback = ""},
      Field{.page = 1, .key = "resizable", .kind = Kind::Toggle, .fallback = "true"},
      Field{.page = 1, .key = "frame", .kind = Kind::Toggle, .fallback = "true"},
      Field{.page = 1, .key = "fullscreen", .kind = Kind::Toggle, .fallback = "false"},
      Field{.page = 1, .key = "always_on_top", .kind = Kind::Toggle, .fallback = "false"},
      Field{.page = 1, .key = "toolbar", .kind = Kind::Toggle, .fallback = "false"},
      Field{.page = 2, .key = "chromium-args", .kind = Kind::Text, .fallback = ""},
      Field{.page = 2, .key = "js-flags", .kind = Kind::Text, .fallback = ""},
      Field{.page = 2, .key = "nodejs", .kind = Kind::Toggle, .fallback = "true"},
  };

  using Values = std::array<std::string, FIELDS.size()>;

  bool open(const std::filesystem::path& project);
  bool editJson(std::string_view text);
  bool editFields(const Values& values);
  bool save();

  [[nodiscard]] bool needsRepair() const {
    return m_needsRepair;
  }

  [[nodiscard]] const std::string& error() const {
    return m_error;
  }

  [[nodiscard]] const Values& values() const {
    return m_values;
  }

  [[nodiscard]] std::string json() const;
  [[nodiscard]] bool modified(std::string_view text) const;
  [[nodiscard]] bool modified(const Values& values) const;

private:
  using Json = nlohmann::ordered_json;

  void refresh();
  ProjectFiles::PackageManifest m_model;
  Json m_draft;
  Values m_values;
  Values m_saved;
  std::string m_savedJson;
  std::string m_error;
  bool m_needsRepair{};
  bool m_extraChanges{};
};
} // namespace editor

#endif
