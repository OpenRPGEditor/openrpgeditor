#pragma once
#include "glacier/core/DiagnosticBag.hpp"
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace ore::script {
class PluginFiles {
public:
  // Only the host chooses the installed plugin directory. A plugin supplies
  // a slash-separated name below it. An empty file succeeds with zero bytes.
  [[nodiscard]] static bool read(const std::filesystem::path& directory, std::string_view relativeName, std::string& bytes, glacier::DiagnosticBag& diagnostics, size_t maxBytes = 8 * 1024 * 1024);
  // The host supplies the active project root. No current project means
  // no access: an empty directory never falls back to the working directory.
  [[nodiscard]] static bool readProject(const std::filesystem::path& projectRoot, std::string_view relativeName, std::string& bytes, glacier::DiagnosticBag& diagnostics,
                                        size_t maxBytes = 8 * 1024 * 1024);
};
} // namespace ore::script
