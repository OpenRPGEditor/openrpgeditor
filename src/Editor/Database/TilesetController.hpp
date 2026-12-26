#ifndef ORE_EDITOR_DATABASE_TILESET_CONTROLLER_HPP
#define ORE_EDITOR_DATABASE_TILESET_CONTROLLER_HPP

#include "Database/DatabaseDocuments.hpp"
#include "Database/TilesetDocument.hpp"

#include <filesystem>
#include <functional>
#include <string>

namespace editor {
class TilesetController {
public:
  using Input = rpgm::DatabaseDocuments::Input;

  [[nodiscard]] bool loaded() const {
    return m_input != nullptr;
  }

  [[nodiscard]] ProjectFiles::TilesetDocument& document() {
    return m_document;
  }

  [[nodiscard]] const ProjectFiles::TilesetDocument& document() const {
    return m_document;
  }

  bool load(const std::filesystem::path& file, Input input);
  bool reload();
  bool save(const std::filesystem::path& file, std::string& error, const std::function<bool()>& beforeCommit);

private:
  void publish() const;
  [[nodiscard]] bool unchanged() const;
  std::filesystem::path m_file;
  Input m_input;
  ProjectFiles::TilesetDocument m_document;
};
} // namespace editor

#endif
