#include "Editor/App/ProjectWorkspace.hpp"
#include "Database/ISettingsManager.hpp"
#include "Database/ProjectExtensions.hpp"

namespace editor {
namespace {
using Json = glacier::Settings::Json;
using Settings = glacier::Settings;

Json workspaceKeys(const Json& source) {
  auto result = Json::object();
  for (const auto& [key, value] : source.items()) {
    if (key.starts_with("dock.") || key == "workspace" || key == "zoomStep" || key == "editorPage" || key == "mapMode") {
      result[key] = value;
    }
  }

  return result;
}

bool readLocal(const TransientSettingsManager& store, Json& data) {
  const auto settings = store.getJson();
  const auto workspace = settings.find("workspace");
  if (workspace == settings.end()) {
    return true;
  }

  if (!workspace->is_object()) {
    return false;
  }

  const auto glacier = workspace->find("glacier");
  if (glacier == workspace->end()) {
    return true;
  }

  if (!glacier->is_object()) {
    return false;
  }

  data = *glacier;
  return true;
}
} // namespace

Settings loadWorkspace(const std::filesystem::path& root, const Settings& global) {
  Settings result;
  if (global.value("workspace") == "1") {
    result.merge(workspaceKeys(global.getJson()));
  }

  const auto& store = TransientSettingsManager::instance();
  auto local = Json::object();
  if (!root.empty() && store.canSaveProject(root) && readLocal(store, local) && local.contains("workspace")) {
    Settings candidate;
    candidate.merge(workspaceKeys(local));
    if (candidate.value("workspace") == "1") {
      return candidate;
    }
  }

  return result;
}

bool saveWorkspace(const std::filesystem::path& root, Settings& global, const Settings& state) {
  auto values = workspaceKeys(state.getJson());
  values["workspace"] = "1";
  auto& store = TransientSettingsManager::instance();
  if (!root.empty() && store.canSaveProject(root)) {
    auto local = Json::object();
    if (!readLocal(store, local)) {
      return false;
    }

    local.update(values);
    store.setValue("workspace/glacier", local);
    return store.saveProject(root);
  }

  // Never leak a broken project's layout to all other projects.
  if (!root.empty() && rpgm::projectExtensionsEnabled(root)) {
    return false;
  }

  global.merge(values);
  return true;
}
} // namespace editor
