#ifndef ORE_EDITOR_DATABASE_TILESET_CONTROLLER_HPP
#define ORE_EDITOR_DATABASE_TILESET_CONTROLLER_HPP

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/TilesetDocument.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace editor {
class TilesetController {
public:
  using Input = rpgm::DatabaseDocuments::Input;

  [[nodiscard]] bool loadedFrom(const std::filesystem::path& file) const {
    return loaded() && m_file == file;
  }

  [[nodiscard]] const std::filesystem::path& file() const {
    return m_file;
  }

  [[nodiscard]] bool loaded() const {
    return m_draft->input != nullptr;
  }

  [[nodiscard]] ProjectFiles::TilesetDocument& document() {
    return m_draft->document;
  }

  [[nodiscard]] const ProjectFiles::TilesetDocument& document() const {
    return m_draft->document;
  }

  bool load(const std::filesystem::path& file, Input input);
  bool reload();
  bool stage(rpgm::DatabaseSave& batch, std::string& error);

private:
  struct Draft {
    Input input;
    ProjectFiles::TilesetDocument document;
  };

  static void publish(const std::filesystem::path& file, const Input& input);

  std::filesystem::path m_file;
  std::shared_ptr<Draft> m_draft = std::make_shared<Draft>();
};
} // namespace editor

#endif
