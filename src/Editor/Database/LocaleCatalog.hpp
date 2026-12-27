#ifndef ORE_LOCALE_CATALOG_HPP
#define ORE_LOCALE_CATALOG_HPP

#include "Database/DatabaseGeneration.hpp"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace editor {
class LocaleCatalog {
public:
  struct Language {
    std::string code;
    std::string description;
  };

  bool open(const std::filesystem::path& project);

  [[nodiscard]] const std::vector<Language>& languages() const {
    return m_languages;
  }

  [[nodiscard]] std::map<int, std::string> maps() const;

private:
  std::filesystem::path m_project;
  rpgm::DatabaseGeneration m_generation;
  std::vector<Language> m_languages;
  std::map<int, std::string> m_files;
};
} // namespace editor
#endif
