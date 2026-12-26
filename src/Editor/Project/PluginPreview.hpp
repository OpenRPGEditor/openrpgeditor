#ifndef ORE_PLUGIN_PREVIEW_HPP
#define ORE_PLUGIN_PREVIEW_HPP

#include <filesystem>
#include <optional>

struct Plugins;

namespace editor {
// Recognize a literal sprite offset without executing project scripts.
[[nodiscard]] std::optional<int> previewCharacterShift(const Plugins& plugins, const std::filesystem::path& project);
} // namespace editor

#endif
