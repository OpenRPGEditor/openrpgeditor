#pragma once

#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Font.hpp"
#include <filesystem>
#include <nlohmann/json_fwd.hpp>

namespace editor {
// Own only the aliases registered for the active project. Switching projects
// or turning the preference off leaves the UI and command fonts untouched.
class ProjectFonts {
public:
  ProjectFonts(glacier::FontManager& fonts, glacier::DiagnosticBag& diagnostics)
  : m_fonts(fonts)
  , m_diagnostics(diagnostics) {}

  ~ProjectFonts();
  ProjectFonts(const ProjectFonts&) = delete;
  ProjectFonts& operator=(const ProjectFonts&) = delete;
  void setProject(const std::filesystem::path& root, const nlohmann::ordered_json& system);
  void setEnabled(bool enabled);
  static bool isAlias(std::string_view family);

private:
  void load();
  bool loadFiles();
  void clear();
  glacier::FontManager& m_fonts;
  glacier::DiagnosticBag& m_diagnostics;
  std::filesystem::path m_root;
  std::vector<std::string> m_declared;
  std::vector<std::string> m_aliases;
  bool m_enabled{};
};
} // namespace editor
