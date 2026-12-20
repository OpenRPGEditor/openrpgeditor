#pragma once

#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Image.hpp"

#include <filesystem>
#include <string_view>

namespace ore::script {
class PluginImages {
public:
  // The host supplies the installed plugin's folder, never a script argument.
  // Script paths name a PNG relative to this folder, e.g. "icons/pencil.png".
  [[nodiscard]] static glacier::Image load(const std::filesystem::path& pluginDirectory, std::string_view relativeName, glacier::DiagnosticBag& diagnostics);
};
} // namespace ore::script
