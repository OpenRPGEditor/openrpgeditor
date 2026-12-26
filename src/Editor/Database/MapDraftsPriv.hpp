#ifndef ORE_EDITOR_DATABASE_MAP_DRAFTS_PRIV_HPP
#define ORE_EDITOR_DATABASE_MAP_DRAFTS_PRIV_HPP

#include "Database/TilesetDocument.hpp"
#include <nlohmann/json_fwd.hpp>

namespace editor {
// Borrowed for one synchronous lookup. A missing draft uses the published project.
struct MapDrafts {
  const ProjectFiles::TilesetDocument* tilesets{};
  const nlohmann::ordered_json* troops{};
};
} // namespace editor

#endif
