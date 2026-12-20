#include "snowman.as"

// A drawing tool: drag out a rectangle, and the selection is drawn on every other tile of it, like a checkerboard
class CheckerboardTool : MapTool {
  string name() const override { return "Checkerboard"; }
  string description() const override { return "Drag to draw the selection on every other tile of a rectangle."; }
  string undoText() const override { return "Draw Checkerboard"; }

  void begin(MapStroke@ stroke) override { move(stroke); }
  // Nothing is drawn until the mouse comes up, until then it's shown with the tiles it'll get
  void move(MapStroke@ stroke) override { stroke.setPaintPreview(cells(stroke), stroke.startX, stroke.startY); }
  void end(MapStroke@ stroke) override {
    stroke.paint(cells(stroke), stroke.startX, stroke.startY);
    stroke.clearPreview();
  }

  private array<MapCell>@ cells(MapStroke@ stroke) const {
    array<MapCell>@ checkered = array<MapCell>();
    foreach (MapCell cell : stroke.rectangleCells(stroke.startX, stroke.startY, stroke.x, stroke.y)) {
      if ((cell.x + cell.y - stroke.startX - stroke.startY) % 2 == 0) {
        checkered.insertLast(cell);
      }
    }
    return checkered;
  }
}

class ExamplePlugin : EditorPlugin {
  void onLoad() override {
    // A button that can go on any toolbar: it starts on the Plugins toolbar, and Customize Toolbars puts it elsewhere
    editor::addMapTool("checkerboard", CheckerboardTool());
    editor::addMapTool("snowman", SnowmanTool());
    editor::addToolbarAction("greet", "", "Say Hello", "Logs a greeting to the Plugin Log", ToolbarCallback(this.greet), ToolbarCondition(this.greeted));

    log::info("Loaded");
  }

  void onDraw() override {
    if (!m_didDraw) {
      log::info("Draw");
      m_didDraw = true;
    }
  }

  void onUnload() override { log::info("Unloaded"); }

  void greet() {
    m_greetings++;
    log::info(format("Hello! ({} so far)", m_greetings));
  }

  // Shown checked once it's greeted
  bool greeted() { return m_greetings > 0; }

  private bool m_didDraw = false;
  private int m_greetings = 0;
}
