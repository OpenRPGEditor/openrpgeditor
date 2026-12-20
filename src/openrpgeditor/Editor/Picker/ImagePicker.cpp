#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <algorithm>

namespace editor {
using namespace glacier;
using Json = nlohmann::ordered_json;
namespace {
int number(const Json& image, const char* key, int fallback, int maximum) {
  const auto it = image.find(key);
  return it != image.end() && it->is_number_integer() && *it >= 0 && *it <= maximum ? it->get<int>() : fallback;
}
} // namespace

ImagePicker::ImagePicker()
: Dialog(tr("Select an Image")) {
  setOpen(false);
  m_names = emplaceChild<ListWidget>();
  m_names->rowSelected.connect([this](int row) {
    if (row >= 0)
      select(row);
  });
  m_sheet = emplaceChild<CheckerboardButton>();
  m_sheet->setOverlay([this](render::Renderer& renderer, Rect) { paintCursor(renderer); });
  m_caption = emplaceChild<Label>();
  m_buttons[0] = emplaceChild<PushButton>();
  m_buttons[1] = emplaceChild<PushButton>();
  m_buttons[0]->clicked.connect([this] { accept(); });
  m_buttons[1]->clicked.connect([this] { reject(); });
  translate();
  m_translation = translations().changed.connectScoped([this] { translate(); });
}

void ImagePicker::translate() {
  setTitle(tr("Select an Image"));
  m_buttons[0]->setText(tr("OK"));
  m_buttons[1]->setText(tr("Cancel"));
  for (size_t i = 0; i < m_entries.size(); ++i) {
    const auto& entry = m_entries[i];
    m_names->setCellText(int(i), 0, i == 0 ? tr("(None)") : entry.tileSheet < 0 ? entry.name : trFormat("[Tileset {}]", char('B' + entry.tileSheet)));
  }
  updateCaption();
}

void ImagePicker::open(std::string directory, std::string selected, Loader loader) {
  m_character = false;
  m_image = nullptr;
  m_tiles = nullptr;
  m_selected = std::move(selected);
  m_loader = std::move(loader);
  if (!m_loader)
    m_loader = [directory](std::string_view name) { return ResourceManager::instance()->loadImage(directory + "/" + std::string(name)); };
  populate(std::move(directory), 0);
}

void ImagePicker::openCharacter(const Json& image, const MapTiles* tiles) {
  m_character = true;
  m_image = image.is_object() ? image : Json::object();
  m_tiles = tiles;
  const auto it = m_image.find("characterName");
  m_selected = it != m_image.end() && it->is_string() ? it->get<std::string>() : std::string{};
  m_loader = [](std::string_view name) { return ResourceManager::instance()->loadCharacterImage(name).withFilter(render::TextureFilter::Nearest); };
  populate("characters", number(m_image, "tileId", 0, 8191));
}

void ImagePicker::populate(std::string directory, int tileId) {
  auto names = ResourceManager::instance()->getDirectoryContents("img/" + directory, ".png");
  std::ranges::sort(names);
  m_entries.clear();
  m_entries.push_back({});
  int selected = 0;
  if (m_tiles) {
    for (int i = 0; i < 4; ++i) {
      if (m_tiles->images[5 + i].isNull())
        continue;
      if (tileId > 0 && tileId / 256 == i)
        selected = int(m_entries.size());
      m_entries.push_back({{}, i});
    }
  }
  for (auto& name : names) {
    if (!tileId && name == m_selected)
      selected = int(m_entries.size());
    m_entries.push_back({std::move(name)});
  }
  // Retain missing project assets until the user explicitly picks another entry.
  if (!selected && (!m_selected.empty() || tileId > 0)) {
    selected = int(m_entries.size());
    m_entries.push_back({tileId > 0 ? trFormat("Tile {}", tileId) : m_selected, -1, true});
  }
  m_names->clear();
  for (size_t i = 0; i < m_entries.size(); ++i)
    m_names->addItem({});
  m_original = m_image;
  m_originalSelection = m_selected;
  m_names->setCurrentRow(selected);
  if (m_character)
    m_image = m_original;
  translate();
  setOpen(true);
  for (auto* widget : FocusChain(*this).tabStops())
    widget->setFocused(widget == m_names);
}

void ImagePicker::select(int row) {
  const auto& entry = m_entries[row];
  const int previousTile = number(m_image, "tileId", 0, 8191);
  m_tileSheet = entry.tileSheet;
  m_selected = entry.name;
  m_columns = m_rows = 1;
  if (entry.missing) {
    m_image = m_original;
    if (number(m_original, "tileId", 0, 8191) > 0)
      m_selected.clear();
    m_sheet->setImage({});
    m_preview.setImage({});
    updateCaption();
    return;
  }
  int x = 0;
  int y = 0;
  Image sheet;
  if (m_tileSheet >= 0) {
    sheet = m_tiles->images[5 + m_tileSheet];
    m_columns = m_rows = 16;
    const int id = previousTile % 256;
    x = id % 8 + (id / 128) * 8;
    y = id / 8 % 16;
  } else if (row > 0) {
    if (m_selected.find_first_of("/\\:") == std::string::npos)
      sheet = m_loader(m_selected);
    if (m_character) {
      const bool single = std::string_view(m_selected).substr(0, m_selected.find_first_not_of("!$")).contains('$');
      m_columns = single ? 3 : 12;
      m_rows = single ? 4 : 8;
      const int index = single ? 0 : number(m_image, "characterIndex", 0, 7);
      x = index % 4 * 3 + number(m_image, "pattern", 1, 2);
      y = index / 4 * 4 + util::max(0, number(m_image, "direction", 2, 8) / 2 - 1);
    }
  }
  m_sheet->setImage(sheet);
  choose(x, y);
}

void ImagePicker::choose(int x, int y) {
  if (m_entries[m_names->currentRow()].missing)
    return;
  m_x = util::clamp(x, 0, m_columns - 1);
  m_y = util::clamp(y, 0, m_rows - 1);
  m_preview.setImage(m_sheet->image(), {float(m_x) / m_columns, float(m_y) / m_rows, 1.f / m_columns, 1.f / m_rows});
  if (m_character) {
    // Tiles B through E are stored as two adjacent blocks of eight columns.
    m_image["tileId"] = m_tileSheet < 0 ? 0 : m_tileSheet * 256 + m_x / 8 * 128 + m_y * 8 + m_x % 8;
    m_image["characterName"] = m_selected;
    m_image["characterIndex"] = m_tileSheet < 0 ? m_y / 4 * 4 + m_x / 3 : 0;
    m_image["pattern"] = m_tileSheet < 0 ? m_x % 3 : 0;
    m_image["direction"] = m_tileSheet < 0 ? 2 * (m_y % 4 + 1) : 2;
  }
  updateCaption();
}

void ImagePicker::updateCaption() {
  if (m_names->currentRow() <= 0)
    m_caption->setText(tr("(None)"));
  else if (m_sheet->image().isNull())
    m_caption->setText(tr("Image unavailable"));
  else if (m_tileSheet >= 0)
    m_caption->setText(trFormat("Tile {}", number(m_image, "tileId", 0, 1023)));
  else if (m_character) {
    constexpr std::array directions{trNoop("Down"), trNoop("Left"), trNoop("Right"), trNoop("Up")};
    m_caption->setText(trFormat("Index {}    {}    Pattern {}", m_y / 4 * 4 + m_x / 3, tr(directions[m_y % 4]), m_x % 3));
  } else
    m_caption->setText(trFormat("{} × {}", m_sheet->image().width(), m_sheet->image().height()));
}

Rect ImagePicker::sheetRect() const {
  const auto bounds = m_sheet->geometry().inset(Margins::uniform(4));
  const auto& image = m_sheet->image();
  if (image.isNull() || bounds.width <= 0 || bounds.height <= 0)
    return {};
  const float scale = util::min(1.f, util::min(bounds.width / image.width(), bounds.height / image.height()));
  const float w = scale * image.width();
  const float h = scale * image.height();
  return {bounds.x + (bounds.width - w) / 2, bounds.y + (bounds.height - h) / 2, w, h};
}

void ImagePicker::paintCursor(render::Renderer& renderer) {
  if (!m_character || m_sheet->image().isNull())
    return;
  const auto rect = sheetRect();
  const float w = rect.width / m_columns;
  const float h = rect.height / m_rows;
  const Rect cell{rect.x + m_x * w, rect.y + m_y * h, w, h};
  renderer.drawRectBorder(cell, Color::fromHex(0x151515), 3);
  renderer.drawRectBorder(cell.inset(Margins::uniform(1)), Color::fromHex(0xffffff), 1);
}

bool ImagePicker::handle(const render::InputEvent& event) {
  if (!isOpen())
    return false;
  using enum render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return true;
  }
  if (handleMove(event, m_viewport) || handleViewScrollBars(event, {m_names}))
    return true;
  const Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_pointer = point;
    m_names->handleMouseMove(point);
    for (auto* item : FocusChain(*this).tabStops())
      item->setHovered(item->geometry().contains(point));
  }
  if (event.type == MouseWheel)
    m_names->handleWheel(event.y, m_pointer);
  if (m_sheet->isFocused()) {
    if (event.type == KeyLeft || event.type == KeyRight || event.type == KeyUp || event.type == KeyDown) {
      choose(m_x + (event.type == KeyRight) - (event.type == KeyLeft), m_y + (event.type == KeyDown) - (event.type == KeyUp));
      return true;
    }
    if (event.type == KeyEnter || event.type == KeySpace) {
      accept();
      return true;
    }
  }
  FocusChain focus(*this);
  if (focus.handleEvent(event))
    return true;
  if (event.type == MouseDown && event.button == 1) {
    if (m_names->handleClick(point)) {
      if (event.clicks >= 2 && (!m_character || m_names->currentRow() == 0))
        accept();
    } else if (m_sheet->isFocused()) {
      const auto rect = sheetRect();
      if (rect.width > 0 && rect.height > 0 && rect.contains(point)) {
        choose(int((point.x - rect.x) * m_columns / rect.width), int((point.y - rect.y) * m_rows / rect.height));
        if (event.clicks >= 2)
          accept();
      }
    } else if (auto* button = dynamic_cast<AbstractButton*>(focus.current()))
      button->click();
  } else if (event.type == KeyEnter)
    accept();
  return true;
}

void ImagePicker::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  const auto& metrics = renderer.window().displayMetrics();
  m_viewport = {0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  layoutIn(m_viewport, {820, 614});
  const auto area = contentsRect().inset(Margins::uniform(12));
  const float width = util::min(196.f, area.width * .3f);
  const float height = util::max(0.f, area.height - 80);
  m_names->setGeometry({area.x, area.y, width, height});
  m_sheet->setGeometry({area.x + width + 10, area.y, area.width - width - 10, height});
  m_caption->setGeometry({area.x + 84, area.bottom() - 78, area.width - 84, 32});
  m_footer.layout({area.x + 84, area.bottom() - 36, area.width - 84, 36}, m_buttons);
  renderer.drawRectFilled(m_viewport, Color::fromHex(0, .3f));
  setModifiedTitle(*this, m_character ? m_image != m_original : m_selected != m_originalSelection);
  Dialog::render(renderer, theme);
  m_preview.setGeometry({area.x, area.bottom() - 74, 74, 74});
  m_preview.render(renderer, theme);
}
} // namespace editor
