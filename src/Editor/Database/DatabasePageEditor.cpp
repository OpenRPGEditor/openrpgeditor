#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/Translation.hpp"
#include "Editor/Database/AnimationEditor.hpp"
#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Database/ClassEditor.hpp"
#include "Editor/Database/DatabaseSections.hpp"
#include "Editor/Database/GameConstants.hpp"
#include "Editor/Database/MappingEditor.hpp"
#include "Editor/Database/ProjectTexts.hpp"
#include "Editor/Database/RecordEditor.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Database/RecordPickers.hpp"
#include "Editor/Database/SystemRecords.hpp"
#include "Editor/Database/TemplateEditor.hpp"
#include "Editor/Database/TroopEditor.hpp"
#include "Editor/Graphics/AnimationPreview.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <cstddef>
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
#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <memory>

namespace editor {
namespace {
constexpr int ANIMATIONS_CATEGORY = 9;
constexpr int COMMON_EVENTS_CATEGORY = 11;

using Json = nlohmann::ordered_json;

struct SystemImages {
  const char* first;
  const char* second;
  const char* firstDirectory;
  const char* secondDirectory;
};

const SystemImages* systemImages(const DatabasePages& pages, std::string_view selected) {
  if (pages.category() != 12 || !selected.starts_with('/')) {
    return nullptr;
  }

  selected.remove_prefix(1);
  static constexpr SystemImages pairs[]{
      {"title1Name", "title2Name", "titles1", "titles2"},
      {"battleback1Name", "battleback2Name", "battlebacks1", "battlebacks2"},
  };

  const auto& system = pages.document();
  for (const auto& pair : pairs) {
    if (selected != pair.first && selected != pair.second) {
      continue;
    }

    if (system.contains(pair.first) && system[pair.first].is_string() && system.contains(pair.second) && system[pair.second].is_string()) {
      return &pair;
    }
  }

  return nullptr;
}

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
    return glacier::trFormat("{} entries", value.size());
  }

  return value.dump();
}

std::string folded(std::string text) {
  for (auto& ch : text) {
    ch = char(std::tolower(static_cast<unsigned char>(ch)));
  }

  return text;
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
      refresh();
    }
  });

  m_effects = emplaceChild<EffectList>(std::move(choices));
  m_effects->setVisible(false);
  m_effects->changed.connect([this](Json entries) {
    if (!m_effectKey.empty() && m_record >= 0 && m_record < int(m_rows.size())) {
      commit(m_rows[m_record] / m_effectKey, std::move(entries));
    }
  });

  m_timeline = emplaceChild<AnimationTimeline>();
  m_timeline->setObjectName("animationTimeline");
  m_timeline->setVisible(false);
  m_preview = emplaceChild<AnimationPreview>(*m_timeline);
  m_preview->setObjectName("animationPreview");
  m_preview->setVisible(false);

  m_timeline->detailsToggled.connect([this] {
    setGeometry(geometry());
  });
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

  m_timeline->trackChanged.connect([this](const std::string& key, Json entries) {
    if (!m_timeline->isVisible() || m_pages.category() != ANIMATIONS_CATEGORY || m_record < 0 || m_record >= std::ssize(m_rows)) {
      return;
    }

    const auto path = m_rows[m_record] / key;
    commit(path, std::move(entries));
  });

  visibilityChanged.connect([this](bool visible) {
    if (!visible) {
      showTimeline(nullptr);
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
      showRecord(row);
    }
  });

  m_fields->selectionChanged.connect([this](int row) {
    if (!m_updating) {
      showValue(row);
    }
  });

  m_fields->expansionChanged.connect([this](int row, bool expanded) {
    if (m_updating || row < 0 || row >= int(m_paths.size())) {
      return;
    }

    const auto key = m_paths[row].to_string();
    if (key.starts_with("/#")) {
      auto title = m_fields->rowLabel(row);
      if (expanded) {
        m_collapsed.erase(std::string(title));
      } else {
        m_collapsed.insert(std::string(title));
      }
    } else if (expanded) {
      m_expanded.insert(key);
    } else {
      m_expanded.erase(key);
    }

    showFields(key);
  });

  m_apply->clicked.connect([this] {
    apply();
  });

  m_clear->clicked.connect([this] {
    m_value->setText("");
    m_value->setFocused(true);
  });

  m_add->clicked.connect([this] {
    if (const auto* pair = systemImages(m_pages, m_selected)) {
      const auto& system = m_pages.document();
      imagePairRequested.emit(pair->firstDirectory, pair->secondDirectory, system[pair->first].get<std::string>(), system[pair->second].get<std::string>());
      return;
    }

    changeArray(true);
  });

  m_remove->clicked.connect([this] {
    changeArray(false);
  });

  m_records->dummyRowActivated.connect([this] {
    const auto& data = m_pages.document();
    if (m_pages.category() == 19) {
      std::string key(m_value->text());
      if (key.empty() || data.contains(key)) {
        m_status->setText(glacier::tr("Enter a new, unique key."));
        return;
      }

      m_selected = (Path{} / key).to_string();
      commit(Path(m_selected), "");
    } else if (m_pages.category() == 18) {
      if (!data.contains("docs") || data["docs"].empty()) {
        return;
      }

      auto entry = data["docs"][0];
      entry["names"].push_back(glacier::tr("New topic"));
      entry["texts"].push_back("");
      m_expanded.insert("/docs");
      m_expanded.insert("/docs/0");
      m_expanded.insert("/docs/0/names");
      commit(Path("/docs/0"), std::move(entry));
    } else if (m_pages.category() == 16) {
      const auto& records = data["templates"];
      Json next = {{"id", int(records.size() + 1)}, {"name", glacier::tr("New template")}, {"type", 0}, {"note", ""}, {"commands", ""}, {"parameters", Json::array()}};
      m_expanded.insert("/templates");
      commit(Path("/templates/-"), std::move(next));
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
  m_selected.clear();
  m_expanded.clear();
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
    showEffects(nullptr);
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
  m_query = folded(std::string(text));
  m_byName = byName;
  if (isVisible()) {
    refresh();
  }
}

void DatabasePageEditor::choosePanel() {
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
  const bool system = page >= 12 && page <= 14;
  const bool texts = page == 18 || page == 19;
  const bool record = page == 2 || page == 4 || page == 5 || page == 6 || page == 8 || page == COMMON_EVENTS_CATEGORY;
  m_advanced->setVisible(page == ANIMATIONS_CATEGORY || page == 17 || page == 16 || record || page == 7 || page == 1 || system || page == 15 || texts);
  if (!m_advanced->isChecked()) {
    if (page == ANIMATIONS_CATEGORY && m_pages.document().is_array()) {
      if (m_animations == nullptr) {
        m_animations = emplaceChild<AnimationEditor>(m_pages);
        m_animations->previewChanged.connect([this] {
          if (m_panel == m_animations && m_pages.category() == ANIMATIONS_CATEGORY && m_record >= 0 && m_record < std::ssize(m_rows)) {
            showTimeline(&m_pages.document().at(m_rows.at(m_record)));
          }
        });
      }

      if (m_animations->ready()) {
        usePanel(m_animations);
      }
    }

    if (page == 15) {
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

    if (page == 1) {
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
        m_recordsPanel->commandRequested.connect([this](std::string path, int row) {
          editCommand(std::move(path), row);
        });
      }

      usePanel(m_recordsPanel);
    }

    if (page == 17) {
      if (!m_mappings) {
        m_mappings = emplaceChild<MappingEditor>(m_pages);
        m_mappings->fileChanged.connect([this] {
          m_heading->setText(m_pages.file().filename().string());
        });
      }

      usePanel(m_mappings);
    }

    if (page == 16) {
      if (!m_templates) {
        m_templates = emplaceChild<TemplateEditor>(m_pages);
        m_templates->commandRequested.connect([this](std::string path, int row) {
          editCommand(std::move(path), row);
        });
      }

      usePanel(m_templates);
    }

    if (page == 7) {
      if (!m_troops) {
        m_troops = emplaceChild<TroopEditor>(m_pages, m_actorNames);
        m_troops->imagePairRequested.connect([this](std::string a, std::string b, std::string first, std::string second) {
          imagePairRequested.emit(a, b, first, second);
        });

        m_troops->commandRequested.connect([this](std::string path, int row) {
          editCommand(std::move(path), row);
        });

        m_troops->battleTestRequested.connect([this](int id) {
          battleTestRequested.emit(id);
        });
      }

      usePanel(m_troops);
    }

    if (system) {
      if (!m_system) {
        m_system = emplaceChild<SystemRecords>(m_pages);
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

  showEffects(nullptr);
  if (page != ANIMATIONS_CATEGORY) {
    showTimeline(nullptr);
  }

  setGeometry(geometry());
}

bool DatabasePageEditor::setMaximum(int count) {
  if (!m_ready || !m_open || !commitProperty() || !m_pages.setMaximum(count, m_mz)) {
    return false;
  }

  const int previous = m_record;
  refreshChoices();
  refresh();
  if (previous >= std::ssize(m_rows) && !m_rows.empty()) {
    const int last = static_cast<int>(m_rows.size()) - 1;
    m_records->setSelectedRow(last);
    m_records->scrollToRow(last);
    showRecord(last);
  }

  return true;
}

void DatabasePageEditor::refresh() {
  if (!m_ready || !m_open || m_pages.category() < 0) {
    return;
  }

  const auto& data = m_pages.document();
  const auto old = m_record >= 0 && m_record < int(m_rows.size()) ? m_rows[m_record] : Path{};
  m_updating = true;
  m_records->clearRows();
  m_fields->clear();
  m_rows.clear();
  choosePanel();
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
  m_column->setTitle(type >= 0 && type < std::ssize(titles) ? glacier::tr(*(titles.begin() + type)) : glacier::tr("Records"));

  const bool create = type == 16 || type == 18 || type == 19;
  m_records->setDummyRow(create ? glacier::TableView::DummyRowMode::Click : glacier::TableView::DummyRowMode::Disabled, type == 16   ? glacier::tr("+ New template")
                                                                                                                        : type == 18 ? glacier::tr("+ New topic")
                                                                                                                                     : glacier::tr("+ Add translation key"));
  m_fields->setHeaders({glacier::tr("Property"), glacier::tr("Value")});
  const auto add = [&](Path path, std::string label) {
    if (!m_query.empty() && folded(label).find(m_query) == std::string::npos && (m_byName || folded(data[path].dump()).find(m_query) == std::string::npos)) {
      return;
    }

    m_rows.push_back(path);
    m_records->addRow({std::move(label)});
  };

  if (data.is_array()) {
    for (size_t i = 0; i < data.size(); ++i) {
      const auto& obj = data[i];
      if (!obj.is_object()) {
        continue;
      }

      auto name = obj.contains("name") && obj["name"].is_string() ? obj["name"].get<std::string>() : std::string{};
      add(Path{} / i, std::format("{:04}  {}", i, name));
    }
  } else if (data.is_object()) {
    const auto category = m_pages.category();
    const auto path = category == 14 && data.contains("terms") ? Path("/terms") : Path{};
    add(path, glacier::tr("All settings"));
    for (const auto& section : databaseSections(category, m_mz, false)) {
      for (const auto& key : section.keys) {
        if (data[path].contains(key)) {
          add(path / key, caption(key));
        }
      }
    }
  }

  const auto found = std::ranges::find(m_rows, old);
  const int row = m_rows.empty() ? -1 : found == m_rows.end() ? 0 : int(found - m_rows.begin());
  m_records->setSelectedRow(row);
  m_updating = false;
  showRecord(row);
}

bool DatabasePageEditor::selectReference(int id, int entry) {
  if (!m_ready || !m_open || !m_pages.hasReference(m_pages.category(), id, entry)) {
    return false;
  }

  const bool common = m_pages.category() == COMMON_EVENTS_CATEGORY;
  const auto slot = static_cast<std::size_t>(id);
  // Filtering and null slots make a file ID different from its visible row.
  const auto found = std::ranges::find(m_rows, Path{} / slot);
  if (found == m_rows.end()) {
    return false;
  }

  const int row = static_cast<int>(found - m_rows.begin());
  if (entry >= 0) {
    m_advanced->setChecked(false);
  }

  m_records->setSelectedRow(row);
  m_records->scrollToRow(row);
  if (common) {
    return entry < 0 || (m_recordsPanel != nullptr && m_panel == m_recordsPanel && m_recordsPanel->selectStep(entry));
  }

  auto* effects = activeEffects();
  return effects != nullptr && effects->selectEntry(entry);
}

void DatabasePageEditor::showRecord(int row) {
  m_record = row;
  if (m_panel) {
    const bool valid = row >= 0 && row < int(m_rows.size());
    m_name = valid ? m_records->cellText(row, 0) : std::string{};
    m_heading->setText(valid ? m_name : glacier::tr("No matching records"));
    m_showPanel(valid ? m_rows[row].to_string() : std::string{});
    if (m_panel == m_animations) {
      showTimeline(valid ? &m_pages.document().at(m_rows.at(row)) : nullptr);
    }

    return;
  }

  if (row < 0 || row >= int(m_rows.size())) {
    m_name.clear();
    showTimeline(nullptr);
    showEffects(nullptr);
    m_heading->setText(glacier::tr("No matching records"));
    m_fields->clear();
    showValue(-1);
    return;
  }

  const auto& obj = m_pages.document()[m_rows[row]];
  m_name = m_records->cellText(row, 0);
  showEffects(&obj);
  showTimeline(m_pages.category() == ANIMATIONS_CATEGORY ? &obj : nullptr);
  auto title = m_name;
  if (m_pages.category() == ANIMATIONS_CATEGORY) {
    title += animationType(obj) == AnimationType::Cells ? glacier::tr("   ·   MV cell animation") : glacier::tr("   ·   MZ particle effect");
  }

  m_heading->setText(title);
  showFields(m_selected);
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

void DatabasePageEditor::editCommand(std::string path, int row) {
  const bool encoded = m_panel && m_panel == m_templates;
  if (!m_panel || row < 0 || (!encoded && (m_record < 0 || m_record >= int(m_rows.size()) || !path.starts_with(m_rows[m_record].to_string() + "/")))) {
    return;
  }

  const auto& data = m_pages.document();
  const auto key = Path(path);
  if (!encoded && !data.contains(key)) {
    return;
  }

  auto list = encoded ? m_templates->commands(path) : data[key];
  if (!list.is_array() || size_t(row) >= list.size()) {
    return;
  }

  EventCommandEditor model(list);
  if (!list[row].is_object() || !list[row].contains("code") || !list[row]["code"].is_number_integer()) {
    return;
  }

  const bool insert = list[row]["code"] == 0;
  if (!insert && model.generated(row)) {
    return;
  }

  const auto command = insert ? Json::object() : model.merged(row);
  const bool hasElse = !insert && model.elseRow(row) >= 0;
  m_command = std::make_unique<EventCommandDialog>();
  m_command->setMZ(m_mz);
  m_command->accepted.connect([this, key, path, row, insert, encoded, original = std::move(list), file = m_pages.file()] {
    const auto& current = m_pages.document();
    if (!m_open || file != m_pages.file() || (encoded ? m_panel != m_templates || m_templates->commands(path) != original : !current.contains(key) || current[key] != original)) {
      return;
    }

    auto next = original;
    EventCommandEditor editor(next);
    const auto& command = m_command->command();
    const int index = insert ? editor.insert(row, command) : editor.replace(row, command);
    if (index < 0) {
      return;
    }

    if (command.is_object() && next[index].contains("code") && next[index]["code"] == 111) {
      editor.setElseBranch(index, m_command->wantsElseBranch());
    }

    if (encoded) {
      if (m_templates->update(path, next)) {
        m_templates->refresh();
      }
    } else if (m_pages.set(path, std::move(next))) {
      showRecord(m_record);
    }
  });

  m_command->open(command, hasElse);
}

void DatabasePageEditor::setGroupedObjects(bool grouped) {
  m_groupedObjects = grouped;
  if (m_pickers) {
    m_pickers->setGroupedObjects(grouped);
  }
}

bool DatabasePageEditor::editingEffects() const {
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
  if (m_animations != nullptr && m_panel == m_animations && m_animations->editingOverlay()) {
    m_animations->renderOverlay(renderer, theme);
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
  if (m_animations != nullptr && m_panel == m_animations && m_animations->editingOverlay()) {
    const auto& metrics = renderer.window().displayMetrics();
    return m_animations->handle(event, {.x = 0, .y = 0, .width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()});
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

void DatabasePageEditor::showEffects(const Json* record) {
  m_effectKey.clear();
  if (record && m_pages.category() >= 1 && m_pages.category() <= 8) {
    const auto key = m_pages.category() == 2 ? "effects" : "traits";
    if (record->contains(key) && (*record)[key].is_array()) {
      m_effectKey = key;
      m_effects->setProject(m_pages.file().parent_path());
      m_effects->setEntries(m_effectKey == "traits", (*record)[key]);
    }
  }

  if (m_effects->isVisible() != !m_effectKey.empty()) {
    m_effects->setVisible(!m_effectKey.empty());
    setGeometry(geometry());
  }
}

bool DatabasePageEditor::editingProperty() const {
  return m_timeline != nullptr && m_timeline->isVisible() && m_timeline->editingProperty();
}

bool DatabasePageEditor::commitProperty() {
  return !editingProperty() || m_timeline->commitProperty();
}

bool DatabasePageEditor::playingSounds() const {
  return m_preview != nullptr && m_preview->playingSounds();
}

void DatabasePageEditor::showTimeline(const Json* record) {
  const bool visible = record != nullptr && (!record->contains("frames") || record->at("frames").is_array());
  if (visible) {
    const auto slot = m_rows.at(static_cast<std::size_t>(m_record));
    m_timeline->setRecordWriter([this, file = m_pages.file(), slot](const Json& snapshot, Json value) {
      if (!m_open || !m_timeline->isVisible() || m_pages.category() != ANIMATIONS_CATEGORY || m_pages.file() != file || m_record < 0 || m_record >= std::ssize(m_rows) ||
          m_rows.at(static_cast<std::size_t>(m_record)) != slot || !m_pages.document().contains(slot) || m_pages.document().at(slot) != snapshot) {
        return false;
      }

      // Inserting a cell frame can shift several timings. Commit one history entry.
      if (!m_pages.set(slot.to_string(), std::move(value))) {
        m_status->setText(m_pages.error());
        return false;
      }

      showRecord(m_record);
      return true;
    });

    m_timeline->setPropertyWriter([this, file = m_pages.file(), slot](const Json& snapshot, const std::string& relative, Json value) {
      if (!m_open || !m_timeline->isVisible() || m_pages.category() != ANIMATIONS_CATEGORY || m_pages.file() != file || m_record < 0 || m_record >= std::ssize(m_rows) ||
          m_rows.at(static_cast<std::size_t>(m_record)) != slot || !m_pages.document().contains(slot)) {
        return false;
      }

      // A stale cell or timing must never edit a different entry at the same
      // index. General name edits outside the timeline can proceed independently.
      const auto& current = m_pages.document().at(slot);
      const Path field(relative);
      const auto component = relative.substr(1, relative.find('/', 1) - 1);
      const bool changedFrames = current.contains("frames") != snapshot.contains("frames") ||
                                 (snapshot.contains("frames") && (!current.at("frames").is_array() || current.at("frames").size() != snapshot.at("frames").size()));
      if (changedFrames || !current.contains(field) || !snapshot.contains(field) || current.at(component) != snapshot.at(component) || current.contains("id") != snapshot.contains("id") ||
          (current.contains("id") && current.at("id") != snapshot.at("id"))) {
        showRecord(m_record);
        return false;
      }

      if (relative.ends_with("/se/name") && (!value.is_string() || (!value.get_ref<const std::string&>().empty() && !ResourceManager::validSoundName(value.get_ref<const std::string&>())))) {
        return false;
      }

      if (!m_pages.set((slot / field).to_string(), std::move(value))) {
        m_status->setText(m_pages.error());
        return false;
      }

      showRecord(m_record);
      return true;
    });

    m_timeline->setRecord(*record, slot.to_string());

    m_preview->setRecord(m_pages.file().parent_path().parent_path(), *record);
  } else {
    m_timeline->setRecordWriter({});
    m_timeline->setPropertyWriter({});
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
  if (!m_timeline->isVisible() || m_record < 0 || m_record >= int(m_rows.size())) {
    return;
  }

  const auto path = m_rows[m_record] / track;
  const auto key = path / index;
  if (!m_pages.document().contains(key)) {
    return;
  }

  for (const auto& section : databaseSections(9, m_mz, track == "timings")) {
    if (std::ranges::contains(section.keys, track)) {
      m_collapsed.erase(section.title);
    }
  }

  m_expanded.insert(path.to_string());
  m_expanded.insert(key.to_string());
  showFields((key / "frame").to_string());
}

void DatabasePageEditor::append(glacier::TreeNode& node, const Path& path, const Json& value) {
  m_paths.push_back(path);
  node.columns = {display(value)};
  if (!value.is_structured() || value.empty()) {
    return;
  }

  node.expanded = m_expanded.contains(path.to_string());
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

void DatabasePageEditor::showFields(std::string selected) {
  if (m_record < 0 || m_record >= int(m_rows.size())) {
    return;
  }

  m_updating = true;
  m_fields->clear();
  m_paths.clear();
  const auto& root = m_pages.document();
  const auto& path = m_rows[m_record];
  const auto& obj = root[path];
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
    if (!m_effectKey.empty()) {
      used.insert(m_effectKey);
    }

    const auto sections = databaseSections(category, m_mz, category == ANIMATIONS_CATEGORY && animationType(obj) == AnimationType::Cells);
    for (const auto& section : sections) {
      auto group = Path{} / ("#" + section.title);
      glacier::TreeNode* parent = nullptr;
      for (const auto& key : section.keys) {
        if (!obj.contains(key) || !used.insert(key).second) {
          continue;
        }

        if (!parent) {
          parent = &m_fields->addRootItem(section.title);
          parent->columns = {""};
          m_paths.push_back(group);
          parent->expanded = !m_collapsed.contains(section.title);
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

    if (category != 13 && (category != 17 || m_pages.file().filename() != rpgm::files::SYSTEM)) {
      if (category == 12) {
        used.insert({"terms", "elements", "skillTypes", "weaponTypes", "armorTypes", "equipTypes", "switches", "variables"});
      }

      for (const auto& [key, value] : obj.items()) {
        if (!used.contains(key)) {
          append(m_fields->addRootItem(caption(key)), path / key, value);
        }
      }
    }
  }

  const auto found = std::ranges::find(m_paths, Path(selected));
  int index = found == m_paths.end() ? -1 : int(found - m_paths.begin());
  if (index < 0) {
    for (size_t i = 0; i < m_paths.size(); ++i) {
      if (root.contains(m_paths[i])) {
        index = int(i);
        break;
      }
    }
  }

  m_fields->setSelectedRow(index);
  m_updating = false;
  showValue(index);
}

void DatabasePageEditor::showValue(int row) {
  const auto& doc = m_pages.document();
  const auto* path = row >= 0 && row < int(m_paths.size()) ? &m_paths[row] : nullptr;
  const Json* v = path && doc.contains(*path) ? &doc[*path] : nullptr;
  m_selected = path ? path->to_string() : "";
  const bool editable = v && (v->is_string() || v->is_number());
  const bool locale = m_pages.category() == 19;
  m_value->setText(editable ? display(*v) : "");
  m_value->setEnabled(editable || locale);
  m_value->setPlaceholderText(locale ? glacier::tr("New key or translation") : "");
  m_clear->setEnabled(editable || locale);
  m_apply->setEnabled(editable || (v && v->is_boolean()));
  m_apply->setText(v && v->is_boolean() ? glacier::tr("Toggle") : glacier::tr("Apply"));
  const bool member = v && !path->empty() && !path->parent_pointer().empty() && doc[path->parent_pointer()].is_array();
  const bool canAppend = v && v->is_array() && m_pages.category() == 15 && path->to_string().find('/', 1) == std::string::npos;
  const bool images = systemImages(m_pages, m_selected) != nullptr;
  m_add->setText(images ? glacier::tr("Images…") : canAppend ? glacier::tr("Add constant") : glacier::tr("Duplicate"));
  const bool variableLength = member && !path->parent_pointer().empty() &&
                              (path->parent_pointer().back() == "traits" || path->parent_pointer().back() == "effects" || path->parent_pointer().back() == "learnings" ||
                               path->parent_pointer().back() == "members" || path->parent_pointer().back() == "actions");
  m_add->setEnabled(images || variableLength || canAppend);
  m_remove->setEnabled(variableLength);
  m_status->setText(v ? caption(v->type_name()) : "");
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

  const auto* pair = systemImages(m_pages, m_selected);
  if (!pair) {
    return;
  }

  // Both layers belong to a single undo step, even when both names change.
  auto system = m_pages.document();
  system[pair->first] = first;
  system[pair->second] = second;
  commit(Path{}, std::move(system));
}

void DatabasePageEditor::commit(const Path& path, Json value) {
  if (!m_pages.set(path.to_string(), std::move(value))) {
    m_status->setText(m_pages.error());
    return;
  }

  refreshChoices();
  refresh();
}

void DatabasePageEditor::apply() {
  if (!m_apply->isEnabled() || m_selected.empty()) {
    return;
  }

  const Path path(m_selected);
  const auto& doc = m_pages.document();
  if (!doc.contains(path)) {
    return;
  }

  const auto& old = doc[path];
  if (old.is_boolean()) {
    return commit(path, !old.get<bool>());
  }

  if (old.is_string()) {
    return commit(path, std::string(m_value->text()));
  }

  const auto number = Json::parse(m_value->text(), nullptr, false);
  if (!number.is_number() || (old.is_number_integer() && !number.is_number_integer())) {
    m_status->setText(glacier::tr("Enter a valid number."));
    return;
  }

  commit(path, number);
}

void DatabasePageEditor::changeArray(bool add) {
  if (m_selected.empty() || !(add ? m_add : m_remove)->isEnabled()) {
    return;
  }

  const Path path(m_selected);
  if (m_pages.category() == 15 && add) {
    m_expanded.insert(m_selected);
    commit(path / "-", Json::array({0, glacier::tr("New constant")}));
    return;
  }

  const auto parent = path.parent_pointer();
  auto list = m_pages.document()[parent];
  size_t slot = 0;
  const auto& key = path.back();
  if (std::from_chars(key.data(), key.data() + key.size(), slot).ec != std::errc{} || slot >= list.size()) {
    return;
  }

  if (add) {
    const auto value = list[slot];
    list.insert(list.begin() + slot + 1, value);
  } else {
    list.erase(list.begin() + slot);
  }

  commit(parent, std::move(list));
}

bool DatabasePageEditor::handle(const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
  using enum glacier::render::InputEventType;
  if (!m_ready || !isVisible()) {
    return false;
  }

  if (m_animations != nullptr && m_panel == m_animations && m_animations->editingOverlay()) {
    return m_animations->handle(event, geometry());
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

  if (m_advanced->isVisible()) {
    auto point = glacier::Vec2{event.x, event.y};
    if (event.type == MouseMove) {
      m_advanced->setHovered(m_advanced->geometry().contains(point));
    }

    if (event.type == MouseDown && event.button == 1 && m_advanced->geometry().contains(point)) {
      m_advanced->click();
      return true;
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
    if (row >= 0 && row < int(m_rows.size())) {
      m_records->setSelectedRow(row);
      m_records->scrollToRow(row);
    }

    return true;
  }

  if (m_panel) {
    auto handled = m_input(event, m_panel->geometry());
    if (handled && m_record >= 0 && m_record < int(m_rows.size())) {
      const auto& path = m_rows[m_record];
      const auto& row = m_pages.document()[path];
      if (row.contains("name") && row["name"].is_string()) {
        const auto label = std::format("{:04}  {}", row.contains("id") && row["id"].is_number_integer() ? row["id"].get<int>() : m_record + 1, row["name"].get_ref<const std::string&>());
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

  if (m_fields->handleEvent(event)) {
    return true;
  }

  for (auto* button : {m_apply, m_clear, m_add, m_remove}) {
    if (event.type == MouseMove) {
      button->setHovered(button->geometry().contains(cursor));
    }

    if (event.type == MouseDown && event.button == 1 && button->isEnabled() && button->geometry().contains(cursor)) {
      button->click();
      return true;
    }
  }

  return false;
}
} // namespace editor
