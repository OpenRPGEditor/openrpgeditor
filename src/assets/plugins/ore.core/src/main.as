// ore.core: the core of the plugin API, a library every plugin links against.
//
// Everything here is shared, so the editor and every plugin see the same EditorPlugin class and the same helpers.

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
