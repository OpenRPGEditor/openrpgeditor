#ifndef ORE_PLUGIN_EXTENSIONS_HPP
#define ORE_PLUGIN_EXTENSIONS_HPP

#include <filesystem>
#include <string>
#include <vector>

namespace editor {
class PluginExtensions {
public:
  struct Candidate {
    std::string plugin;
    std::string extension;
  };

  // Suggestions only. The caller decides which suffixes to enable.
  [[nodiscard]] static std::vector<Candidate> scan(const std::filesystem::path& projectRoot);
};
} // namespace editor

#endif
