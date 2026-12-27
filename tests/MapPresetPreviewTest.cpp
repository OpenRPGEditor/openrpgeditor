#include "Editor/Map/MapPresetPreview.hpp"
#include "Database/Database.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Project/Project.hpp"

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonTransaction.hpp"
#include "Editor/Map/MapPresetStore.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Image.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <png.h>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;

struct Directory {
  explicit Directory(fs::path path)
  : root(std::move(path)) {}

  Directory(const Directory&) = delete;
  Directory& operator=(const Directory&) = delete;
  Directory(Directory&&) = delete;
  Directory& operator=(Directory&&) = delete;

  fs::path root;

  ~Directory() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

bool sheet(const fs::path& file, std::size_t channel) {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  image.width = image.height = 64;
  image.format = PNG_FORMAT_RGBA;
  std::vector<std::uint8_t> pixels(PNG_IMAGE_SIZE(image));

  for (std::size_t i = 0; i < pixels.size() / 4; ++i) {
    pixels.at((4 * i) + (i % image.width < 8 ? channel : 2)) = 255;
    pixels.at((4 * i) + 3) = 255;
  }

  const bool ok = png_image_write_to_file(&image, file.string().c_str(), 0, pixels.data(), 0, nullptr) != 0;
  png_image_free(&image);
  return ok;
}

using Pixel = std::array<std::uint8_t, 4>;
constexpr Pixel RED{255, 0, 0, 255};
constexpr Pixel GREEN{0, 255, 0, 255};
constexpr Pixel BLUE{0, 0, 255, 255};

bool matches(const glacier::Image& image, std::size_t column, std::size_t row, Pixel expected) {
  return column < image.width() && row < image.height() && std::ranges::equal(image.rgba8().subspan(4 * ((row * image.width()) + column), 4), expected);
}

bool check(bool passed, const std::source_location where = std::source_location::current()) {
  if (!passed) {
    std::println(stderr, "Map preset preview failed at line {}", where.line());
  }

  return passed;
}
} // namespace

int main() {
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / ("ore-map-preview-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (!check(!ec && fs::create_directory(root, ec))) {
    return 1;
  }

  const Directory cleanup(root);
  const auto folder = root / "img/tilesets";
  if (!check(fs::create_directories(folder, ec) && sheet(folder / "Town.png", 0) && sheet(folder / "Forest.png", 1))) {
    return 1;
  }

  ResourceManager::instance()->setBasepath(root.string());
  editor::Project project;
  project.tileSize = 4;
  project.data = root / "data";
  project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
  const auto publish = [&](std::string_view file, editor::Json value) {
    project.documents->publish(rpgm::files::dataFile(project.data, file), std::make_shared<rpgm::JsonTransaction>(std::move(value), "original"));
  };
  // A dense index with a non-consecutive source ID. The active map uses a different tileset.
  project.maps = {{.id = 7, .name = "North", .order = 1, .expanded = false}, {.id = 1, .name = "Town", .order = 2, .expanded = false}};
  project.editMapId = 1;
  publish(rpgm::files::MAP_INFOS, editor::Json::array({nullptr, editor::MapOperations::info(7, 0, 1, "North"), editor::MapOperations::info(1, 0, 2, "Town")}));
  publish(rpgm::files::SYSTEM, {{"tileSize", 4}, {"editMapId", 1}});
  const editor::Json sets = editor::Json::array({
      nullptr,
      {{"name", "Town"}, {"id", 1}, {"tilesetNames", {"", "", "", "", "", "Town", "", "", ""}}},
      {{"name", "Forest"}, {"id", 2}, {"tilesetNames", {"", "", "", "Forest", "Forest", "Forest", "", "", ""}}, {"flags", {0, 0, 16}}},
  });
  publish(rpgm::files::TILESETS, sets);
  auto town = editor::MapOperations::create(2, 1, 1);
  town.at("data").at(0) = 1;
  auto forest = editor::MapOperations::create(2, 1, 2);
  forest.at("data").at(0) = 1;
  forest.at("data").at(1) = 2;
  forest.at("data").at(8) = 0x10001;
  forest.at("data").at(10) = 12;
  forest.emplace("foreign", editor::Json{{"note", "keep"}});
  publish(rpgm::files::mapName(1), town);
  publish(rpgm::files::mapName(7), forest);
  editor::MapTreeDocument tree;
  editor::MapState canvas;
  if (!check(tree.open(project) && tree.load(canvas, 1))) {
    return 1;
  }

  canvas.layers.at(0).applyStroke({{0, 2}}, "Paint");
  if (!check(canvas.isModified())) {
    return 1;
  }

  const auto edited = canvas.updated();
  const auto revision = canvas.layers.at(0).revision();
  auto replacement = sets;
  replacement.at(1).at("name") = "Woods";
  replacement.at(1).emplace("mode", 0);
  replacement.at(1).emplace("flags", editor::Json::array({0, 0, 16}));
  replacement.at(1).at("tilesetNames").at(5) = "";
  replacement.at(1).at("tilesetNames").at(6) = "Forest";
  publish(rpgm::files::TILESETS, replacement);
  std::string error;
  const auto changed = editor::MapPresetPreview::loadTiles(project, tree, 1, error);
  if (!check(changed && changed->isUpper(2) && changed->images.at(5).isNull() && matches(changed->images.at(6), 0, 0, GREEN))) {
    return 1;
  }

  if (!check(canvas.updated() == edited && canvas.isModified() && canvas.layers.at(0).canUndo() && canvas.layers.at(0).revision() == revision)) {
    return 1;
  }

  if (!check(matches(canvas.tiles.images.at(5), 0, 0, RED) && canvas.tiles.images.at(6).isNull())) {
    return 1;
  }

  // Publishing a database edit must not reopen the map or checkpoint a stroke.
  if (!check(canvas.refreshTileset(project) && canvas.tileset == "Woods" && canvas.worldTileset && canvas.tiles.isUpper(2) && canvas.tiles.images.at(5).isNull() &&
             matches(canvas.tiles.images.at(6), 0, 0, GREEN))) {
    return 1;
  }

  if (!check(canvas.updated() == edited && canvas.isModified() && canvas.layers.at(0).canUndo() && canvas.layers.at(0).revision() == revision)) {
    return 1;
  }

  replacement.at(1).at("name") = "Broken";
  replacement.at(1).at("flags") = editor::Json::array();
  replacement.at(1).at("mode") = 1;
  replacement.at(1).at("tilesetNames").at(5) = "Town";
  replacement.at(1).at("tilesetNames").at(8) = "Missing";
  publish(rpgm::files::TILESETS, replacement);
  if (!check(!canvas.refreshTileset(project) && canvas.tileset == "Woods" && canvas.worldTileset && canvas.tiles.isUpper(2) && canvas.tiles.images.at(5).isNull() &&
             matches(canvas.tiles.images.at(6), 0, 0, GREEN))) {
    return 1;
  }

  replacement.at(1).at("tilesetNames").at(8) = 9;
  publish(rpgm::files::TILESETS, replacement);
  if (!check(!editor::MapPresetPreview::loadTiles(project, tree, 1, error) && !error.empty())) {
    return 1;
  }

  if (!check(!canvas.refreshTileset(project) && canvas.tileset == "Woods" && canvas.tiles.isUpper(2))) {
    return 1;
  }

  publish(rpgm::files::TILESETS, sets);
  const auto current = project.documents;
  project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
  publish(rpgm::files::TILESETS, sets);
  if (!check(!canvas.refreshTileset(project) && canvas.tileset == "Woods")) {
    return 1;
  }

  project.documents = current;
  if (!check(canvas.refreshTileset(project) && !canvas.worldTileset && canvas.tileset == "Town" && !canvas.tiles.isUpper(2) && matches(canvas.tiles.images.at(5), 0, 0, RED) &&
             canvas.tiles.images.at(6).isNull() && canvas.updated() == edited && canvas.layers.at(0).revision() == revision)) {
    return 1;
  }

  if (!check(!editor::MapPresetPreview::create(project, tree, 0, error) && !error.empty())) {
    return 1;
  }

  if (!check(!editor::MapPresetPreview::loadTiles(project, tree, 2, error) && !error.empty())) {
    return 1;
  }

  const auto tiles = editor::MapPresetPreview::loadTiles(project, tree, 7, error);
  if (!tiles || !check(error.empty() && tiles->tileSize == 4 && tiles->isUpper(2))) {
    return 1;
  }

  if (!check(matches(tiles->images.at(3), 0, 0, GREEN) && matches(tiles->images.at(4), 0, 0, GREEN))) {
    return 1;
  }

  {
    ProjectFiles::TilesetDocument edits;
    auto rows = sets;
    rows.at(1).emplace("flags", editor::Json::array());
    if (!edits.load(rows)) {
      return 2;
    }

    edits.setSheet(1, 5, "Town");
    edits.setFlags(1, 2, 1, 0);
    const editor::MapDrafts drafts{.tilesets = &edits};
    const auto staged = editor::MapPresetPreview::loadTiles(project, tree, 7, error, drafts);
    const auto picture = editor::MapPresetPreview::create(project, tree, 7, error, &canvas, drafts);
    if (!staged || staged->isUpper(2) || !picture || !matches(editor::MapPresetStore::preview(picture->png), 2, 3, RED)) {
      return 3;
    }

    edits.setMaximum(1, 0);
    if (editor::MapPresetPreview::loadTiles(project, tree, 7, error, drafts) || error.empty()) {
      return 4;
    }
  }

  const auto preview = editor::MapPresetPreview::create(project, tree, 7, error, &canvas);
  if (!preview || !check(preview->sourceId == 7 && preview->name == "North" && preview->mz && preview->map == forest && error.empty())) {
    return 1;
  }

  const auto image = editor::MapPresetStore::preview(preview->png);
  if (!check(image.width() == 8 && image.height() == 4 && matches(image, 0, 0, {0, 127, 0, 255}) && matches(image, 3, 3, GREEN) && matches(image, 7, 0, BLUE))) {
    return 1;
  }

  const auto active = editor::MapPresetPreview::create(project, tree, 1, error, &canvas);
  if (!check(active && active->map == canvas.updated() && matches(editor::MapPresetStore::preview(active->png), 0, 0, BLUE))) {
    return 1;
  }

  if (!check(canvas.isModified() && !tree.isModified() && !tree.canUndo() && project.editMapId == 1 && *tree.map(1) == town)) {
    return 1;
  }

  auto staged = forest;
  staged.at("tilesetId") = 1;
  if (!check(tree.edit(7, {{"name", "Staged"}}, staged))) {
    return 1;
  }

  const auto stagedPreview = editor::MapPresetPreview::create(project, tree, 7, error, &canvas);
  if (!check(stagedPreview && stagedPreview->sourceId == 7 && stagedPreview->name == "Staged" && stagedPreview->map == staged &&
             matches(editor::MapPresetStore::preview(stagedPreview->png), 2, 3, RED))) {
    return 1;
  }

  const editor::MapPresetStore store(root / "settings");
  if (!check(!preview->save(store, "  ", "") && store.entries().empty())) {
    return 1;
  }

  if (!check(preview->save(store, "North path", "Through the forest"))) {
    return 1;
  }

  const auto entries = store.entries();
  if (!check(entries.size() == 1 && entries.front().name == "North path" && entries.front().description == "Through the forest" && entries.front().tilesetId == 2 && entries.front().mz)) {
    return 1;
  }

  const auto reloaded = store.load(entries.front());
  if (!check(reloaded && reloaded->map == forest && matches(reloaded->preview, 3, 3, GREEN))) {
    return 1;
  }

  if (!check(tree.undo() && !tree.isModified() && canvas.isModified())) {
    return 1;
  }

  auto details = town;
  details.update({{"note", "Changed in properties"}});
  if (!check(tree.edit(1, editor::Json::object(), details))) {
    return 1;
  }

  const auto combined = editor::MapPresetPreview::create(project, tree, 1, error, &canvas);
  if (!check(combined && combined->map.at("note") == details.at("note") && combined->map.at("data").at(0) == 2)) {
    return 1;
  }

  if (!check(tree.undo() && !tree.isModified())) {
    return 1;
  }

  auto conflict = town;
  conflict.at("data").at(0) = 3;
  if (!check(tree.edit(1, editor::Json::object(), conflict) && !editor::MapPresetPreview::create(project, tree, 1, error, &canvas))) {
    return 1;
  }

  if (!check(!error.empty() && tree.undo() && !tree.isModified())) {
    return 1;
  }

  auto malformed = sets;
  malformed.at(2).at("tilesetNames").at(3) = "../Town";
  publish(rpgm::files::TILESETS, malformed);
  if (!check(!editor::MapPresetPreview::create(project, tree, 7, error) && !error.empty())) {
    return 1;
  }

  malformed.at(2).at("tilesetNames") = editor::Json::array();
  publish(rpgm::files::TILESETS, malformed);
  if (!check(!editor::MapPresetPreview::loadTiles(project, tree, 7, error))) {
    return 1;
  }

  publish(rpgm::files::TILESETS, sets);
  auto oversized = forest;
  oversized.at("width") = 256;
  oversized.at("height") = 257;
  oversized.at("data") = std::vector<int>(257UZ * 256 * 6);
  publish(rpgm::files::mapName(7), oversized);
  // Reopen to clear the tree's undo snapshots and use the latest managed input.
  if (!check(tree.open(project) && !editor::MapPresetPreview::create(project, tree, 7, error) && !error.empty())) {
    return 1;
  }

  publish(rpgm::files::mapName(7), editor::MapOperations::create(256, 1, 2));
  project.tileSize = 48;
  const auto wide = editor::MapPresetPreview::create(project, tree, 7, error);
  if (!check(wide && editor::MapPresetStore::preview(wide->png).width() == 1024)) {
    return 1;
  }

  project.tileSize = 4;
  publish(rpgm::files::mapName(7), forest);
  project.database = std::make_shared<Database>(root.string(), "", "", false);
  project.database->documents = project.documents;
  auto& typed = project.database->tilesets.emplace().tilesets().emplace_back();
  typed.setValid(true);
  typed.setId(2);
  typed.setTilesetNames({"", "", "", "", "", "Town", "", "", ""});
  const auto typedPreview = editor::MapPresetPreview::create(project, tree, 7, error);
  if (!check(typedPreview && !typedPreview->mz && matches(editor::MapPresetStore::preview(typedPreview->png), 2, 3, RED))) {
    return 1;
  }

  if (!check(!fs::exists(project.data) && !tree.isModified())) {
    return 1;
  }

  return 0;
}
