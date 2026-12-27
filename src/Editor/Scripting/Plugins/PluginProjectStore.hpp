#ifndef ORE_PLUGIN_PROJECT_STORE_HPP
#define ORE_PLUGIN_PROJECT_STORE_HPP

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
class PluginProjectStore {
public:
  using Path = std::filesystem::path;

  struct Project {
    Path file;
    Path layout;
    std::string name;
    std::string version;
    std::string identifier;
    std::string author;
  };

  struct Change {
    Path path;
    std::string_view contents;
    std::optional<std::string_view> original;
  };

  [[nodiscard]] static bool describe(const Path& file, Project& project);
  [[nodiscard]] static std::vector<Project> discover(const Path& projectRoot, const Path& userRoot, const Project& current);
  [[nodiscard]] static bool readText(const Path& file, std::string& text);
  [[nodiscard]] static bool create(const Path& root, std::string_view script, std::string_view layout, Project& project);
  [[nodiscard]] static bool writeFiles(const std::vector<Change>& changes);
};
} // namespace editor

#endif
