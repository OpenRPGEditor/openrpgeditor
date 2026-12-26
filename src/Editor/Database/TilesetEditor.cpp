#include "TilesetEditor.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Map/Checkerboard.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/SideTabBar.hpp"
#include "Utils/AtomicFile.hpp"
#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#ifdef EDITOR_JSON
#include <nlohmann/json.hpp>
#endif

namespace editor {
namespace {
constexpr std::array categories{trNoop("Actors"), trNoop("Classes"),        trNoop("Skills"),     trNoop("Items"),    trNoop("Weapons"),       trNoop("Armors"), trNoop("Enemies"),
                                trNoop("Troops"), trNoop("States"),         trNoop("Animations"), trNoop("Tilesets"), trNoop("Common Events"), trNoop("System"), trNoop("Types"),
                                trNoop("Terms"),  trNoop("Game Constants"), trNoop("Templates"),  trNoop("Mappings"), trNoop("Documentation"), trNoop("Locale")};
constexpr std::array captions{
    trNoop("Name"), trNoop("Mode"), trNoop("A1 (Animation)"), trNoop("A2 (Ground)"), trNoop("A3 (Buildings)"), trNoop("A4 (Walls)"), trNoop("A5 (Normal)"), "B", "C", "D", "E"};
constexpr std::array names{trNoop("Passage"), trNoop("Passage (4 dir)"), trNoop("Ladder"), trNoop("Bush"), trNoop("Counter"), trNoop("Damage Floor"), trNoop("Terrain Tag")};
constexpr std::array pages{"A1", "A2", "A3", "A4", "A5", "B", "C", "D", "E"};
constexpr std::array starts{2048, 2816, 4352, 5888, 1536, 0, 256, 512, 768};
constexpr std::array rows{2, 4, 4, 6, 16, 32, 32, 32, 32};
} // namespace

TilesetEditor::TilesetEditor()
: m_atlas(ResourceManager::instance()->loadTileMarkers(0, 0)) {
  m_filterGroup = emplaceChild<glacier::HeaderedGroupBox>();
  m_filterGroup->setCheckable(true);
  m_filterGroup->toggled.connect([this](bool) {
    refreshRecords();
  });

  m_filter = m_filterGroup->emplaceChild<glacier::LineEdit>();

  m_byHeader = m_filterGroup->emplaceChild<glacier::CheckBox>();
  m_filter->textChanged.connect([this](auto) {
    refreshRecords();
  });

  m_byHeader->clicked.connect([this] {
    refreshRecords();
  });

  auto slot = m_categories.begin();
  for (const auto* name : categories) {
    auto* button = emplaceChild<glacier::PushButton>();
    const auto index = m_sideTabs.count();
    button->setCheckable(true);
    button->setVisible(index < DatabasePages::standardCategories);
    button->setEnabled(index < DatabasePages::standardCategories);

    button->setObjectName(std::string("category") + name);
    m_sideTabs.addTab(*button);

    *slot++ = button;
  }

  m_items = emplaceChild<ItemEditor>();
  m_actors = emplaceChild<ActorEditor>(m_items->effectChoices());
  m_databasePage = emplaceChild<DatabasePageEditor>(m_items->effectChoices());
  m_databasePage->battleTestRequested.connect([this](int id) {
    if (currentCategory() == TROOPS_CATEGORY && id > 0) {
      battleTestRequested.emit(id);
    }
  });

  m_databasePage->imagePairRequested.connect([this](std::string directory1, std::string directory2, std::string selected1, std::string selected2) {
    m_systemImages.openPair(std::move(directory1), std::move(directory2), std::move(selected1), std::move(selected2));
  });

  m_systemImages.accepted.connect([this] {
    m_databasePage->setImagePair(m_systemImages.selectedImage(), m_systemImages.selectedImage2());
  });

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
  for (const auto* column : {m_column, m_actors->recordPanel(), m_items->recordPanel(), m_databasePage->recordPanel()}) {
    if (column != nullptr) {
      auto* button = column->maximumButton();
      button->clicked.connect([this, button] {
        if (button == activeMaximum()) {
          openMaximum();
        }
      });
    }
  }

  m_limitPicker.accepted.connect([this] {
    const int count = m_limitPicker.maximum();
    if (showingActors()) {
      m_actors->setMaximum(count);
    } else if (showingItems()) {
      m_items->setMaximum(count);
    } else if (showingPage()) {
      m_databasePage->setMaximum(count);
    } else if (currentCategory() == TILESETS_CATEGORY) {
      resizeSets(count);
    }
  });

  m_general = emplaceChild<glacier::HeaderedGroupBox>();
  m_images = emplaceChild<glacier::HeaderedGroupBox>();
  m_flags = emplaceChild<glacier::HeaderedGroupBox>();
  m_noteGroup = emplaceChild<glacier::HeaderedGroupBox>();
  m_name = emplaceChild<glacier::LineEdit>();
  m_note = emplaceChild<glacier::LineEdit>();
  m_kind = emplaceChild<glacier::ComboBox>();

  m_kind->currentIndexChanged.connect([this](int kind) {
    if (!m_updating) {
      m_sets[m_selected].kind = kind;
      m_tilesetsModified = m_limit != m_savedLimit || m_sets != m_checkpoint;
    }
  });

  m_name->textChanged.connect([this](auto text) {
    if (!m_updating) {
      m_sets[m_selected].name = text;
      m_tilesetsModified = m_limit != m_savedLimit || m_sets != m_checkpoint;
      refreshRecords();
    }
  });

  m_note->textChanged.connect([this](auto text) {
    if (!m_updating) {
      m_sets[m_selected].note = text;
      m_tilesetsModified = m_limit != m_savedLimit || m_sets != m_checkpoint;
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

  for (int i = 0; i < 3; ++i) {
    m_footer[i] = emplaceChild<glacier::PushButton>();
    m_footer[i]->clicked.connect([this, i] {
      if (i == 1) {
        m_actors->discard();
        m_items->discard();
        m_databasePage->pages().discard();
        if (showingPage()) {
          m_databasePage->refresh();
        }

        m_sets = m_checkpoint;
        m_limit = m_savedLimit;
        m_tilesetsModified = false;
        m_undo.clear();
        m_redo.clear();
        selectSet(glacier::util::min(m_selected, setCount() - 1));
      } else {
        applied.emit();
        if (isModified()) {
          return;
        }
      }

      if (i != 2) {
        finished.emit(i == 0);
      }
    });
  }

  retranslate();
  m_translation = glacier::translations().changed.connectScoped([this] {
    retranslate();
  });

  m_sideTabs.currentChanged.connect([this](int category) {
    activateCategory(category);
  });

  selectMode(Mode::Passage);
  showActors(false);
}

void TilesetEditor::retranslate() {
  m_filterGroup->setTitle(glacier::tr("Filter"));
  m_filter->setPlaceholderText(glacier::tr("Search"));
  m_byHeader->setText(glacier::tr("By header"));
  m_column->setTitle(glacier::tr("Tilesets"));
  m_general->setTitle(glacier::tr("General Settings"));
  m_images->setTitle(glacier::tr("Images"));
  m_flags->setTitle(glacier::tr("Flags"));
  m_noteGroup->setTitle(glacier::tr("Note"));
  for (size_t i = 0; i < m_categories.size(); ++i) {
    m_categories[i]->setText(glacier::tr(categories[i]));
  }

  for (size_t i = 0; i < m_modes.size(); ++i) {
    m_modes[i]->setText(glacier::tr(names[i]));
  }

  for (size_t i = 0; i < m_captions.size(); ++i) {
    m_captions[i]->setText(i >= 7 ? std::string(captions[i]) : glacier::tr(captions[i]));
  }

  m_footer[0]->setText(glacier::tr("OK"));
  m_footer[1]->setText(glacier::tr("Cancel"));
  m_footer[2]->setText(glacier::tr("Apply"));
  const int selected = m_kind->currentIndex();
  const bool updating = std::exchange(m_updating, true);
  m_kind->setItems({glacier::tr("World"), glacier::tr("Area")});
  if (selected >= 0) {
    m_kind->setCurrentIndex(selected);
  }

  m_updating = updating;
}

std::string TilesetEditor::categoryTitle() const {
  return std::string(m_sideTabs.button(currentCategory())->text());
}

std::string_view TilesetEditor::name() const {
  if (activePluginTab() != nullptr) {
    return {};
  }

  return showingPage() ? m_databasePage->name() : showingItems() ? m_items->name() : showingActors() ? m_actors->name() : std::string_view(m_sets[m_selected].name);
}

void TilesetEditor::refreshRecords() {
  m_databasePage->filter(m_filterGroup->isChecked() ? m_filter->text() : std::string_view{}, m_byHeader->isChecked());
  m_items->filter(m_filterGroup->isChecked() ? m_filter->text() : std::string_view{}, m_byHeader->isChecked());
  m_actors->filter(m_filterGroup->isChecked() ? m_filter->text() : std::string_view{}, m_byHeader->isChecked());
  m_updating = true;
  m_records->clearRows();
  m_visibleSets.clear();
  for (int i = 0; i < setCount(); ++i) {
    auto& item = m_sets[i];
    const auto id = std::to_string(item.index);
    const auto label = std::string(id.size() < 4 ? 4 - id.size() : 0, '0') + id + ": " + item.name;
    const std::string_view match = m_byHeader->isChecked() ? std::string_view(item.name) : std::string_view(label);
    if (m_filterGroup->isChecked() && !match.contains(m_filter->text())) {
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

bool TilesetEditor::categoryAvailable(int category) const {
  return m_sideTabs.isAvailable(category) && (category < DatabasePages::standardCategories || category >= std::ssize(m_categories) || m_databasePage->pages().extensionsEnabled());
}

ore::script::PluginUi* TilesetEditor::activePluginTab() const {
  const int offset = currentCategory() - static_cast<int>(m_categories.size());
  return offset >= 0 && offset < std::ssize(m_pluginTabs) ? (m_pluginTabs.begin() + offset)->panel.get() : nullptr;
}

void TilesetEditor::removePluginTabs(const ore::script::PluginUi& owner) {
  if (!std::ranges::any_of(m_pluginTabs, [&](const auto& tab) {
        return tab.owner == &owner;
      })) {
    return;
  }

  for (auto index = std::ssize(m_pluginTabs); index > 0; --index) {
    const auto it = m_pluginTabs.begin() + (index - 1);
    const auto& tab = *it;
    if (tab.owner != &owner) {
      continue;
    }

    if (activePluginTab() == tab.panel.get()) {
      showCategory(TILESETS_CATEGORY);
    }

    auto* button = tab.button;
    m_pluginTabs.erase(it);
    m_sideTabs.removeTab(static_cast<int>(std::ssize(m_categories) + index - 1));
    takeChild(button);
  }

  layoutControls();
}

void TilesetEditor::updatePluginTabs(const ore::script::PluginUi& owner) {
  if (m_sideTabs.count() < static_cast<int>(m_categories.size())) {
    return;
  }

  std::string selected;
  for (const auto& tab : m_pluginTabs) {
    if (tab.owner == &owner && activePluginTab() == tab.panel.get()) {
      selected = tab.id;
    }
  }

  // Build isolated forms before retiring the last working set.
  std::vector<PluginTab> pending;
  const auto tabs = owner.databaseTabs();
  for (const auto& info : tabs) {
    auto panel = std::make_unique<ore::script::PluginUi>();
    if (!owner.openDatabaseTab(info.id, *panel)) {
      return;
    }

    pending.push_back({.owner = &owner, .id = info.id, .button = nullptr, .panel = std::move(panel)});
  }

  removePluginTabs(owner);
  if (pending.empty()) {
    return;
  }

  auto info = tabs.begin();
  for (auto& tab : pending) {
    tab.button = emplaceChild<glacier::PushButton>(info->title);
    ++info;
    tab.button->setObjectName("pluginCategory." + tab.id);
    const int index = m_sideTabs.addTab(*tab.button);
    m_pluginTabs.push_back(std::move(tab));
    if (m_pluginTabs.back().id == selected) {
      showCategory(index);
    }
  }

  layoutControls();
}

void TilesetEditor::showCategory(int category) {
  if (!categoryAvailable(category)) {
    category = TILESETS_CATEGORY;
  }

  if (category == currentCategory()) {
    activateCategory(category);
  } else {
    m_sideTabs.setCurrentIndex(category);
  }
}

void TilesetEditor::activateCategory(int category) {
  if (m_limitPicker.isOpen()) {
    m_limitPicker.reject();
  }

  if (m_systemImages.isOpen()) {
    m_systemImages.reject();
  }

  m_actors->hidePopup();
  m_items->hidePopup();
  if (auto* panel = activePluginTab()) {
    panel->setGeometry(m_databasePage->geometry());
  }

  m_databasePage->setVisible(showingPage());
  if (showingPage()) {
    m_databasePage->open(category);
  }

  m_actors->setVisible(showingActors());
  m_items->setVisible(showingItems());
  bool properties = false;
  for (auto& child : children()) {
    auto* widget = dynamic_cast<glacier::Widget*>(child.get());
    if (widget == m_column) {
      properties = true;
    }

    if (widget == m_footer[0]) {
      break;
    }

    if (properties) {
      widget->setVisible(currentCategory() == TILESETS_CATEGORY);
    }
  }

  for (auto* page : m_pages) {
    page->setVisible(currentCategory() == TILESETS_CATEGORY && page->isEnabled());
  }

  m_kind->hidePopup();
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
  const auto& set = m_sets[index];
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
    page->setVisible(currentCategory() == TILESETS_CATEGORY && page->isEnabled());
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
  m_hover = -1;
  m_row = 0;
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
}

void TilesetEditor::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  layoutControls();
}

void TilesetEditor::layoutControls() {
  const auto g = geometry();
  const float bar = 15;
  const float minWidth = 814;
  constexpr float pluginRow = 27;
  const float pluginHeight = pluginRow * static_cast<float>(m_pluginTabs.size());
  const float minHeight = 518 + pluginHeight;
  const float availableHeight = glacier::util::max(0.f, g.height - 44);
  const bool horizontal = g.width - (availableHeight < minHeight ? bar : 0) < minWidth;
  const bool vertical = availableHeight - (horizontal ? bar : 0) < minHeight;
  m_view = {g.x, g.y, glacier::util::max(0.f, g.width - (vertical ? bar : 0)), glacier::util::max(0.f, availableHeight - (horizontal ? bar : 0))};
  const float width = glacier::util::max(minWidth, m_view.width);
  const float height = glacier::util::max(minHeight, m_view.height);
  m_horizontal.setGeometry({g.x, m_view.bottom(), m_view.width, bar});
  m_vertical.setGeometry({m_view.right(), g.y, bar, m_view.height});
  m_horizontal.setVisible(horizontal);
  m_vertical.setVisible(vertical);
  m_horizontal.setRange(0, width - m_view.width);
  m_vertical.setRange(0, height - m_view.height);
  m_horizontal.setPageStep(m_view.width);
  m_vertical.setPageStep(m_view.height);
  const float origin = g.x - m_horizontal.value();
  const float x = origin + 5;
  const float y = g.y + 5 - m_vertical.value();
  const float sidebar = glacier::util::clamp(width * .138f, 108.f, 148.f);
  m_filterGroup->setGeometry({x, y, sidebar, 81});
  m_filter->setGeometry({x + 6, y + 25, sidebar - 12, 25});
  m_byHeader->setGeometry({x + 6, y + 51, sidebar - 12, 24});
  const float body = height - 10;
  const int count = m_categories.back()->isVisible() ? int(m_categories.size()) : DatabasePages::standardCategories;
  const float line = glacier::util::min(pluginRow, (body - 88 - pluginHeight) / static_cast<float>(count));
  for (int i = 0; i < count; ++i) {
    m_categories[i]->setGeometry({x, y + 87 + i * line, sidebar, line - 1});
  }

  float top = y + 87 + (static_cast<float>(count) * line);
  for (const auto& tab : m_pluginTabs) {
    tab.button->setGeometry({.x = x, .y = top, .width = sidebar, .height = pluginRow - 1});
    top += pluginRow;
  }

  const float records = x + sidebar + 5;
  m_actors->setGeometry({records, y, width - sidebar - 16, body});
  m_items->setGeometry(m_actors->geometry());
  m_databasePage->setGeometry(m_actors->geometry());
  if (auto* panel = activePluginTab()) {
    panel->setGeometry(m_databasePage->geometry());
  }
  const float listWidth = RecordPanel::columnWidth(width - sidebar - 16);
  m_column->setGeometry({records, y, listWidth, body});
  const float left = records + listWidth + 5;
  const float available = width - (left - origin) - 6;
  const float form = available * .25f;
  m_general->setGeometry({left, y, form, 96});
  m_images->setGeometry({left, y + 102, form, body - 102});
  for (int i = 0; i < 11; ++i) {
    if (i >= 2 && i < 7 && form < 202) {
      m_captions[i]->setText(pages[i - 2]);
    } else if (i >= 2 && i < 7) {
      m_captions[i]->setText(glacier::tr(captions[i]));
    }

    const float label = glacier::util::min(form * .38f, 56.f);
    const float labelWidth = form >= 202 && i >= 2 ? 105 : label;
    const float top = i < 2 ? y + 27 + 32 * i : y + 129 + (i - 2) * glacier::util::min(39.f, (body - 134) / 9);
    m_captions[i]->setGeometry({left + 6, top, labelWidth, 26});
    glacier::Widget* field = m_name;
    if (i == 1) {
      field = m_kind;
    } else if (i >= 2) {
      field = m_slots[i - 2];
    }

    field->setGeometry({left + labelWidth + 6, top, form - labelWidth - 12, 26});
  }

  m_cell = glacier::util::min(48.f, glacier::util::floor((available - form - 151) / 8));
  m_grid = {left + form + 7, y, m_cell * 8, body - 35};
  int shown = 0;
  for (auto* tab : m_pages) {
    if (tab->isEnabled()) {
      tab->setGeometry({m_grid.x + shown++ * 40, m_grid.bottom() + 6, 37, 28});
    }
  }

  const float right = m_grid.right() + 8;
  const float rightWidth = origin + width - right - 5;
  m_flags->setGeometry({right, y, rightWidth, 263});
  for (int i = 0; i < 7; ++i) {
    m_modes[i]->setGeometry({right + 6, y + 26 + i * 33.f, rightWidth - 12, 29});
  }

  m_noteGroup->setGeometry({right, y + 269, rightWidth, body - 269});
  m_note->setGeometry({right + 6, y + 295, rightWidth - 12, body - 301});
  buttons.layout({g.x + 5, g.bottom() - 40, g.width - 10, 38}, m_footer);
  changeScroll(0);
}

void TilesetEditor::changeScroll(int amount) {
  if (m_cell < 1) {
    return;
  }

  m_row = glacier::util::clamp(m_row + amount, 0, glacier::util::max(0, int(m_rows.size()) - glacier::util::max(1, int(m_grid.height / m_cell))));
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
  if (id <= 0 || id >= 8192 || (m_mode == Mode::Direction && id >= 2048 && id < 4352)) {
    return;
  }

  const int base = id >= 2048 ? id - (id - 2048) % 48 : id;
  auto& flags = m_sets[m_selected].flags;
  auto first = flags.begin() + base;
  if (m_undo.size() == 256) {
    m_undo.erase(m_undo.begin());
  }

  const int count = id >= 2048 ? 48 : 1;
  m_undo.emplace_back(FlagChange{m_selected, base, {first, first + count}});
  m_redo.clear();
  // Ground and autotile pages have no above-character passage state.
  const auto value = m_mode == Mode::Passage && id >= 1536 ? static_cast<std::uint16_t>((*first & ~31) | ((*first & 15) == 15 ? 0 : 15)) : changeFlag(*first, m_mode, reverse, direction);
  std::fill_n(first, count, value);
  m_tilesetsModified = m_limit != m_savedLimit || m_sets != m_checkpoint;
}

glacier::PushButton* TilesetEditor::activeMaximum() const {
  if (currentCategory() == TILESETS_CATEGORY) {
    return m_maximum;
  }

  const RecordPanel* column = nullptr;
  if (showingActors()) {
    column = m_actors->recordPanel();
  } else if (showingItems()) {
    column = m_items->recordPanel();
  } else if (showingPage()) {
    column = m_databasePage->recordPanel();
  }

  return column != nullptr && column->isVisible() ? column->maximumButton() : nullptr;
}

void TilesetEditor::openMaximum() {
  const auto* maximum = activeMaximum();
  if (maximum == nullptr || !maximum->isVisible() || !maximum->isEnabled() || editingOverlay()) {
    return;
  }

  ObjectPicker::Objects records;
  int count{};
  int selected = 1;
  if (currentCategory() == TILESETS_CATEGORY) {
    count = m_limit;
    selected = m_sets.at(m_selected).index;
    for (const auto& set : m_sets) {
      records.emplace(set.index, set.name);
    }
  } else if (showingActors()) {
    count = m_actors->maximum();
    for (const auto& actor : m_actors->document().records()) {
      records.emplace(actor.index, actor.name);
    }
  } else {
    count = showingItems() ? m_items->maximum() : m_databasePage->pages().maximum();
    const auto& data = showingItems() ? m_items->items() : m_databasePage->pages().document();
    for (int id = 1; id <= count; ++id) {
      const auto& row = data[id];
      if (row.is_object()) {
        const auto name = row.find("name");
        records.emplace(id, name != row.end() && name->is_string() ? name->get<std::string>() : std::string{});
      }
    }

    if (showingItems()) {
      selected = m_items->selectedId();
    }
  }

  m_limitPicker.openMaximum(glacier::tr("Change Maximum"), std::move(records), selected, m_databasePage->groupedObjects(), count, [this](int limit) {
    return std::optional<std::string>{currentCategory() == TILESETS_CATEGORY && limit < m_sets.front().index ? glacier::tr("Keep at least one tileset.") : std::string{}};
  });
}

void TilesetEditor::resizeSets(int limit) {
  if (limit == m_limit || limit < 1) {
    return;
  }

  Resize change{limit, m_selected, {}};
  for (int id = m_limit + 1; id <= limit; ++id) {
    auto& set = change.tail.emplace_back();
    set.index = id;
    set.kind = 0;
  }

  swapSize(change);
  m_undo.emplace_back(std::move(change));
  m_redo.clear();
  m_tilesetsModified = m_limit != m_savedLimit || m_sets != m_checkpoint;
}

void TilesetEditor::swapSize(Resize& change) {
  // Store only the removed suffix. Empty slots between IDs stay empty, and
  // undo after a save can restore the exact fields belonging to each record.
  if (change.limit < m_limit) {
    const auto first = std::ranges::upper_bound(m_sets, change.limit, {}, &Set::index);
    change.tail.assign(std::make_move_iterator(first), std::make_move_iterator(m_sets.end()));
    m_sets.erase(first, m_sets.end());
  } else {
    m_sets.insert(m_sets.end(), std::make_move_iterator(change.tail.begin()), std::make_move_iterator(change.tail.end()));
    change.tail = std::vector<Set>{};
  }

  std::swap(m_limit, change.limit);
  const auto selected = std::exchange(change.selected, m_selected);
  selectSet(glacier::util::min(selected, setCount() - 1));
}

void TilesetEditor::undo(bool redo) {
  if (activePluginTab() != nullptr) {
    return;
  }

  if (editingOverlay()) {
    return;
  }

  if (showingPage()) {
    if (m_databasePage->pages().undo(redo)) {
      m_databasePage->refresh();
    }

    return;
  }

  if (showingItems()) {
    m_items->undo(redo);
    return;
  }

  if (showingActors()) {
    m_actors->undo(redo);
    return;
  }

  auto& from = redo ? m_redo : m_undo;
  auto& to = redo ? m_undo : m_redo;
  if (from.empty()) {
    return;
  }

  auto& item = from.back();
  if (auto* resize = std::get_if<Resize>(&item)) {
    swapSize(*resize);
  } else if (auto* change = std::get_if<FlagChange>(&item)) {
    auto& flags = m_sets.at(change->set).flags;
    std::swap_ranges(change->previous.begin(), change->previous.end(), flags.begin() + change->base);
  }

  m_tilesetsModified = m_limit != m_savedLimit || m_sets != m_checkpoint;
  to.push_back(std::move(item));
  from.pop_back();
}

void TilesetEditor::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (m_limitPicker.isOpen()) {
    m_limitPicker.handle(event);
    return;
  }

  if (m_systemImages.isOpen()) {
    m_systemImages.handle(event);
    return;
  }

  if (showingPage() && m_databasePage->editingEffects()) {
    if (event.type == MouseMove) {
      m_cursor = {event.x, event.y};
    }

    m_databasePage->handleEffects(renderer, event, m_cursor);
    return;
  }

  if (showingActors() && m_actors->editingOverlay()) {
    if (event.type == MouseMove) {
      m_cursor = {event.x, event.y};
    }

    m_actors->handle(renderer, event, m_cursor);
    return;
  }

  if (showingItems() && m_items->isEditingEffect()) {
    if (event.type == MouseMove) {
      m_cursor = {event.x, event.y};
    }

    m_items->handle(renderer, event, m_cursor);
    return;
  }

  if (showingItems() && m_items->handlePopup(event)) {
    return;
  }

  if (showingActors() && m_actors->handlePopup(event)) {
    return;
  }

  if (m_kind->isPopupVisible() && m_kind->handlePopupEvent(event)) {
    return;
  }

  const glacier::Vec2 pos{event.x, event.y};
  if (m_dragBar) {
    if (event.type == MouseUp || event.type == FocusLost || event.type == KeyEscape || event.leftButtonHeld == false) {
      m_dragBar->setPressed(false);
      m_dragBar = nullptr;
    } else if (event.type == MouseMove) {
      const glacier::Vec2 delta = m_dragBar == &m_horizontal ? glacier::Vec2{m_grabOffset, 0} : glacier::Vec2{0, m_grabOffset};
      m_dragBar->setValueFromPoint(pos + delta);
      layoutControls();
    }

    return;
  }

  if (currentCategory() == TILESETS_CATEGORY && (event.type != MouseDown || m_view.contains(pos)) && handleViewScrollBars(event, {m_records})) {
    return;
  }

  if (event.type == MouseMove || event.type == MouseDown) {
    m_cursor = pos;
    for (auto* bar : {&m_horizontal, &m_vertical}) {
      bar->setHovered(bar->isVisible() && bar->geometry().contains(pos));
      if (bar->isHovered() && event.type == MouseDown && event.button == 1) {
        m_dragBar = bar;
        bar->setPressed(true);
        const auto thumb = bar->thumbRect();
        const auto diff = glacier::util::rectCenter(thumb) - pos;
        m_grabOffset = thumb.contains(pos) ? (bar == &m_horizontal ? diff.x : diff.y) : 0;
        if (!thumb.contains(pos)) {
          bar->setValueFromPoint(pos);
          layoutControls();
        }

        return;
      }
    }

    for (auto* button : m_footer) {
      button->setHovered(button->geometry().contains(pos));
      if (button->isHovered() && event.type == MouseDown && event.button == 1) {
        button->click();
        return;
      }
    }

    if (!m_view.contains(pos)) {
      m_filterGroup->handleEvent({.type = MouseLeave});
      m_byHeader->setHovered(false);
      m_hover = -1;
      return;
    }
  }

  if (event.type == MouseDown && !geometry().contains({event.x, event.y})) {
    return;
  }

  if (auto* panel = activePluginTab()) {
    const auto bounds = m_databasePage->geometry();
    const bool pointer = event.type == MouseMove || event.type == MouseDown || event.type == MouseUp;
    if (!pointer || (bounds.contains(pos) && m_view.contains(pos))) {
      if (event.type == MouseDown) {
        if (auto* focused = m_focus.current()) {
          focused->setFocused(false);
        }
      }

      if (m_focus.current() == nullptr && panel->handleEvent(event)) {
        return;
      }
    } else if (event.type == MouseMove) {
      panel->handleEvent({.type = MouseLeave});
    }
  }

  if (auto* button = activeMaximum(); button != nullptr && button->isVisible() && (event.type == MouseMove || event.type == MouseDown || event.type == MouseLeave)) {
    button->setHovered(event.type != MouseLeave && button->geometry().contains(pos));
    if (event.type == MouseDown && event.button == 1 && button->isHovered()) {
      button->click();
      return;
    }
  }

  if (m_sideTabs.handleEvent(event)) {
    return;
  }

  if (showingPage() && (m_databasePage->handleEffects(renderer, event, m_cursor) || m_databasePage->handle(event, m_cursor))) {
    return;
  }

  if (showingItems() && m_items->handle(renderer, event, m_cursor)) {
    return;
  }

  if (auto* field = dynamic_cast<glacier::LineEdit*>(m_focus.current()); field && (event.type == TextInput || event.type == KeyBackspace)) {
    std::string value(field->text());
    if (event.type == TextInput) {
      value += event.text;
    } else if (!value.empty()) {
      auto pos = value.size() - 1;
      while (pos > 0 && (static_cast<unsigned char>(value[pos]) & 192) == 128) {
        --pos;
      }

      value.resize(pos);
    }

    field->setText(std::move(value));
    return;
  }

  if (m_focus.handleEvent(renderer, event) || m_filterGroup->handleEvent(event)) {
    return;
  }

  if (showingActors() && m_actors->handle(renderer, event, m_cursor)) {
    return;
  }

  if (event.type == MouseLeave || event.type == MouseMove || event.type == MouseDown) {
    m_byHeader->setHovered(event.type != MouseLeave && m_byHeader->isEnabled() && m_byHeader->geometry().contains(pos));
    if (m_byHeader->isHovered() && event.type == MouseDown && event.button == 1) {
      m_byHeader->click();
      return;
    }
  }

  if (event.type == MouseLeave) {
    m_hover = -1;
    for (auto& child : children()) {
      if (auto* widget = dynamic_cast<glacier::Widget*>(child.get())) {
        widget->setHovered(false);
      }
    }

    return;
  }

  if (event.type == MouseWheel) {
    if (!geometry().contains(m_cursor)) {
      return;
    }

    if (currentCategory() == TILESETS_CATEGORY && m_records->handleWheel(event.y, m_cursor)) {
      return;
    }

    if (currentCategory() == TILESETS_CATEGORY && event.y != 0 && m_grid.contains(m_cursor)) {
      changeScroll(event.y > 0 ? -2 : 2);
    } else {
      if (event.x != 0 || event.shift || !m_vertical.isVisible()) {
        m_horizontal.setValue(m_horizontal.value() - (event.x != 0 ? event.x : event.y) * 36);
      } else {
        m_vertical.setValue(m_vertical.value() - event.y * 36);
      }

      layoutControls();
    }

    return;
  }

  if (event.type != MouseMove && event.type != MouseDown) {
    return;
  }

  m_cursor = {event.x, event.y};
  if (currentCategory() == TILESETS_CATEGORY) {
    m_records->handleMouseMove(m_cursor);
    if (event.type == MouseDown && event.button == 1) {
      if (m_records->handleClick(m_cursor)) {
        return;
      }

      if (m_kind->geometry().contains(m_cursor)) {
        m_kind->showPopup(renderer);
        return;
      }
    }
  }

  for (auto& child : children()) {
    auto* button = dynamic_cast<glacier::AbstractButton*>(child.get());
    if (!button || !button->isVisible()) {
      continue;
    }

    button->setHovered(button->geometry().contains(m_cursor));
    if (event.type == MouseDown && event.button == 1 && button->isHovered()) {
      button->click();
      return;
    }
  }

  m_hover = -1;
  if (!m_grid.contains(m_cursor) || m_cell < 1 || currentCategory() != TILESETS_CATEGORY) {
    return;
  }

  const float x = (event.x - m_grid.x) / m_cell;
  const float y = (event.y - m_grid.y) / m_cell;
  m_hover = tileAt(int(x), int(y) + m_row);
  if (event.type == MouseDown && (event.button == 1 || event.button == 3)) {
    edit(m_hover, event.button == 3, directionAt(x - int(x), y - int(y)));
  }
}

void TilesetEditor::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isVisible()) {
    return;
  }

  renderer.pushClipRect(m_view);
  paint(renderer, theme);
  for (const auto& child : children()) {
    auto* widget = dynamic_cast<glacier::Widget*>(child.get());
    if (widget == m_footer.front()) {
      break;
    }

    if (widget) {
      widget->render(renderer, theme);
    }
  }

  for (const auto& tab : m_pluginTabs) {
    tab.button->render(renderer, theme);
  }

  if (auto* panel = activePluginTab()) {
    const auto bounds = m_databasePage->geometry();
    renderer.pushClipRect(bounds);
    const auto clip = renderer.currentClipRect();
    if (clip.width > 0 && clip.height > 0) {
      panel->render(renderer, theme);
    }

    renderer.popClipRect();
  }

  renderer.popClipRect();
  m_horizontal.render(renderer, theme);
  m_vertical.render(renderer, theme);
  renderer.drawRectFilled({geometry().x, geometry().bottom() - 43, geometry().width, 1}, theme.palette.border);
  for (auto* button : m_footer) {
    button->render(renderer, theme);
  }

  if (showingActors()) {
    m_actors->renderOverlay(renderer, theme);
  }

  if (showingItems()) {
    m_items->renderOverlay(renderer, theme);
  }

  if (showingPage()) {
    m_databasePage->renderOverlay(renderer, theme);
  }

  m_systemImages.render(renderer, theme);
  m_limitPicker.render(renderer, theme);
}

void TilesetEditor::paint(glacier::render::Renderer& r, const glacier::Theme& theme) {
  const auto& colors = theme.palette;

  if (currentCategory() != TILESETS_CATEGORY || m_cell < 1 || m_grid.height < 1) {
    return;
  }

  r.drawRect(m_grid, colors.base, colors.border, 2, 1);
  r.pushClipRect(m_grid);
  const float markerSize = m_cell * (m_mode == Mode::Direction ? 1.f / 3 : .5f);
  const auto atlas = r.rasterizeAtlas(m_atlas, 4, 5, markerSize);
  const int end = glacier::util::min(int(m_rows.size()), m_row + int(m_grid.height / m_cell) + 1);
  paintCheckerboard(r, {m_grid.x, m_grid.y, m_cell * 8, (end - m_row) * m_cell}, m_grid);
  for (int visual = m_row; visual < end; ++visual) {
    const auto [slot, y] = m_rows[visual];
    const auto& sheet = m_sheets[slot];
    if (sheet.isNull()) {
      if (visual == m_row || y == 0) {
        r.drawText({m_grid.x, m_grid.y + (visual - m_row) * m_cell}, glacier::tr("Image unavailable"), colors.textSecondary);
      }

      continue;
    }

    for (int x = 0; x < 8; ++x) {
      glacier::Rect cell{m_grid.x + x * m_cell, m_grid.y + (visual - m_row) * m_cell, m_cell, m_cell};
      {
        // Representative swatches for animated and multi-shape groups.
        if (slot < 4) {
          const int column = slot == 0 ? std::array{0, 0, 6, 6, 8, 14, 8, 14, 0, 6, 0, 6, 8, 14, 8, 14}[8 * y + x] : x * 2;
          const int row = slot == 0 ? (x % 2 + 2 * y) * 3 : slot == 1 ? 3 * y : slot == 2 ? 2 * y : 5 * (y / 2) + 3 * (y % 2);
          const int height = std::array{12, 12, 8, 15}[slot];
          const int top = slot == 0 ? std::array{0, 3, 0, 3, 0, 0, 3, 3, 6, 6, 9, 9, 6, 6, 9, 9}[8 * y + x] : row;
          r.drawImageRegion(cell, sheet, {column / 16.f, float(top) / height, 1.f / 16, 1.f / height});
        } else {
          const int columns = slot > 4 ? 16 : 8;
          const int lines = slot > 4 ? 16 : rows[slot];
          r.drawImageRegion(cell, sheet, {float(x + 8 * (y / 16)) / columns, float(y % 16) / lines, 1.f / columns, 1.f / lines});
        }
      }

      int id = tileAt(x, visual);
      r.drawRectBorder(cell, id == m_hover ? colors.accent : glacier::Color::fromHex(0x111111, .4f), id == m_hover ? 2 : 1, 0);
      if (id <= 0 || (m_mode == Mode::Direction && slot < 2)) {
        continue;
      }

      auto marker = [&](int index, int dx, int dy, float size) {
        const float sideLength = m_cell * size;
        glacier::Rect dst{cell.x + (m_cell - sideLength) / 2 + dx * m_cell / 3, cell.y + (m_cell - sideLength) / 2 + dy * m_cell / 3, sideLength, sideLength};
        if (!atlas.isNull()) {
          r.drawImageRegion(dst, atlas, {(index % 4) * .25f, (index / 4) * .2f, .25f, .2f}, id == m_hover ? 1.f : .79f);
        } else {
          constexpr std::array labels{"O", "X", "H", ".", "v", "<", ">", "^", "*", "~", "D", "!", "0", "1", "2", "3", "4", "5", "6", "7"};
          r.drawRectFilled(dst, glacier::Color::fromHex(0x111111, .75f), 2);
          r.drawText(glacier::util::centerTextInRect(dst, r.measureText(labels[index]), 0, 0), labels[index], glacier::Color{});
        }
      };

      const auto flags = flag(id);
      if (m_mode == Mode::Direction) {
        marker(3, 0, 0, 1.f / 3);
        for (int i = 0; i < 4; ++i) {
          constexpr int dx[] = {0, -1, 1, 0};
          constexpr int dy[] = {1, 0, 0, -1};
          marker(flags & (1 << i) ? 3 : i + 4, dx[i], dy[i], 1.f / 3);
        }
      } else {
        marker(markerIndex(flags, m_mode), 0, 0, .5f);
      }
    }
  }

  r.popClipRect();
}

void TilesetEditor::bindDatabase(const std::filesystem::path& file, const nlohmann::ordered_json* events) {
  if (m_limitPicker.isOpen()) {
    m_limitPicker.reject();
  }

  if (m_systemImages.isOpen()) {
    m_systemImages.reject();
  }

  m_file = file;
  m_databasePage->pages().setDirectory(file.parent_path());
  const bool extensions = m_databasePage->pages().extensionsEnabled();
  for (int i = DatabasePages::standardCategories; i < int(m_categories.size()); ++i) {
    m_categories[i]->setVisible(extensions);
    m_categories[i]->setEnabled(extensions);
  }

  if (!extensions && showingPage() && currentCategory() >= DatabasePages::standardCategories) {
    showCategory(TILESETS_CATEGORY);
  }

  const bool haveItems = m_items->load(file.parent_path() / "Items.json", events);
  if (showingPage()) {
    m_databasePage->open(currentCategory());
  }

  m_categories[ITEMS_CATEGORY]->setEnabled(haveItems);
  if (!haveItems && showingItems()) {
    showCategory(TILESETS_CATEGORY);
  }

  const bool available = m_actors->load(file.parent_path() / "Actors.json");
  m_categories[ACTORS_CATEGORY]->setEnabled(available);
  if (!available) {
    m_actors->document() = {};
    showActors(false);
  }

  m_error.clear();
}

bool TilesetEditor::reload() {
  if (m_limitPicker.isOpen()) {
    m_limitPicker.reject();
  }

  if (m_systemImages.isOpen()) {
    m_systemImages.reject();
  }

  m_error.clear();
  if (showingPage()) {
    if (!m_databasePage->pages().reload()) {
      m_error = m_databasePage->pages().error();
      return false;
    }

    m_databasePage->refresh();
    return true;
  }

  if (showingItems()) {
    if (m_items->load(m_file.parent_path() / "Items.json", nullptr, true)) {
      return true;
    }

    m_error = m_items->error();
    return false;
  }

  if (showingActors()) {
    if (m_actors->load(m_file.parent_path() / "Actors.json", true)) {
      return true;
    }

    m_error = glacier::tr(m_actors->document().error());
    return false;
  }

  if (loadTilesets(m_file, m_directory)) {
    return true;
  }

  m_error = glacier::tr("Could not read Tilesets.json.");
  return false;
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
  if (!data.is_array()) {
    return false;
  }

  std::vector<Set> sets;
  for (size_t i = 0; i < data.size(); ++i) {
    const auto& item = data.at(i);
    if (item.is_null()) {
      continue;
    }

    if (!item.contains("name") || !item["name"].is_string() || !item.contains("tilesetNames") || !item.contains("flags") || (item.contains("mode") && !item["mode"].is_number_integer()) ||
        (item.contains("note") && !item["note"].is_string())) {
      return false;
    }

    for (const auto& sheet : item["tilesetNames"]) {
      if (!sheet.is_string()) {
        return false;
      }
    }

    Set set;
    set.index = int(i);
    set.source = item;
    set.source.erase("flags");
    set.name = item.at("name").get<std::string>();
    set.kind = item.value("mode", 1);
    set.note = item.value("note", std::string{});
    if (!item.at("tilesetNames").is_array() || item.at("tilesetNames").size() != set.sheets.size()) {
      return false;
    }

    set.sheets = item.at("tilesetNames").get<decltype(set.sheets)>();
    for (auto& sheet : set.sheets) {
      if (!ResourceManager::validSheetName(sheet)) {
        return false;
      }
    }

    const auto& flags = item.at("flags");
    if (!flags.is_array()) {
      return false;
    }

    set.flags.resize(glacier::util::max(flags.size(), size_t(8192)));
    for (size_t j = 0; j < flags.size(); ++j) {
      if (!flags[j].is_number_integer() || flags[j] < 0 || flags[j] > 65535) {
        return false;
      }

      set.flags[j] = flags[j].get<std::uint16_t>();
    }

    sets.push_back(std::move(set));
  }

  if (sets.empty()) {
    return false;
  }

  m_source = snapshot->source();
  if (snapshot == &local) {
    rpgm::commitDocument(file, data, m_source);
  }

  m_limit = static_cast<int>(data.size() - 1);
  m_maximum->setEnabled(data.front().is_null());
  m_sets = std::move(sets);
  m_directory = directory.empty() ? file.parent_path().parent_path() / "img" / "tilesets" : directory;
  m_undo.clear();
  m_redo.clear();
  selectSet(0);
  checkpoint();
  return true;

#else
  (void)file;
  (void)directory;
  return false;
#endif
}

void TilesetEditor::overlayBattleData(std::string_view file, nlohmann::ordered_json& data) const {
  if (const auto* edits = m_databasePage->pages().modifiedDocument(file)) {
    data = *edits;
  } else if (file == "Items.json" && m_items->isModified()) {
    data = m_items->items();
  } else if (file == "Actors.json" && data.is_array()) {
    m_actors->document().overlay(data);
  } else if (file == "Tilesets.json" && m_tilesetsModified && data.is_array()) {
    overlayTilesets(data);
  }
}

void TilesetEditor::overlayTilesets(nlohmann::ordered_json& data) const {
  auto& slots = data.get_ref<nlohmann::ordered_json::array_t&>();
  slots.clear();
  slots.resize(static_cast<size_t>(m_limit) + 1);
  for (const auto& set : m_sets) {
    auto& item = slots.at(set.index);
    item = set.source;
    if (item.is_null()) {
      item = {{"id", set.index}, {"tilesetNames", set.sheets}};
    }

    item["name"] = set.name;
    item["mode"] = set.kind;
    item["note"] = set.note;
    item["flags"] = set.flags;
  }
}

bool TilesetEditor::save(const std::filesystem::path& file) {
#ifdef EDITOR_JSON
  m_error.clear();
  if (m_source.empty() || file != m_file) {
    m_error = glacier::tr("Open the database before saving.");
    return false;
  }

  if (m_databasePage->pages().isModified() && !m_databasePage->pages().save()) {
    m_error = m_databasePage->pages().error();
    return false;
  }

  if (m_items->isModified() && !m_items->save()) {
    m_error = m_items->error();
    return false;
  }

  if (!m_tilesetsModified) {
    if (m_actors->save()) {
      return true;
    }

    m_error = glacier::tr(m_actors->document().error());
    return false;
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
    m_error = glacier::tr("Tilesets.json changed outside the editor. Reload before saving.");
    return false;
  }

  auto data = nlohmann::ordered_json::parse(m_source, nullptr, false);
  overlayTilesets(data);

  auto bytes = data.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  rpgm::AtomicFile output(file);
  if (nlohmann::ordered_json::parse(bytes, nullptr, false) != data || !output.stage(bytes)) {
    m_error = glacier::tr("Could not write Tilesets.json.");
  } else if (!unchanged()) {
    m_error = glacier::tr("Tilesets.json changed outside the editor. Reload before saving.");
  } else if (!m_actors->save()) {
    m_error = glacier::tr(m_actors->document().error());
  } else if (!output.commit()) {
    m_error = glacier::tr("Could not replace Tilesets.json.");
  }

  if (!m_error.empty()) {
    return false;
  }

  rpgm::commitDocument(file, data, bytes);
  m_source = std::move(bytes);
  checkpoint();
  return true;
#else
  (void)file;
  return false;
#endif
}
} // namespace editor
