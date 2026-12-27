#ifndef ORE_EDITOR_APP_ENGINE_REQUIREMENTS_HPP
#define ORE_EDITOR_APP_ENGINE_REQUIREMENTS_HPP

#include "glacier/core/Application.hpp"
#include "glacier/core/Settings.hpp"

namespace editor {
inline void initializeDeveloperMode(const glacier::Settings& settings, bool developerMode, bool allowMissing) {
  glacier::Application::setDeveloperMode(developerMode || allowMissing || settings.value("developer_mode") == "1");
}

inline bool allowMissingEngines(const glacier::Settings& settings, bool requested = false) {
  return glacier::Application::developerMode() && (requested || settings.value("allow_missing_engines") == "1");
}
} // namespace editor

#endif
