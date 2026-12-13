#pragma once

#include "Editor/Map/Tools/IMapTool.hpp"
#include "Editor/Scripting/Plugins/PluginHost.hpp"

#include <atomic>
#include <string>

class asIScriptEngine;

/**
 * A stroke as scripts see it: MapStroke. Scripts can keep a handle to it, so it's reference counted, and only works
 * while the editor is calling the tool; after that its methods throw.
 */
class ScriptMapStroke {
public:
  void addRef() { ++m_references; }
  void release() {
    if (--m_references == 0) {
      delete this;
    }
  }

  void setStroke(MapToolStroke* stroke) { m_stroke = stroke; }
  // The stroke, or null after setting a script exception
  [[nodiscard]] MapToolStroke* stroke() const;

private:
  std::atomic<int> m_references{1};
  MapToolStroke* m_stroke{nullptr};
};

/**
 * A drawing tool written in AngelScript: a script object that implements IScriptableMapTool, usually by extending
 * ore.core's MapTool. Its name, description, icon and options are asked once, when it's added.
 */
class ScriptMapTool final : public IMapTool {
public:
  ScriptMapTool(PluginHost& host, ScriptObject object, std::string identifier);
  ~ScriptMapTool() override;
  ScriptMapTool(const ScriptMapTool&) = delete;
  ScriptMapTool& operator=(const ScriptMapTool&) = delete;

  [[nodiscard]] std::string_view identifier() const override { return m_identifier; }
  [[nodiscard]] std::string name() const override { return m_name; }
  [[nodiscard]] std::string description() const override { return m_description; }
  [[nodiscard]] std::string fontIcon() const override { return m_icon; }
  [[nodiscard]] bool needsSelection() const override { return m_needsSelection; }
  [[nodiscard]] bool usesQuarters() const override { return m_usesQuarters; }
  [[nodiscard]] std::string undoText(bool regionMode) const override;

  void begin(MapToolStroke& stroke) override { call("void begin(MapStroke@ stroke)", stroke); }
  void move(MapToolStroke& stroke) override { call("void move(MapStroke@ stroke)", stroke); }
  void end(MapToolStroke& stroke) override { call("void end(MapStroke@ stroke)", stroke); }
  void cancel(MapToolStroke& stroke) override { call("void cancel(MapStroke@ stroke)", stroke); }
  void hover(MapToolStroke& stroke) override { call("void hover(MapStroke@ stroke)", stroke); }

  // Lets the script object go when its plugin is unloaded, a stroke that's going on carries on without it
  void detach() { m_object = {}; }

  /**
   * Registers MapCell, MapStroke and IScriptableMapTool. The stroke's methods:
   *
   *   - x, y, quarterX, quarterY, and the same with start and previous, where the cursor is, where the stroke began
   *     and where it was at the last call
   *   - mapWidth, mapHeight and tileAt(x, y, layer), the map
   *   - hasSelection, selectionWidth, selectionHeight, regionMode and region, what's selected in the tileset
   *   - paint(cells, originX, originY) and erase(cells), which draw the selection as the editor's tools do
   *   - drawTile(x, y, layer, tileId), hasShadow() and setShadow() by quarters, and setRegion(x, y, region)
   *   - rectangleCells(), ellipseCells(), lineCells(), floodCells(x, y) and selectionCells(x, y)
   *   - setPreview(cells), setPreviewQuarters(quarters) and clearPreview(), what's highlighted on the map
   */
  static bool registerBindings(asIScriptEngine* engine);

private:
  void call(const char* declaration, MapToolStroke& stroke);

  PluginHost& m_host;
  ScriptObject m_object;
  ScriptMapStroke* m_stroke;
  std::string m_identifier;
  std::string m_name;
  std::string m_description;
  std::string m_icon;
  std::string m_undoText;
  bool m_needsSelection{true};
  bool m_usesQuarters{false};
};
