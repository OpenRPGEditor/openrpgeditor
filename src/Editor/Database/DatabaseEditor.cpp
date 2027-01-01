#include "DatabaseEditor.hpp"
#include "Database/ActorDocument.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseRecord.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/ReferenceCatalogue.hpp"
#include "Database/SearchResult.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Database/ActorEditor.hpp"
#include "Editor/Database/DatabaseFrame.ui.hpp"
#include "Editor/Database/DatabaseNavigation.ui.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/ItemEditor.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Database/TemplateController.hpp"
#include "Editor/Database/TilesetEditor.hpp"
#include "Editor/Map/EventExtensions.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/Layout.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/SideTabBar.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
#ifdef EDITOR_JSON
#include <nlohmann/json.hpp>
#endif

namespace editor {
namespace {
constexpr std::array CATEGORY_IDS{
    "categoryActors", "categoryClasses",       "categorySkills",     "categoryItems",    "categoryWeapons",       "categoryArmors", "categoryEnemies",
    "categoryTroops", "categoryStates",        "categoryAnimations", "categoryTilesets", "categoryCommonEvents",  "categorySystem", "categoryTypes",
    "categoryTerms",  "categoryGameConstants", "categoryTemplates",  "categoryMappings", "categoryDocumentation", "categoryLocale",
};

DatabasePages::Names recordLabels(const auto& records) {
  DatabasePages::Names names;
  for (const auto& record : records) {
    if (record.index > 0 && std::in_range<int>(record.index)) {
      names.emplace(static_cast<int>(record.index), record.name);
    }
  }

  return names;
}
} // namespace

DatabaseEditor::DatabaseEditor()
: m_navigation(emplaceChild<glacier::JsonLayout>()) {
  m_navigation->setObjectName("databaseNavigation");
  if (!loadNavigation()) {
    m_error = glacier::tr("Could not load the database navigation form.");
    setEnabled(false);
    return;
  }

  m_filterGroup->toggled.connect([this](bool) {
    refreshRecords();
  });

  m_filter->textChanged.connect([this](auto) {
    refreshRecords();
  });

  m_byHeader->clicked.connect([this] {
    refreshRecords();
  });

  for (auto* button : m_categories) {
    const bool standard = m_sideTabs.count() < DatabasePages::STANDARD_CATEGORIES;
    button->setVisible(standard);
    button->setEnabled(standard);
    button->setSizePolicy(glacier::SizePolicy::ignored());
    button->setMaximumSize({.width = button->maximumSize().width, .height = 26});
    m_sideTabs.addTab(*button);
  }

  createPages();
  if (!m_tiles->ready()) {
    m_error = glacier::tr("Could not load the tileset record form.");
    setEnabled(false);
    return;
  }

  m_tiles->selectionChanging.connect([this] {
    if (currentCategory() == TILESETS_CATEGORY && m_limitPicker.isOpen()) {
      m_limitPicker.reject();
    }
  });

  for (const auto* column : {m_tiles->recordPanel(), m_actors->recordPanel(), m_items->recordPanel(), m_databasePage->recordPanel()}) {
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
    // Record the field edit before resizing repopulates the selected row.
    if (showingActors()) {
      m_actors->commitInput();
      m_actors->setMaximum(count);
    } else if (showingItems()) {
      m_items->commitInput();
      m_items->setMaximum(count);
    } else if (showingPage()) {
      m_databasePage->setMaximum(count);
    } else if (currentCategory() == TILESETS_CATEGORY) {
      m_tiles->resizeSets(count);
    }
  });

  m_limitPicker.rejected.connect([this] {
    if (currentCategory() == TILESETS_CATEGORY && m_tiles->cancelTilesetCheck) {
      m_tiles->cancelTilesetCheck();
    }
  });

  if (!loadFrame()) {
    m_error = glacier::tr("Could not load the database frame.");
    setEnabled(false);
    return;
  }

  const auto& [acceptButton, cancelButton, applyButton] = m_footer;
  acceptButton->clicked.connect([this] {
    if (showingPage() && !m_databasePage->commitProperty()) {
      return;
    }

    commitRecordInput();
    applied.emit();
    if (!isModified()) {
      finished.emit(true);
    }
  });

  applyButton->clicked.connect([this] {
    if (showingPage() && !m_databasePage->commitProperty()) {
      return;
    }

    commitRecordInput();
    applied.emit();
  });

  cancelButton->clicked.connect([this] {
    m_databasePage->pages().discard();
    m_databasePage->refreshChoices();
    m_actors->discard();
    m_actors->refreshCatalogues();
    m_items->discard();
    if (showingPage()) {
      m_databasePage->refresh();
    }

    m_tiles->discard();
    finished.emit(false);
  });

  m_translation = glacier::translations().changed.connectScoped([this] {
    layoutControls();
  });
  m_sideTabs.currentChanged.connect([this](int category) {
    activateCategory(category);
  });

  m_ready = true;
  showActors(false);
}

bool DatabaseEditor::loadNavigation() {
  FormBindings navigation(*m_navigation, "DatabaseNavigation");
  if (!navigation.load<glacier::generated::DATABASE_NAVIGATION>()) {
    return false;
  }

  navigation.bind(m_filterGroup, "filterGroup");
  navigation.bind(m_filter, "databaseFilter");
  navigation.bind(m_byHeader, "byHeader");
  static_assert(CATEGORY_IDS.size() == std::tuple_size_v<decltype(m_categories)>);
  const auto* name = CATEGORY_IDS.data();
  for (auto& button : m_categories) {
    navigation.bind(button, *name++);
  }

  if (!navigation.valid()) {
    return false;
  }

  m_byHeader->setSizePolicy(glacier::SizePolicy::preferred());
  return true;
}

void DatabaseEditor::createPages() {
  m_items = emplaceChild<ItemEditor>();
  m_actors = emplaceChild<ActorEditor>(m_items->effectChoices());
  const auto actorNames = [this] {
    return recordLabels(m_actors->document().records());
  };

  m_databasePage = emplaceChild<DatabasePageEditor>(m_items->effectChoices(), actorNames);
  m_actors->setCatalogueProvider([this](std::string_view kind) {
    return m_databasePage->pages().editedCatalogue(kind);
  });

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

  m_tiles = emplaceChild<TilesetEditor>();
}

bool DatabaseEditor::loadFrame() {
  m_frame = emplaceChild<glacier::JsonLayout>();
  m_frame->setObjectName("databaseFrame");
  FormBindings frame(*m_frame, "DatabaseFrame");
  if (!frame.load<glacier::generated::DATABASE_FRAME>()) {
    return false;
  }

  auto& [acceptButton, cancelButton, applyButton] = m_footer;
  frame.bind(m_columns, "databaseColumns");
  frame.bind(m_navigationArea, "navigationArea");
  frame.bind(m_editorArea, "editorArea");
  frame.bind(m_divider, "databaseDivider");
  frame.bind(m_footerRow, "databaseFooter");
  frame.bind(acceptButton, "databaseAccept");
  frame.bind(cancelButton, "tilesetCancel");
  frame.bind(applyButton, "databaseApply");
  return frame.valid() && m_columns->layout() != nullptr && m_footerRow->layout() != nullptr;
}

std::string DatabaseEditor::categoryTitle() const {
  if (!m_ready) {
    return glacier::tr("Database");
  }

  return std::string(m_sideTabs.button(currentCategory())->text());
}

std::string_view DatabaseEditor::name() const {
  if (activePluginTab() != nullptr) {
    return {};
  }

  if (showingPage()) {
    return m_databasePage->name();
  }

  if (showingItems()) {
    return m_items->name();
  }

  if (showingActors()) {
    return m_actors->name();
  }

  return m_tiles->name();
}

void DatabaseEditor::refreshRecords() {
  // Setting the filter from code can rebuild the form before focus leaves the edited field.
  if (showingPage() && !m_databasePage->commitProperty()) {
    return;
  }

  commitRecordInput();
  m_databasePage->filter(m_filterGroup->isChecked() ? m_filter->text() : std::string_view{}, m_byHeader->isChecked());
  m_items->filter(m_filterGroup->isChecked() ? m_filter->text() : std::string_view{}, m_byHeader->isChecked());
  m_actors->filter(m_filterGroup->isChecked() ? m_filter->text() : std::string_view{}, m_byHeader->isChecked());
  m_tiles->filter(m_filterGroup->isChecked() ? m_filter->text() : std::string_view{}, m_byHeader->isChecked());
}

EventExtensions DatabaseEditor::eventExtensions(int mapId) {
  if (!m_ready || mapId <= 0) {
    return {};
  }

  return {
      .locale =
          [this, mapId] {
            return m_databasePage->pages().localeDocument("en", mapId);
          },
      .templates =
          [this] {
            return TemplateController::eventTarget(
                m_databasePage->pages(),
                [this] {
                  return m_databasePage->commitProperty();
                },
                [this] {
                  m_databasePage->refresh();
                });
          },
  };
}

bool DatabaseEditor::replaceCommonEvent(int id, const nlohmann::ordered_json& before, const nlohmann::ordered_json& after) {
  auto& pages = m_databasePage->pages();
  if (!pages.replaceCommonEvent(id, before, after)) {
    m_error = pages.error();
    return false;
  }

  if (showingPage() && pages.file().filename() == rpgm::files::COMMON_EVENTS) {
    m_databasePage->refresh();
  }

  m_error.clear();
  (void)showReference(DatabasePages::COMMON_EVENTS_CATEGORY, id, magic_enum::enum_integer(SearchResult::CommonField::Name));
  return true;
}

bool DatabaseEditor::categoryAvailable(int category) const {
  return m_ready && m_sideTabs.isAvailable(category) && (category < DatabasePages::STANDARD_CATEGORIES || category >= std::ssize(m_categories) || m_databasePage->pages().extensionsEnabled());
}

ore::script::PluginUi* DatabaseEditor::activePluginTab() const {
  const int offset = currentCategory() - static_cast<int>(m_categories.size());
  return offset >= 0 && offset < std::ssize(m_pluginTabs) ? (m_pluginTabs.begin() + offset)->panel.get() : nullptr;
}

void DatabaseEditor::removePluginTabs(const ore::script::PluginUi& owner) {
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
    if (m_pressedFormButton == button) {
      m_pressedFormButton = nullptr;
    }

    if (m_hoveredFormButton == button) {
      m_hoveredFormButton = nullptr;
    }

    m_pluginTabs.erase(it);
    m_sideTabs.removeTab(static_cast<int>(std::ssize(m_categories) + index - 1));
    takeChild(button);
  }

  layoutControls();
}

void DatabaseEditor::updatePluginTabs(const ore::script::PluginUi& owner) {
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

bool DatabaseEditor::showCategory(int category) {
  if (!m_ready || (showingPage() && !m_databasePage->commitProperty())) {
    return false;
  }

  if (!categoryAvailable(category)) {
    category = TILESETS_CATEGORY;
  }

  if (category == currentCategory()) {
    activateCategory(category);
  } else {
    m_sideTabs.setCurrentIndex(category);
  }

  return currentCategory() == category;
}

void DatabaseEditor::commitRecordInput() {
  m_items->commitInput();
  m_actors->commitInput();
}

void DatabaseEditor::activateCategory(int category) {
  m_tiles->closePicker();
  if (m_limitPicker.isOpen()) {
    m_limitPicker.reject();
  }

  if (m_systemImages.isOpen()) {
    m_systemImages.reject();
  }

  m_actors->hidePopup();
  commitRecordInput();
  m_items->hidePopup();
  if (!showingPage()) {
    m_databasePage->refreshChoices();
  }

  if (auto* panel = activePluginTab()) {
    panel->setGeometry(m_databasePage->geometry());
  }

  m_databasePage->setVisible(showingPage());
  if (showingPage()) {
    m_databasePage->open(category);
  }

  m_actors->setVisible(showingActors());
  if (showingActors()) {
    m_actors->refreshCatalogues();
  }

  m_items->setVisible(showingItems());
  if (showingItems()) {
    m_items->setAnimations(m_databasePage->pages(), m_databasePage->groupedObjects());
  }

  updateFormHover({}, true);
  m_tiles->activate(category == TILESETS_CATEGORY);
}

bool DatabaseEditor::editingOverlay() const {
  if (m_limitPicker.isOpen() || m_systemImages.isOpen() || (m_tiles != nullptr && m_tiles->editingOverlay())) {
    return true;
  }

  if (showingActors()) {
    return m_actors != nullptr && m_actors->editingOverlay();
  }

  if (showingItems()) {
    return m_items != nullptr && m_items->editingOverlay();
  }

  return showingPage() && m_databasePage != nullptr && m_databasePage->editingEffects();
}

bool DatabaseEditor::showReference(const SearchResult& result) {
  using Source = SearchResult::ResultSource;
  if (result.resultSource() == Source::CommonEvent) {
    return showReference(DatabasePages::COMMON_EVENTS_CATEGORY, result.getCommonEventId(), result.getStep());
  }

  if (result.resultSource() == Source::TroopMember || result.resultSource() == Source::TroopPage) {
    return showReference(TROOPS_CATEGORY, result.getParentId(), result.getStep(), &result);
  }

  if (result.resultSource() != Source::Special) {
    return false;
  }

  const auto* catalogue = rpgm::references::findCatalogue(result.getParentType(), &rpgm::references::Catalogue::parent);
  if (catalogue == nullptr) {
    return false;
  }

  const auto& files = rpgm::files::CORE;
  const auto category = std::ranges::find(files, catalogue->file) - files.begin();
  return category < std::ssize(files) && showReference(static_cast<int>(category), result.getParentId(), result.getDataId(), result.learningSkill() > 0 ? &result : nullptr);
}

bool DatabaseEditor::showReference(int category, int id, int entry) {
  return showReference(category, id, entry, nullptr);
}

bool DatabaseEditor::showReference(int category, int id, int entry, const SearchResult* source) {
  if (!categoryAvailable(category) || id <= 0 || editingOverlay()) {
    return false;
  }

  // Validate against all staged rows before activation can change the active undo stack.
  const auto valid = [&] {
    if (source != nullptr) {
      if (source->learningSkill() > 0) {
        return m_databasePage->pages().hasReference(category, id, entry, source->learningSkill());
      }

      return m_databasePage->pages().troopSlot(*source).has_value();
    }

    switch (category) {
    case ACTORS_CATEGORY:
      return m_actors->hasTraitReference(id, entry);
    case ITEMS_CATEGORY:
      return m_items->hasEffectReference(id, entry);
    default:
      return m_databasePage->pages().hasReference(category, id, entry);
    }
  };

  if (!valid()) {
    return false;
  }

  if (currentCategory() != category) {
    if (!showCategory(category)) {
      return false;
    }
  } else if (showingActors() || showingItems()) {
    // A reference jump bypasses the focus change from clicking a record.
    commitRecordInput();
  } else if (showingPage() && !m_databasePage->commitProperty()) {
    return false;
  }

  const auto select = [&] {
    if (showingActors()) {
      return m_actors->selectTrait(id, entry);
    }

    if (showingItems()) {
      return m_items->selectItem(id, entry);
    }

    return showingPage() && m_databasePage->selectReference(id, entry, source);
  };

  if (select()) {
    return true;
  }

  if (!m_filterGroup->isChecked() || m_filter->text().empty()) {
    return false;
  }

  m_filterGroup->setChecked(false);
  return select();
}

void DatabaseEditor::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  layoutControls();
}

void DatabaseEditor::ensureLayout() {
  if (m_rtl != isRightToLeft() || m_columns->layout()->isDirty() || m_footerRow->layout()->isDirty()) {
    layoutControls();
  }
}

void DatabaseEditor::layoutControls() {
  if (!m_ready) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    m_rtl = isRightToLeft();
    m_dragBar = nullptr;
    updateFormHover({}, true);
    m_tiles->clearHover();
    m_tiles->hidePopup();
    for (auto* bar : {&m_horizontal, &m_vertical}) {
      bar->setHovered(false);
      bar->setPressed(false);
    }

    for (auto* button : m_footer) {
      button->setHovered(false);
    }
  }

  m_horizontal.setLayoutDirection(layoutDirection());
  m_vertical.setLayoutDirection(layoutDirection());
  m_frame->setGeometry(geometry());
  const auto bounds = m_columns->geometry();
  constexpr float minWidth = 814;
  constexpr float pluginRow = 27;
  const float pluginHeight = pluginRow * static_cast<float>(m_pluginTabs.size());
  const float minHeight = 518 + pluginHeight;
  const float bar = glacier::util::min(15.F, glacier::util::min(bounds.width, bounds.height));
  const bool horizontal = bounds.width - (bounds.height < minHeight ? bar : 0) < minWidth;
  const bool vertical = bounds.height - (horizontal ? bar : 0) < minHeight;
  const auto view = bounds.inset({.right = vertical ? bar : 0, .bottom = horizontal ? bar : 0});
  m_view = glacier::visualRect(view, bounds, m_rtl);
  const float width = glacier::util::max(minWidth, m_view.width);
  const float height = glacier::util::max(minHeight, m_view.height);
  m_horizontal.setGeometry(glacier::visualRect({.x = view.x, .y = view.bottom(), .width = view.width, .height = bar}, bounds, m_rtl));
  m_vertical.setGeometry(glacier::visualRect({.x = view.right(), .y = view.y, .width = bar, .height = view.height}, bounds, m_rtl));
  m_horizontal.setVisible(horizontal);
  m_vertical.setVisible(vertical);
  m_horizontal.setRange(0, width - m_view.width);
  m_vertical.setRange(0, height - m_view.height);
  m_horizontal.setPageStep(m_view.width);
  m_vertical.setPageStep(m_view.height);

  // Arrange the two slots on a shared logical page, then clip their editors
  // to the viewport. The tile grid retains its physical column order.
  const float sidebar = glacier::util::clamp(width * .138f, 108.f, 148.f);
  if (m_navigationArea->minimumSize().width != sidebar) {
    m_navigationArea->setFixedWidth(sidebar);
    m_frame->updateLayout();
  }

  const glacier::Rect page{.x = view.x - m_horizontal.value(), .y = view.y - m_vertical.value(), .width = width, .height = height};
  m_columns->layout()->setGeometry(glacier::visualRect(page, bounds, m_rtl));
  const auto navigation = m_navigationArea->geometry().inset({.bottom = pluginHeight});
  m_navigation->setGeometry(navigation);
  const auto* last = m_categories.back()->isVisible() ? m_categories.back() : std::get<DatabasePages::STANDARD_CATEGORIES - 1>(m_categories);
  float pluginTop = last->geometry().bottom() + 1;
  for (const auto& tab : m_pluginTabs) {
    tab.button->setGeometry({.x = navigation.x, .y = pluginTop, .width = navigation.width, .height = pluginRow - 1});
    pluginTop += pluginRow;
  }

  const auto area = m_editorArea->geometry();
  m_actors->setGeometry(area);
  m_items->setGeometry(area);
  m_databasePage->setGeometry(area);
  if (auto* panel = activePluginTab()) {
    panel->setGeometry(area);
  }

  m_tiles->setGeometry(area);
  const auto margins = m_footerRow->layout()->margins();
  buttons.layout(m_footerRow->geometry().inset({.left = margins.left, .right = margins.right}), m_footer);
}

glacier::PushButton* DatabaseEditor::activeMaximum() const {
  if (currentCategory() == TILESETS_CATEGORY) {
    return m_tiles->recordPanel()->maximumButton();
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

void DatabaseEditor::openMaximum() {
  const auto* maximum = activeMaximum();
  if (maximum == nullptr || !maximum->isVisible() || !maximum->isEnabled() || editingOverlay()) {
    return;
  }

  ObjectPicker::Objects records;
  int count{};
  int selected{};
  if (currentCategory() == TILESETS_CATEGORY) {
    if (!m_tiles->document().canResize()) {
      return;
    }

    count = m_tiles->document().maximum();
    selected = m_tiles->selectedId();
    records = recordLabels(m_tiles->document().records());
  } else if (showingActors()) {
    count = m_actors->maximum();
    selected = m_actors->selectedSlot();
    records = recordLabels(m_actors->document().records());
  } else {
    count = showingItems() ? m_items->maximum() : m_databasePage->pages().maximum();
    const auto& data = showingItems() ? m_items->items() : m_databasePage->pages().document();
    records = rpgm::slotNames(data);

    // The limit applies to array slots, independent of filtering and imported IDs.
    selected = showingItems() ? m_items->selectedSlot() : m_databasePage->selectedSlot();
  }

  const auto category = static_cast<std::size_t>(currentCategory());
  const int ceiling = ObjectLimits(m_file.parent_path()).records(rpgm::files::CORE.at(category));
  m_limitPicker.openMaximum(
      glacier::tr("Change Maximum"), std::move(records), selected, m_databasePage->groupedObjects(), count,
      [this](int limit) {
        return currentCategory() == TILESETS_CATEGORY ? m_tiles->checkMaximum(limit) : std::optional<std::string>{std::string{}};
      },
      1, glacier::util::max(count, ceiling));
}

glacier::LineEdit* DatabaseEditor::historyInput() const {
  if (m_filter->isFocused() && m_filter->isVisible() && m_filter->isEnabled()) {
    return m_filter;
  }

  if (showingActors()) {
    return m_actors->propertyInput();
  }

  if (showingItems()) {
    return m_items->propertyInput();
  }

  return showingPage() ? m_databasePage->propertyInput() : nullptr;
}

bool DatabaseEditor::canRestore(bool redo) const {
  if (!hasActiveDocument() || editingOverlay()) {
    return false;
  }

  if (const auto* field = historyInput()) {
    return redo ? field->canRedo() : field->canUndo();
  }

  if (showingPage()) {
    const auto& pages = m_databasePage->pages();
    return redo ? pages.canRedo() : pages.canUndo();
  }

  if (showingItems()) {
    return redo ? m_items->canRedo() : m_items->canUndo();
  }

  if (showingActors()) {
    const auto& actors = m_actors->document();
    return redo ? actors.canRedo() : actors.canUndo();
  }

  return redo ? m_tiles->canRedo() : m_tiles->canUndo();
}

void DatabaseEditor::undo(bool redo) {
  if (!canRestore(redo)) {
    return;
  }

  if (auto* field = historyInput()) {
    if (redo) {
      field->redo();
    } else {
      field->undo();
    }

    return;
  }

  if (showingPage()) {
    m_databasePage->undo(redo);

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

  m_tiles->undo(redo);
}

void DatabaseEditor::updateFormHover(glacier::Vec2 point, bool clear) {
  glacier::AbstractButton* hit = nullptr;
  if (!clear && m_view.contains(point)) {
    hit = m_byHeader->geometry().contains(point) ? static_cast<glacier::AbstractButton*>(m_byHeader) : dynamic_cast<glacier::PushButton*>(m_navigation->widgetAt(point));
    for (const auto& tab : m_pluginTabs) {
      if (tab.button->geometry().contains(point)) {
        hit = tab.button;
        break;
      }
    }

    if (hit == nullptr && currentCategory() == TILESETS_CATEGORY) {
      hit = dynamic_cast<glacier::PushButton*>(m_tiles->widgetAt(point));
    }
  }

  if (hit != nullptr && !hit->isEnabled()) {
    hit = nullptr;
  }

  if (m_hoveredFormButton == hit) {
    return;
  }

  if (m_hoveredFormButton != nullptr) {
    m_hoveredFormButton->setHovered(false);
  }

  m_hoveredFormButton = hit;
  if (hit != nullptr) {
    hit->setHovered(true);
  }
}

void DatabaseEditor::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event) {
  if (!m_ready) {
    return;
  }

  using enum glacier::render::InputEventType;
  ensureLayout();
  if (m_pressedFormButton != nullptr) {
    auto* button = m_pressedFormButton;
    const bool release = event.type == MouseUp && event.button == 1;
    const bool lost = (event.type == MouseMove || event.type == MouseLeave) && event.leftButtonHeld == false;
    if (release || lost || event.type == FocusLost || event.type == KeyEscape || event.type == MouseDown) {
      m_pressedFormButton = nullptr;
      button->setPressed(false);
      if (release) {
        const glacier::Vec2 point{.x = event.x, .y = event.y};
        if ((button->isFocused() || button == activeMaximum()) && button->isVisible() && button->isEnabled() && m_view.contains(point) && button->geometry().contains(point)) {
          button->click();
        }

        return;
      }
    }
  }

  if (event.type == MouseLeave || event.type == FocusLost) {
    for (auto* button : m_footer) {
      button->setHovered(false);
    }
  }

  if (m_tiles->editingOverlay()) {
    m_tiles->handle(renderer, event, m_cursor);
    return;
  }

  if (m_limitPicker.isOpen()) {
    m_limitPicker.handle(event);
    return;
  }

  if (m_systemImages.isOpen()) {
    m_systemImages.handle(event);
    return;
  }

  if ((event.type == KeyUndo || event.type == KeyRedo) && hasActiveDocument() && !editingOverlay()) {
    undo(event.type == KeyRedo);
    return;
  }

  if (showingPage() && m_databasePage->editingProperty()) {
    const glacier::Vec2 cursor{.x = event.x, .y = event.y};
    if (event.type == KeySave) {
      m_footer.back()->click();
      return;
    }

    // Navigation and the footer run before the database page. Commit a
    // valid draft to its original record before moving focus elsewhere.
    const bool outside = !m_view.contains(cursor) || !m_databasePage->geometry().contains(cursor);
    const bool discard = event.button == 1 && std::get<1>(m_footer)->geometry().contains(cursor);
    if (event.type == MouseDown && outside && !discard && !m_databasePage->commitProperty()) {
      return;
    }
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

  if (showingItems() && m_items->editingOverlay()) {
    if (event.type == MouseMove) {
      m_cursor = {event.x, event.y};
    }

    m_items->handle(renderer, event, m_cursor);
    return;
  }

  if ((showingItems() || showingActors()) && event.type == KeySave) {
    m_footer.back()->click();
    return;
  }

  if (showingItems() && m_items->handlePopup(event)) {
    return;
  }

  if (showingActors() && m_actors->handlePopup(event)) {
    return;
  }

  if (m_tiles->handlePopup(event)) {
    return;
  }

  const glacier::Vec2 pos{event.x, event.y};
  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseLeave || event.type == FocusLost) {
    updateFormHover(pos, event.type == MouseLeave || event.type == FocusLost || m_dragBar != nullptr);
  }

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

  if (currentCategory() == TILESETS_CATEGORY && (event.type != MouseDown || m_view.contains(pos)) && m_tiles->handleScrollBar(event)) {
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
      m_tiles->clearHover();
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
    if (event.type == MouseDown && event.button == 1 && button->isHovered() && button->isEnabled()) {
      m_pressedFormButton = button;
      button->setPressed(true);
      return;
    }
  }

  if (currentCategory() == TILESETS_CATEGORY && event.type == KeyInput && m_view.contains(m_cursor) && m_tiles->handleView(event, m_cursor)) {
    return;
  }

  if (m_sideTabs.handleEvent(event)) {
    return;
  }

  if (showingPage() && (m_databasePage->handleEffects(renderer, event, m_cursor) || m_databasePage->handle(event, m_cursor, m_view))) {
    return;
  }

  // The item form handles pointer input locally. Release the sidebar's
  // keyboard focus before the form selects a new field.
  if (showingItems() && event.type == MouseDown && event.button == 1 && m_items->geometry().contains(pos)) {
    m_navigation->handleEvent({.type = FocusLost});
  }

  if (showingItems() && m_items->handle(renderer, event, m_cursor)) {
    return;
  }

  if (m_focus.handleEvent(renderer, event) || m_filterGroup->handleEvent(event)) {
    return;
  }

  if (event.type == MouseDown && event.button == 1 && m_hoveredFormButton != nullptr) {
    m_pressedFormButton = m_hoveredFormButton;
    m_pressedFormButton->setPressed(true);
    return;
  }

  if (showingActors() && m_actors->handle(renderer, event, m_cursor)) {
    return;
  }

  if (event.type == MouseLeave) {
    m_tiles->clearHover();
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

    if (currentCategory() == TILESETS_CATEGORY && m_view.contains(m_cursor) && m_tiles->handleView(event, m_cursor)) {
      return;
    }

    constexpr float scrollStep = 36.F;
    if (event.x != 0 || event.shift || !m_vertical.isVisible()) {
      const float horizontal = m_rtl ? -event.x : event.x;
      m_horizontal.setValue(m_horizontal.value() - ((event.x != 0 ? horizontal : event.y) * scrollStep));
    } else {
      m_vertical.setValue(m_vertical.value() - (event.y * scrollStep));
    }

    layoutControls();
    updateFormHover(m_cursor, false);
    return;
  }

  if (event.type != MouseMove && event.type != MouseDown) {
    return;
  }

  m_cursor = {event.x, event.y};
  if (currentCategory() == TILESETS_CATEGORY) {
    m_tiles->handle(renderer, event, m_cursor);
  }
}

void DatabaseEditor::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!m_ready || !isVisible()) {
    return;
  }

  ensureLayout();
  renderer.pushClipRect(m_view);
  for (const auto& child : children()) {
    auto* widget = dynamic_cast<glacier::Widget*>(child.get());
    if (widget != nullptr && widget != m_frame) {
      widget->render(renderer, theme);
    }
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
  renderer.drawRectFilled(m_divider->geometry().inset({.top = 1}), theme.palette.border);
  m_frame->render(renderer, theme);

  if (showingActors()) {
    m_actors->renderOverlay(renderer, theme);
  }

  if (showingItems()) {
    m_items->renderOverlay(renderer, theme);
  }

  if (showingPage()) {
    m_databasePage->renderOverlay(renderer, theme);
  }

  if (currentCategory() == TILESETS_CATEGORY) {
    m_tiles->renderOverlay(renderer, theme);
  }

  m_systemImages.render(renderer, theme);
  m_limitPicker.render(renderer, theme);
}

void DatabaseEditor::bindDatabase(const std::filesystem::path& file, const nlohmann::ordered_json* events) {
  if (!m_ready) {
    return;
  }

  m_tiles->closePicker();
  if (m_limitPicker.isOpen()) {
    m_limitPicker.reject();
  }

  if (m_systemImages.isOpen()) {
    m_systemImages.reject();
  }

  m_file = file;
  m_databasePage->pages().setDirectory(file.parent_path(), [this](const std::filesystem::path& path) -> std::optional<DatabasePages::Names> {
    const auto name = path.filename();
    if (name == rpgm::files::ACTORS && m_actors->document().isModified()) {
      return recordLabels(m_actors->document().records());
    }

    if (name == rpgm::files::ITEMS && m_items->isModified()) {
      return rpgm::catalogueNames(m_items->items());
    }

    if (name == rpgm::files::TILESETS && m_tiles->loadedFrom(path) && m_tiles->isModified()) {
      return recordLabels(m_tiles->document().records());
    }

    return std::nullopt;
  });
  const bool extensions = m_databasePage->pages().extensionsEnabled();
  for (int i = DatabasePages::STANDARD_CATEGORIES; i < int(m_categories.size()); ++i) {
    m_categories[i]->setVisible(extensions);
    m_categories[i]->setEnabled(extensions);
  }

  if (!extensions && showingPage() && currentCategory() >= DatabasePages::STANDARD_CATEGORIES) {
    showCategory(TILESETS_CATEGORY);
  }

  const bool haveItems = m_items->load(rpgm::files::dataFile(file.parent_path(), rpgm::files::ITEMS), events);
  m_categories[ITEMS_CATEGORY]->setEnabled(haveItems);
  if (haveItems && showingItems()) {
    m_items->setAnimations(m_databasePage->pages(), m_databasePage->groupedObjects());
  } else if (!haveItems && showingItems()) {
    showCategory(TILESETS_CATEGORY);
  }

  // System and Troops resolve actor names as soon as the page opens.
  const bool available = m_actors->load(rpgm::files::dataFile(file.parent_path(), rpgm::files::ACTORS));
  m_categories[ACTORS_CATEGORY]->setEnabled(available);
  if (!available && showingActors()) {
    showActors(false);
  }

  if (showingPage()) {
    m_databasePage->open(currentCategory());
  }

  m_error.clear();
}

bool DatabaseEditor::reload() {
  if (!canChangeDocument()) {
    return false;
  }

  m_error.clear();
  if (showingPage()) {
    if (!m_databasePage->pages().reload()) {
      m_error = m_databasePage->pages().error();
      return false;
    }

    m_databasePage->refreshChoices();
    m_databasePage->refresh();
    return true;
  }

  if (showingItems()) {
    if (m_items->load(rpgm::files::dataFile(m_file.parent_path(), rpgm::files::ITEMS), nullptr, true)) {
      m_items->setAnimations(m_databasePage->pages(), m_databasePage->groupedObjects());
      m_databasePage->refreshChoices();
      return true;
    }

    m_error = m_items->error();
    return false;
  }

  if (showingActors()) {
    if (m_actors->load(rpgm::files::dataFile(m_file.parent_path(), rpgm::files::ACTORS), true)) {
      return true;
    }

    m_error = glacier::tr(m_actors->document().error());
    return false;
  }

  if (m_tiles->reload()) {
    return true;
  }

  m_error = glacier::tr("Could not read Tilesets.json.");
  return false;
}

const nlohmann::ordered_json* DatabaseEditor::stagedRecords(std::string_view file, nlohmann::ordered_json& scratch) const {
  if (const auto* edits = m_databasePage->pages().modifiedDocument(file)) {
    return edits;
  }

  if (file == rpgm::files::ITEMS && m_items->isModified()) {
    return &m_items->items();
  }

  const auto& actors = m_actors->document();
  if (file != rpgm::files::ACTORS || !actors.isModified()) {
    return nullptr;
  }

  scratch = actors.referenceRows();
  return &scratch;
}

void DatabaseEditor::overlayBattleData(std::string_view file, nlohmann::ordered_json& data) const {
  if (const auto* edits = m_databasePage->pages().modifiedDocument(file)) {
    data = *edits;
  } else if (file == rpgm::files::ITEMS && m_items->isModified()) {
    data = m_items->items();
  } else if (file == rpgm::files::ACTORS) {
    m_actors->document().overlay(data);
  } else if (file == rpgm::files::TILESETS && m_tiles->document().isModified()) {
    m_tiles->document().overlay(data);
  }
}

void DatabaseEditor::cancelReferenceCheck() {
  if (m_checkingReferences && tilesets().cancelTilesetCheck) {
    tilesets().cancelTilesetCheck();
  }

  m_checkingReferences = false;
}

bool DatabaseEditor::save(const std::filesystem::path& file) {
  if (!m_ready) {
    return false;
  }

  m_checkingReferences = false;
#ifdef EDITOR_JSON
  m_error.clear();
  if (!m_tiles->loadedFrom(file) || file != m_file) {
    m_error = glacier::tr("Open the database before saving.");
    return false;
  }

  // Application Save and Save on Exit can run before the inline field loses focus.
  commitRecordInput();
  if (!m_databasePage->commitProperty()) {
    m_error = glacier::tr("Unable to apply this value.");
    return false;
  }

  // Map edits and undo can change references after the user confirms a resize.
  // Wait before staging any files so polling never rewrites a temporary file.
  const auto& sets = tilesets().document();
  if (sets.maximum() < sets.savedMaximum()) {
    const auto issue = tilesets().checkMaximum(sets.maximum());
    if (!issue) {
      m_checkingReferences = true;
      m_error = glacier::tr("Checking tileset references…");
      return false;
    }

    if (!issue->empty()) {
      m_error = *issue;
      return false;
    }
  }

  // Validate and stage every dirty document before any editor publishes a
  // replacement. Each editor advances its checkpoint only on its own commit.
  rpgm::DatabaseSave batch;
  auto& pages = m_databasePage->pages();
  if (pages.isModified() && !pages.stage(batch)) {
    m_error = pages.error();
    return false;
  }

  if (m_items->isModified() && !m_items->stage(batch)) {
    m_error = m_items->error();
    return false;
  }

  auto& actors = m_actors->document();
  const bool saveActors = actors.isModified();
  if (saveActors && !actors.stage(batch)) {
    m_error = glacier::tr(actors.error());
    return false;
  }

  if (!m_tiles->stage(batch, m_error)) {
    return false;
  }

  const bool saved = batch.commit();
  if (saveActors && !actors.isModified()) {
    m_actors->refreshMarkers();
  }

  if (!saved) {
    m_error = glacier::trFormat("Cannot replace {}. Check for external changes or write errors.", batch.failedFile().filename().string());
  }

  return saved;
#else
  (void)file;
  return false;
#endif
}

} // namespace editor
