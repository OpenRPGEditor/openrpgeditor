#ifndef ORE_MAP_WORKSPACE_HPP
#define ORE_MAP_WORKSPACE_HPP

#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Map/MapBrowser.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"

#include <functional>
#include <memory>
#include <string>

namespace editor {
struct MapState;
struct Project;

// The host owns the project, canvas and dock. Their addresses stay stable
// while the project and the MapState subobject of the canvas are replaced.
class MapWorkspace {
public:
  MapWorkspace(Project& project, MapState& canvas, MapBrowser& browser);
  ~MapWorkspace();
  MapWorkspace(MapWorkspace&&) = delete;
  MapWorkspace& operator=(MapWorkspace&&) = delete;
  MapWorkspace(const MapWorkspace&) = delete;
  MapWorkspace& operator=(const MapWorkspace&) = delete;

  bool open();
  void reset();
  MapTreeDocument& document();
  bool select(int mapId);
  bool showMapReference(int mapId, int encounter);
  bool capture();
  bool replaceEvents(int mapId, const MapTreeDocument::Json& before, const MapTreeDocument::Json& after);
  bool save();
  // Save applied edits under an exit prompt. A failed save leaves the open
  // dialog and its unapplied draft in place.
  bool saveForExit();
  bool reload();
  bool undo();
  bool redo();
  [[nodiscard]] bool canUndo() const;
  [[nodiscard]] bool canRedo() const;
  [[nodiscard]] bool isModified() const;
  [[nodiscard]] const std::string& error() const;

  void setGroupedObjects(bool grouped);
  bool request(MapBrowser::Action action, int id);
  bool cut(int id);
  bool merge(int id);
  [[nodiscard]] bool isOpen() const;
  [[nodiscard]] glacier::Dialog* activeDialog() const;
  void layout(glacier::Rect area);
  bool handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme);

  // Borrowed only for the duration of a map removal check.
  std::function<const MapTreeDocument::Json*()> stagedSystem;
  std::function<MapDrafts()> stagedCatalogues;
  std::function<glacier::Vec2()> center;
  std::function<bool()> strokeActive;
  std::function<void()> beforeMapChange;
  // The index can change after a tree operation even if the active map did not.
  std::function<void(int index, bool replaced)> mapChanged;
  glacier::Signal<std::string> failed;
  glacier::Signal<std::string> message;

private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};
} // namespace editor

#endif
