#ifndef ORE_PLUGIN_EXTENSIONS_HPP
#define ORE_PLUGIN_EXTENSIONS_HPP

#include <filesystem>
#include <span>
#include <string>
#include <vector>

struct Plugin;

namespace editor {
class PluginExtensions {
public:
  struct Candidate {
    std::string plugin;
    std::string extension;
  };

  // Suggestions only. The caller decides which suffixes to enable.
  [[nodiscard]] static std::vector<Candidate> scan(const std::filesystem::path& projectRoot);
  [[nodiscard]] static std::vector<Candidate> scan(const std::filesystem::path& projectRoot, std::span<const Plugin> plugins);
};
} // namespace editor

#endif
