#include "Editor/Map/ReferenceSearchDialog.hpp"
#include "Database/CommandParser.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Database/MapInfo.hpp"
#include "Database/ReferenceSearch.hpp"
#include "Database/SearchResult.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/ReferenceSearchDialog.ui.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <format>
#include <iterator>
#include <limits>
#include <SDL3/SDL_stdinc.h>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
namespace generated = glacier::generated;
namespace render = glacier::render;
using glacier::Alignment;
using glacier::Color;
using glacier::Dialog;
using glacier::DialogCode;
using glacier::FocusChain;
using glacier::JsonLayout;
using glacier::Rect;
using glacier::SizePolicy;
using glacier::Theme;
using glacier::tr;
using glacier::translations;
using glacier::trFormat;
using glacier::Vec2;
using glacier::Widget;

namespace {
struct Target {
  const char* name{};
  SearchType type{};
  bool text{};
};

constexpr std::array TARGETS = {
    Target{.name = trNoop("Switch"), .type = SearchType::Switch},
    Target{.name = trNoop("Variable"), .type = SearchType::Variable},
    Target{.name = trNoop("Event name"), .type = SearchType::EventName, .text = true},
    Target{.name = trNoop("Map"), .type = SearchType::Map},
    Target{.name = trNoop("Event on this map"), .type = SearchType::Event},
    Target{.name = trNoop("Text"), .type = SearchType::Text, .text = true},
    Target{.name = trNoop("Script"), .type = SearchType::Script, .text = true},
    Target{.name = trNoop("Audio file"), .type = SearchType::Audio, .text = true},
    Target{.name = trNoop("Common event"), .type = SearchType::CommonEvent},
    Target{.name = trNoop("Actor"), .type = SearchType::Actor},
    Target{.name = trNoop("Class"), .type = SearchType::Class},
    Target{.name = trNoop("Skill"), .type = SearchType::Skill},
    Target{.name = trNoop("Item"), .type = SearchType::Items},
    Target{.name = trNoop("Weapon"), .type = SearchType::Weapons},
    Target{.name = trNoop("Armor"), .type = SearchType::Armors},
    Target{.name = trNoop("Equipment ID"), .type = SearchType::Equipment},
    Target{.name = trNoop("Enemy"), .type = SearchType::Enemy},
    Target{.name = trNoop("State"), .type = SearchType::State},
    Target{.name = trNoop("Animation"), .type = SearchType::Animation},
    Target{.name = trNoop("Picture ID"), .type = SearchType::PictureId},
    Target{.name = trNoop("Range containing ID"), .type = SearchType::Range},
    Target{.name = trNoop("Switch OFF condition"), .type = SearchType::ConditionSwitchOFF},
};

int targetIndex(SearchType type) {
  int index = 0;
  for (const auto& target : TARGETS) {
    if (target.type == type) {
      return index;
    }

    ++index;
  }

  return -1;
}

const MapInfo* currentMap(const Database& db) {
  if (db.mapInfos) {
    const auto* current = db.mapInfos->currentMap();
    for (const auto& info : db.mapInfos->mapInfos()) {
      if (info && &*info == current && info->id() > 0 && info->mapLoaded()) {
        return &*info;
      }
    }
  }

  return nullptr;
}

ObjectPicker::Objects catalogue(const Database& db, SearchType type) {
  ObjectPicker::Objects names;
  const auto add = [&](const auto& record) {
    if (record.id() > 0) {
      names.try_emplace(record.id(), record.name());
    }
  };

  const auto records = [&](const auto& rows) {
    for (const auto& row : rows) {
      if (row.isValid()) {
        add(row);
      }
    }
  };

  switch (type) {
  case SearchType::Switch:
  case SearchType::ConditionSwitchOFF:
  case SearchType::Variable:
    if (db.system) {
      const auto& rows = type == SearchType::Variable ? db.system->variables() : db.system->switches();
      for (size_t i = 1; i < rows.size(); ++i) {
        names.emplace(static_cast<int>(i), rows.at(i));
      }
    }

    break;
  case SearchType::Map:
    if (db.mapInfos) {
      for (const auto& info : db.mapInfos->mapInfos()) {
        if (info) {
          add(*info);
        }
      }
    }

    break;
  case SearchType::Event:
    if (const auto* info = currentMap(db)) {
      for (const auto& event : info->map()->events()) {
        if (event) {
          add(*event);
        }
      }
    }

    break;
  case SearchType::CommonEvent:
    if (db.commonEvents) {
      for (const auto& event : db.commonEvents->events()) {
        if (event) {
          add(*event);
        }
      }
    }

    break;
  case SearchType::Actor:
    if (db.actors) {
      records(db.actors->actorList());
    }

    break;
  case SearchType::Class:
    if (db.classes) {
      records(db.classes->classes());
    }

    break;
  case SearchType::Skill:
    if (db.skills) {
      records(db.skills->skills());
    }

    break;
  case SearchType::Items:
    if (db.items) {
      records(db.items->items());
    }

    break;
  case SearchType::Weapons:
    if (db.weapons) {
      records(db.weapons->weapons());
    }

    break;
  case SearchType::Armors:
    if (db.armors) {
      records(db.armors->armors());
    }

    break;
  case SearchType::Enemy:
    if (db.enemies) {
      records(db.enemies->enemies());
    }

    break;
  case SearchType::State:
    if (db.states) {
      records(db.states->states());
    }

    break;
  case SearchType::Animation:
    if (db.animations) {
      records(db.animations->animations());
    }

    break;
  default:
    break;
  }

  return names;
}
} // namespace

ReferenceSearchDialog::ReferenceSearchDialog()
: Dialog(tr("Event Searcher"))
, m_form(emplaceChild<JsonLayout>()) {
  setOpen(false);

  m_form->factory().registerType<EllipsisButton>("EllipsisButton", "Input", "PushButton");
  FormBindings form(*m_form, "ReferenceSearchDialog");
  if (!form.load<generated::REFERENCE_SEARCH_DIALOG>()) {
    return;
  }

  form.bind(m_searchLabel, "searchLabel");
  form.bind(m_resultsLabel, "resultsLabel");
  form.bind(m_type, "type");
  form.bind(m_id, "targetId");
  form.bind(m_object, "object");
  form.bind(m_query, "query");
  form.bind(m_search, "search");
  form.bind(m_scope, "scope");
  form.bind(m_kind, "kind");
  form.bind(m_filter, "filter");
  form.bind(m_clear, "clear");
  form.bind(m_results, "results");
  form.bind(m_status, "status");
  form.bind(m_previous, "previous");
  form.bind(m_next, "next");
  form.bind(m_buttonRow, "footer");
  form.bind(m_buttons.at(0), "open");
  form.bind(m_buttons.at(1), "close");
  if (!form.valid()) {
    return;
  }

  m_ready = true;
  m_id->setRange(1, std::numeric_limits<int>::max());
  m_object->setSizePolicy(SizePolicy::Expanding, SizePolicy::Fixed);
  m_results->setColumnsResizable(true);
  translate();
  m_results->setColumnWidth(0, 98);
  m_results->setColumnWidth(3, 54);
  m_results->setColumnWidth(4, 54);
  m_results->setColumnWidth(5, 84);
  for (const int column : {3, 4, 5}) {
    m_results->setColumnAlignment(column, Alignment::Trailing);
  }

  m_type->currentIndexChanged.connect([this](int index) {
    if (!m_loading && index >= 0 && std::cmp_less(index, std::size(TARGETS))) {
      m_target = TARGETS.at(static_cast<std::size_t>(index)).type;
      updateTarget();
    }
  });

  m_id->valueChanged.connect([this](int) {
    if (!m_loading) {
      updateCaption();
      resetResults();
    }
  });

  m_query->textChanged.connect([this](std::string_view) {
    if (!m_loading) {
      resetResults();
    }
  });

  m_object->clicked.connect([this] {
    if (m_database && m_database == Database::instance()) {
      refreshNames();
      updateCaption();
      if (!m_names.empty()) {
        clearPointer();
        m_picker.open(std::string(m_type->currentText()), m_names, m_id->value(), m_grouped);
      }
    }
  });

  m_picker.accepted.connect([this] {
    if (!m_database || m_database != Database::instance()) {
      return;
    }

    refreshNames();
    if (m_names.contains(m_picker.selectedId())) {
      m_id->setValue(m_picker.selectedId());
    }

    updateCaption();
  });

  m_search->clicked.connect([this] {
    run();
  });
  m_kind->currentIndexChanged.connect([this](int) {
    if (!m_loading) {
      filter();
    }
  });

  m_filter->textChanged.connect([this](std::string_view) {
    if (!m_loading) {
      filter();
    }
  });

  m_clear->clicked.connect([this] {
    m_loading = true;
    m_kind->setCurrentIndex(0);
    m_filter->setText({});
    m_loading = false;
    filter();
    focus(m_filter);
  });

  m_results->rowSelected.connect([this](int row) {
    m_buttons.at(0)->setEnabled(row >= 0);
  });
  m_previous->clicked.connect([this] {
    step(-1);
  });
  m_next->clicked.connect([this] {
    step(1);
  });
  m_buttons.at(0)->clicked.connect([this] {
    activate();
  });
  m_buttons.at(1)->clicked.connect([this] {
    close();
  });
  finished.connect([this](DialogCode) {
    m_picker.setOpen(false);
    m_type->hidePopup();
    m_kind->hidePopup();
    m_database = nullptr;
    m_searching = false;
    m_data.reset();
    if (m_source) {
      m_source->clear();
    }

    m_names.clear();
    m_entries.clear();
    m_visible.clear();
    m_results->clearRows();
    m_searched = false;
  });

  m_translation = translations().changed.connectScoped([this] {
    translate();
  });
}

void ReferenceSearchDialog::translate() {
  m_loading = true;
  setTitle(tr("Event Searcher"));
  std::vector<std::string> labels;
  labels.reserve(TARGETS.size());

  for (const auto& target : TARGETS) {
    labels.push_back(tr(target.name));
  }

  m_type->setItems(std::move(labels));
  m_type->setCurrentIndex(targetIndex(m_target));
  const int kind = m_kind->currentIndex();
  m_kind->setItems({tr("All types"), tr("Event"), tr("Command"), tr("Common"), tr("Effect"), tr("Trait")});
  m_kind->setCurrentIndex(kind);
  m_kind->setToolTip(tr("Filter by reference type"));
  m_id->setToolTip(tr("Enter a numeric ID"));
  m_query->setPlaceholderText(tr("Enter text to find"));
  m_filter->setToolTip(tr("Filter results (Ctrl+F)"));
  m_previous->setToolTip(tr("Previous result (Shift+F3)"));
  m_next->setToolTip(tr("Next result (F3)"));
  m_results->setHeaders({tr("Type"), tr("Map / source"), tr("Event / record"), tr("Page"), tr("Step"), tr("Position"), tr("Reference")});
  m_loading = false;
  if (isOpen()) {
    if (m_searching) {
      filter();
      updateScope();
    } else if (m_searched) {
      finishSearch();
    } else {
      updateTarget();
    }
  }
}

void ReferenceSearchDialog::focus(Widget* control) {
  for (auto* field : {m_query, m_filter}) {
    if (field != control) {
      field->deselect();
    }
  }

  for (auto* item : FocusChain(*m_form).controls()) {
    item->setFocused(item == control);
  }

  m_replaceId = control == m_id;
}

void ReferenceSearchDialog::open() {
  if (!m_ready) {
    return;
  }

  m_database = Database::instance();
  m_picker.setOpen(false);
  clearPointer();
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_loading = true;
  m_target = SearchType::Switch;
  m_type->setCurrentIndex(targetIndex(m_target));
  m_kind->setCurrentIndex(0);
  m_filter->setText({});
  m_query->setText({});
  m_id->setValue(1);
  m_loading = false;
  setOpen(true);
  updateTarget();
  focus(m_id);
}

void ReferenceSearchDialog::close() {
  if (isOpen()) {
    reject();
  }
}

void ReferenceSearchDialog::updateTarget() {
  const int index = targetIndex(m_target);
  if (index < 0) {
    return;
  }

  const bool text = TARGETS.at(static_cast<std::size_t>(index)).text;
  if (text) {
    m_id->setFocused(false);
    m_object->setFocused(false);
  } else {
    m_query->setFocused(false);
    m_query->deselect();
  }

  m_id->setVisible(!text);
  m_object->setVisible(!text);
  m_query->setVisible(text);
  refreshNames();
  updateCaption();
  resetResults();
}

int ReferenceSearchDialog::currentMapId() const {
  if (m_source) {
    return m_source->currentMap();
  }

  const auto* map = (m_database != nullptr) && m_database == Database::instance() ? currentMap(*m_database) : nullptr;
  return (map != nullptr) ? map->id() : 0;
}

void ReferenceSearchDialog::refreshNames() {
  m_names.clear();
  if ((m_database == nullptr) || m_database != Database::instance()) {
    return;
  }

  m_names = catalogue(*m_database, m_target);
  if (m_source) {
    m_source->addNames(m_target, m_names);
  }
}

void ReferenceSearchDialog::updateCaption() {
  const int id = m_id->value();
  std::string name;
  if (const auto found = m_names.find(id); found != m_names.end()) {
    name = found->second;
  } else if ((m_database != nullptr) && m_database == Database::instance()) {
    if (m_target == SearchType::CommonEvent) {
      name = m_database->commonEventName(id);
    }

    if (m_target == SearchType::Animation) {
      name = m_database->animationName(id);
    }
  }

  m_object->setEnabled(!m_names.empty());
  m_object->setText(Database::nameAndId(name, id));
}

void ReferenceSearchDialog::resetResults() {
  m_searching = false;
  m_data.reset();
  if (m_source) {
    m_source->cancel();
  }

  m_entries.clear();
  m_visible.clear();
  m_searched = false;
  m_loading = true;
  m_kind->setCurrentIndex(0);
  m_filter->setText({});
  m_loading = false;
  filter();
  updateScope();
}

void ReferenceSearchDialog::updateScope() {
  const bool active = (m_database != nullptr) && m_database == Database::instance();
  const int map = active && m_target == SearchType::Event ? currentMapId() : 0;
  m_search->setText(m_searching ? tr("Cancel") : tr("Search"));
  if (!active) {
    m_scope->setText(tr("No project open"));
  } else if (m_searching && m_source && m_target != SearchType::Event) {
    m_scope->setText(trFormat("Searching maps ({} of {})", m_source->completed(), m_source->mapCount()));
  } else if (m_target == SearchType::Event) {
    const auto name = m_source ? m_source->mapName(map) : m_database->mapName(map);
    m_scope->setText((map != 0) ? trFormat("Current map {}", Database::nameAndId(name, map, 3)) : tr("Select a loaded map"));
  } else if (m_source) {
    const int total = m_source->mapCount();
    if (!m_data) {
      m_scope->setText(trFormat("All maps ({})", total));
    } else if (m_source->skipped() != 0) {
      m_scope->setText(trFormat("Searched {} of {} maps", total - m_source->skipped(), total));
    } else {
      m_scope->setText(trFormat("Searched {} maps", total));
    }
  } else {
    int total{};
    int loaded{};
    if (m_database->mapInfos) {
      for (const auto& info : m_database->mapInfos->mapInfos()) {
        if (info && info->id() > 0) {
          ++total;
          loaded += static_cast<int>(info->mapLoaded());
        }
      }
    }

    m_scope->setText(loaded < total ? trFormat("Loaded maps only ({} of {})", loaded, total) : trFormat("Loaded maps ({})", loaded));
  }

  m_search->setEnabled(active && (m_target != SearchType::Event || map > 0) && (!m_query->isVisible() || !m_query->text().empty()));
}

bool ReferenceSearchDialog::search(SearchType type, int id) {
  if (!m_ready) {
    return false;
  }

  if (!isOpen()) {
    open();
  }

  const int index = targetIndex(type);
  if (index < 0 || TARGETS.at(static_cast<std::size_t>(index)).text || id <= 0) {
    resetResults();
    return false;
  }

  m_loading = true;
  m_type->setCurrentIndex(index);
  m_target = type;
  m_id->setValue(id);
  m_loading = false;
  updateTarget();
  return run();
}

bool ReferenceSearchDialog::search(SearchType type, std::string_view text) {
  if (!m_ready) {
    return false;
  }

  if (!isOpen()) {
    open();
  }

  const int index = targetIndex(type);
  if (index < 0 || !TARGETS.at(static_cast<std::size_t>(index)).text) {
    resetResults();
    return false;
  }

  m_loading = true;
  m_type->setCurrentIndex(index);
  m_target = type;
  m_query->setText(std::string(text));
  m_loading = false;
  updateTarget();
  return run();
}

bool ReferenceSearchDialog::run() {
  if (m_searching) {
    cancelSearch();
    return false;
  }

  if ((m_database == nullptr) || m_database != Database::instance() || (m_query->isVisible() && m_query->text().empty())) {
    resetResults();
    return false;
  }

  if (!m_source) {
    return finishSearch();
  }

  if (m_target == SearchType::Event && (currentMapId() == 0)) {
    resetResults();
    return false;
  }

  m_entries.clear();
  m_visible.clear();
  m_searched = false;
  m_searching = true;
  m_data = m_source->begin(m_target);
  filter();
  updateScope();
  if (m_target == SearchType::Event) {
    advanceSearch();
  }

  return m_searching || m_searched;
}

void ReferenceSearchDialog::cancelSearch() {
  if (!m_searching) {
    return;
  }

  resetResults();
  m_status->setText(tr("Search canceled."));
  focus(m_query->isVisible() ? static_cast<Widget*>(m_query) : static_cast<Widget*>(m_id));
}

void ReferenceSearchDialog::advanceSearch() {
  if (!m_searching || !m_source) {
    return;
  }

  if (m_database != Database::instance()) {
    close();
    return;
  }

  switch (m_source->advance()) {
  case ReferenceSearchSource::Progress::Working:
    updateScope();
    break;
  case ReferenceSearchSource::Progress::Complete:
    m_searching = false;
    finishSearch();
    break;
  case ReferenceSearchSource::Progress::Changed:
    resetResults();
    m_status->setText(tr("The project changed. Search again."));
    break;
  }
}

bool ReferenceSearchDialog::finishSearch() {
  if ((m_database == nullptr) || m_database != Database::instance()) {
    resetResults();
    return false;
  }

  if (m_source && m_target == SearchType::CommonEvent) {
    refreshNames();
    updateCaption();
  }

  ReferenceSearch refs(m_data);
  // Event IDs are local to one map. A common event has no fixed calling map.
  const int map = m_target == SearchType::Event ? currentMapId() : 0;
  if (m_target == SearchType::Event) {
    if (map == 0) {
      resetResults();
      return false;
    }

    refs.searchAllListsByTarget(m_id->value(), m_target);
  } else if (m_query->isVisible()) {
    refs.findAllReferences(std::string(m_query->text()), m_target);
  } else {
    refs.findAllReferences(m_id->value(), m_target);
  }

  m_entries.clear();
  m_visible.clear();
  m_entries.reserve(refs.totalSize());
  const auto add = [&](const auto& results, Kind kind) {
    for (const auto& result : results) {
      if (map && result.getMapId() != map) {
        continue;
      }

      auto cells = describe(result, kind, false);
      if (!cells.empty()) {
        m_entries.push_back({result, kind, std::move(cells)});
      }
    }
  };

  add(refs.getEvents(), Kind::Event);
  add(refs.getCommands(), Kind::Command);
  add(refs.getCommons(), Kind::Common);
  add(refs.getEffects(), Kind::Effect);
  add(refs.getTraits(), Kind::Trait);
  m_searched = true;
  updateScope();
  filter();
  if (!m_visible.empty()) {
    focus(m_results);
  } else if (!m_entries.empty()) {
    focus(m_filter);
  } else if (m_query->isVisible()) {
    focus(m_query);
  } else {
    focus(m_id);
  }

  return true;
}

// A row holds IDs and presentation text, never a pointer into a map or record
// vector. Re-resolve the selected slot and its query before offering navigation.
std::vector<std::string> ReferenceSearchDialog::describe(const SearchResult& result, Kind kind, bool verify) const {
  auto* db = Database::instance();
  if (!result.isCurrent() || db != m_database) {
    return {};
  }

  const auto& command = result.getCommand();
  const int step = result.getStep();
  const auto& label = m_kind->items().at(static_cast<std::size_t>(kind));
  const auto number = [](int index) {
    return index < 0 ? std::string{} : std::to_string(index + 1);
  };
  const auto validCommand = [&](const auto& list) {
    if (!verify) {
      return step >= 0;
    }

    bool current = false;
    const IEventCommand* previous = nullptr;
    CommandParser::visitRows(list, [&](const auto& row, int index) {
      if (index == step - 1) {
        previous = row.get();
      } else if (index == step) {
        current = row == command;
      }
    });

    return current && (m_query->isVisible() ? command->hasRowReference(std::string(m_query->text()), m_target) : ReferenceSearch::matchesTarget(*command, previous, m_id->value(), m_target));
  };

  if (result.resultSource() == SearchResult::ResultSource::Event) {
    const int map = result.getMapId();
    const auto* event = result.getEvent();
    if ((event == nullptr) || (verify && m_target == SearchType::Event && currentMapId() != map)) {
      return {};
    }

    std::string name;
    if (!verify && m_data && m_data->maps.contains(map)) {
      name = m_data->maps.at(map).name;
    } else {
      name = m_source ? m_source->mapName(map) : db->mapName(map);
    }

    const int page = result.getPage();
    std::string reference;
    if (command) {
      const auto* current = event->page(page);
      if ((current == nullptr) || !validCommand(current->list())) {
        return {};
      }

      reference = DecodeEnumName(command->code());
    } else if (page < 0) {
      if (verify && !event->name().contains(m_query->text())) {
        return {};
      }

      reference = tr("Event name");
    } else {
      if (verify && !event->isConditionalReference(m_id->value(), m_target).contains(page)) {
        return {};
      }

      reference = tr("Page condition");
    }

    return {label, Database::nameAndId(name, map, 3), Database::eventNameAndId(event), number(page), number(step), std::format("{}, {}", event->x(), event->y()), reference};
  }

  if (result.resultSource() == SearchResult::ResultSource::CommonEvent) {
    auto* event = result.getCommonEvent();
    if (event == nullptr) {
      return {};
    }

    if (command) {
      if (!validCommand(event->commands())) {
        return {};
      }
    } else if (verify && !(step == -2 ? event->hasReference(m_id->value(), m_target) : event->hasStringReference(std::string(m_query->text()), m_target))) {
      return {};
    }

    const auto description = step == -2 ? tr("Trigger") : tr("Event name");
    return {
        label, tr("Common events"), Database::nameAndId(event->name(), event->id()), {}, number(step), {}, command ? DecodeEnumName(command->code()) : description,
    };
  }

  const int slot = result.getDataId();
  const int id = result.getParentId();
  const auto parent = result.getParentType();
  std::vector<std::string> cells;
  const auto property = [&](std::string title, auto& group, const auto& rows) {
    const auto fill = [&](const auto& name, auto& values) {
      if (slot < 0 || static_cast<size_t>(slot) >= values.size() || (verify && !values.at(static_cast<std::size_t>(slot)).hasReference(m_id->value(), m_target))) {
        return;
      }

      cells = {label, title, Database::nameAndId(name, id), {}, number(slot), {}, DecodeEnumName(values.at(static_cast<std::size_t>(slot)).code())};
    };

    if (m_data && m_data->records.contains(parent)) {
      auto& records = *m_data->records.at(parent);
      const auto found = records.find(id);
      if (found == records.end()) {
        return;
      }

      auto& record = found->second;
      if (kind == Kind::Effect) {
        fill(record.name, record.effects);
      } else {
        fill(record.name, record.traits);
      }
    } else if (group) {
      auto& records = rows(*group);
      const auto found = std::ranges::find_if(records, [&](const auto& record) {
        return record.id() == id;
      });
      if (found == records.end()) {
        return;
      }

      if constexpr (requires { found->effects(); }) {
        fill(found->name(), found->effects());
      } else {
        fill(found->name(), found->traits());
      }
    }
  };

  switch (parent) {
  case SpecialDataParent::Skills:
    property(tr("Skills"), db->skills, [](auto& value) -> auto& {
      return value.skills();
    });
    break;
  case SpecialDataParent::Items:
    property(tr("Items"), db->items, [](auto& value) -> auto& {
      return value.items();
    });
    break;
  case SpecialDataParent::Actors:
    property(tr("Actors"), db->actors, [](auto& value) -> auto& {
      return value.actorList();
    });
    break;
  case SpecialDataParent::Classes:
    property(tr("Classes"), db->classes, [](auto& value) -> auto& {
      return value.classes();
    });
    break;
  case SpecialDataParent::Weapon:
    property(tr("Weapons"), db->weapons, [](auto& value) -> auto& {
      return value.weapons();
    });
    break;
  case SpecialDataParent::Armor:
    property(tr("Armors"), db->armors, [](auto& value) -> auto& {
      return value.armors();
    });
    break;
  case SpecialDataParent::Enemies:
    property(tr("Enemies"), db->enemies, [](auto& value) -> auto& {
      return value.enemies();
    });
    break;
  case SpecialDataParent::States:
    property(tr("States"), db->states, [](auto& value) -> auto& {
      return value.states();
    });
    break;
  default:
    break;
  }

  return cells;
}

void ReferenceSearchDialog::filter() {
  const std::string query(m_filter->text());
  const auto kind = Kind(m_kind->currentIndex());
  const int prior = m_results->selectedRow();
  const auto selected = prior >= 0 && static_cast<size_t>(prior) < m_visible.size() ? m_visible.at(static_cast<std::size_t>(prior)) : m_entries.size();
  m_results->clearRows();
  m_visible.clear();
  int row = 0;
  for (size_t i = 0; i < m_entries.size(); ++i) {
    const auto& entry = m_entries.at(i);
    if (kind != Kind::All && kind != entry.kind) {
      continue;
    }

    if (!query.empty() && std::ranges::none_of(entry.cells, [&](const auto& cell) {
          return SDL_strcasestr(cell.c_str(), query.c_str());
        })) {
      continue;
    }

    if (i == selected) {
      row = static_cast<int>(m_visible.size());
    }

    m_visible.push_back(i);
    m_results->addRow(entry.cells);
  }

  if (!m_visible.empty()) {
    m_results->setSelectedRow(row);
  }

  m_clear->setEnabled(!query.empty() || kind != Kind::All);
  m_buttons.at(0)->setEnabled(!m_visible.empty());
  m_previous->setEnabled(m_visible.size() > 1);
  m_next->setEnabled(m_visible.size() > 1);
  std::string status;
  if (m_searching) {
    status = tr("Press Escape to cancel.");
  } else if (!m_searched) {
    status = tr("Choose a target and search.");
  } else if (m_entries.empty()) {
    status = tr("No references found.");
  } else {
    status = trFormat("Showing {} of {} references", m_visible.size(), m_entries.size());
  }

  if (m_source && m_searched) {
    if (m_source->skipped() != 0) {
      status = m_source->skipped() == 1 ? trFormat("{} • 1 map skipped", status) : trFormat("{} • {} maps skipped", status, m_source->skipped());
    }

    if (m_source->missingCommonEvents()) {
      status = trFormat("{} • Common events unavailable", status);
    }
  }

  m_status->setText(status);
}

void ReferenceSearchDialog::step(int direction) {
  const int count = m_results->rowCount();
  if (count > 0) {
    m_results->setSelectedRow((m_results->selectedRow() + count + direction) % count);
  }
}

void ReferenceSearchDialog::activate() {
  const int row = m_results->selectedRow();
  if (row < 0 || static_cast<size_t>(row) >= m_visible.size()) {
    return;
  }

  const auto& entry = m_entries.at(m_visible.at(static_cast<std::size_t>(row)));
  if (m_database != Database::instance() || (m_source && !m_source->isCurrent(entry.result)) || describe(entry.result, entry.kind, true) != entry.cells) {
    resetResults();
    m_status->setText(tr("This reference changed. Search again."));
    return;
  }

  const auto result = entry.result;
  const auto snapshot = m_data;
  accept();
  // The accepted result may outlive the dialog. Retain only its source.
  if (snapshot) {
    snapshot->records.clear();
    std::erase_if(snapshot->maps, [&](const auto& item) {
      return item.first != result.getMapId();
    });
    if (result.resultSource() != SearchResult::ResultSource::CommonEvent) {
      snapshot->commonEvents.reset();
    }
  }

  navigate.emit(result);
}

void ReferenceSearchDialog::clearPointer() {
  m_pointer = {};
  m_results->clearHover();
  m_results->handleScrollBarEvent({.type = render::InputEventType::FocusLost});
}

bool ReferenceSearchDialog::handle(render::Renderer& renderer, const render::InputEvent& event, Rect area) {
  if (!isOpen()) {
    return false;
  }

  using enum render::InputEventType;
  if (m_database != Database::instance()) {
    close();
    return true;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  if (m_picker.handle(event)) {
    return true;
  }

  for (auto* combo : {m_type, m_kind}) {
    if (combo->isPopupVisible()) {
      combo->handlePopupEvent(event);
      return true;
    }
  }

  m_pointer.update(event);
  if (event.type == FocusLost || event.type == MouseLeave) {
    m_results->clearHover();
  }

  if (handleViewScrollBars(event, {m_results})) {
    return true;
  }

  if (handleMove(event, area)) {
    placeControls();
    return true;
  }

  if (event.type == KeyEscape) {
    if (m_searching) {
      cancelSearch();
    } else if (m_filter->isFocused() && m_clear->isEnabled()) {
      m_clear->click();
    } else {
      close();
    }

    return true;
  }

  if (event.type == KeyFind) {
    focus(m_filter);
    return true;
  }

  if (event.type == KeyFindNext || (m_filter->isFocused() && (event.type == KeyDown || event.type == KeyUp))) {
    step(event.shift || event.type == KeyUp ? -1 : 1);
    return true;
  }

  const Vec2 point{.x = event.x, .y = event.y};
  const bool click = event.type == MouseDown && event.button == 1;
  for (auto* combo : {m_type, m_kind}) {
    if ((click && combo->geometry().contains(point)) || (combo->isFocused() && (event.type == KeyEnter || event.type == KeySpace))) {
      clearPointer();
      focus(combo);
      combo->showPopup(renderer);
      return true;
    }
  }

  if (event.type == MouseMove) {
    m_results->handleMouseMove(point);
  }

  if (event.type == MouseWheel && m_results->geometry().contains(m_pointer.position)) {
    m_results->handleWheel(event.y, m_pointer.position);
    return true;
  }

  if (click && m_results->geometry().contains(point)) {
    focus(m_results);
    if (m_results->handleClick(point, event.clicks) && event.clicks >= 2) {
      activate();
    }

    return true;
  }

  if (event.type == KeyEnter && (m_results->isFocused() || m_filter->isFocused())) {
    activate();
    return true;
  }

  if (m_id->isVisible() && m_id->isFocused() && (event.type == TextInput || event.type == KeyBackspace || event.type == KeyDelete)) {
    if (event.type == TextInput) {
      const auto digits = (m_replaceId ? std::string{} : std::to_string(m_id->value())) + event.text;
      int id{};
      const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), id);
      if (error == std::errc{} && end == digits.data() + digits.size() && id > 0) {
        m_id->setValue(id);
        m_replaceId = false;
      }
    } else {
      const int id = event.type == KeyDelete ? 0 : m_id->value() / 10;
      m_id->setValue(glacier::util::max(id, 1));
      m_replaceId = id == 0;
    }

    return true;
  }

  if (!m_form->handleEvent(event) && event.type == KeyEnter && m_search->isEnabled()) {
    run();
  }

  if (click || event.type == KeyTab) {
    m_replaceId = m_id->isFocused();
  }

  return true;
}

void ReferenceSearchDialog::layout(Rect area) {
  if (!isOpen()) {
    return;
  }

  if (m_database != Database::instance()) {
    close();
    return;
  }

  if (m_searching) {
    advanceSearch();
  }

  layoutIn(area, {.width = 848, .height = 562});
  placeControls();
}

void ReferenceSearchDialog::placeControls() {
  if (m_rtl != isRightToLeft()) {
    m_rtl = isRightToLeft();
    m_type->hidePopup();
    m_kind->hidePopup();
    clearPointer();
    m_form->handleEvent({.type = render::InputEventType::MouseLeave});
  }

  m_picker.setLayoutDirection(layoutDirection());
  const auto bounds = contentsRect().inset({.left = 14, .top = 8, .right = 14, .bottom = 8});
  m_searchLabel->setVisible(bounds.width >= 650);
  m_resultsLabel->setVisible(bounds.width >= 760);
  m_form->setGeometry(bounds);
  m_footer.layout(m_buttonRow->geometry(), m_buttons);
}

void ReferenceSearchDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen()) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  renderer.drawRectFilled(renderer.currentClipRect(), Color::fromHex(0, .38f));
  Dialog::render(renderer, theme);
  for (auto* combo : {m_type, m_kind}) {
    combo->pollPopupEvents();
    combo->renderPopup(renderer, theme);
  }

  m_picker.render(renderer, theme);
}
} // namespace editor
