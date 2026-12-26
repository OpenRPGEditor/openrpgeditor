#include "TilesetEditor.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Database/TileFlags.hpp"
#include "Editor/Database/TileMarkerGlow.hpp"
#include "Editor/Map/Checkerboard.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "Utils/AtomicFile.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#ifdef EDITOR_JSON
#include <nlohmann/json.hpp>
#endif

namespace editor {
namespace {
constexpr std::array captions{
    trNoop("Name"), trNoop("Mode"), trNoop("A1 (Animation)"), trNoop("A2 (Ground)"), trNoop("A3 (Buildings)"), trNoop("A4 (Walls)"), trNoop("A5 (Normal)"), "B", "C", "D", "E"};
constexpr std::array names{trNoop("Passage"), trNoop("Passage (4 dir)"), trNoop("Ladder"), trNoop("Bush"), trNoop("Counter"), trNoop("Damage Floor"), trNoop("Terrain Tag")};
constexpr std::array pages{"A1", "A2", "A3", "A4", "A5", "B", "C", "D", "E"};
constexpr std::array starts{2048, 2816, 4352, 5888, 1536, 0, 256, 512, 768};
constexpr std::array rows{2, 4, 4, 6, 16, 32, 32, 32, 32};
} // namespace

TilesetEditor::TilesetEditor()
: m_atlas(ResourceManager::instance()->loadTileMarkers(0, 0)) {
  m_column = emplaceChild<RecordPanel>();
  m_records = m_column->bind("tilesets");
  m_records->rowSelected.connect([this](int row) {
    if (!m_updating && row >= 0 && row < int(m_visibleSets.size())) {
      selectSet(m_visibleSets[row]);
    }
  });

  m_maximum = m_column->maximumButton();
  m_maximum->setObjectName("tilesetMaximum");
  m_maximum->setEnabled(false);
  m_general = emplaceChild<glacier::HeaderedGroupBox>();
  m_images = emplaceChild<glacier::HeaderedGroupBox>();
  m_flags = emplaceChild<glacier::HeaderedGroupBox>();
  m_noteGroup = emplaceChild<glacier::HeaderedGroupBox>();
  m_name = emplaceChild<glacier::LineEdit>();
  m_note = emplaceChild<glacier::LineEdit>();
  m_kind = emplaceChild<glacier::ComboBox>();

  m_kind->currentIndexChanged.connect([this](int kind) {
    if (!m_updating) {
      m_tilesets.setKind(static_cast<size_t>(m_selected), kind);
    }
  });

  m_name->textChanged.connect([this](auto text) {
    if (!m_updating) {
      m_tilesets.setName(static_cast<size_t>(m_selected), text);
      refreshRecords();
    }
  });

  m_note->textChanged.connect([this](auto text) {
    if (!m_updating) {
      m_tilesets.setNote(static_cast<size_t>(m_selected), text);
    }
  });

  for (int i = 0; i < 11; ++i) {
    m_captions[i] = emplaceChild<glacier::Label>();
  }

  for (int i = 0; i < 9; ++i) {
    auto* button = emplaceChild<glacier::PushButton>();
    button->clicked.connect([this, i] {
      selectPage(i < 5 ? 0 : i - 4);
      for (int row = 0; row < int(m_rows.size()); ++row) {
        if (m_rows[row].sheet == i) {
          changeScroll(row);
          break;
        }
      }
    });

    m_slots[i] = button;
  }

  for (int i = 0; i < 7; ++i) {
    auto* button = emplaceChild<glacier::PushButton>();
    button->setCheckable(true);
    m_modes[i] = button;
    button->clicked.connect([this, i] {
      selectMode(Mode(i));
    });
  }

  for (int i = 0; i < 5; ++i) {
    auto* button = emplaceChild<glacier::PushButton>(std::string(1, char('A' + i)));
    m_pages[i] = button;
    button->setCheckable(true);
    button->clicked.connect([this, i] {
      selectPage(i);
    });
  }

  retranslate();
  m_translation = glacier::translations().changed.connectScoped([this] {
    retranslate();
  });

  selectMode(Mode::Passage);
}

void TilesetEditor::retranslate() {
  m_column->setTitle(glacier::tr("Tilesets"));
  m_general->setTitle(glacier::tr("General Settings"));
  m_images->setTitle(glacier::tr("Images"));
  m_flags->setTitle(glacier::tr("Flags"));
  m_noteGroup->setTitle(glacier::tr("Note"));
  for (size_t i = 0; i < m_modes.size(); ++i) {
    m_modes[i]->setText(glacier::tr(names[i]));
  }

  for (size_t i = 0; i < m_captions.size(); ++i) {
    m_captions[i]->setText(i >= 7 ? std::string(captions[i]) : glacier::tr(captions[i]));
  }

  const int selected = m_kind->currentIndex();
  const bool updating = std::exchange(m_updating, true);
  m_kind->setItems({glacier::tr("World"), glacier::tr("Area")});
  if (selected >= 0) {
    m_kind->setCurrentIndex(selected);
  }

  m_updating = updating;
}

std::string_view TilesetEditor::name() const {
  return m_tilesets.records().empty() ? std::string_view{} : std::string_view(m_tilesets.records().at(static_cast<size_t>(m_selected)).name);
}

void TilesetEditor::filter(std::string_view text, bool header) {
  m_filter = text;
  m_byHeader = header;
  refreshRecords();
}

void TilesetEditor::discard() {
  m_tilesets.discard();
  selectSet(glacier::util::min(m_selected, setCount() - 1));
}

void TilesetEditor::refreshRecords() {
  m_updating = true;
  m_records->clearRows();
  m_visibleSets.clear();
  for (int i = 0; i < setCount(); ++i) {
    const auto& item = m_tilesets.records().at(static_cast<size_t>(i));
    const auto id = std::to_string(item.index);
    const auto label = std::string(id.size() < 4 ? 4 - id.size() : 0, '0') + id + ": " + item.name;
    const std::string_view match = m_byHeader ? std::string_view(item.name) : std::string_view(label);
    if (!match.contains(m_filter)) {
      continue;
    }

    m_visibleSets.push_back(i);
    m_records->addRow({label});
    if (i == m_selected) {
      m_records->setSelectedRow(m_records->rowCount() - 1);
    }
  }

  m_updating = false;
}

void TilesetEditor::selectMode(Mode mode) {
  m_mode = mode;
  for (int i = 0; i < 7; ++i) {
    m_modes[i]->setChecked(i == int(mode));
  }
}

void TilesetEditor::selectSet(int index) {
  if (index < 0 || index >= setCount()) {
    return;
  }

  m_selected = index;
  const auto& set = m_tilesets.records().at(static_cast<size_t>(index));
  m_updating = true;
  m_name->setText(set.name);
  m_note->setText(set.note);
  m_kind->setCurrentIndex(set.kind);
  refreshRecords();
  for (auto* page : m_pages) {
    page->setEnabled(false);
  }

  for (int i = 0; i < 9; ++i) {
    const auto& sheet = set.sheets[i];
    auto* slot = m_slots[i];
    slot->setText(sheet);
    slot->setEnabled(!sheet.empty());
    if (slot->isEnabled()) {
      m_pages[i < 5 ? 0 : i - 4]->setEnabled(true);
    }

    m_sheets[i] = sheet.empty() ? glacier::Image{} : ResourceManager::instance()->loadTilesetImage(sheet);
  }

  for (auto* page : m_pages) {
    page->setVisible(page->isEnabled());
  }

  if (!m_pages[m_page]->isEnabled()) {
    for (int i = 0; i < 5; ++i) {
      if (m_pages[i]->isEnabled()) {
        m_page = i;
        break;
      }
    }
  }

  selectPage(m_page);
}

void TilesetEditor::selectPage(int page) {
  m_page = page;
  m_hover.reset();
  m_viewport.resetPage();
  for (int i = 0; i < 5; ++i) {
    m_pages[i]->setChecked(i == page);
  }

  m_rows.clear();
  for (int i = 0; i < 9; ++i) {
    if ((i < 5 ? 0 : i - 4) != page || !m_slots[i]->isEnabled()) {
      continue;
    }

    for (int y = 0; y < rows[i]; ++y) {
      m_rows.push_back({i, y});
    }
  }
  changeScroll(0);
}

void TilesetEditor::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  const auto records = rect.x;
  const auto body = rect.height;
  const auto pageTop = rect.y;
  const auto listWidth = RecordPanel::columnWidth(rect.width);
  m_column->setGeometry({.x = records, .y = pageTop, .width = listWidth, .height = body});
  const float left = records + listWidth + 5;
  const float available = rect.right() - left;
  const float form = available * .25F;
  m_general->setGeometry({.x = left, .y = pageTop, .width = form, .height = 96});
  m_images->setGeometry({.x = left, .y = pageTop + 102, .width = form, .height = body - 102});
  for (size_t i = 0; i < m_captions.size(); ++i) {
    if (i >= 2 && i < 7 && form < 202) {
      m_captions.at(i)->setText(pages.at(i - 2));
    } else if (i >= 2 && i < 7) {
      m_captions.at(i)->setText(glacier::tr(captions.at(i)));
    }

    const float label = glacier::util::min(form * .38F, 56.F);
    const float labelWidth = form >= 202 && i >= 2 ? 105 : label;
    const float top = i < 2 ? pageTop + 27 + (32 * static_cast<float>(i)) : pageTop + 129 + (static_cast<float>(i - 2) * glacier::util::min(39.F, (body - 134) / 9));
    m_captions.at(i)->setGeometry({.x = left + 6, .y = top, .width = labelWidth, .height = 26});
    glacier::Widget* field = m_name;
    if (i == 1) {
      field = m_kind;
    } else if (i >= 2) {
      field = m_slots.at(i - 2);
    }

    field->setGeometry({.x = left + labelWidth + 6, .y = top, .width = form - labelWidth - 12, .height = 26});
  }

  m_cell = glacier::util::min(48.F, glacier::util::floor((available - form - 151) / 8));
  m_grid = {.x = left + form + 7, .y = pageTop, .width = m_cell * 8, .height = body - 35};
  int shown = 0;
  for (auto* tab : m_pages) {
    if (tab->isEnabled()) {
      tab->setGeometry({.x = m_grid.x + (static_cast<float>(shown++) * 40), .y = m_grid.bottom() + 6, .width = 37, .height = 28});
    }
  }

  const float right = m_grid.right() + 8;
  const float rightWidth = rect.right() - right + 1;
  m_flags->setGeometry({.x = right, .y = pageTop, .width = rightWidth, .height = 263});
  for (size_t i = 0; i < m_modes.size(); ++i) {
    m_modes.at(i)->setGeometry({.x = right + 6, .y = pageTop + 26 + (static_cast<float>(i) * 33.F), .width = rightWidth - 12, .height = 29});
  }

  m_noteGroup->setGeometry({.x = right, .y = pageTop + 269, .width = rightWidth, .height = body - 269});
  m_note->setGeometry({.x = right + 6, .y = pageTop + 295, .width = rightWidth - 12, .height = body - 301});
  changeScroll(0);
}

void TilesetEditor::changeScroll(int amount) {
  m_viewport.layout(m_grid, static_cast<int>(m_rows.size()));
  m_viewport.scroll(0, static_cast<float>(amount));
  m_cell = m_viewport.cell();
}

int TilesetEditor::tileAt(int x, int y) const {
  if (x < 0 || x >= 8 || y < 0 || y >= int(m_rows.size())) {
    return -1;
  }

  auto [slot, row] = m_rows[y];
  if (m_sheets[slot].isNull()) {
    return -1;
  }

  return starts[slot] + (8 * row + x) * (slot < 4 ? 48 : 1);
}

void TilesetEditor::edit(int id, bool reverse, int direction) {
  if (m_tilesets.records().empty() || id <= 0 || id >= TileHelper::TILE_ID_MAX || (m_mode == Mode::Direction && id >= TileHelper::TILE_ID_A1 && id < TileHelper::TILE_ID_A3)) {
    return;
  }

  constexpr int shapes = 48;
  const bool autotile = id >= TileHelper::TILE_ID_A1;
  const int base = autotile ? id - ((id - TileHelper::TILE_ID_A1) % shapes) : id;
  const auto current = flag(base);
  // Ground and autotile pages have no above-character passage state.
  const auto value =
      m_mode == Mode::Passage && id >= TileHelper::TILE_ID_A5 ? static_cast<std::uint16_t>((current & ~31U) | ((current & 15U) == 15U ? 0U : 15U)) : changeFlag(current, m_mode, reverse, direction);
  m_tilesets.setFlags(static_cast<size_t>(m_selected), base, autotile ? shapes : 1, value);
}

void TilesetEditor::resizeSets(int limit) {
  const int row = m_tilesets.setMaximum(limit, m_selected);
  if (row >= 0) {
    selectSet(row);
  }
}

void TilesetEditor::undo(bool redo) {
  const auto selection = m_tilesets.undo(m_selected, redo);
  if (selection.row >= 0) {
    selectSet(selection.row);
  }
}

bool TilesetEditor::handleScrollBar(const glacier::render::InputEvent& event) {
  return handleViewScrollBars(event, {m_records});
}

bool TilesetEditor::handleView(const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
  if (event.type == glacier::render::InputEventType::MouseWheel && m_records->handleWheel(event.y, cursor)) {
    return true;
  }

  if (!m_viewport.handle(event, cursor)) {
    return false;
  }

  m_hover = cursor;
  m_cell = m_viewport.cell();
  return true;
}

void TilesetEditor::clearHover() {
  m_hover.reset();
  for (auto& child : children()) {
    if (auto* widget = dynamic_cast<glacier::Widget*>(child.get())) {
      widget->setHovered(false);
    }
  }
}

void TilesetEditor::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
  using enum glacier::render::InputEventType;
  m_records->handleMouseMove(cursor);
  if (event.type == MouseDown && event.button == 1) {
    if (m_records->handleClick(cursor)) {
      return;
    }

    if (m_kind->geometry().contains(cursor)) {
      m_kind->showPopup(renderer);
      return;
    }
  }

  for (auto& child : children()) {
    auto* button = dynamic_cast<glacier::AbstractButton*>(child.get());
    if (!button || !button->isVisible()) {
      continue;
    }

    button->setHovered(button->geometry().contains(cursor));
    if (event.type == MouseDown && event.button == 1 && button->isHovered()) {
      button->click();
      return;
    }
  }

  m_hover.reset();
  if (!m_grid.contains(cursor) || m_cell < 1) {
    return;
  }

  m_hover = cursor;
  if (event.type == MouseDown && (event.button == 1 || event.button == 3)) {
    const auto point = m_viewport.tile(cursor);
    const auto column = static_cast<int>(point.x);
    const auto row = static_cast<int>(point.y);
    edit(tileAt(column, row), event.button == 3, directionAt(point.x - static_cast<float>(column), point.y - static_cast<float>(row)));
  }
}

void TilesetEditor::paint(glacier::render::Renderer& r, const glacier::Theme& theme) {
  const auto& colors = theme.palette;

  if (m_cell < 1 || m_grid.height < 1) {
    return;
  }

  r.drawRect(m_grid, colors.base, colors.border, 2, 1);
  r.pushClipRect(m_grid);
  const float markerSize = m_cell * (m_mode == Mode::Direction ? 1.f / 3 : .5f);
  const auto atlas = r.rasterizeAtlas(m_atlas, 4, 5, markerSize);
  const int first = m_viewport.firstRow();
  const int end = glacier::util::min(static_cast<int>(m_rows.size()), first + static_cast<int>(std::ceil(m_grid.height / m_cell)) + 1);
  const float left = m_viewport.left();
  const float top = m_viewport.top();
  paintCheckerboard(r, {.x = left, .y = top, .width = m_cell * 8, .height = static_cast<float>(end) * m_cell}, m_grid);
  glacier::Rect highlight{};
  int symbol = -1;
  for (int visual = first; visual < end; ++visual) {
    const auto [slot, y] = m_rows[visual];
    const auto& sheet = m_sheets[slot];
    if (sheet.isNull()) {
      if (visual == first || y == 0) {
        r.drawText({.x = m_grid.x, .y = top + (static_cast<float>(visual) * m_cell)}, glacier::tr("Image unavailable"), colors.textSecondary);
      }

      continue;
    }

    for (int x = 0; x < 8; ++x) {
      const glacier::Rect cell{.x = left + (static_cast<float>(x) * m_cell), .y = top + (static_cast<float>(visual) * m_cell), .width = m_cell, .height = m_cell};
      if (!glacier::util::rectOverlaps(cell, m_grid)) {
        continue;
      }

      {
        // Representative swatches for animated and multi-shape groups.
        if (slot < 4) {
          const int column = slot == 0 ? std::array{0, 0, 6, 6, 8, 14, 8, 14, 0, 6, 0, 6, 8, 14, 8, 14}.at((8 * y) + x) : x * 2;
          const int row = slot == 0 ? (x % 2 + 2 * y) * 3 : slot == 1 ? 3 * y : slot == 2 ? 2 * y : 5 * (y / 2) + 3 * (y % 2);
          const float height = std::array{12.F, 12.F, 8.F, 15.F}.at(slot);
          const int sourceRow = slot == 0 ? std::array{0, 3, 0, 3, 0, 0, 3, 3, 6, 6, 9, 9, 6, 6, 9, 9}.at((8 * y) + x) : row;
          r.drawImageRegion(cell, sheet, {.x = static_cast<float>(column) / 16.F, .y = static_cast<float>(sourceRow) / height, .width = 1.F / 16, .height = 1.F / height});
        } else {
          const int columns = slot > 4 ? 16 : 8;
          const int lines = slot > 4 ? 16 : rows[slot];
          r.drawImageRegion(cell, sheet, {float(x + 8 * (y / 16)) / columns, float(y % 16) / lines, 1.f / columns, 1.f / lines});
        }
      }

      const int id = tileAt(x, visual);
      r.drawRectBorder(cell, glacier::Color::fromHex(0x111111, .4F));

      if (id <= 0 || (m_mode == Mode::Direction && slot < 2)) {
        continue;
      }

      const bool hovered = m_hover && cell.contains(*m_hover);
      int target = 0;
      if (hovered && m_mode == Mode::Direction) {
        target = directionAt((m_hover->x - cell.x) / m_cell, (m_hover->y - cell.y) / m_cell);
      }

      const auto marker = [&](int index, int dx, int dy, float size, int direction) {
        const float sideLength = m_cell * size;
        glacier::Rect dst{cell.x + (m_cell - sideLength) / 2 + dx * m_cell / 3, cell.y + (m_cell - sideLength) / 2 + dy * m_cell / 3, sideLength, sideLength};
        const bool active = hovered && target == direction;
        if (active) {
          highlight = dst;
          symbol = index;
        }

        if (!atlas.isNull()) {
          if (!active) {
            r.drawImageRegion(dst, atlas, TileMarkerGlow::source(index), .70F);
          }
        } else {
          constexpr std::array labels{"O", "X", "H", ".", "v", "<", ">", "^", "*", "~", "D", "!", "0", "1", "2", "3", "4", "5", "6", "7"};
          r.drawRectFilled(dst, glacier::Color::fromHex(0x111111, .75f), 2);
          r.drawText(glacier::util::centerTextInRect(dst, r.measureText(labels[index]), 0, 0), labels[index], glacier::Color{});
        }
      };

      const auto flags = flag(id);
      if (m_mode == Mode::Direction) {
        marker(3, 0, 0, 1.F / 3, 0);
        marker((flags & 1U) != 0 ? 3 : 4, 0, 1, 1.F / 3, 1);
        marker((flags & 2U) != 0 ? 3 : 5, -1, 0, 1.F / 3, 2);
        marker((flags & 4U) != 0 ? 3 : 6, 1, 0, 1.F / 3, 4);
        marker((flags & 8U) != 0 ? 3 : 7, 0, -1, 1.F / 3, 8);
      } else {
        marker(markerIndex(flags, m_mode), 0, 0, .5F, 0);
      }
    }
  }

  if (highlight.width > 0) {
    m_glow.paint(r, atlas, symbol, highlight, colors.hoverBorder.value_or(colors.accentHover));
  }

  r.popClipRect();
}

bool TilesetEditor::loadTilesets(const std::filesystem::path& file, const std::filesystem::path& directory, const rpgm::JsonTransaction* snapshot) {
#ifdef EDITOR_JSON
  rpgm::JsonTransaction local;
  if (!snapshot) {
    if (!local.read(file, [](const auto& rows) {
          return rows.is_array();
        })) {
      return false;
    }

    snapshot = &local;
  }

  const auto& data = snapshot->value();
  ProjectFiles::TilesetDocument document;
  if (!document.load(data)) {
    return false;
  }

  for (const auto& set : document.records()) {
    for (const auto& sheet : set.sheets) {
      if (!ResourceManager::validSheetName(sheet)) {
        return false;
      }
    }
  }

  m_source = snapshot->source();
  if (snapshot == &local) {
    rpgm::commitDocument(file, data, m_source);
  }

  m_tilesets = std::move(document);
  m_maximum->setEnabled(m_tilesets.canResize());
  m_directory = directory.empty() ? file.parent_path().parent_path() / "img" / "tilesets" : directory;
  selectSet(0);
  return true;

#else
  (void)file;
  (void)directory;
  return false;
#endif
}

bool TilesetEditor::save(const std::filesystem::path& file, std::string& error, const std::function<bool()>& beforeCommit) {
#ifdef EDITOR_JSON
  error.clear();
  if (m_source.empty()) {
    error = glacier::tr("Open the database before saving.");
    return false;
  }
  if (!m_tilesets.isModified()) {
    return beforeCommit();
  }
  const auto unchanged = [&] {
    std::ifstream current(file);
    if (!current) {
      return false;
    }

    const auto disk = nlohmann::json::parse(current, nullptr, false);
    return !disk.is_discarded() && disk == nlohmann::json::parse(m_source, nullptr, false);
  };

  if (!unchanged()) {
    error = glacier::tr("Tilesets.json changed outside the editor. Reload before saving.");
    return false;
  }

  auto data = nlohmann::ordered_json::parse(m_source, nullptr, false);
  m_tilesets.overlay(data);

  auto bytes = data.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  rpgm::AtomicFile output(file);
  if (nlohmann::ordered_json::parse(bytes, nullptr, false) != data || !output.stage(bytes)) {
    error = glacier::tr("Could not write Tilesets.json.");
  } else if (!unchanged()) {
    error = glacier::tr("Tilesets.json changed outside the editor. Reload before saving.");
  } else if (!beforeCommit()) {
    return false;
  } else if (!output.commit()) {
    error = glacier::tr("Could not replace Tilesets.json.");
  }

  if (!error.empty()) {
    return false;
  }

  rpgm::commitDocument(file, data, bytes);
  m_source = std::move(bytes);
  m_tilesets.checkpoint();
  return true;
#else
  (void)file;
  return false;
#endif
}

} // namespace editor
