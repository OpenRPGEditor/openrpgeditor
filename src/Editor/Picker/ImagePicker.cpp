#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/MediaInputPriv.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#if ORE_COMPILE_LAYOUTS
#include "Editor/Picker/ImagePicker.ui.hpp"
#endif
#include <algorithm>
#include <cctype>

namespace editor {
using Json = nlohmann::ordered_json;

namespace {
int number(const Json& image, const char* key, int fallback, int maximum) {
  const auto it = image.find(key);
  return it != image.end() && it->is_number_integer() && *it >= 0 && *it <= maximum ? it->get<int>() : fallback;
}
} // namespace

bool ImagePicker::loadForm() {
  m_form = emplaceChild<glacier::JsonLayout>();
  auto& factory = m_form->factory();
  factory.registerType<CheckerboardButton>("CheckerboardButton", "Images", "PushButton");
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  const bool loaded = m_form->load(glacier::generated::IMAGE_PICKER, diagnostics);
#else
  const auto bytes = glacier::Resource::read(":/assets/layouts/ImagePicker.json");
  const bool loaded = bytes && m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
  if (!loaded) {
    diagnostics.error("{}", glacier::tr("Could not load the image picker form"));
    return false;
  }
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "ImagePicker");
#endif
  bool valid = true;
  const auto bind = [&]<typename T>(T*& control, const std::string& id) {
    control = dynamic_cast<T*>(m_form->widget(id));
    if (!control) {
      diagnostics.error("{}", glacier::trFormat("Missing image picker control {}", id));
      valid = false;
    }
  };

  bind(m_search, "imageSearch");
  bind(m_clear, "clearSearch");
  bind(m_back.names, "imageFiles");
  bind(m_front.names, "overlayFiles");
  bind(m_sheet, "imageSheet");
  bind(m_preview, "imagePreview");
  bind(m_caption, "caption");
  bind(m_buttonRow, "footer");
  bind(m_buttons[0], "ok");
  bind(m_buttons[1], "cancel");
  return valid;
}

ImagePicker::ImagePicker()
: glacier::Dialog(glacier::tr("Select an Image")) {
  setOpen(false);
  m_ready = loadForm();
  if (!m_ready) {
    return;
  }

  m_preview->setTabStop(false);
  m_sheet->setSizePolicy(glacier::SizePolicy::ignored());
  m_preview->setSizePolicy(glacier::SizePolicy::ignored());
  m_clear->clicked.connect([this] {
    m_search->setText({});
    m_clear->setFocused(false);
    m_search->setFocused(true);
  });

  m_search->textChanged.connect([this](std::string_view) {
    if (!m_filtering) {
      filter(m_back);
      if (m_paired) {
        filter(m_front);
      }
    }
  });

  m_back.names->rowSelected.connect([this](int row) {
    if (!m_filtering && row >= 0 && !folderSelected(m_back)) {
      select(m_back.visible[row]);
    }
  });

  m_front.names->rowSelected.connect([this](int row) {
    if (m_filtering || row < 0 || !m_paired || folderSelected(m_front)) {
      return;
    }

    m_front.active = m_front.visible[row];
    m_front.selected = m_front.entries[m_front.active].name;
    m_overlay = load(m_front);
    updateCaption();
  });

  m_sheet->setOverlay([this](glacier::render::Renderer& renderer, glacier::Rect bounds) {
    drawFront(renderer, bounds);
    paintCursor(renderer);
  });

  m_preview->setOverlay([this](glacier::render::Renderer& renderer, glacier::Rect bounds) {
    drawFront(renderer, bounds);
  });

  m_buttons[0]->clicked.connect([this] {
    accept();
  });

  m_buttons[1]->clicked.connect([this] {
    reject();
  });

  translate();
  m_translation = glacier::translations().changed.connectScoped([this] {
    translate();
  });
}

void ImagePicker::translate() {
  setTitle(glacier::tr("Select an Image"));
  m_buttons[0]->setText(glacier::tr("OK"));
  m_buttons[1]->setText(glacier::tr("Cancel"));
  m_search->setPlaceholderText(glacier::tr("Search images"));
  m_clear->setText(glacier::tr("Clear"));
  filter(m_back);
  if (m_paired) {
    filter(m_front);
  }

  updateCaption();
}

// Keep selection independent of filtered row numbers, even when the selected file is hidden.
void ImagePicker::filter(Layer& layer) {
  m_filtering = true;
  layer.names->clear();
  layer.visible.clear();
  const auto query = m_search->text();
  int current = -1;
  for (size_t i = 0; i < layer.entries.size(); ++i) {
    const auto& entry = layer.entries[i];
    std::string label;
    if (!i) {
      label = glacier::tr("(None)");
    } else if (entry.tileSheet >= 0) {
      label = glacier::trFormat("[Tileset {}]", char('B' + entry.tileSheet));
    } else if (entry.missing || entry.folder) {
      label = entry.name;
    } else {
      label = entry.file.stem().generic_string();
    }

    if (i && !(entry.folder && label == "..") && !query.empty() && std::ranges::search(label, query, [](unsigned char a, unsigned char b) {
                                                                     return std::tolower(a) == std::tolower(b);
                                                                   }).begin() == label.end()) {
      continue;
    }

    if (int(i) == layer.active) {
      current = int(layer.visible.size());
    }

    layer.visible.push_back(int(i));
    if (entry.folder) {
      layer.directory.addFolder(*layer.names, std::move(label));
    } else {
      layer.names->addItem(std::move(label));
    }
  }

  layer.names->setCurrentRow(current);
  if (current >= 0) {
    layer.names->scrollToRow(current);
  }

  m_filtering = false;
}

void ImagePicker::setup(bool paired) {
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_filtering = true;
  m_search->setText({});
  m_filtering = false;
  m_character = false;
  m_face = false;
  m_tileSheet = -1;
  m_original = nullptr;
  m_image = nullptr;
  m_tiles = nullptr;
  m_paired = paired;
  m_front.names->setVisible(paired);
  m_front.names->clear();
  m_front.entries.clear();
  m_front.selected.clear();
  m_overlay = {};
  m_sheet->setImage({});
  m_preview->setImage({});
}

void ImagePicker::open(std::string directory, std::string selected, Loader loader) {
  if (!m_ready) {
    return;
  }

  setup(false);
  m_back.selected = std::move(selected);
  m_back.loader = std::move(loader);
  populate(m_back, directory);
  showPicker();
}

void ImagePicker::openPair(std::string directory1, std::string directory2, std::string selected1, std::string selected2) {
  if (!m_ready) {
    return;
  }

  setup(true);
  m_back.selected = std::move(selected1);
  m_front.selected = std::move(selected2);
  m_back.loader = {};
  m_front.loader = {};
  populate(m_back, directory1);
  populate(m_front, directory2);
  showPicker();
}

void ImagePicker::openFace(std::string selected, int index) {
  if (!m_ready) {
    return;
  }

  setup(false);
  m_face = true;
  m_originalFaceIndex = m_faceIndex = glacier::util::clamp(index, 0, 7);
  m_back.selected = std::move(selected);
  m_back.loader = [](std::string_view name) {
    return ResourceManager::instance()->loadFaceImage(name);
  };

  populate(m_back, "faces");
  showPicker();
}

void ImagePicker::openCharacter(const Json& image, const MapTiles* tiles) {
  if (!m_ready) {
    return;
  }

  setup(false);
  m_character = true;
  m_image = image.is_object() ? image : Json::object();
  m_tiles = tiles;
  const auto it = m_image.find("characterName");
  m_back.selected = it != m_image.end() && it->is_string() ? it->get<std::string>() : std::string{};
  m_back.loader = [](std::string_view name) {
    return ResourceManager::instance()->loadCharacterImage(name).withFilter(glacier::render::TextureFilter::Nearest);
  };

  m_original = m_image;
  populate(m_back, "characters", number(m_image, "tileId", 0, 8191));
  m_image = m_original;
  showPicker();
}

void ImagePicker::populate(Layer& layer, const std::string& directory, int tileId) {
  if (!layer.loader) {
    layer.loader = [directory](std::string_view name) {
      return ResourceManager::instance()->loadImage(directory + "/" + std::string(name));
    };
  }

  layer.directory.open(ResourceManager::instance()->imagePath(), directory, layer.selected, MediaDirectory::Type::Image);
  layer.original = layer.selected;
  layer.missing = false;
  rebuild(layer, tileId, true);
}

void ImagePicker::rebuild(Layer& layer, int tileId, bool initial) {
  layer.entries.clear();
  layer.entries.push_back({});
  int selected = 0;
  if (m_tiles) {
    for (int i = 0; i < 4; ++i) {
      if (m_tiles->images[5 + i].isNull()) {
        continue;
      }

      if (tileId > 0 && tileId / 256 == i) {
        selected = int(layer.entries.size());
      }

      layer.entries.push_back({{}, i});
    }
  }

  for (const auto& item : layer.directory.entries()) {
    if (!item.folder && !tileId && item.key == layer.selected) {
      selected = int(layer.entries.size());
    }

    layer.entries.push_back({item.folder ? item.label : item.key, -1, false, item.folder, item.path});
  }

  if (!initial) {
    layer.active = selected || (layer.selected.empty() && !tileId) ? selected : -1;
    filter(layer);
    return;
  }

  // Retain missing project assets until the user explicitly picks another entry.
  if (!selected && (!layer.selected.empty() || tileId > 0)) {
    selected = int(layer.entries.size());
    layer.entries.push_back({tileId > 0 ? glacier::trFormat("Tile {}", tileId) : layer.selected, -1, true});
  }

  layer.missing = layer.entries[selected].missing;
  layer.active = selected;
  if (&layer == &m_back) {
    select(selected);
  } else {
    m_overlay = load(layer);
  }
}

bool ImagePicker::folderSelected(const Layer& layer) const {
  const int row = layer.names->currentRow();
  return row >= 0 && row < int(layer.visible.size()) && layer.entries[layer.visible[row]].folder;
}

bool ImagePicker::navigate(Layer& layer, bool up) {
  if (!up && !folderSelected(layer)) {
    return false;
  }

  const auto label = up ? ".." : layer.entries[layer.visible[layer.names->currentRow()]].name;
  if (layer.directory.enter(label)) {
    if (!m_search->text().empty()) {
      m_search->setText({});
    }

    rebuild(layer, m_character ? number(m_image, "tileId", 0, 8191) : 0, false);
  }

  return true;
}

void ImagePicker::showPicker() {
  translate();
  setOpen(true);
  for (auto* widget : glacier::FocusChain(*this).tabStops()) {
    widget->setFocused(widget == m_back.names);
  }
}

void ImagePicker::select(int row) {
  m_back.active = row;
  const auto& entry = m_back.entries[row];
  const int previousTile = number(m_image, "tileId", 0, 8191);
  m_tileSheet = entry.tileSheet;
  m_back.selected = entry.name;
  m_back.missing = entry.missing;
  m_columns = m_rows = 1;
  if (entry.missing) {
    m_image = m_original;
    m_faceIndex = m_originalFaceIndex;
    if (number(m_original, "tileId", 0, 8191) > 0) {
      m_back.selected.clear();
    }

    m_sheet->setImage({});
    m_preview->setImage({});
    updateCaption();
    return;
  }

  int x = 0;
  int y = 0;
  glacier::Image sheet;
  if (m_tileSheet >= 0) {
    sheet = m_tiles->images[5 + m_tileSheet];
    m_columns = m_rows = 16;
    const int id = previousTile % 256;
    x = id % 8 + (id / 128) * 8;
    y = id / 8 % 16;
  } else if (row > 0) {
    sheet = load(m_back);
    if (m_face) {
      m_columns = 4;
      m_rows = 2;
      x = m_faceIndex % 4;
      y = m_faceIndex / 4;
    } else if (m_character) {
      const bool single = ResourceManager::characterPrefix(m_back.selected).contains('$');
      m_columns = single ? 3 : 12;
      m_rows = single ? 4 : 8;
      const int index = single ? 0 : number(m_image, "characterIndex", 0, 7);
      x = index % 4 * 3 + number(m_image, "pattern", 1, 2);
      y = index / 4 * 4 + glacier::util::max(0, number(m_image, "direction", 2, 8) / 2 - 1);
    }
  }

  m_sheet->setImage(sheet);
  choose(x, y);
}

void ImagePicker::choose(int x, int y) {
  if (m_back.missing) {
    return;
  }

  m_x = glacier::util::clamp(x, 0, m_columns - 1);
  m_y = glacier::util::clamp(y, 0, m_rows - 1);
  m_preview->setImage(m_sheet->image(), {float(m_x) / m_columns, float(m_y) / m_rows, 1.f / m_columns, 1.f / m_rows});
  if (m_face) {
    m_faceIndex = m_y * 4 + m_x;
  }

  if (m_character) {
    // Tiles B through E are stored as two adjacent blocks of eight columns.
    m_image["tileId"] = m_tileSheet < 0 ? 0 : m_tileSheet * 256 + m_x / 8 * 128 + m_y * 8 + m_x % 8;
    m_image["characterName"] = m_back.selected;
    m_image["characterIndex"] = m_tileSheet < 0 ? m_y / 4 * 4 + m_x / 3 : 0;
    m_image["pattern"] = m_tileSheet < 0 ? m_x % 3 : 0;
    m_image["direction"] = m_tileSheet < 0 ? 2 * (m_y % 4 + 1) : 2;
  }

  updateCaption();
}

glacier::Image ImagePicker::load(const Layer& layer) {
  if (layer.active < 0 || layer.selected.empty() || !layer.directory.available(layer.entries[layer.active].file)) {
    return {};
  }

  return layer.loader(layer.selected);
}

void ImagePicker::drawFront(glacier::render::Renderer& renderer, glacier::Rect bounds) {
  if (!m_paired || m_overlay.isNull()) {
    return;
  }

  const auto scale = glacier::util::min(1.f, glacier::util::min(bounds.width / m_overlay.width(), bounds.height / m_overlay.height()));
  const auto width = scale * m_overlay.width();
  const auto height = scale * m_overlay.height();
  renderer.drawImage({bounds.x + (bounds.width - width) / 2, bounds.y + (bounds.height - height) / 2, width, height}, m_overlay);
}

void ImagePicker::updateCaption() {
  if (m_paired) {
    m_caption->setText(glacier::trFormat("{} + {}", m_back.selected.empty() ? glacier::tr("(None)") : m_back.selected, m_front.selected.empty() ? glacier::tr("(None)") : m_front.selected));
    return;
  }

  if (m_back.active == 0) {
    m_caption->setText(glacier::tr("(None)"));
  } else if (m_sheet->image().isNull()) {
    m_caption->setText(glacier::tr("Image unavailable"));
  } else if (m_tileSheet >= 0) {
    m_caption->setText(glacier::trFormat("Tile {}", number(m_image, "tileId", 0, 1023)));
  } else if (m_face) {
    m_caption->setText(glacier::trFormat("Face {}", m_faceIndex + 1));
  } else if (m_character) {
    constexpr std::array directions{trNoop("Down"), trNoop("Left"), trNoop("Right"), trNoop("Up")};
    m_caption->setText(glacier::trFormat("Index {}    {}    Pattern {}", m_y / 4 * 4 + m_x / 3, glacier::tr(directions[m_y % 4]), m_x % 3));
  } else {
    m_caption->setText(glacier::trFormat("{} × {}", m_sheet->image().width(), m_sheet->image().height()));
  }
}

glacier::Rect ImagePicker::sheetRect() const {
  const auto bounds = m_sheet->geometry().inset(glacier::Margins::uniform(4));
  const auto& image = m_sheet->image();
  if (image.isNull() || bounds.width <= 0 || bounds.height <= 0) {
    return {};
  }

  const float scale = glacier::util::min(1.f, glacier::util::min(bounds.width / image.width(), bounds.height / image.height()));
  const float w = scale * image.width();
  const float h = scale * image.height();
  return {bounds.x + (bounds.width - w) / 2, bounds.y + (bounds.height - h) / 2, w, h};
}

void ImagePicker::paintCursor(glacier::render::Renderer& renderer) {
  if ((!m_character && !m_face) || m_sheet->image().isNull()) {
    return;
  }

  const auto rect = sheetRect();
  const float w = rect.width / m_columns;
  const float h = rect.height / m_rows;
  const glacier::Rect cell{rect.x + m_x * w, rect.y + m_y * h, w, h};
  renderer.drawRectBorder(cell, glacier::Color::fromHex(0x151515), 3);
  renderer.drawRectBorder(cell.inset(glacier::Margins::uniform(1)), glacier::Color::fromHex(0xffffff), 1);
}

bool ImagePicker::handle(const glacier::render::InputEvent& event) {
  if (!isOpen()) {
    return false;
  }

  using enum glacier::render::InputEventType;
  if (handleMediaButton(*m_form, event, {m_clear, m_buttons.at(0), m_buttons.at(1)})) {
    return true;
  }

  for (auto* layer : {&m_back, &m_front}) {
    if (!layer->names->isFocused() || (layer == &m_front && !m_paired)) {
      continue;
    }

    if (event.type == KeyBackspace || event.type == KeyLeft) {
      return navigate(*layer, true);
    }

    if ((event.type == KeyEnter || event.type == KeyRight) && navigate(*layer, false)) {
      return true;
    }
  }

  if (event.type == TextInput || event.type == KeyBackspace) {
    std::string text(m_search->text());
    if (event.type == TextInput) {
      text += event.text;
    } else if (!text.empty()) {
      auto pos = text.size() - 1;
      while (pos && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80) {
        --pos;
      }

      text.resize(pos);
    }

    m_search->setText(std::move(text));
    return true;
  }

  if (event.type == KeyEscape) {
    reject();
    return true;
  }

  if (handleMove(event, m_viewport) || handleViewScrollBars(event, {m_back.names, m_front.names})) {
    return true;
  }

  const glacier::Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_pointer = point;
    m_back.names->handleMouseMove(point);
    m_front.names->handleMouseMove(point);
    for (auto* item : glacier::FocusChain(*this).tabStops()) {
      item->setHovered(item->geometry().contains(point));
    }
  }

  if (event.type == MouseWheel && (m_back.names->handleWheel(event.y, m_pointer) || (m_paired && m_front.names->handleWheel(event.y, m_pointer)))) {
    return true;
  }

  // Typing while the list has focus can filter out its current row. Down
  // should select the first match, leaving the explicit None row for Home.
  if (event.type == KeyDown || (event.type == KeyEnter && m_search->isFocused())) {
    auto* list = m_paired && (m_front.names->isFocused() || (m_search->isFocused() && m_back.names->count() < 2)) ? m_front.names : m_back.names;
    if (m_search->isFocused() || (list->isFocused() && list->currentRow() < 0 && !m_search->text().empty())) {
      const int first = list->count() > 1 && list->cellText(1, 0) == ".." ? 2 : 1;
      if (list->count() > first) {
        list->setCurrentRow(first);
        m_search->setFocused(false);
        list->setFocused(true);
      }

      return true;
    }
  }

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

  glacier::FocusChain focus(*this);
  if (focus.handleEvent(event)) {
    return true;
  }

  if (event.type == MouseDown && event.button == 1) {
    if (m_back.names->handleClick(point) || (m_paired && m_front.names->handleClick(point))) {
      auto& layer = m_paired && m_front.names->geometry().contains(point) ? m_front : m_back;
      if (event.clicks >= 2 && navigate(layer, false)) {
        return true;
      }

      if (event.clicks >= 2 && !m_paired && ((!m_character && !m_face) || m_back.active == 0)) {
        accept();
      }
    } else if (m_sheet->isFocused()) {
      const auto rect = sheetRect();
      if (rect.width > 0 && rect.height > 0 && rect.contains(point)) {
        choose(int((point.x - rect.x) * m_columns / rect.width), int((point.y - rect.y) * m_rows / rect.height));
        if (event.clicks >= 2) {
          accept();
        }
      }
    }
  } else if (event.type == KeyEnter) {
    accept();
  }

  return true;
}

void ImagePicker::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  m_viewport = renderer.currentClipRect();
  layoutIn(m_viewport, {m_paired ? 1030.f : 820.f, 652});
  const auto area = contentsRect().inset(glacier::Margins::uniform(12));
  m_back.directory.tintFolders(*m_back.names, theme.palette.textPrimary);
  if (m_paired) {
    m_front.directory.tintFolders(*m_front.names, theme.palette.textPrimary);
  }

  m_form->setGeometry(area);
  m_footer.layout(m_buttonRow->geometry(), m_buttons);
  renderer.drawRectFilled(m_viewport, glacier::Color::fromHex(0, .3f));
  setModifiedTitle(*this,
                   m_character ? m_image != m_original : (m_face && m_faceIndex != m_originalFaceIndex) || m_back.selected != m_back.original || (m_paired && m_front.selected != m_front.original));
  glacier::Dialog::render(renderer, theme);
}
} // namespace editor
