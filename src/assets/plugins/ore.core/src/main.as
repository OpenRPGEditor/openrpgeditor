// ore.core: the core of the plugin API, a library every plugin links against.
//
// Everything here is shared, so the editor and every plugin see the same EditorPlugin and MapTool classes and the same
// helpers.

// The class a plugin extends. The editor creates the plugin's class once, and calls what it overrides.
shared abstract class EditorPlugin {
  // When the plugin is loaded: add tabs, command editors and the like to the editor here
  void onLoad() {}
  // Before the plugin goes. What it added to the editor is removed after this.
  void onUnload() {}
  // A project was opened, once its database is ready; also after onLoad, if a project is open then
  void onProjectOpened() {}
  // Before the open project is closed
  void onProjectClosed() {}
  // Every frame, for windows of the plugin's own
  void onDraw() {}
}

// The class a drawing tool extends, added with editor.addMapTool(). Override what the tool does differently: by
// default it draws nothing, needs something selected in the tileset, moves a tile at a time and shows the selection
// under the cursor. The stroke only works during the call it's given to.
shared abstract class MapTool : IScriptableMapTool {
  // Shown on its button and in the Draw menu; its icon is a character from the editor's icon font
  string name() const { return "Map Tool"; }
  string description() const { return ""; }
  string icon() const { return ""; }
  // What a stroke is called in the map's history, the editor's "Paint Tiles" if empty
  string undoText() const { return ""; }
  // Strokes are ignored without a selection, unless this is false
  bool needsSelection() const { return true; }
  // Whether move() is called each quarter of a tile, as for shadows, instead of each tile
  bool usesQuarters() const { return false; }

  // When the mouse goes down on the map
  void begin(MapStroke@ stroke) {}
  // Each time the cursor moves to another tile during a stroke
  void move(MapStroke@ stroke) {}
  // When the mouse comes up; everything the stroke changed is one step in the map's history
  void end(MapStroke@ stroke) {}
  // When the stroke is cancelled, with Escape or a right click, instead of end(): the editor takes back what it drew
  void cancel(MapStroke@ stroke) {}
  // Between strokes, each time the cursor moves: what a stroke would draw from here, shown with the tiles it'd get.
  // setPreview() highlights cells that aren't drawn with the selection, as an eraser's.
  void hover(MapStroke@ stroke) {
    stroke.setPaintPreview(stroke.selectionCells(stroke.x, stroke.y), stroke.x, stroke.y);
  }
}

namespace core {
  // An ID as the database shows it, e.g. 0001
  shared string padId(int id) {
    return formatInt(id, "0", 4);
  }

  // A list of words as a sentence: "a, b and c"
  shared string listOf(const array<string>@ words) {
    string text;
    for (uint i = 0; i < words.length(); ++i) {
      text += (i == 0 ? "" : i + 1 == words.length() ? " and " : ", ") + words[i];
    }
    return text;
  }
}
