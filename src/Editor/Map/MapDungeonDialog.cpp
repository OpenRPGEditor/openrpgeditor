#include "Editor/Map/MapDungeonDialog.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/DungeonGenerator.hpp"
#include "Editor/Map/MapDungeonDialog.ui.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include <cstdint>
#include <utility>

namespace editor {
namespace {
constexpr int COLUMNS = 8;
constexpr int ROWS = 3;

// Each selectable row skips one row of wall sides or alternate floor tiles.
int sheetOffset(int cell) {
  return ((cell / COLUMNS) * 2 * COLUMNS) + (cell % COLUMNS);
}
} // namespace

MapDungeonDialog::MapDungeonDialog()
: glacier::Dialog(glacier::tr("Generate Dungeon")) {
  setOpen(false);
  m_form = emplaceChild<glacier::JsonLayout>();
  m_form->factory().registerType<CheckerboardButton>("CheckerboardButton", "Images", "PushButton");
  FormBindings bindings(*m_form, "MapDungeonDialog");
  if (!bindings.load<glacier::generated::MAP_DUNGEON_DIALOG>()) {
    return;
  }

  bindings.bind(m_rooms, "rooms");
  bindings.bind(m_maze, "maze");
  bindings.bind(m_margins, "margins");
  bindings.bind(m_wide, "wide");
  bindings.bind(m_walls.button, "walls");
  bindings.bind(m_floors.button, "floors");
  bindings.bind(m_walls.missing, "missingA4");
  bindings.bind(m_floors.missing, "missingA5");
  bindings.bind(m_buttonRow, "footer");
  bindings.bind(m_footer[0], "ok");
  bindings.bind(m_footer[1], "cancel");
  m_ready = bindings.valid();
  if (!m_ready) {
    return;
  }

  m_walls.wall = true;
  for (auto* sheet : {&m_walls, &m_floors}) {
    sheet->button->setSizePolicy(glacier::SizePolicy::ignored());
    sheet->button->setOverlay([this, sheet](glacier::render::Renderer& renderer, glacier::Rect) {
      sheet->paint(renderer, m_accent);
    });
  }

  m_footer[0]->clicked.connect([this] {
    accept();
  });

  m_footer[1]->clicked.connect([this] {
    reject();
  });
}

void MapDungeonDialog::Sheet::reset(const glacier::Image& source, int size) {
  selected = 0;
  pressed = -1;
  hovered = -1;
  tileSize = size;
  const bool available = size > 0 && !source.isNull() && source.width() / size >= (wall ? 16u : 8u) && source.height() / size >= (wall ? 15u : 7u);
  image = available ? source.withFilter(glacier::render::TextureFilter::Nearest) : glacier::Image{};
  missing->setVisible(!available);
  button->setVisible(available);
}

glacier::Rect MapDungeonDialog::Sheet::grid() const {
  const auto bounds = button->geometry().inset(glacier::Margins::uniform(4));
  const int units = wall ? ROWS * 2 : ROWS;
  const float cell = glacier::util::max(0.f, glacier::util::floor(glacier::util::min(bounds.width / COLUMNS, bounds.height / units)));
  return {bounds.x + glacier::util::floor((bounds.width - cell * COLUMNS) / 2), bounds.y + glacier::util::floor((bounds.height - cell * units) / 2), cell * COLUMNS, cell * units};
}

int MapDungeonDialog::Sheet::cellAt(glacier::Vec2 point) const {
  const auto bounds = grid();
  if (bounds.width <= 0 || bounds.height <= 0 || !bounds.contains(point)) {
    return -1;
  }

  const int column = int((point.x - bounds.x) * COLUMNS / bounds.width);
  const int row = int((point.y - bounds.y) * ROWS / bounds.height);
  return column < COLUMNS && row < ROWS ? row * COLUMNS + column : -1;
}

void MapDungeonDialog::Sheet::paint(glacier::render::Renderer& renderer, glacier::Color accent) const {
  const auto bounds = grid();
  if (image.isNull() || bounds.width <= 0 || bounds.height <= 0) {
    return;
  }

  const float cellWidth = bounds.width / COLUMNS;
  const float cellHeight = bounds.height / ROWS;
  // A4 has three rows of roof and wall pairs. A5 uses every other row starting at tile 16.
  const float u = float(tileSize) / image.width();
  const float v = float(tileSize) / image.height();
  for (int row = 0; row < ROWS; ++row) {
    const glacier::Rect source{0, (wall ? 1 + 5 * row : 2 + 2 * row) * v, (wall ? 16 : 8) * u, (wall ? 4 : 1) * v};
    renderer.drawImageRegion({bounds.x, bounds.y + row * cellHeight, bounds.width, cellHeight}, image, source);
  }

  const auto cell = [&](int id) {
    return glacier::Rect{bounds.x + (id % COLUMNS) * cellWidth, bounds.y + (id / COLUMNS) * cellHeight, cellWidth, cellHeight};
  };

  if (hovered >= 0 && hovered != selected) {
    renderer.drawRectBorder(cell(hovered), accent, 2);
  }

  renderer.drawRectBorder(cell(selected), glacier::Color::fromHex(0x151515), 3);
  renderer.drawRectBorder(cell(selected).inset(glacier::Margins::uniform(1)), glacier::Color::fromHex(0xffffff), 1);
}

bool MapDungeonDialog::Sheet::handle(const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (!button->isVisible()) {
    return false;
  }

  if (event.type == MouseMove) {
    hovered = cellAt({event.x, event.y});
  }

  if (event.type == MouseLeave || event.type == FocusLost) {
    hovered = -1;
  }

  if (event.type == MouseDown && event.button == 1) {
    pressed = cellAt({.x = event.x, .y = event.y});
  } else if (event.type == MouseUp && event.button == 1) {
    // The layout captures the entire sheet, but each tile is a separate target.
    const int cell = std::exchange(pressed, -1);
    if (cell >= 0 && button->isPressed() && button->isFocused() && cell == cellAt({.x = event.x, .y = event.y})) {
      selected = cell;
    }
  } else if (event.type == FocusLost || ((event.type == MouseMove || event.type == MouseLeave) && event.leftButtonHeld == false)) {
    pressed = -1;
  }

  if (!button->isFocused()) {
    return false;
  }

  switch (event.type) {
  case KeyLeft:
    if (selected % COLUMNS > 0) {
      --selected;
    }

    break;
  case KeyRight:
    if (selected % COLUMNS < COLUMNS - 1) {
      ++selected;
    }

    break;
  case KeyUp:
    if (selected >= COLUMNS) {
      selected -= COLUMNS;
    }

    break;
  case KeyDown:
    if (selected < COLUMNS * (ROWS - 1)) {
      selected += COLUMNS;
    }

    break;
  case KeyHome:
    selected = 0;
    pressed = -1;
    break;
  case KeyEnd:
    selected = COLUMNS * ROWS - 1;
    break;
  default:
    return false;
  }

  return true;
}

void MapDungeonDialog::open(const MapTiles& tiles) {
  if (!m_ready) {
    return;
  }

  setTitle(glacier::tr("Generate Dungeon"));
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_rooms->setChecked(true);
  m_rooms->setFocused(true);
  m_wide->setChecked(false);
  m_margins->setChecked(false);
  m_walls.reset(tiles.images[3], tiles.tileSize);
  m_floors.reset(tiles.images[4], tiles.tileSize);
  m_footer[0]->setEnabled(!m_walls.image.isNull() && !m_floors.image.isNull());
  setOpen(true);
}

DungeonGenerator::Options MapDungeonDialog::options(std::uint32_t seed) const {
  return {.maze = maze(), .margins = margins(), .wide = wide(), .roofTile = roofTile(), .wallTile = wallTile(), .floorTile = floorTile(), .seed = seed == 0 ? 1U : seed};
}

int MapDungeonDialog::roofTile() const {
  return TileHelper::makeAutoTileId(TileHelper::getAutoTileKind(TileHelper::TILE_ID_A4) + sheetOffset(m_walls.selected), 0);
}

int MapDungeonDialog::wallTile() const {
  return roofTile() + DungeonGenerator::WALL_OFFSET;
}

int MapDungeonDialog::floorTile() const {
  return DungeonGenerator::FIRST_FLOOR + sheetOffset(m_floors.selected);
}

void MapDungeonDialog::layout(glacier::Rect area) {
  if (!isOpen()) {
    return;
  }

  layoutIn(area, {328, 588});
  const auto bounds = geometry();
  m_form->setGeometry({bounds.x + 10, bounds.y + 34, bounds.width - 20, bounds.height - 40});
  // Use one tile scale so corresponding wall and floor columns stay aligned.
  const bool paired = m_walls.button->isVisible() && m_floors.button->isVisible();
  const float width = paired ? glacier::util::min(m_walls.grid().width, m_floors.grid().width) : 0.f;
  for (auto* sheet : {&m_walls, &m_floors}) {
    if (!sheet->button->isVisible()) {
      continue;
    }

    auto grid = sheet->grid();
    if (paired) {
      const float height = width / COLUMNS * ROWS * (sheet->wall ? 2 : 1);
      grid.x += (grid.width - width) / 2;
      grid.y += glacier::util::floor((grid.height - height) / 2);
      grid.width = width;
      grid.height = height;
    }

    sheet->button->setGeometry(grid.inset(glacier::Margins::uniform(-4)));
  }

  m_box.layout(m_buttonRow->geometry(), m_footer);
}

void MapDungeonDialog::handle(const glacier::render::InputEvent& event, glacier::Rect area) {
  using enum glacier::render::InputEventType;
  if (!isOpen() || handleMove(event, area)) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (m_walls.handle(event) || m_floors.handle(event)) {
    return;
  }

  if (event.type == KeyEnter && !m_footer[1]->isFocused()) {
    if (m_footer[0]->isEnabled()) {
      accept();
    }

    return;
  }

  m_form->handleEvent(event);
}

void MapDungeonDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  m_accent = theme.palette.accent;
  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38f));
  glacier::Dialog::render(renderer, theme);
}
} // namespace editor
