#ifndef ORE_EDITOR_DATABASE_EXTENSION_FILES_HPP
#define ORE_EDITOR_DATABASE_EXTENSION_FILES_HPP

#include <string_view>

namespace editor::extensionFiles {
inline constexpr std::string_view CONSTANTS = "Constants.json";
inline constexpr std::string_view TEMPLATES = "Templates.json";
inline constexpr std::string_view MAPPINGS = "LCFMapping.json";
inline constexpr std::string_view DOCUMENTATION = "Documentation.json";
inline constexpr std::string_view LOCALES = "locales.json";
inline constexpr std::string_view SCRIPT = "Constants.js";
} // namespace editor::extensionFiles

#endif
