// Snowman: a goofy map tool for Open RPG Editor.
//
// Pick a snowy tile, then click the map for a snowman standing on that tile, or drag up or down to make him taller.
// He's built from three balls of the selected tile, with stick arms. His top hat, coal eyes, mouth and buttons are
// erased holes, so whatever is under them shows through: void on an empty layer, the ground on a snowy field.
//
// To use it, put it in a plugin's src folder as its main script (the plugin's meta.json needs
// "dependencies": ["ore.core ^1.0"] for MapTool), or paste SnowmanTool into an existing plugin and add
// editor::addMapTool("snowman", SnowmanTool()) to its onLoad().

class SnowmanTool : MapTool {
  string name() const override { return "Snowman"; }
  string description() const override { return "Click for a snowman made of the selection, or drag to make him taller."; }
  string icon() const override { return "☃"; }
  string undoText() const override { return "Build Snowman"; }

  // Until the mouse comes up he's only shown, with the tiles he'll get
  void begin(MapStroke@ stroke) override { move(stroke); }
  void move(MapStroke@ stroke) override {
    Snowman snowman(stroke, stroke.startX, stroke.startY, stroke.x, stroke.y);
    stroke.setPaintPreview(snowman.body, snowman.x, snowman.bottom);
  }
  void end(MapStroke@ stroke) override {
    Snowman snowman(stroke, stroke.startX, stroke.startY, stroke.x, stroke.y);
    stroke.paint(snowman.body, snowman.x, snowman.bottom);
    stroke.erase(snowman.holes);
    stroke.clearPreview();
  }
  void hover(MapStroke@ stroke) override {
    Snowman snowman(stroke, stroke.x, stroke.y, stroke.x, stroke.y);
    stroke.setPaintPreview(snowman.body, snowman.x, snowman.bottom);
  }
}

// Where a snowman's tiles go: standing on the lower of the two rows, centered on the first column, and as tall as the
// rows are apart, but never too small to have a face
class Snowman {
  array<MapCell>@ body = array<MapCell>();
  array<MapCell>@ holes = array<MapCell>();
  int x;
  int bottom;

  Snowman(MapStroke@ stroke, int startX, int startY, int endX, int endY) {
    x = startX;
    bottom = startY > endY ? startY : endY;
    const int dragged = (endY > startY ? endY - startY : startY - endY) + 1;
    const int height = dragged < 20 ? 20 : dragged;
    m_width = stroke.mapWidth;
    m_height = stroke.mapHeight;

    // A top hat, then the head, middle and bottom balls, each a little bigger than the one above
    const int hat = height / 5;
    const int rest = height - hat;
    const int head = rest * 30 / 100 < 5 ? 5 : rest * 30 / 100;
    const int middle = rest * 34 / 100;
    const int base = rest - head - middle;
    const int baseTop = bottom - base + 1;
    const int middleTop = baseTop - middle + 1; // the balls squish into each other by a row
    const int headTop = middleTop - head + 1;

    ball(baseTop, base);
    ball(middleTop, middle);
    ball(headTop, head);

    // Stick arms waving from the middle ball, one up and one out
    const int armY = middleTop + middle / 3;
    const int reach = middle / 2 + 2;
    add(body, stroke.lineCells(x - middle / 2 - 1, armY, x - middle / 2 - reach, armY - reach + 1));
    add(body, stroke.lineCells(x + middle / 2 + 1, armY, x + middle / 2 + reach, armY - 1));

    // His face: coal eyes, a crooked grin
    const int eyeY = headTop + head / 4;
    hole(x - 1, eyeY);
    hole(x + 1, eyeY);
    const int mouthY = headTop + head * 3 / 5;
    hole(x - 2, mouthY);
    hole(x - 1, mouthY + 1);
    hole(x, mouthY + 1);
    hole(x + 1, mouthY + 1);
    hole(x + 2, mouthY - 1);

    // Coal buttons down his front
    for (int row = middleTop + 2; row < baseTop + base / 2; row += 2) {
      hole(x, row);
    }

    // A top hat on his head, wider at the brim, a little rakish
    const int brimY = headTop - 1;
    for (int dx = -head / 2 - 1; dx <= head / 2 + 1; ++dx) {
      hole(x + dx, brimY);
    }
    for (int row = brimY - hat + 1; row < brimY; ++row) {
      for (int dx = -head / 2 + 1; dx <= head / 2; ++dx) {
        hole(x + dx, row);
      }
    }

    // Whatever's a hole isn't snow
    array<MapCell>@ snow = array<MapCell>();
    foreach (MapCell cell : body) {
      if (!m_holes.exists(key(cell.x, cell.y))) {
        snow.insertLast(cell);
      }
    }
    @body = snow;
  }

  private void ball(int top, int size) {
    // One wider than tall, so he's a bit portly
    const int left = x - size / 2 - 1;
    add(body, ellipse(left, top, left + size + 1, top + size - 1));
  }

  // The tiles inside an ellipse, filled
  private array<MapCell>@ ellipse(int x0, int y0, int x1, int y1) {
    array<MapCell>@ cells = array<MapCell>();
    const float cx = (x0 + x1) / 2.0f;
    const float cy = (y0 + y1) / 2.0f;
    const float rx = (x1 - x0 + 1) / 2.0f;
    const float ry = (y1 - y0 + 1) / 2.0f;
    for (int row = y0; row <= y1; ++row) {
      for (int column = x0; column <= x1; ++column) {
        const float dx = (column - cx) / rx;
        const float dy = (row - cy) / ry;
        if (dx * dx + dy * dy <= 1.0f) {
          MapCell cell;
          cell.x = column;
          cell.y = row;
          cells.insertLast(cell);
        }
      }
    }
    return cells;
  }

  private void add(array<MapCell>@ cells, const array<MapCell>@ more) {
    foreach (MapCell cell : more) {
      if (cell.x < 0 || cell.y < 0 || cell.x >= m_width || cell.y >= m_height || m_taken.exists(key(cell.x, cell.y))) {
        continue;
      }
      m_taken.set(key(cell.x, cell.y), true);
      cells.insertLast(cell);
    }
  }

  private void hole(int column, int row) {
    if (column < 0 || row < 0 || column >= m_width || row >= m_height || m_holes.exists(key(column, row))) {
      return;
    }
    m_holes.set(key(column, row), true);
    MapCell cell;
    cell.x = column;
    cell.y = row;
    holes.insertLast(cell);
  }

  private string key(int column, int row) const { return column + "," + row; }

  private int m_width;
  private int m_height;
  private dictionary m_taken;
  private dictionary m_holes;
}

// The plugin, when this is its main script
// class SnowmanPlugin : EditorPlugin {
//  void onLoad() override { editor::addMapTool("snowman", SnowmanTool()); }
//}
