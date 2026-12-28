#include "TilesetEditor.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Database/TileFlags.hpp"
#include "Editor/Database/TileMarkerGlow.hpp"
#include "Editor/Database/TilesetController.hpp"
#include "Editor/Database/TilesetRecord.ui.hpp"
#include "Editor/Map/Checkerboard.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
namespace {
constexpr std::array MODE_IDS{"passage", "directions", "ladder", "bush", "counter", "damageFloor", "terrainTag"};
constexpr std::array PAGES{"A1", "A2", "A3", "A4", "A5", "B", "C", "D", "E"};
constexpr std::array STARTS{2048, 2816, 4352, 5888, 1536, 0, 256, 512, 768};
constexpr std::array ROWS{2, 4, 4, 6, 16, 32, 32, 32, 32};
} // namespace

TilesetEditor::TilesetEditor()
: m_atlas(ResourceManager::instance()->loadTileMarkers(0, 0))
, m_recordForm(emplaceChild<glacier::JsonLayout>()) {
  m_recordForm->setObjectName("tilesetRecord");

  if (!loadForms()) {
    setEnabled(false);
    return;
  }

  m_ready = true;
  m_records->rowSelected.connect([this](int row) {
    if (!m_updating && m_filter.select(row)) {
      showSelection();
    }
  });
  m_maximum->setEnabled(false);
  m_sheetPicker.finished.connect([this](glacier::DialogCode result) {
    const int slot = std::exchange(m_sheetSlot, -1);
    if (result != glacier::DialogCode::Accepted) {
      return;
    }

    if (slot >= 0) {
      chooseSheet(slot);
    }
  });

  m_kind->currentIndexChanged.connect([this](int kind) {
    if (!m_updating && hasSelection()) {
      m_controller.document().setKind(static_cast<size_t>(m_selected), kind);
    }
  });
  m_name->textChanged.connect([this](auto text) {
    if (!m_updating && hasSelection()) {
      m_controller.document().setName(static_cast<size_t>(m_selected), text);
      // Keep the active row pinned until the next search, even mid-rename.
      m_records->setCellText(m_filter.row(), 0, recordLabel(m_selected));
    }
  });
  m_note->textChanged.connect([this](auto text) {
    if (!m_updating && hasSelection()) {
      m_controller.document().setNote(static_cast<size_t>(m_selected), text);
    }
  });

  for (int i = 0; i < 9; ++i) {
    auto* button = m_slots.at(i);
    button->setSizePolicy(glacier::SizePolicy::ignored());
    button->setEnabled(false);
    button->clicked.connect([this, i] {
      if (!hasSelection() || m_sheetPicker.isOpen()) {
        return;
      }

      m_sheetPicker.open("tilesets", selectedRecord().sheets.at(static_cast<size_t>(i)), [](std::string_view name) {
        return ResourceManager::instance()->loadTilesetImage(name);
      });
      if (m_sheetPicker.isOpen()) {
        m_sheetSlot = i;
      }
    });
  }

  for (int i = 0; i < 7; ++i) {
    auto* button = m_modes.at(i);
    button->setSizePolicy(glacier::SizePolicy::preferred());
    button->clicked.connect([this, i] {
      selectMode(static_cast<Mode>(i));
    });
  }

  for (int i = 0; i < 5; ++i) {
    m_pages.at(i)->clicked.connect([this, i] {
      selectPage(i);
    });
  }

  retranslate();
  m_translation = glacier::translations().changed.connectScoped([this] {
    retranslate();
    setGeometry(geometry());
  });

  selectMode(Mode::Passage);
}

bool TilesetEditor::loadForms() {
  m_recordForm->factory().registerNative<EllipsisButton, RecordPanel>();
  FormBindings record(*m_recordForm, "TilesetRecord");
  if (!record.load<glacier::generated::TILESET_RECORD>()) {
    return false;
  }

  record.bind(m_column, "tilesetList");
  if (m_column == nullptr) {
    return false;
  }

  m_records = m_column->bind("tilesets");
  m_maximum = m_column->maximumButton();
  m_maximum->setObjectName("tilesetMaximum");
  record.bind(m_fields, "tilesetFields");
  record.bind(m_palette, "tilesetPalette");
  record.bind(m_options, "tilesetOptions");
  record.bind(m_gridArea, "tilesetGrid");
  record.bind(m_tabs, "tilesetTabs");
  record.bind(m_name, "tilesetName");
  record.bind(m_kind, "tilesetKind");
  record.bind(m_note, "tilesetNote");
  record.bind(m_captions.at(0), "tilesetNameLabel");
  record.bind(m_captions.at(1), "tilesetKindLabel");
  for (size_t i = 0; i < PAGES.size(); ++i) {
    record.bind(m_slots.at(i), std::format("tileset{}", PAGES.at(i)));
    record.bind(m_captions.at(i + 2), std::format("tileset{}Label", PAGES.at(i)));
  }

  for (size_t i = 0; i < MODE_IDS.size(); ++i) {
    record.bind(m_modes.at(i), MODE_IDS.at(i));
  }

  for (size_t i = 0; i < m_pages.size(); ++i) {
    record.bind(m_pages.at(i), std::format("tilesetPage{}", static_cast<char>('A' + i)));
  }

  if (!record.valid()) {
    return false;
  }

  m_maximum->setSizePolicy(glacier::SizePolicy::preferred());
  m_name->setSizePolicy(glacier::SizePolicy::ignored());
  m_kind->setSizePolicy(glacier::SizePolicy::ignored());
  return true;
}

void TilesetEditor::retranslate() {
  // The JSON translation binding restores the long captions before this callback.
  for (size_t i = 0; i < m_sheetLabels.size(); ++i) {
    m_sheetLabels.at(i) = m_captions.at(i + 2)->text();
    m_captions.at(i + 2)->setToolTip(m_sheetLabels.at(i));
  }

  const int selected = m_kind->currentIndex();
  const bool updating = std::exchange(m_updating, true);
  m_column->setTitle(glacier::tr("Tilesets"));
  m_kind->setItems({glacier::tr("World"), glacier::tr("Area")});
  if (selected >= 0) {
    m_kind->setCurrentIndex(selected);
  }

  m_updating = updating;
}

std::string_view TilesetEditor::name() const {
  return hasSelection() ? std::string_view(selectedRecord().name) : std::string_view{};
}

void TilesetEditor::filter(std::string_view query, bool nameOnly) {
  if (m_ready && m_filter.setQuery(query, nameOnly)) {
    refreshRecords(m_selected, false);
  }
}

void TilesetEditor::activate(bool active) {
  if (!m_ready) {
    return;
  }

  setVisible(active);
  m_recordForm->setVisible(active);
  m_maximum->setVisible(active);
  if (!active) {
    closePicker();
    clearHover();
    m_note->setFocused(false);
  }

  for (auto* page : m_pages) {
    page->setVisible(active && hasSelection() && page->isEnabled());
  }

  m_recordForm->updateLayout();
  hidePopup();
}

void TilesetEditor::closePicker() {
  if (m_sheetPicker.isOpen()) {
    m_sheetPicker.reject();
  }
}

void TilesetEditor::discard() {
  if (!m_ready) {
    return;
  }

  closePicker();
  m_controller.document().discard();
  m_note->setFocused(false);
  m_note->clearHistory();
  selectSet(glacier::util::min(m_selected, setCount() - 1));
}

std::string TilesetEditor::recordLabel(int index) const {
  const auto& record = document().records().at(static_cast<std::size_t>(index));
  return std::format("{:04}: {}", record.index, record.name);
}

void TilesetEditor::refreshRecords(int preferred, bool force) {
  const int previous = m_filter.slot();
  m_updating = true;
  m_records->clearRows();
  m_filter.begin(preferred);
  for (int index = 0; index < setCount(); ++index) {
    const auto& record = document().records().at(static_cast<std::size_t>(index));
    auto label = recordLabel(index);
    if (m_filter.append(index, record.name, label)) {
      m_records->addRow({std::move(label)});
    }
  }

  if (hasSelection()) {
    m_records->setSelectedRow(m_filter.row());
    m_records->scrollToRow(m_filter.row());
  }

  m_updating = false;
  if (force || previous != m_filter.slot()) {
    showSelection();
  }
}

void TilesetEditor::selectMode(Mode mode) {
  if (!m_ready) {
    return;
  }

  m_mode = mode;
  for (int i = 0; i < 7; ++i) {
    m_modes.at(i)->setChecked(i == static_cast<int>(mode));
  }
}

void TilesetEditor::selectSet(int index) {
  if (m_ready && index >= 0 && index < setCount()) {
    refreshRecords(index, true);
  }
}

void TilesetEditor::showSelection() {
  selectionChanging.emit();
  closePicker();
  hidePopup();
  m_hover.reset();
  const bool selected = hasSelection();
  m_fields->setVisible(selected);
  m_palette->setVisible(selected);
  m_options->setVisible(selected);
  if (!selected) {
    m_note->setFocused(false);
    m_name->setFocused(false);
    m_rows.clear();
    m_sheets = {};
    m_recordForm->updateLayout();
    return;
  }

  if (m_selected != m_filter.slot()) {
    m_note->clearHistory();
    m_note->setCursorPosition(0);
  }

  m_selected = m_filter.slot();
  const auto& record = selectedRecord();
  m_updating = true;
  m_name->setText(record.name);
  m_note->setText(record.note);
  m_kind->setCurrentIndex(record.kind);
  m_updating = false;
  layoutRecord(geometry());
  updateSheets();
}

void TilesetEditor::chooseSheet(int slot) {
  const auto& name = m_sheetPicker.selectedImage();
  if (!hasSelection() || !ResourceManager::validSheetName(name)) {
    return;
  }

  m_controller.document().setSheet(static_cast<size_t>(m_selected), static_cast<size_t>(slot), name);
  updateSheets(slot);
}

void TilesetEditor::updateSheets(int slot) {
  for (auto* page : m_pages) {
    page->setEnabled(false);
  }

  const auto& sheets = selectedRecord().sheets;
  for (int index = 0; std::cmp_less(index, sheets.size()); ++index) {
    const auto& name = sheets.at(index);
    if (!name.empty()) {
      m_pages.at(index < 5 ? 0 : index - 4)->setEnabled(true);
    }

    if (slot < 0 || index == slot) {
      m_slots.at(index)->setText(name);
      m_slots.at(index)->setToolTip(name);
      m_slots.at(index)->setEnabled(true);
      m_sheets.at(index) = name.empty() ? glacier::Image{} : ResourceManager::instance()->loadTilesetImage(name);
    }
  }

  if (slot >= 0 && !sheets.at(slot).empty()) {
    m_page = slot < 5 ? 0 : slot - 4;
  }

  for (auto* page : m_pages) {
    page->setVisible(isVisible() && page->isEnabled());
  }

  if (!m_pages.at(m_page)->isEnabled()) {
    for (int i = 0; i < 5; ++i) {
      if (m_pages.at(i)->isEnabled()) {
        m_page = i;
        break;
      }
    }
  }

  m_tabs->updateLayout();
  selectPage(m_page);
  if (slot >= 0) {
    for (int row = 0; std::cmp_less(row, m_rows.size()); ++row) {
      if (m_rows.at(static_cast<size_t>(row)).sheet == slot) {
        changeScroll(row);
        break;
      }
    }
  }
}

void TilesetEditor::selectPage(int page) {
  m_page = page;
  m_hover.reset();
  m_viewport.resetPage();
  for (int i = 0; i < 5; ++i) {
    m_pages.at(i)->setChecked(i == page);
  }

  m_rows.clear();
  for (int i = 0; i < 9; ++i) {
    if ((i < 5 ? 0 : i - 4) != page || !hasSelection() || selectedRecord().sheets.at(static_cast<size_t>(i)).empty()) {
      continue;
    }

    for (int y = 0; y < ROWS[i]; ++y) {
      m_rows.push_back({i, y});
    }
  }
  changeScroll(0);
}

void TilesetEditor::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  if (m_ready) {
    layoutRecord(rect);
    changeScroll(0);
  }
}

void TilesetEditor::layoutRecord(glacier::Rect area) {
  const float list = RecordPanel::columnWidth(area.width);
  const float available = area.width - list - 5;
  const float fields = available * .25F;
  const float tile = glacier::util::clamp(glacier::util::floor((available - fields - 151) / TilesetViewport::COLUMNS), 0.F, 48.F);
  const auto size = [](glacier::Widget& widget, float value) {
    if (widget.minimumSize().width != value || widget.maximumSize().width != value) {
      widget.setFixedWidth(value);
    }
  };

  size(*m_column, list);
  size(*m_fields, fields);
  size(*m_palette, tile * TilesetViewport::COLUMNS);
  const float label = glacier::util::min(fields * .38F, 56.F);
  const bool compact = fields < 202;
  for (size_t i = 0; i < m_captions.size(); ++i) {
    size(*m_captions.at(i), i < 2 || compact ? label : 105);
    if (i >= 2 && i - 2 < m_sheetLabels.size()) {
      m_captions.at(i)->setText(compact ? PAGES.at(i - 2) : m_sheetLabels.at(i - 2));
    }
  }

  m_recordForm->setGeometry(area);
  // The form places the entire sheet. Atlas columns and passage bits stay physical.
  m_grid = m_gridArea->geometry();
}

void TilesetEditor::changeScroll(int amount) {
  m_viewport.layout(m_grid, static_cast<int>(m_rows.size()), isRightToLeft());
  m_viewport.scroll(0, static_cast<float>(amount));
  m_cell = m_viewport.cell();
}

int TilesetEditor::tileAt(int x, int y) const {
  if (x < 0 || x >= 8 || y < 0 || y >= int(m_rows.size())) {
    return -1;
  }

  auto [slot, row] = m_rows[y];
  if (m_sheets.at(slot).isNull()) {
    return -1;
  }

  return STARTS[slot] + (8 * row + x) * (slot < 4 ? 48 : 1);
}

void TilesetEditor::edit(int id, bool reverse, int direction) {
  if (!hasSelection() || id <= 0 || id >= TileHelper::TILE_ID_MAX || (m_mode == Mode::Direction && id >= TileHelper::TILE_ID_A1 && id < TileHelper::TILE_ID_A3)) {
    return;
  }

  constexpr int shapes = 48;
  const bool autotile = id >= TileHelper::TILE_ID_A1;
  const int base = autotile ? id - ((id - TileHelper::TILE_ID_A1) % shapes) : id;
  const auto current = flag(base);
  // Ground and autotile pages have no above-character passage state.
  const auto value =
      m_mode == Mode::Passage && id >= TileHelper::TILE_ID_A5 ? static_cast<std::uint16_t>((current & ~31U) | ((current & 15U) == 15U ? 0U : 15U)) : changeFlag(current, m_mode, reverse, direction);
  m_controller.document().setFlags(static_cast<size_t>(m_selected), base, autotile ? shapes : 1, value);
}

std::optional<std::string> TilesetEditor::checkMaximum(int limit) const {
  const auto& sets = document().records();
  if (sets.empty() || limit < sets.front().index) {
    return glacier::tr("Keep at least one tileset.");
  }

  if (limit < document().savedMaximum() && checkTilesetLimit) {
    return checkTilesetLimit(limit);
  }

  return std::string{};
}

void TilesetEditor::resizeSets(int limit) {
  if (limit > document().maximum() && limit > ObjectLimits(m_controller.file().parent_path()).records(rpgm::files::TILESETS)) {
    return;
  }

  const int row = m_controller.document().setMaximum(limit, m_selected);
  if (row >= 0) {
    selectSet(row);
  }
}

void TilesetEditor::undo(bool redo) {

  if (editingOverlay()) {
    return;
  }

  if (editingNote()) {
    if (redo) {
      m_note->redo();
    } else {
      m_note->undo();
    }

    return;
  }

  const auto selection = m_controller.document().undo(m_selected, redo);
  if (selection.row >= 0 && (selection.sheet < 0 || selection.row != m_selected)) {
    selectSet(selection.row);
  }

  if (selection.sheet >= 0 && hasSelection() && selection.row == m_selected) {
    updateSheets(selection.sheet);
  }
}

bool TilesetEditor::handleScrollBar(const glacier::render::InputEvent& event) {
  if (hasSelection() && m_viewport.handleBar(event)) {
    m_hover.reset();
    return true;
  }

  return handleViewScrollBars(event, {m_records});
}

bool TilesetEditor::handleView(const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
  if (event.type == glacier::render::InputEventType::MouseWheel && m_records->handleWheel(event.y, cursor)) {
    return true;
  }

  if (!hasSelection() || !m_viewport.handle(event, cursor)) {
    return false;
  }

  m_hover = cursor;
  m_cell = m_viewport.cell();
  return true;
}

void TilesetEditor::clearHover() {
  m_hover.reset();
  if (m_ready) {
    m_note->handleEvent({.type = glacier::render::InputEventType::MouseLeave});
  }

  for (auto& child : children()) {
    if (auto* widget = dynamic_cast<glacier::Widget*>(child.get())) {
      widget->setHovered(false);
    }
  }
}

void TilesetEditor::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
  using enum glacier::render::InputEventType;
  if (!m_ready || !isVisible()) {
    return;
  }

  if (editingOverlay()) {
    m_sheetPicker.handle(event);
    return;
  }

  m_records->handleMouseMove(cursor);
  if (event.type == MouseDown && event.button == 1) {
    if (m_records->handleClick(cursor)) {
      return;
    }

    if (hasSelection() && m_kind->geometry().contains(cursor)) {
      m_kind->showPopup(renderer);
      return;
    }
  }

  m_hover.reset();
  if (!hasSelection() || !grid().contains(cursor) || m_cell < 1) {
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
  const auto bounds = grid();

  if (!hasSelection() || m_cell < 1 || bounds.height < 1) {
    return;
  }

  r.drawRect(bounds, colors.base, colors.border, 2, 1);
  r.pushClipRect(bounds);
  const float markerSize = m_cell * (m_mode == Mode::Direction ? 1.f / 3 : .5f);
  const auto atlas = r.rasterizeAtlas(m_atlas, 4, 5, markerSize);
  const int first = m_viewport.firstRow();
  const int end = glacier::util::min(static_cast<int>(m_rows.size()), first + static_cast<int>(std::ceil(bounds.height / m_cell)) + 1);
  const float left = m_viewport.left();
  const float top = m_viewport.top();
  paintCheckerboard(r, {.x = left, .y = top, .width = m_cell * 8, .height = static_cast<float>(end) * m_cell}, bounds);
  glacier::Rect highlight{};
  int symbol = -1;
  for (int visual = first; visual < end; ++visual) {
    const auto [slot, y] = m_rows[visual];
    const auto& sheet = m_sheets.at(slot);
    if (sheet.isNull()) {
      if (visual == first || y == 0) {
        r.drawText({.x = bounds.x, .y = top + (static_cast<float>(visual) * m_cell)}, glacier::tr("Image unavailable"), colors.textSecondary);
      }

      continue;
    }

    for (int x = 0; x < 8; ++x) {
      const glacier::Rect cell{.x = left + (static_cast<float>(x) * m_cell), .y = top + (static_cast<float>(visual) * m_cell), .width = m_cell, .height = m_cell};
      if (!glacier::util::rectOverlaps(cell, bounds)) {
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
          const int lines = slot > 4 ? 16 : ROWS[slot];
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
  m_viewport.renderBars(r, theme);
}

bool TilesetEditor::loadTilesets(const std::filesystem::path& file, const std::filesystem::path& directory, TilesetController::Input input) {
  if (!m_ready || !m_controller.load(file, std::move(input))) {
    return false;
  }

  m_directory = directory.empty() ? file.parent_path().parent_path() / "img" / "tilesets" : directory;
  refreshDocument();
  return true;
}

bool TilesetEditor::reload() {
  if (!m_ready || !m_controller.reload()) {
    return false;
  }

  refreshDocument();
  return true;
}

void TilesetEditor::refreshDocument() {
  closePicker();
  m_note->clearHistory();
  m_maximum->setEnabled(document().canResize());
  selectSet(0);
}

bool TilesetEditor::stage(rpgm::DatabaseSave& batch, std::string& error) {
  return m_controller.stage(batch, error);
}

} // namespace editor
