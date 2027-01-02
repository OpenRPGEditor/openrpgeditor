#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Database/CommandSequence.hpp"
#include "Database/DatabaseField.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/SearchResult.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabaseCommandController.hpp"
#include "Editor/Database/DatabaseFieldController.hpp"
#include "Editor/Database/DatabaseFieldTree.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordCommands.hpp"
#include "Editor/Map/Commands/CommandMenu.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <array>
#include <set>
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/Translation.hpp"
#include "Editor/Database/AnimationEditor.hpp"
#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Database/AnimationTimelineController.hpp"
#include "Editor/Database/ClassEditor.hpp"
#include "Editor/Database/DatabaseSections.hpp"
#include "Editor/Database/GameConstants.hpp"
#include "Editor/Database/MappingEditor.hpp"
#include "Editor/Database/ProjectTexts.hpp"
#include "Editor/Database/RecordEditor.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Database/RecordPickers.hpp"
#include "Editor/Database/SystemController.hpp"
#include "Editor/Database/SystemRecords.hpp"
#include "Editor/Database/TemplateEditor.hpp"
#include "Editor/Database/TroopEditor.hpp"
#include "Editor/Graphics/AnimationPreview.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Widgets/FormInputPriv.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/DatabasePage.ui.hpp"
#endif
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <format>
#include <iterator>
#include <magic_enum/magic_enum.hpp>
#include <memory>

namespace editor {
namespace {
constexpr int ANIMATIONS_CATEGORY = AnimationTimelineController::CATEGORY;
constexpr int COMMON_EVENTS_CATEGORY = DatabasePages::COMMON_EVENTS_CATEGORY;

using Json = nlohmann::ordered_json;

std::string caption(std::string_view key) {
  std::string result;
  for (unsigned char c : key) {
    if (std::isupper(c) && !result.empty()) {
      result += ' ';
    }

    result += result.empty() ? char(std::toupper(c)) : char(c);
  }

  return glacier::tr(result);
}

std::string display(const Json& value) {
  if (value.is_string()) {
    return value.get<std::string>();
  }

  if (value.is_boolean()) {
    return value.get<bool>() ? glacier::tr("Yes") : glacier::tr("No");
  }

  if (value.is_null()) {
    return glacier::tr("None");
  }

  if (value.is_structured()) {
    return value.size() == 1 ? glacier::tr("1 entry") : glacier::trFormat("{} entries", value.size());
  }

  return value.dump();
}

} // namespace

DatabasePageEditor::~DatabasePageEditor() = default;

DatabasePageEditor::DatabasePageEditor(std::shared_ptr<EffectChoices> choices, std::function<DatabasePages::Names()> actors)
: m_actorNames(std::move(actors)) {
  m_form = emplaceChild<glacier::JsonLayout>();
  m_form->factory().registerNative<RecordPanel>();
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  if (!m_form->load(glacier::generated::DATABASE_PAGE, diagnostics)) {
    return;
  }
#else
  const auto bytes = glacier::Resource::read(":/assets/layouts/DatabasePage.json");
  if (!bytes || !m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics)) {
    return;
  }
#endif
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "DatabasePage");
#endif
  m_column = dynamic_cast<RecordPanel*>(m_form->widget("pageRecords"));
  m_records = m_column != nullptr ? m_column->bind("records") : nullptr;
  m_fields = dynamic_cast<glacier::TreeView*>(m_form->widget("fields"));
  m_value = dynamic_cast<glacier::LineEdit*>(m_form->widget("value"));
  m_heading = dynamic_cast<glacier::Label*>(m_form->widget("heading"));
  m_status = dynamic_cast<glacier::Label*>(m_form->widget("status"));
  m_apply = dynamic_cast<glacier::PushButton*>(m_form->widget("apply"));
  m_clear = dynamic_cast<glacier::PushButton*>(m_form->widget("clear"));
  m_add = dynamic_cast<glacier::PushButton*>(m_form->widget("add"));
  m_remove = dynamic_cast<glacier::PushButton*>(m_form->widget("remove"));
  if (!m_records || !m_fields || !m_heading || !m_status || !m_value || !m_apply || !m_clear || !m_add || !m_remove) {
    return;
  }

  m_advanced = dynamic_cast<glacier::CheckBox*>(m_form->widget("advanced"));
  m_previewArea = m_form->widget("animationPreviewArea");
  if (m_advanced == nullptr || m_previewArea == nullptr || m_form->widget("fieldArea") == nullptr || m_form->widget("recordBody") == nullptr) {
    return;
  }

  m_advanced->toggled.connect([this](bool) {
    if (!m_updating) {
      if (m_recordsPanel != nullptr && m_panel == m_recordsPanel) {
        m_recordsPanel->commitInput();
      }

      refresh();
    }
  });

  m_effects = emplaceChild<EffectList>(std::move(choices));
  m_effects->setVisible(false);
  m_effects->changed.connect([this](Json entries) {
    if (m_effectController.hasList() && m_rows.valid(m_record)) {
      const record::Selection selected{.pages = m_pages, .category = m_pages.category(), .path = m_rows.path(m_record).to_string()};
      const bool saved = m_effectController.apply(selected, std::move(entries), m_effects->rowChange());
      finishEdit(saved ? DatabaseFieldController::Result::Applied : DatabaseFieldController::Result::Stale);
    }
  });

  m_timeline = emplaceChild<AnimationTimeline>();
  m_timeline->setObjectName("animationTimeline");
  m_timeline->setVisible(false);
  m_preview = emplaceChild<AnimationPreview>(*m_timeline);
  m_preview->setObjectName("animationPreview");
  m_preview->setVisible(false);

  m_timeline->framesPlayed.connect([this](int first, int last) {
    m_preview->playSounds(first, last);
  });
  m_timeline->playbackCancelled.connect([this] {
    m_preview->stopSounds();
  });
  m_timeline->detailsToggled.connect([this] {
    setGeometry(geometry());
  });
  m_timeline->keySelected.connect([this](const std::string& key, int index) {
    selectTiming(key, index);
  });

  m_timeline->trackChanged.connect([this](const std::string&, const Json&) {
    if (m_timeline->isVisible() && m_pages.category() == ANIMATIONS_CATEGORY && m_rows.valid(m_record)) {
      showRecord(m_record);
    }
  });

  visibilityChanged.connect([this](bool visible) {
    if (!visible) {
      if (auto* menu = activeCommandMenu(); menu != nullptr) {
        menu->closeMenus();
      }

      showTimeline(nullptr);
      if (m_system != nullptr && m_system->activeDialog() != nullptr) {
        m_system->activeDialog()->reject();
      }

      if (m_pickers) {
        m_pickers->close();
      }

      if (m_command && m_command->isOpen()) {
        m_command->reject();
      }
    }
  });

  m_fields->setBranchLines(glacier::TreeView::BranchLines::Solid);
  m_fields->setBranchRadius(4);
  m_records->rowSelected.connect([this](int row) {
    if (!m_updating) {
      if (m_recordsPanel != nullptr && m_panel == m_recordsPanel) {
        m_recordsPanel->commitInput();
      }

      m_tree.forget();
      showRecord(row);
    }
  });

  m_fields->selectionChanged.connect([this](int row) {
    if (!m_updating) {
      m_tree.forget();
      showValue(row);
    }
  });

  m_fields->expansionChanged.connect([this](int row, bool expanded) {
    if (m_updating) {
      return;
    }

    if (const auto selected = m_tree.toggle(row, expanded)) {
      m_tree.forget();
      showFields(*selected);
    }
  });

  m_apply->clicked.connect([this] {
    apply();
  });

  m_clear->clicked.connect([this] {
    m_value->setFocused(true);
    m_value->selectAll();
    m_value->handleEvent({.type = glacier::render::InputEventType::KeyDelete});
  });

  m_add->clicked.connect([this] {
    const auto& field = m_fieldController.field();
    if (field.titleImages) {
      if (const auto images = m_fieldController.requestImages()) {
        const bool title = *field.titleImages;
        imagePairRequested.emit(title ? "titles1" : "battlebacks1", title ? "titles2" : "battlebacks2", images->first, images->second);
      }
      return;
    }

    if (field.constants) {
      finishEdit(m_fieldController.change(DatabaseFieldController::Action::AddConstant, glacier::tr("New constant")));
      return;
    }

    finishEdit(m_fieldController.change(DatabaseFieldController::Action::Duplicate));
  });

  m_remove->clicked.connect([this] {
    finishEdit(m_fieldController.change(DatabaseFieldController::Action::Remove));
  });

  m_records->dummyRowActivated.connect([this] {
    switch (m_pages.category()) {
    case DatabasePages::LOCALES_CATEGORY:
      finishEdit(m_fieldController.create(m_value->text()));
      break;
    case DatabasePages::DOCUMENTATION_CATEGORY:
      finishEdit(m_fieldController.create(glacier::tr("New topic")));
      break;
    case DatabasePages::TEMPLATES_CATEGORY:
      finishEdit(m_fieldController.create(glacier::tr("New template")));
      break;
    default:
      break;
    }
  });

  m_ready = true;
}

void DatabasePageEditor::setGeometry(const glacier::Rect& bounds) {
  glacier::Widget::setGeometry(bounds);
  if (!m_ready) {
    return;
  }

  m_column->fit(bounds.width);
  auto form = bounds;
  if (m_timeline->isVisible()) {
    const bool expanded = m_timeline->detailsVisible();
    const float minimum = expanded ? 216.F : m_timeline->minimumSizeHint().height;
    const float height = glacier::util::clamp(bounds.height * (expanded ? .48F : .32F), minimum, m_timeline->sizeHint().height);
    m_timeline->setGeometry({bounds.x, bounds.bottom() - height, bounds.width, height});
    form.height = glacier::util::max(0.f, bounds.height - height - 8);
  }

  if (m_effects->isVisible()) {
    const float width = glacier::util::clamp(bounds.width * .34f, 280.f, 440.f);
    m_effects->setGeometry({bounds.right() - width, bounds.y, width, bounds.height});
    form.width = glacier::util::max(0.f, bounds.width - width - 8.f);
  }

  m_form->setGeometry(form);
  if (m_panel) {
    m_panel->setGeometry(m_form->widget("recordBody")->geometry());
  }

  if (m_preview->isVisible()) {
    m_preview->setGeometry(m_animations != nullptr && m_panel == m_animations ? m_animations->previewRect() : m_previewArea->geometry());
  }

  m_fields->setFirstColumnWidth(m_fields->geometry().width * .5f);
}

void DatabasePageEditor::refreshChoices() {
  if (m_effects == nullptr) {
    return;
  }

  m_effects->choices()->setDrafts({
      .system = m_pages.editedCatalogue("elements"),
      .skills = m_pages.editedCatalogue("skills"),
      .states = m_pages.editedCatalogue("states"),
      .commonEvents = m_pages.editedCatalogue("commonEvents"),
  });
}

void DatabasePageEditor::open(int category) {
  if (!m_ready) {
    return;
  }

  if (m_command && m_command->isOpen()) {
    m_command->reject();
  }

  if (m_pickers) {
    m_pickers->close();
  }

  m_record = -1;
  m_fieldController = DatabaseFieldController(m_pages);
  m_tree = {};
  m_name.clear();
  showTimeline(nullptr);
  m_open = m_pages.select(category);
  m_updating = true;
  m_advanced->setChecked(false);
  m_updating = false;
  if (!m_open) {
    choosePanel();
    m_rows.clear();
    showTimeline(nullptr);
    showEffects(false);
    m_records->setDummyRow(glacier::TableView::DummyRowMode::Disabled);
    m_records->clearRows();
    m_fields->clear();
    m_heading->setText(glacier::tr("Could not open database page"));
    showValue(-1);
    m_status->setText(m_pages.error());
    return;
  }

  if (category < DatabasePages::STANDARD_CATEGORIES) {
    m_effects->setProject(m_pages.file().parent_path());
  }

  refreshChoices();

  std::error_code ec;
  m_mz = std::filesystem::exists(m_pages.file().parent_path().parent_path() / "Game.rmmzproject", ec);
  refresh();
}

void DatabasePageEditor::filter(std::string_view text, bool byName) {
  if (m_rows.query().empty() && !text.empty() && m_rows.valid(m_record)) {
    m_tree.remember(m_rows.path(m_record), m_fieldController.selected());
  }

  m_rows.filter(text, byName);
  if (isVisible()) {
    refresh();
  }
}

void DatabasePageEditor::choosePanel() {
  if (auto* menu = activeCommandMenu(); menu != nullptr) {
    menu->closeMenus();
  }

  if (m_system != nullptr && m_system->activeDialog() != nullptr) {
    m_system->activeDialog()->reject();
  }

  if (m_animations != nullptr && m_panel == m_animations) {
    m_animations->closeOverlay();
  }

  if (m_panel) {
    m_panel->setVisible(false);
  }

  m_input = {};
  m_showPanel = {};
  m_panel = nullptr;
  const int page = m_open ? m_pages.category() : -1;
  const bool system = page >= categoryId(DatabaseCategory::System) && page <= categoryId(DatabaseCategory::Terms);
  const bool texts = page == categoryId(DatabaseCategory::Documentation) || page == categoryId(DatabaseCategory::Locales);
  const bool record = RecordEditor::supportsCategory(page);
  m_advanced->setVisible(page == ANIMATIONS_CATEGORY || page == categoryId(DatabaseCategory::Mappings) || page == categoryId(DatabaseCategory::Templates) || record ||
                         page == categoryId(DatabaseCategory::Troop) || page == categoryId(DatabaseCategory::Class) || system || page == categoryId(DatabaseCategory::GameConstants) || texts);
  if (!m_advanced->isChecked()) {
    if (page == ANIMATIONS_CATEGORY && m_pages.document().is_array()) {
      if (m_animations == nullptr) {
        m_animations = emplaceChild<AnimationEditor>(m_pages);
        m_animations->setObjectName("animationEditor");
        m_animations->previewChanged.connect([this] {
          if (m_panel == m_animations && m_pages.category() == ANIMATIONS_CATEGORY && m_rows.valid(m_record)) {
            showTimeline(m_rows.lookup(m_pages.document(), m_record));
          }
        });
      }

      if (m_animations->ready()) {
        usePanel(m_animations);
      }
    }

    if (page == categoryId(DatabaseCategory::GameConstants)) {
      if (!m_constants) {
        m_constants = emplaceChild<GameConstants>(m_pages);
      }

      usePanel(m_constants);
    }

    if (texts) {
      if (!m_texts) {
        m_texts = emplaceChild<ProjectTexts>(m_pages);
      }

      usePanel(m_texts);
    }

    if (page == categoryId(DatabaseCategory::Class)) {
      if (!m_classes) {
        m_classes = emplaceChild<ClassEditor>(m_pages, m_effects->choices());
      }

      usePanel(m_classes);
    }

    if (record) {
      if (!m_recordsPanel) {
        m_recordsPanel = emplaceChild<RecordEditor>(m_pages, m_effects->choices());
        m_pickers = std::make_unique<RecordPickers>(m_pages, *m_recordsPanel);
        m_pickers->setGroupedObjects(m_groupedObjects);
        m_recordsPanel->commandRequested.connect([this](std::string path, int row, bool insert) {
          editCommand(std::move(path), row, insert);
        });
      }

      usePanel(m_recordsPanel);
    }

    if (page == categoryId(DatabaseCategory::Mappings)) {
      if (!m_mappings) {
        m_mappings = emplaceChild<MappingEditor>(m_pages);
        m_mappings->fileChanged.connect([this] {
          m_heading->setText(m_pages.file().filename().string());
        });
      }

      usePanel(m_mappings);
    }

    if (page == categoryId(DatabaseCategory::Templates)) {
      if (!m_templates) {
        m_templates = emplaceChild<TemplateEditor>(m_pages);
        m_templates->commandRequested.connect([this](std::string path, int row, bool insert) {
          editCommand(std::move(path), row, insert);
        });
      }

      usePanel(m_templates);
    }

    if (page == categoryId(DatabaseCategory::Troop)) {
      if (!m_troops) {
        m_troops = emplaceChild<TroopEditor>(m_pages, m_actorNames);
        m_troops->imagePairRequested.connect([this](std::string a, std::string b, std::string first, std::string second) {
          imagePairRequested.emit(a, b, first, second);
        });

        m_troops->commandRequested.connect([this](std::string path, int row, bool insert) {
          editCommand(std::move(path), row, insert);
        });

        m_troops->battleTestRequested.connect([this](int id) {
          battleTestRequested.emit(id);
        });
      }

      usePanel(m_troops);
    }

    if (system) {
      if (!m_system) {
        m_system = emplaceChild<SystemRecords>(m_pages, m_actorNames);
        m_system->setStartMaps(m_startMaps, m_groupedObjects);
        m_system->toneRequested.connect([this](std::array<int, 3> tone) {
          m_command = std::make_unique<EventCommandDialog>();
          m_command->setMZ(m_mz);
          m_command->setChangeCommandVisible(false);
          m_command->setCommitHandler([this](const Json& command, rpgm::CommandSequence::Edit) {
            using enum EventCommandDialog::CommitResult;
            if (!m_open || m_panel != m_system) {
              return Stale;
            }

            SystemController::Tone selected{};
            const auto result = SystemController::readToneCommand(command, selected);
            if (result != SystemController::Result::Applied) {
              return result == SystemController::Result::InvalidNumber ? Retry : Stale;
            }

            return m_system->setWindowTone(selected) ? Applied : Stale;
          });
          m_command->open(SystemController::toneCommand(tone));
        });

        m_system->imagePairRequested.connect([this](std::string a, std::string b, std::string first, std::string second) {
          imagePairRequested.emit(a, b, first, second);
        });
      }

      usePanel(m_system);
    }
  }

  const bool visible = m_panel == nullptr || (m_panel != m_mappings && m_pages.document().is_array());
  m_column->setVisible(visible);
  m_records->setVisible(visible);
  m_column->maximumButton()->setVisible(m_open && visible && m_pages.maximum() >= 0);

  for (const auto* id : {"fieldArea", "fields", "valueControls", "actions"}) {
    m_form->widget(id)->setVisible(!m_panel);
  }

  m_form->widget("recordBody")->setVisible(m_panel);
  if (m_panel) {
    showValue(-1);
  }

  showEffects(false);
  if (page != ANIMATIONS_CATEGORY) {
    showTimeline(nullptr);
  }

  setGeometry(geometry());
}

int DatabasePageEditor::selectedSlot() const {
  if (!m_open || !m_rows.valid(m_record) || !m_pages.document().is_array()) {
    return -1;
  }

  const auto& path = m_rows.path(m_record);
  if (path.empty()) {
    return -1;
  }

  const auto slot = rpgm::fieldIndex(path.back(), m_pages.document().size());
  return slot && std::in_range<int>(*slot) ? static_cast<int>(*slot) : -1;
}

bool DatabasePageEditor::setMaximum(int count) {
  if (!m_ready || !m_open || !commitProperty() || !m_pages.setMaximum(count, m_mz)) {
    return false;
  }

  const int previous = m_record;
  refreshChoices();
  refresh();
  if (previous >= m_rows.count() && m_rows.count() > 0) {
    const int last = m_rows.count() - 1;
    m_records->setSelectedRow(last);
    m_records->scrollToRow(last);
    showRecord(last);
  }

  return true;
}

void DatabasePageEditor::undo(bool redo) {
  DatabasePages::RestoredRow restored;
  if (!m_pages.undo(redo, &restored)) {
    return;
  }

  refreshChoices();
  refresh();
  if (auto* commands = activeCommands(); commands != nullptr && restored.commands) {
    commands->restore(*restored.commands, redo);
  }

  if (restored.row < 0 || restored.path.size() != 2 || !m_rows.valid(m_record) || m_rows.path(m_record) != Path{} / restored.path.front()) {
    return;
  }

  if (restored.path.back() == "learnings" && m_classes != nullptr && m_panel == m_classes) {
    (void)m_classes->selectLearning(restored.row, false);
  } else if (restored.path.back() == "actions" && m_recordsPanel != nullptr && m_panel == m_recordsPanel) {
    m_recordsPanel->restoreAction(restored.row);
  } else if (auto* list = activeEffects(); list != nullptr && (restored.path.back() == "effects" || restored.path.back() == "traits")) {
    (void)list->selectEntry(restored.row);
  }
}

void DatabasePageEditor::refresh() {
  if (!m_ready || !m_open || m_pages.category() < 0) {
    return;
  }

  const auto& data = m_pages.document();
  const auto old = m_rows.valid(m_record) ? m_rows.path(m_record) : Path{};
  m_updating = true;
  m_records->clearRows();
  m_fields->clear();
  m_rows.clear();
  choosePanel();
  m_rows.watchSearchSource(m_panel == nullptr ? m_pages.watchDocumentation() : DatabasePages::RecordWatch{});
  if (m_panel && (!data.is_array() || m_panel == m_mappings)) {
    m_record = -1;
    m_name = m_pages.file().filename().string();
    m_heading->setText(m_name);
    m_updating = false;
    m_showPanel({});
    return;
  }

  const int type = m_pages.category();
  static constexpr std::array titles{
      trNoop("Actors"), trNoop("Classes"),        trNoop("Skills"),     trNoop("Items"),    trNoop("Weapons"),       trNoop("Armors"),  trNoop("Enemies"),
      trNoop("Troops"), trNoop("States"),         trNoop("Animations"), trNoop("Tilesets"), trNoop("Common Events"), trNoop("System"),  trNoop("Types"),
      trNoop("Terms"),  trNoop("Game Constants"), trNoop("Templates"),  trNoop("Mappings"), trNoop("Documentation"), trNoop("Locales"),
  };
  static_assert(titles.size() == magic_enum::enum_count<DatabaseCategory>());
  m_column->setTitle(type >= 0 && type < std::ssize(titles) ? glacier::tr(titles.at(static_cast<std::size_t>(type))) : glacier::tr("Records"));

  using RowMode = glacier::TableView::DummyRowMode;
  switch (type) {
  case DatabasePages::TEMPLATES_CATEGORY:
    m_records->setDummyRow(RowMode::Click, glacier::tr("+ New template"));
    break;
  case DatabasePages::DOCUMENTATION_CATEGORY:
    m_records->setDummyRow(RowMode::Click, glacier::tr("+ New topic"));
    break;
  case DatabasePages::LOCALES_CATEGORY:
    m_records->setDummyRow(RowMode::Click, glacier::tr("+ Add translation key"));
    break;
  default:
    m_records->setDummyRow(RowMode::Disabled);
    break;
  }

  m_fields->setHeaders({glacier::tr("Property"), glacier::tr("Value")});
  if (data.is_array()) {
    m_rows.loadArray(data, [this](std::string label) {
      m_records->addRow({std::move(label)});
    });
  } else if (data.is_object()) {
    const auto add = [&](const Path& key, std::string label) {
      if (m_rows.append(key, data.at(key), label)) {
        m_records->addRow({std::move(label)});
      }
    };

    const auto category = m_pages.category();
    const auto path = category == categoryId(DatabaseCategory::Terms) && data.contains("terms") ? Path("/terms") : Path{};
    add(path, glacier::tr("All settings"));
    for (const auto& section : databaseSections(category, m_mz, false)) {
      for (const auto& key : section.keys) {
        if (data[path].contains(key)) {
          add(path / key, caption(key));
        }
      }
    }
  }

  const int row = m_rows.restore(m_tree.recordOr(old));
  m_records->setSelectedRow(row);
  m_updating = false;
  showRecord(row);
  if (m_rows.query().empty()) {
    m_tree.forget();
  }
}

bool DatabasePageEditor::selectReference(int id, int entry, const SearchResult* source) {
  if (!m_ready || !m_open || editingEffects()) {
    return false;
  }

  const int skill = source != nullptr ? source->learningSkill() : 0;
  if (source != nullptr && skill == 0) {
    if (m_pages.category() != categoryId(DatabaseCategory::Troop)) {
      return false;
    }

    const auto record = m_pages.troopSlot(*source);
    if (!record) {
      return false;
    }

    id = *record;
  } else if (!m_pages.hasReference(m_pages.category(), id, entry, skill)) {
    return false;
  }

  const bool common = m_pages.category() == COMMON_EVENTS_CATEGORY;
  const auto slot = static_cast<std::size_t>(id);
  // Filtering and null slots make a file ID different from its visible row.
  const int row = m_rows.indexOf(Path{} / slot);
  if (row < 0) {
    return false;
  }

  if (source != nullptr || entry >= 0) {
    m_advanced->setChecked(false);
  }

  m_records->setSelectedRow(row);
  m_records->scrollToRow(row);
  if (skill > 0) {
    if (m_classes == nullptr || m_panel != m_classes) {
      return false;
    }

    m_records->setFocused(false);
    return m_classes->selectLearning(entry, true);
  }

  if (source != nullptr || common) {
    const bool selected = source != nullptr ? m_troops != nullptr && m_panel == m_troops && m_troops->selectReference(*source)
                                            : entry < 0 || (m_recordsPanel != nullptr && m_panel == m_recordsPanel && m_recordsPanel->selectStep(entry));
    if (selected && (source != nullptr || entry >= 0)) {
      m_records->setFocused(false);
    }

    return selected;
  }

  auto* effects = activeEffects();
  return effects != nullptr && effects->selectEntry(entry);
}

void DatabasePageEditor::showRecord(int row) {
  const auto* record = m_rows.lookup(m_pages.document(), row);
  if (record == nullptr && m_rows.valid(row)) {
    refresh();
    return;
  }

  m_record = row;
  if (m_panel) {
    const bool valid = record != nullptr;
    m_name = valid ? m_records->cellText(row, 0) : std::string{};
    m_heading->setText(valid ? m_name : glacier::tr("No matching records"));
    m_showPanel(valid ? m_rows.path(row).to_string() : std::string{});
    if (m_panel == m_animations) {
      showTimeline(m_rows.lookup(m_pages.document(), row));
    }

    return;
  }

  if (record == nullptr) {
    m_name.clear();
    showTimeline(nullptr);
    showEffects(false);
    m_heading->setText(glacier::tr("No matching records"));
    m_fields->clear();
    showValue(-1);
    return;
  }

  const auto& obj = *record;
  m_name = m_records->cellText(row, 0);
  showEffects(true);
  showTimeline(m_pages.category() == ANIMATIONS_CATEGORY ? &obj : nullptr);
  auto title = m_name;
  if (m_pages.category() == ANIMATIONS_CATEGORY) {
    title += animationType(obj) == AnimationType::Cells ? glacier::tr("   ·   MV cell animation") : glacier::tr("   ·   MZ particle effect");
  }

  m_heading->setText(title);
  showFields(m_tree.fieldOr(m_rows.path(row), m_fieldController.selected()));
}

EffectList* DatabasePageEditor::activeEffects() const {
  if (m_panel && m_panel == m_recordsPanel) {
    return m_recordsPanel->effects();
  }

  if (m_panel && m_panel == m_classes) {
    return m_classes->effects();
  }

  return m_effects && m_effects->isVisible() ? m_effects : nullptr;
}

record::RecordCommands* DatabasePageEditor::activeCommands() const {
  if (m_panel == nullptr) {
    return nullptr;
  }

  if (m_panel == m_recordsPanel) {
    return m_recordsPanel->commandList();
  }

  if (m_panel == m_templates) {
    return m_templates->commandList();
  }

  if (m_panel == m_troops) {
    return m_troops->commandList();
  }

  return nullptr;
}

CommandMenu* DatabasePageEditor::activeCommandMenu() const {
  auto* commands = activeCommands();
  return commands != nullptr ? commands->openMenu() : nullptr;
}

void DatabasePageEditor::editCommand(std::string path, int row, bool insert) {
  if (m_panel == nullptr) {
    return;
  }

  const bool encoded = m_panel == m_templates;
  const auto transaction = std::make_shared<DatabaseCommandController>(m_pages, std::move(path), row, insert);
  if (encoded) {
    if (!transaction->openTemplate(m_templates->controller())) {
      return;
    }
  } else if (!m_rows.valid(m_record) || !transaction->openRecord(m_rows.path(m_record).to_string())) {
    return;
  }

  m_command = std::make_unique<EventCommandDialog>();
  m_command->setMZ(m_mz);
  m_command->setPluginEditors(m_pluginEditors);
  if (m_panel == m_troops) {
    m_command->setTroopMembers(m_troops->memberNames());
  }

  const auto* list = activeCommands();
  const auto history = list == nullptr ? nullptr : list->capture();
  m_command->setCommitHandler([this, transaction, encoded, history](const auto& command, rpgm::CommandSequence::Edit edit) {
    using enum EventCommandDialog::CommitResult;
    if (!m_open || (encoded && m_panel != m_templates)) {
      return Stale;
    }

    if (transaction->apply(command, edit, history)) {
      return Applied;
    }

    return transaction->current() ? Retry : Stale;
  });

  m_command->accepted.connect([this, transaction, history] {
    if (auto* commands = activeCommands(); commands != nullptr) {
      commands->refreshCommand(transaction->selectedStep(), history, !transaction->command().empty());
    }
  });

  m_command->open(transaction->command(), transaction->hasElse(), transaction->dialogue(), list != nullptr && !insert ? list->movementStep(row) : -1);
}

void DatabasePageEditor::setStartMaps(StartMaps maps) {
  m_startMaps = std::move(maps);
  if (m_system != nullptr) {
    m_system->setStartMaps(m_startMaps, m_groupedObjects);
  }
}

void DatabasePageEditor::setGroupedObjects(bool grouped) {
  if (m_system != nullptr && m_groupedObjects != grouped) {
    m_system->setStartMaps(m_startMaps, grouped);
  }

  m_groupedObjects = grouped;
  if (m_effects != nullptr) {
    m_effects->choices()->setGroupedObjects(grouped);
  }

  if (m_pickers) {
    m_pickers->setGroupedObjects(grouped);
  }
}

bool DatabasePageEditor::editingEffects() const {
  if (m_classes != nullptr && m_panel == m_classes && m_classes->activeDialog() != nullptr) {
    return true;
  }

  if (m_system != nullptr && m_panel == m_system && m_system->activeDialog() != nullptr) {
    return true;
  }

  if (activeCommandMenu() != nullptr) {
    return true;
  }

  if (m_animations != nullptr && m_panel == m_animations && m_animations->editingOverlay()) {
    return true;
  }

  if (m_pickers && m_pickers->isOpen()) {
    return true;
  }

  if (m_command && m_command->isOpen()) {
    return true;
  }

  auto* effects = activeEffects();
  return effects && effects->isEditing();
}

void DatabasePageEditor::pollPopups() {
  if (m_animations != nullptr && m_panel == m_animations) {
    m_animations->pollPopups();
  }

  if (auto* effects = activeEffects(); effects && effects->isEditing()) {
    effects->poll();
  }
}

void DatabasePageEditor::renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (m_classes != nullptr && m_panel == m_classes && m_classes->activeDialog() != nullptr) {
    m_classes->renderOverlay(renderer, theme);
    return;
  }

  if (auto* menu = activeCommandMenu(); menu != nullptr) {
    menu->renderOpenPopup(renderer, theme);
    return;
  }

  if (m_animations != nullptr && m_panel == m_animations && m_animations->editingOverlay()) {
    m_animations->renderOverlay(renderer, theme);
    return;
  }

  if (m_system != nullptr && m_panel == m_system && m_system->activeDialog() != nullptr) {
    m_system->activeDialog()->render(renderer, theme);
    return;
  }

  if (m_pickers && m_pickers->isOpen()) {
    return m_pickers->render(renderer, theme);
  }

  if (m_command && m_command->isOpen()) {
    m_command->render(renderer, theme);
    return;
  }

  if (auto* effects = activeEffects(); effects && effects->isEditing()) {
    effects->renderOverlay(renderer, theme);
  }
}

bool DatabasePageEditor::handleEffects(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
  if (m_classes != nullptr && m_panel == m_classes && m_classes->activeDialog() != nullptr) {
    const auto& metrics = renderer.window().displayMetrics();
    m_classes->handle(event, {.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()});
    return true;
  }

  if (auto* menu = activeCommandMenu(); menu != nullptr) {
    return CommandMenu::dispatch(*menu, event);
  }

  if (m_animations != nullptr && m_panel == m_animations && m_animations->editingOverlay()) {
    const auto& metrics = renderer.window().displayMetrics();
    return m_animations->handle(event, {.x = 0, .y = 0, .width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()});
  }

  if (m_system != nullptr && m_panel == m_system && m_system->activeDialog() != nullptr) {
    const auto& metrics = renderer.window().displayMetrics();
    return m_system->handleDialog(event, {.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()});
  }

  if (m_pickers && m_pickers->isOpen()) {
    return m_pickers->handle(event);
  }

  if (m_command && m_command->isOpen()) {
    const auto& metrics = renderer.window().displayMetrics();
    m_command->handle(event, {0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()});
    return true;
  }

  auto* effects = activeEffects();
  return effects && effects->handle(renderer, event, cursor);
}

void DatabasePageEditor::showEffects(bool selected) {
  bool reset = true;
  if (selected) {
    reset = m_effectController.bind({.pages = m_pages, .category = m_pages.category(), .path = m_rows.path(m_record).to_string()});
  } else {
    m_effectController = {};
  }

  const bool visible = m_effectController.hasList();
  if (visible) {
    m_effects->setProject(m_pages.file().parent_path());
    m_effects->setEntries(m_effectController.traits(), m_effectController.entries(), reset);
  } else {
    m_effects->setEntries(false, Json::array(), true);
  }

  if (m_effects->isVisible() != visible) {
    m_effects->setVisible(visible);
    setGeometry(geometry());
  }
}

glacier::LineEdit* DatabasePageEditor::propertyInput() const {
  if (m_recordsPanel != nullptr && m_panel == m_recordsPanel) {
    return m_recordsPanel->propertyInput();
  }

  if (m_system != nullptr && m_panel == m_system) {
    return m_system->propertyInput();
  }

  if (m_timeline != nullptr && m_timeline->isVisible() && m_timeline->editingProperty()) {
    return m_timeline->propertyInput();
  }

  if (!m_open || m_panel != nullptr || !m_value->isEnabled()) {
    return nullptr;
  }

  // After undo returns to the initial text, redo still belongs to this field.
  const bool history = m_value->isFocused() && (m_value->canUndo() || m_value->canRedo());
  return history || m_fieldController.hasDraft(m_value->text()) ? m_value : nullptr;
}

bool DatabasePageEditor::editingProperty() const {
  return propertyInput() != nullptr || (m_system != nullptr && m_panel == m_system && m_system->hasPendingProperty());
}

bool DatabasePageEditor::hasPendingProperty() const {
  if (m_system != nullptr && m_panel == m_system) {
    return m_system->hasPendingProperty();
  }

  if (m_recordsPanel != nullptr && m_panel == m_recordsPanel) {
    return m_recordsPanel->hasPendingInput();
  }

  return (m_timeline != nullptr && m_timeline->isVisible() && m_timeline->hasPendingProperty()) || (m_open && m_panel == nullptr && m_fieldController.hasDraft(m_value->text()));
}

bool DatabasePageEditor::commitProperty() {
  if (m_system != nullptr && m_panel == m_system) {
    return m_system->commitProperty();
  }

  if (m_recordsPanel != nullptr && m_panel == m_recordsPanel) {
    m_recordsPanel->commitInput();
    return true;
  }

  if (m_timeline != nullptr && m_timeline->isVisible() && !m_timeline->commitProperty()) {
    return false;
  }

  if (!m_open || m_panel != nullptr || !m_fieldController.hasDraft(m_value->text())) {
    return true;
  }

  const auto result = m_fieldController.apply(m_value->text());
  finishEdit(result);
  return result == DatabaseFieldController::Result::Applied;
}

bool DatabasePageEditor::playingSounds() const {
  return m_preview != nullptr && m_preview->playingSounds();
}

void DatabasePageEditor::showTimeline(const Json* record) {
  const bool visible = record != nullptr && (!record->contains("frames") || record->at("frames").is_array());
  if (visible) {
    const auto slot = m_rows.path(m_record);
    using Result = AnimationTimelineController::Result;
    const auto controller = std::make_shared<AnimationTimelineController>(m_pages, slot);
    const auto active = [this, controller] {
      return m_open && m_timeline->isVisible() && m_rows.valid(m_record) && controller->active(m_rows.path(m_record));
    };

    const auto finish = [this](Result result, bool track) {
      if (result == Result::Failed) {
        m_status->setText(m_pages.error());
      } else if (result == Result::Stale || (result == Result::Applied && !track)) {
        showRecord(m_record);
      }

      return result == Result::Applied;
    };

    m_timeline->setRecordWriter([controller, active, finish](const Json& snapshot, Json value) {
      return active() && finish(controller->replace(snapshot, std::move(value)), false);
    });

    m_timeline->setPropertyWriter([controller, active, finish](const Json& snapshot, const std::string& path, Json value) {
      return active() && finish(controller->edit(snapshot, path, std::move(value)), false);
    });

    if (m_animations != nullptr && m_panel == m_animations) {
      m_timeline->setSoundPicker([this, active](int index, const Json& cue) {
        if (active() && m_panel == m_animations) {
          m_animations->chooseSound(index, cue);
        }
      });
    } else {
      m_timeline->setSoundPicker({});
    }

    m_timeline->setFlashPicker([this, controller, active, finish](const Json& snapshot, const std::string& path, const Json& color) {
      if (!active() || (m_command && m_command->isOpen())) {
        return;
      }

      const auto draft = AnimationTimelineController::flashCommand(color);
      if (!draft) {
        return;
      }

      m_command = std::make_unique<EventCommandDialog>();
      m_command->setMZ(m_mz);
      m_command->setChangeCommandVisible(false);
      m_command->setCommitHandler([controller, active, finish, snapshot, path, color](const Json& command, rpgm::CommandSequence::Edit) {
        using enum EventCommandDialog::CommitResult;

        if (!active()) {
          return Stale;
        }

        const auto result = controller->editFlash(snapshot, path, color, command);
        if (result == Result::Stale) {
          return Stale;
        }

        return finish(result, false) ? Applied : Retry;
      });

      m_command->open(*draft);
    });

    m_timeline->setTrackWriter([controller, active, finish](const Json& snapshot, const std::string& path, Json value) {
      return active() && finish(controller->edit(snapshot, path, std::move(value)), true);
    });

    m_timeline->setRecord(*record, slot.to_string());

    m_preview->setRecord(m_pages.file().parent_path().parent_path(), *record);
  } else {
    m_timeline->setRecordWriter({});
    m_timeline->setPropertyWriter({});
    m_timeline->setFlashPicker({});
    m_timeline->setSoundPicker({});
    m_timeline->setTrackWriter({});
    m_timeline->setPlaying(false);
    m_timeline->setFrame(0);
    m_preview->clear();
  }

  if (visible != m_timeline->isVisible()) {
    m_previewArea->setVisible(visible);
    m_preview->setVisible(visible);
    m_timeline->setVisible(visible);
    setGeometry(geometry());
  }
}

void DatabasePageEditor::selectTiming(const std::string& track, int index) {
  if (!m_timeline->isVisible() || !m_rows.valid(m_record)) {
    return;
  }

  const auto path = m_rows.path(m_record) / track;
  const auto key = path / index;
  if (!m_pages.document().contains(key)) {
    return;
  }

  const auto frame = key / "frame";
  m_tree.reveal(frame, m_rows.path(m_record), databaseSections(ANIMATIONS_CATEGORY, m_mz, track == "timings"));
  showFields(frame);
}

void DatabasePageEditor::append(glacier::TreeNode& node, const Path& path, const Json& value) {
  m_tree.addField(path);
  node.columns = {display(value)};
  if (!value.is_structured() || value.empty()) {
    return;
  }

  node.expanded = m_tree.expanded(path);
  if (!node.expanded) {
    node.children.emplace_back();
    return;
  }

  for (const auto& [key, child] : value.items()) {
    auto& entry = node.children.emplace_back();
    entry.label = value.is_array() ? std::format("[{}]", key) : caption(key);
    if (child.is_object() && child.contains("name") && child["name"].is_string()) {
      entry.label += "  " + child["name"].get<std::string>();
    }

    append(entry, path / key, child);
  }
}

void DatabasePageEditor::showFields(const DatabaseFieldTree::Row& selected) {
  const auto* record = m_rows.lookup(m_pages.document(), m_record);
  if (record == nullptr) {
    if (m_rows.valid(m_record)) {
      refresh();
    }

    return;
  }

  m_updating = true;
  m_fields->clear();
  m_tree.clearRows();
  const auto& root = m_pages.document();
  const auto& path = m_rows.path(m_record);
  const auto& obj = *record;
  const auto category = m_pages.category();
  if (!root.is_array() && !path.empty() && path.to_string() != "/terms") {
    if (!obj.is_structured()) {
      append(m_fields->addRootItem(m_name), path, obj);
    } else {
      for (const auto& [key, value] : obj.items()) {
        append(m_fields->addRootItem(obj.is_array() ? std::format("[{}]", key) : caption(key)), path / key, value);
      }
    }
  } else {
    std::set<std::string> used{"id"};
    if (m_effectController.hasList()) {
      used.emplace(m_effectController.fieldName());
    }

    const auto sections = databaseSections(category, m_mz, category == ANIMATIONS_CATEGORY && animationType(obj) == AnimationType::Cells);
    for (const auto& section : sections) {
      glacier::TreeNode* parent = nullptr;
      for (const auto& key : section.keys) {
        if (!obj.contains(key) || !used.insert(key).second) {
          continue;
        }

        if (!parent) {
          parent = &m_fields->addRootItem(section.title);
          parent->columns = {""};
          parent->expanded = m_tree.addSection(section.title);
          if (!parent->expanded) {
            parent->children.emplace_back();
          }
        }

        if (parent->expanded) {
          auto& node = parent->children.emplace_back();
          node.label = caption(key);
          append(node, path / key, obj[key]);
        }
      }
    }

    if (category != categoryId(DatabaseCategory::Types) && (category != categoryId(DatabaseCategory::Mappings) || m_pages.file().filename() != rpgm::files::SYSTEM)) {
      if (category == categoryId(DatabaseCategory::System)) {
        used.insert({"terms", "elements", "skillTypes", "weaponTypes", "armorTypes", "equipTypes", "switches", "variables"});
      }

      for (const auto& [key, value] : obj.items()) {
        if (!used.contains(key)) {
          append(m_fields->addRootItem(caption(key)), path / key, value);
        }
      }
    }
  }

  const int index = m_tree.indexOf(selected);
  m_fields->setSelectedRow(index);
  m_updating = false;
  showValue(index);
}

void DatabasePageEditor::showValue(int row) {
  const auto& field = m_fieldController.select(m_tree.field(row));
  const bool locale = m_pages.category() == DatabasePages::LOCALES_CATEGORY;
  m_value->clearHistory();
  m_value->setText(field.value);
  m_value->setEnabled(field.editable || locale);
  m_value->setPlaceholderText(locale ? glacier::tr("New key or translation") : "");
  m_clear->setEnabled(field.editable || locale);
  m_apply->setEnabled(field.editable || field.toggle);
  m_apply->setText(field.toggle ? glacier::tr("Toggle") : glacier::tr("Apply"));
  const auto addLabel = field.constants ? glacier::tr("Add constant") : glacier::tr("Duplicate");
  m_add->setText(field.titleImages ? glacier::tr("Images…") : addLabel);
  m_add->setEnabled(field.titleImages.has_value() || field.member || field.constants);
  m_remove->setEnabled(field.member);
  m_status->setText(field.type.empty() ? "" : caption(field.type));
}

void DatabasePageEditor::setImagePair(const std::string& first, const std::string& second) {
  if (!m_open) {
    return;
  }

  if (m_panel && m_panel == m_troops) {
    m_troops->setImagePair(first, second);
    return;
  }

  if (m_panel && m_panel == m_system) {
    m_system->setImagePair(first, second);
    return;
  }

  if (m_fieldController.acceptImages(first, second)) {
    finishEdit(DatabaseFieldController::Result::Applied);
  }
}

void DatabasePageEditor::finishEdit(DatabaseFieldController::Result result) {
  using enum DatabaseFieldController::Result;
  switch (result) {
  case Applied:
    if (const auto* current = m_rows.lookup(m_pages.document(), m_record)) {
      const auto& record = m_rows.path(m_record);
      const auto category = m_pages.category();
      const bool cells = category == ANIMATIONS_CATEGORY && animationType(*current) == AnimationType::Cells;
      m_tree.reveal(m_fieldController.selected(), record, databaseSections(category, m_mz, cells));
    }

    m_tree.forget();
    refreshChoices();
    refresh();
    break;
  case InvalidNumber:
    m_status->setText(glacier::tr("Enter a valid number."));
    break;
  case DuplicateKey:
    m_status->setText(glacier::tr("Enter a new, unique key."));
    break;
  case Stale:
    refresh();
    m_status->setText(glacier::tr("The field changed. Review the current value."));
    break;
  case Rejected:
    m_status->setText(m_pages.error());
    break;
  }
}

void DatabasePageEditor::apply() {
  if (m_apply->isEnabled()) {
    finishEdit(m_fieldController.apply(m_value->text()));
  }
}

bool DatabasePageEditor::handle(const glacier::render::InputEvent& event, glacier::Vec2 cursor, std::optional<glacier::Rect> viewport) {
  using enum glacier::render::InputEventType;
  if (!m_ready || !isVisible()) {
    return false;
  }

  if (m_animations != nullptr && m_panel == m_animations && m_animations->editingOverlay()) {
    return m_animations->handle(event, geometry());
  }

  if (m_panel == nullptr && m_open && propertyInput() == m_value) {
    if (event.type == KeyEscape) {
      showValue(m_fields->selectedRow());
      return true;
    }

    // Tab can move focus to the tree, where the next arrow selects another field.
    if (event.type == KeyTab && !commitProperty()) {
      return true;
    }

    if (event.type == MouseDown && event.button == 1) {
      // The locale dummy row uses the entry as a new key, not a translation.
      const bool newKey = m_pages.category() == DatabasePages::LOCALES_CATEGORY && m_records->rowRect(m_records->rowCount()).contains(cursor);
      const bool editing = m_value->geometry().contains(cursor) || m_clear->geometry().contains(cursor) || m_apply->geometry().contains(cursor);
      if (!newKey && !editing && !commitProperty()) {
        return true;
      }
    }
  }

  if (m_preview->handle(event, cursor)) {
    return true;
  }

  if (m_timeline->handleEvent(event)) {
    if (event.type == MouseDown) {
      for (auto* widget : glacier::FocusChain(*this).tabStops()) {
        if (widget != m_timeline && widget->parentWidget() != m_timeline) {
          widget->setFocused(false);
        }
      }
    }

    return true;
  }

  if (handleFormButton(*m_form, event, {m_advanced, m_apply, m_clear, m_add, m_remove})) {
    return true;
  }

  if (event.type == MouseMove || event.type == MouseLeave || event.type == FocusLost) {
    const auto* hit = event.type == MouseMove ? m_form->widgetAt(cursor) : nullptr;
    for (auto* button : std::array<glacier::AbstractButton*, 5>{m_advanced, m_apply, m_clear, m_add, m_remove}) {
      button->setHovered(hit != nullptr && hit == button && button->isEnabled());
    }
  }

  if (m_records->isVisible() && m_records->handleScrollBarEvent(event)) {
    return true;
  }

  if (event.type == MouseMove) {
    m_records->handleMouseMove(cursor);
  }

  if (m_records->isVisible() && event.type == MouseWheel && m_records->handleWheel(event.y, cursor)) {
    return true;
  }

  if (m_records->isVisible() && event.type == MouseDown && event.button == 1 && m_records->handleClick(cursor, event.clicks)) {
    for (auto* widget : glacier::FocusChain(*this).tabStops()) {
      widget->setFocused(widget == m_records);
    }

    m_records->setFocused(true);
    return true;
  }

  if (event.type == MouseDown) {
    m_records->setFocused(false);
  }

  if (m_records->isVisible() && m_records->isFocused() && (event.type == KeyUp || event.type == KeyDown)) {
    int row = m_records->selectedRow() + (event.type == KeyDown ? 1 : -1);
    if (m_rows.valid(row)) {
      m_records->setSelectedRow(row);
      m_records->scrollToRow(row);
    }

    return true;
  }

  if (m_panel) {
    auto bounds = m_panel->geometry();
    if (viewport) {
      const auto left = glacier::util::max(bounds.x, viewport->x);
      const auto top = glacier::util::max(bounds.y, viewport->y);
      const auto right = glacier::util::min(bounds.right(), viewport->right());
      const auto bottom = glacier::util::min(bounds.bottom(), viewport->bottom());
      bounds = {.x = left, .y = top, .width = glacier::util::max(0.F, right - left), .height = glacier::util::max(0.F, bottom - top)};
    }

    const bool handled = m_input(event, bounds);
    if (handled && m_rows.valid(m_record)) {
      const auto* row = m_rows.lookup(m_pages.document(), m_record);
      if (row == nullptr) {
        refresh();
      } else if (m_pages.document().is_array()) {
        const auto label = RecordListController::label(m_rows.path(m_record), *row);
        if (m_name != label) {
          m_name = label;
          m_heading->setText(label);
          m_records->setCellText(m_record, 0, label);
        }
      }
    }

    return handled;
  }

  if (event.type == KeyEnter && m_value->isFocused()) {
    apply();
    return true;
  }

  return m_fields->handleEvent(event);
}
} // namespace editor
