#include "Editor/App/ProjectWorkspace.hpp"
#include "Database/ISettingsManager.hpp"
#include "glacier/core/Settings.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>

namespace {
namespace fs = std::filesystem;

struct Fixture {
  fs::path root;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

using Json = glacier::Settings::Json;

Json read(const fs::path& path) {
  return Json::parse(std::ifstream(path), nullptr, false);
}
} // namespace

#define CHECK(test)                                                                                                                                                                                    \
  do {                                                                                                                                                                                                 \
    if (!(test)) {                                                                                                                                                                                     \
      std::fprintf(stderr, "ProjectWorkspaceTest:%d: %s\n", __LINE__, #test);                                                                                                                          \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

int main() {
  glacier::Settings zoom;
  if (editor::workspaceZoomStep(zoom) != 4) {
    return 2;
  }

  zoom.setValue("zoomStep", "20");
  if (editor::workspaceZoomStep(zoom) != 5) {
    return 3;
  }

  zoom.setValue("zoomPercent", "175");
  if (editor::workspaceZoomStep(zoom) != 7) {
    return 4;
  }

  zoom.setValue("zoomPercent", "176");
  if (editor::workspaceZoomStep(zoom) != 5) {
    return 5;
  }

  glacier::Settings global, state;
  auto& store = TransientSettingsManager::instance();
  std::error_code ec;
  const auto base = fs::temp_directory_path(ec) / ("ore-workspace-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  CHECK(!ec && fs::create_directory(base, ec));
  Fixture cleanup{base};
  const auto first = base / "first", second = base / "second", stock = base / "stock";
  CHECK(fs::create_directories(first / "oreconfig", ec) && fs::create_directories(second / "oreconfig", ec) && fs::create_directory(stock, ec));
  global.setValue("vsync", "1");
  state.setValue("vsync", "0");
  state.setValue("zoomStep", "15");
  CHECK(store.loadProject(stock) && editor::saveWorkspace(stock, global, state));
  CHECK(!fs::exists(stock / ".ore") && !fs::exists(stock / "oreconfig") && global.value("vsync") == "1");
  CHECK(fs::create_directory(first / ".ore", ec));
  const auto transient = first / ".ore/transient.json";
  const auto shared = first / "oreconfig/config.json";
  std::ofstream(shared) << R"({"mapStateList":[[3,1]],"plugin":"foreign"})";
  std::ofstream(transient) << R"({"imguiState":"legacy","workspace":{"plugin":13,"glacier":{"custom":42}}})";
  CHECK(store.loadProject(first));
  CHECK(editor::loadWorkspace(first, global).value("zoomStep") == "15");
  state.setValue("zoomStep", "20");
  state.setValue("dock.node.mapPanel", "0.1");
  state.setValue("editorPage", "database");
  state.setValue("mapMode", "tiles");
  CHECK(editor::saveWorkspace(first, global, state));
  auto doc = read(transient);
  CHECK(doc["workspace"]["glacier"]["custom"] == 42 && doc["imguiState"] == "legacy" && doc["workspace"]["plugin"] == 13);
  CHECK(!doc["workspace"]["glacier"].contains("vsync") && global.value("zoomStep") == "15");
  CHECK(read(shared)["plugin"] == "foreign" && read(shared)["mapStateList"][0][0] == 3);
  CHECK(store.loadProject(second) && !editor::saveWorkspace(first, global, state));
  CHECK(editor::loadWorkspace(second, global).value("zoomStep") == "15");
  state.setValue("zoomStep", "9");
  CHECK(editor::saveWorkspace(second, global, state));
  CHECK(store.loadProject(first));
  const auto restored = editor::loadWorkspace(first, global);
  CHECK(restored.value("zoomStep") == "20" && restored.value("dock.node.mapPanel") == "0.1" && restored.value("editorPage") == "database" && restored.value("mapMode") == "tiles");
  std::ofstream(transient) << R"({"external":true})";
  CHECK(!editor::saveWorkspace(first, global, state) && read(transient)["external"] == true);
  std::ofstream(transient) << R"({"workspace":"foreign"})";
  CHECK(store.loadProject(first) && !editor::saveWorkspace(first, global, state) && read(transient)["workspace"] == "foreign");
  std::ofstream(transient) << "invalid";
  CHECK(!store.loadProject(first) && !editor::saveWorkspace(first, global, state));
  CHECK(editor::loadWorkspace(first, global).value("zoomStep") == "15");
  CHECK(fs::create_directory(stock / ".ore", ec));
  std::ofstream(stock / ".ore/transient.json") << R"({"imguiState":"old"})";
  CHECK(store.loadProject(stock) && editor::saveWorkspace(stock, global, state));
  CHECK(!fs::exists(stock / "oreconfig") && read(stock / ".ore/transient.json")["imguiState"] == "old" && global.value("zoomStep") == "15");
  return 0;
}
