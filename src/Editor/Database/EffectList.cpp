#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#endif

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EffectEntry.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/EffectEntryControllerPriv.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <iterator>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/Translation.hpp"
#include "Editor/Database/RecordNames.hpp"
#include "glacier/Glacier.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/EffectEntryForm.ui.hpp"
#include "Editor/Database/EffectListForm.ui.hpp"
#endif
#include <charconv>
#include <cmath>
#include <fstream>
#include <map>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
using effect::display;
using effect::Type;
using effect::Unit;

constexpr std::array EFFECTS{
    Type{
        .category = 0,
        .code = magic_enum::enum_integer(EffectCode::Recover_HP),
        .title = trNoop("Recover HP"),
        .source = {},
        .unit = Unit::Percent,
        .min = -100,
        .max = 100,
        .initial = 0,
        .fixed = 999999,
    },
    Type{
        .category = 0,
        .code = magic_enum::enum_integer(EffectCode::Recover_MP),
        .title = trNoop("Recover MP"),
        .source = {},
        .unit = Unit::Percent,
        .min = -100,
        .max = 100,
        .initial = 0,
        .fixed = 9999,
    },
    Type{.category = 0, .code = magic_enum::enum_integer(EffectCode::Gain_TP), .title = trNoop("Gain TP"), .source = {}, .unit = Unit::Points},
    Type{.category = 1, .code = magic_enum::enum_integer(EffectCode::Add_State), .title = trNoop("Add State"), .source = "states", .unit = Unit::Percent, .min = 0, .max = 100, .initial = 100},
    Type{.category = 1, .code = magic_enum::enum_integer(EffectCode::Remove_State), .title = trNoop("Remove State"), .source = "states", .unit = Unit::Percent, .min = 0, .max = 100, .initial = 100},
    Type{.category = 2, .code = magic_enum::enum_integer(EffectCode::Add_Buff), .title = trNoop("Add Buff"), .source = "params", .unit = Unit::Turns, .min = 1, .max = 1000, .initial = 5},
    Type{.category = 2, .code = magic_enum::enum_integer(EffectCode::Add_Debuff), .title = trNoop("Add Debuff"), .source = "params", .unit = Unit::Turns, .min = 1, .max = 1000, .initial = 5},
    Type{.category = 2, .code = magic_enum::enum_integer(EffectCode::Remove_Buff), .title = trNoop("Remove Buff"), .source = "params"},
    Type{.category = 2, .code = magic_enum::enum_integer(EffectCode::Remove_Debuff), .title = trNoop("Remove Debuff"), .source = "params"},
    Type{.category = 3, .code = magic_enum::enum_integer(EffectCode::Special_Effect), .title = trNoop("Special Effect"), .source = "special"},
    Type{.category = 3, .code = magic_enum::enum_integer(EffectCode::Grow), .title = trNoop("Grow"), .source = "params", .unit = Unit::Points, .min = 1, .max = 9999, .initial = 1},
    Type{.category = 3, .code = magic_enum::enum_integer(EffectCode::Learn_Skill), .title = trNoop("Learn Skill"), .source = "skills"},
    Type{.category = 3, .code = magic_enum::enum_integer(EffectCode::Common_Event), .title = trNoop("Common Event"), .source = "commonEvents"},
};

constexpr std::array TRAITS{
    Type{.category = 0, .code = magic_enum::enum_integer(TraitCode::Element_Rate), .title = trNoop("Element Rate"), .source = "elements", .unit = Unit::Percent, .min = 0, .max = 1000, .initial = 100},
    Type{.category = 0, .code = magic_enum::enum_integer(TraitCode::Debuff_Rate), .title = trNoop("Debuff Rate"), .source = "params", .unit = Unit::Percent, .min = 0, .max = 1000, .initial = 100},
    Type{.category = 0, .code = magic_enum::enum_integer(TraitCode::State_Rate), .title = trNoop("State Rate"), .source = "states", .unit = Unit::Percent, .min = 0, .max = 1000, .initial = 100},
    Type{.category = 0, .code = magic_enum::enum_integer(TraitCode::State_Resist), .title = trNoop("State Resist"), .source = "states"},
    Type{.category = 1, .code = magic_enum::enum_integer(TraitCode::Parameter), .title = trNoop("Parameter"), .source = "params", .unit = Unit::Percent, .min = 0, .max = 1000, .initial = 100},
    Type{.category = 1, .code = magic_enum::enum_integer(TraitCode::Ex_daa_Parameter), .title = trNoop("Ex-Parameter"), .source = "extra", .unit = Unit::Percent, .min = -1000, .max = 1000},
    Type{
        .category = 1,
        .code = magic_enum::enum_integer(TraitCode::Sp_daa_Parameter),
        .title = trNoop("Sp-Parameter"),
        .source = "specialParams",
        .unit = Unit::Percent,
        .min = 0,
        .max = 1000,
        .initial = 100,
    },
    Type{.category = 2, .code = magic_enum::enum_integer(TraitCode::Attack_Element), .title = trNoop("Attack Element"), .source = "elements"},
    Type{.category = 2, .code = magic_enum::enum_integer(TraitCode::Attack_State), .title = trNoop("Attack State"), .source = "states", .unit = Unit::Percent, .min = 0, .max = 1000, .initial = 100},
    Type{.category = 2, .code = magic_enum::enum_integer(TraitCode::Attack_Speed), .title = trNoop("Attack Speed"), .source = {}, .unit = Unit::Points, .min = -1000, .max = 1000},
    Type{.category = 2, .code = magic_enum::enum_integer(TraitCode::Attack_Times__plu_), .title = trNoop("Attack Times +"), .source = {}, .unit = Unit::Points, .min = -9, .max = 9, .initial = 1},
    Type{.category = 2, .code = magic_enum::enum_integer(TraitCode::Attack_Skill), .title = trNoop("Attack Skill"), .source = "skills"},
    Type{.category = 3, .code = magic_enum::enum_integer(TraitCode::Add_Skill_Type), .title = trNoop("Add Skill Type"), .source = "skillTypes"},
    Type{.category = 3, .code = magic_enum::enum_integer(TraitCode::Seal_Skill_Type), .title = trNoop("Seal Skill Type"), .source = "skillTypes"},
    Type{.category = 3, .code = magic_enum::enum_integer(TraitCode::Add_Skill), .title = trNoop("Add Skill"), .source = "skills"},
    Type{.category = 3, .code = magic_enum::enum_integer(TraitCode::Seal_Skill), .title = trNoop("Seal Skill"), .source = "skills"},
    Type{.category = 4, .code = magic_enum::enum_integer(TraitCode::Equip_Weapon), .title = trNoop("Equip Weapon"), .source = "weaponTypes"},
    Type{.category = 4, .code = magic_enum::enum_integer(TraitCode::Equip_Armor), .title = trNoop("Equip Armor"), .source = "armorTypes"},
    Type{.category = 4, .code = magic_enum::enum_integer(TraitCode::Lock_Equip), .title = trNoop("Lock Equip"), .source = "equipTypes"},
    Type{.category = 4, .code = magic_enum::enum_integer(TraitCode::Seal_Equip), .title = trNoop("Seal Equip"), .source = "equipTypes"},
    Type{.category = 4, .code = magic_enum::enum_integer(TraitCode::Slot_Type), .title = trNoop("Slot Type"), .source = "slot"},
    Type{.category = 5, .code = magic_enum::enum_integer(TraitCode::Action_Times__plu_), .title = trNoop("Action Times +"), .source = {}, .unit = Unit::Percent, .min = 0, .max = 100},
    Type{.category = 5, .code = magic_enum::enum_integer(TraitCode::Special_Flag), .title = trNoop("Special Flag"), .source = "flag"},
    Type{.category = 5, .code = magic_enum::enum_integer(TraitCode::Collapse_Effect), .title = trNoop("Collapse Effect"), .source = "collapse"},
    Type{.category = 5, .code = magic_enum::enum_integer(TraitCode::Party_Ability), .title = trNoop("Party Ability"), .source = "ability"},
};

const Json& field(const Json& value, std::string_view name) {
  static const Json missing;
  const auto it = value.find(name);
  return it == value.end() ? missing : *it;
}

int id(const Json& value) {
  return rpgm::fitsInt(value) ? value.get<int>() : 0;
}

void fit(glacier::Widget& root) {
  for (auto& child : root.children()) {
    if (auto* widget = dynamic_cast<glacier::Widget*>(child.get())) {
      widget->setSizePolicy(glacier::SizePolicy::ignored());
      fit(*widget);
    }
  }
}

glacier::Rect viewport(glacier::render::Renderer& renderer) {
  return renderer.currentClipRect();
}

bool loadForms(glacier::JsonLayout& list, glacier::JsonLayout& edit) {
  edit.factory().registerType<EllipsisButton>("EllipsisButton");
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  return list.load(glacier::generated::EFFECT_LIST_FORM, diagnostics) && edit.load(glacier::generated::EFFECT_ENTRY_FORM, diagnostics);
#else
  const auto read = [&](glacier::JsonLayout& form, std::string_view path) {
    auto bytes = glacier::Resource::read(path);
    return bytes && form.load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
  };

  return read(list, ":/assets/layouts/EffectListForm.json") && read(edit, ":/assets/layouts/EffectEntryForm.json");
#endif
}
} // namespace

namespace {
std::string_view recordLabel(const Json& row) {
  const auto& label = row.is_object() ? field(row, "name") : row;
  return label.is_string() ? std::string_view(label.get_ref<const std::string&>()) : std::string_view{};
}

std::vector<std::string> recordLabels(const Json& rows) {
  std::vector<std::string> names;
  if (rows.is_array()) {
    names.reserve(rows.size());
    for (const auto& row : rows) {
      names.emplace_back(recordLabel(row));
    }
  }

  return names;
}
} // namespace

bool EffectChoices::updateSystemTypes(const nlohmann::ordered_json& system) {
  // Zero uses the standard size in IconSheet. Only MZ supports a project override.
  const int size = m_mz ? id(field(system, "iconSize")) : 0;
  bool updated = m_iconSize != size;
  m_iconSize = size;
  for (const auto* key : {"elements", "skillTypes", "weaponTypes", "armorTypes", "equipTypes"}) {
    auto labels = recordLabels(field(system, key));
    const auto current = m_names.find(key);
    if (current == m_names.end() || current->second != labels) {
      m_names.insert_or_assign(key, std::move(labels));
      updated = true;
    }
  }

  return updated;
}

void EffectChoices::setDrafts(const Drafts& drafts) {
  bool updated = drafts.system != nullptr && updateSystemTypes(*drafts.system);
  const auto sync = [this, &updated](const char* key, const Json* rows) {
    if (rows == nullptr || !rows->is_array()) {
      return;
    }

    const auto current = m_names.find(key);
    if (current != m_names.end() && std::ranges::equal(*rows, current->second, {}, recordLabel)) {
      return;
    }

    m_names.insert_or_assign(key, recordLabels(*rows));
    updated = true;
  };

  sync("skills", drafts.skills);
  sync("states", drafts.states);
  sync("commonEvents", drafts.commonEvents);
  if (updated) {
    changed.emit();
  }
}

void EffectChoices::renameRecord(std::string_view kind, std::string_view path, std::string_view name) {
  const auto current = m_names.find(kind);
  if (current == m_names.end() || !path.starts_with('/')) {
    return;
  }

  // Effect references use the array slot, even when an imported ID differs.
  path.remove_prefix(1);
  std::size_t slot{};
  const auto* end = std::to_address(path.end());
  const auto parsed = std::from_chars(std::to_address(path.begin()), end, slot);
  auto& labels = current->second;
  if (parsed.ec != std::errc{} || parsed.ptr != end || slot == 0 || slot >= labels.size() || labels.at(slot) == name) {
    return;
  }

  labels.at(slot) = name;
  changed.emit();
}

void EffectChoices::setSystemTypes(const nlohmann::ordered_json& system) {
  if (updateSystemTypes(system)) {
    changed.emit();
  }
}

void populateDamageElements(glacier::ComboBox& combo, const EffectChoices& choices, int selected, std::vector<int>& ids) {
  ids = {-1, 0};
  std::vector<std::string> labels{glacier::tr("Normal Attack"), glacier::tr("None")};
  const auto elements = choices.names().find("elements");
  if (elements != choices.names().end()) {
    const auto& names = elements->second;
    for (std::size_t index = 1; index < names.size() && std::in_range<int>(index); ++index) {
      ids.push_back(static_cast<int>(index));
      const auto& name = names.at(index);
      labels.push_back(name.empty() ? std::format("#{}", index) : name);
    }
  }

  // Preserve unlisted plugin IDs without allocating the intervening rows.
  const auto found = std::ranges::find(ids, selected);
  const auto position = found - ids.begin();
  if (found == ids.end()) {
    ids.push_back(selected);
    labels.push_back(std::format("#{}", selected));
  }

  combo.setItems(std::move(labels));
  combo.setCurrentIndex(static_cast<int>(position));
}

void EffectChoices::setProject(const std::filesystem::path& path, const nlohmann::ordered_json* events) {
  if (events == nullptr && m_project == path && m_generation.current()) {
    return;
  }

  m_generation = {};
  m_project = path;
  m_names.clear();
  m_mz = false;
  m_iconSize = 0;
  if (path.empty()) {
    changed.emit();
    return;
  }

  const auto input = [&path](std::string_view name) {
    return rpgm::databaseInput(rpgm::files::dataFile(path, name));
  };

  if (const auto system = input(rpgm::files::SYSTEM)) {
    m_mz = system->value().contains("advanced");
    updateSystemTypes(system->value());
  }

  if (const auto states = input(rpgm::files::STATES)) {
    m_names.emplace("states", recordLabels(states->value()));
  }

  if (const auto skills = input(rpgm::files::SKILLS)) {
    m_names.emplace("skills", recordLabels(skills->value()));
  }

  if (events != nullptr) {
    m_names.emplace("commonEvents", recordLabels(*events));
  } else {
    const auto file = rpgm::files::dataFile(path, rpgm::files::COMMON_EVENTS);
    const auto* documents = rpgm::activeDocuments(path);
    const auto resident = documents != nullptr ? documents->find(file) : nullptr;
    // Preserve null slots and avoid loading the full command lists just for labels.
    m_names.emplace("commonEvents", resident != nullptr ? recordLabels(resident->value()) : recordLabels(readRecordNames(file)));
  }

  changed.emit();
}

struct EffectList::Impl {
  EffectList& owner;
  glacier::JsonLayout list;
  glacier::JsonLayout edit;
  glacier::Dialog dialog{""};
  glacier::DialogButtonBox footer;
  glacier::TableView* table{};
  glacier::TableView* types{};
  glacier::ComboBox* target{};
  EllipsisButton* objectTarget{};
  std::unique_ptr<ObjectPicker> picker;
  std::optional<int> objectId;
  glacier::Slider* amountSlider{};
  glacier::TabWidget* categories{};
  std::map<std::string, std::vector<std::string>, std::less<>> choices;
  std::shared_ptr<EffectChoices> project;
  glacier::ScopedConnection projectChanged;
  std::vector<int> ids;
  std::vector<const Type*> group;
  Json entries;
  std::optional<DatabasePages::RowHistory> change;
  int index = -1;
  const Type* selected{};
  effect::EntryController controller;
  bool isTrait = false;
  bool updating = false;
  bool ready = false;
  glacier::ScopedConnection translation;

  Impl(EffectList& widget, std::shared_ptr<EffectChoices> shared)
  : owner(widget)
  , project(shared ? std::move(shared) : std::make_shared<EffectChoices>()) {
    dialog.setOpen(false);
    if (!loadForms(list, edit)) {
      return;
    }
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(list, "EffectListForm");
    LiveLayouts::track(edit, "EffectEntryForm");
#endif
    fit(list);
    fit(edit);
    table = dynamic_cast<glacier::TableView*>(list.widget("entries"));
    types = dynamic_cast<glacier::TableView*>(edit.widget("types"));
    categories = dynamic_cast<glacier::TabWidget*>(edit.widget("categories"));
    objectTarget = dynamic_cast<EllipsisButton*>(edit.widget("objectTarget"));
    target = dynamic_cast<glacier::ComboBox*>(edit.widget("target"));
    auto* amountField = dynamic_cast<glacier::LineEdit*>(edit.widget("amount"));
    amountSlider = dynamic_cast<glacier::Slider*>(edit.widget("amountSlider"));
    if (table == nullptr || types == nullptr || categories == nullptr || target == nullptr || objectTarget == nullptr || amountField == nullptr || amountSlider == nullptr) {
      return;
    }

    amountSlider->setIntegralValues(true);
    amountSlider->valueChanged.connect([this](float value) {
      if (!updating) {
        edit.setValue("amount", display(value));
      }
    });

    amountField->textChanged.connect([this](std::string_view text) {
      if (!updating && selected != nullptr && amountSlider->isVisible()) {
        syncSlider(text);
      }
    });

    table->setHeaders({glacier::tr("Type"), glacier::tr("Content")});
    table->setDummyRow(glacier::TableView::DummyRowMode::DoubleClick, glacier::tr("Add…"));
    table->dummyRowActivated.connect([this] {
      open(-1);
    });

    types->setHeaders({glacier::tr("Type")});
    list.action.connect([this](const glacier::JsonLayoutEvent& e) {
      if (e.id == "add") {
        open(-1);
      }

      if (e.id == "edit") {
        open(table->selectedRow());
      }

      if (e.id == "remove") {
        remove();
      }
    });

    edit.action.connect([this](const glacier::JsonLayoutEvent& e) {
      if (e.id == "objectTarget") {
        pickObject();
      }

      if (e.id == "ok") {
        accept();
      }

      if (e.id == "cancel") {
        dialog.reject();
      }

      if (e.id == "amountLess" || e.id == "amountMore") {
        step("amount", e.id == "amountMore" ? 1 : -1);
      }

      if (e.id == "fixedLess" || e.id == "fixedMore") {
        step("fixed", e.id == "fixedMore" ? 1 : -1);
      }
    });

    categories->currentChanged.connect([this](int category) {
      if (!updating) {
        showGroup(category, nullptr);
      }
    });

    types->rowSelected.connect([this](int row) {
      if (!updating && row >= 0 && row < int(group.size())) {
        configure(group[row]);
      }
    });

    table->rowSelected.connect([this](int) {
      buttons();
    });

    ready = true;
    projectChanged = project->changed.connectScoped([this] {
      refresh(table->selectedRow());
      if (dialog.isOpen() && selected != nullptr && !selected->source.empty()) {
        // Keep the in-progress selection and numeric fields when the catalogue changes.
        if (objectId) {
          // A changed catalogue invalidates the search results, not the parent draft.
          closePicker();
          updateTargets(*selected, objectId);
          return;
        }

        const int row = target->currentIndex();
        if (row >= 0 && row < std::ssize(ids)) {
          updateTargets(*selected, ids.at(row));
        }
      }
    });

    translation = glacier::translations().changed.connectScoped([this] {
      table->setHeaders({glacier::tr("Type"), glacier::tr("Content")});
      types->setHeaders({glacier::tr("Type")});
      table->setDummyRow(glacier::TableView::DummyRowMode::DoubleClick, glacier::tr("Add…"));
      refresh(table->selectedRow());
    });
  }

  std::span<const Type> schema() const {
    return isTrait ? std::span<const Type>(TRAITS) : std::span<const Type>(EFFECTS);
  }

  const Type* typeOf(const Json& entry) const {
    const int code = id(field(entry, "code"));
    for (const auto& type : schema()) {
      if (type.code == code) {
        return &type;
      }
    }

    return nullptr;
  }

  void labels() {
    choices["params"] = {glacier::tr("Max HP"),       glacier::tr("Max MP"),        glacier::tr("Attack"),  glacier::tr("Defense"),
                         glacier::tr("Magic Attack"), glacier::tr("Magic Defense"), glacier::tr("Agility"), glacier::tr("Luck")};
    choices["extra"] = {glacier::tr("Hit Rate"),         glacier::tr("Evasion Rate"),   glacier::tr("Critical Rate"),   glacier::tr("Critical Evasion"), glacier::tr("Magic Evasion"),
                        glacier::tr("Magic Reflection"), glacier::tr("Counter Attack"), glacier::tr("HP Regeneration"), glacier::tr("MP Regeneration"),  glacier::tr("TP Regeneration")};
    choices["specialParams"] = {glacier::tr("Target Rate"),    glacier::tr("Guard Effect"),    glacier::tr("Recovery Effect"), glacier::tr("Pharmacology"), glacier::tr("MP Cost Rate"),
                                glacier::tr("TP Charge Rate"), glacier::tr("Physical Damage"), glacier::tr("Magical Damage"),  glacier::tr("Floor Damage"), glacier::tr("Experience Rate")};
    choices["special"] = {glacier::tr("Escape")};
    choices["slot"] = {glacier::tr("Normal"), glacier::tr("Dual Wield")};
    choices["flag"] = {glacier::tr("Auto Battle"), glacier::tr("Guard"), glacier::tr("Substitute"), glacier::tr("Preserve TP")};
    choices["collapse"] = {glacier::tr("Normal"), glacier::tr("Boss"), glacier::tr("Instant"), glacier::tr("No Disappear")};
    choices["ability"] = {glacier::tr("Encounter Half"),   glacier::tr("Encounter None"), glacier::tr("Cancel Surprise"),
                          glacier::tr("Raise Preemptive"), glacier::tr("Gold Double"),    glacier::tr("Drop Item Double")};
  }

  const std::vector<std::string>& choiceNames(std::string_view source) const {
    if (const auto it = choices.find(source); it != choices.end()) {
      return it->second;
    }

    const auto& names = project->names();
    if (const auto it = names.find(source); it != names.end()) {
      return it->second;
    }

    static const std::vector<std::string> empty;
    return empty;
  }

  std::string name(const Type& type, int dataId) const {
    if (type.source.empty()) {
      return {};
    }

    if (!isTrait && type.code == magic_enum::enum_integer(EffectCode::Add_State) && dataId == 0) {
      return glacier::tr("Normal Attack");
    }

    const auto& values = choiceNames(type.source);
    if (dataId >= 0 && dataId < int(values.size()) && !values[dataId].empty()) {
      return values[dataId];
    }

    return std::format("#{}", dataId);
  }

  std::string content(const Type& type, const Json& entry) const {
    auto text = name(type, id(field(entry, "dataId")));
    if (type.unit == Unit::None) {
      return text;
    }

    if (!text.empty()) {
      text += "  ";
    }

    const rpgm::EffectEntry data(entry, isTrait);
    const auto value = data.amount();
    if (type.unit == Unit::Percent) {
      text += display(value * 100) + "%";
    } else if (type.unit == Unit::Turns) {
      text += glacier::trFormat("{} turns", display(value));
    } else {
      text += display(value);
    }

    if (type.fixed != 0) {
      const auto points = data.fixed();
      text += points < 0 ? " - " : " + ";
      text += display(std::abs(points));
    }

    return text;
  }

  void buttons() {
    const int row = table->selectedRow();
    const bool valid = row >= 0 && row < int(entries.size());
    list.widget("edit")->setEnabled(valid && typeOf(entries[row]));
    list.widget("remove")->setEnabled(valid);
  }

  void refresh(int row) {
    labels();
    table->clearRows();
    for (auto& entry : entries) {
      const auto* type = typeOf(entry);
      if (type) {
        table->addRow({glacier::tr(type->title), content(*type, entry)});
      } else {
        table->addRow({glacier::trFormat("Code {}", id(field(entry, "code"))), entry.dump()});
      }
    }

    table->setSelectedRow(row);
    if (row >= 0) {
      table->scrollToRow(row);
    }

    buttons();
  }

  void commit(int before, int after) {
    refresh(after);
    const auto previous = std::exchange(change, DatabasePages::RowHistory{.before = before, .after = after});
    owner.changed.emit(entries);
    change = previous;
  }

  void remove() {
    const int row = table->selectedRow();
    if (row < 0 || row >= int(entries.size())) {
      return;
    }

    entries.erase(size_t(row));
    commit(row, std::cmp_less(row, entries.size()) ? row : row - 1);
  }

  void open(int row) {
    if (!entries.is_array() || row >= int(entries.size())) {
      return;
    }

    index = row;
    const auto* choice = row < 0 ? &schema().front() : typeOf(entries[row]);
    if (!choice) {
      return;
    }

    updating = true;
    while (categories->count()) {
      categories->removeTab(0);
    }

    if (isTrait) {
      for (auto* label : {trNoop("Rate"), trNoop("Param"), trNoop("Attack"), trNoop("Skill"), trNoop("Equip"), trNoop("Other")}) {
        categories->addTab(glacier::tr(label));
      }
    } else {
      for (auto* label : {trNoop("Recover"), trNoop("State"), trNoop("Param"), trNoop("Other")}) {
        categories->addTab(glacier::tr(label));
      }
    }

    categories->setCurrentIndex(choice->category);
    updating = false;
    showGroup(choice->category, choice);
    dialog.setTitle(isTrait ? glacier::tr("Traits") : glacier::tr("Effects"));
    for (auto* control : glacier::FocusChain(edit).controls()) {
      control->setFocused(false);
    }

    dialog.setOpen(true);
  }

  void showGroup(int category, const Type* choice) {
    updating = true;
    types->clearRows();
    group.clear();
    int row = 0;
    for (auto& type : schema()) {
      if (category != type.category) {
        continue;
      }

      if (isTrait && type.code == magic_enum::enum_integer(TraitCode::Attack_Skill) && !project->isMZ() && choice != &type) {
        continue;
      }

      if (choice == &type) {
        row = int(group.size());
      }

      group.push_back(&type);
      types->addRow({glacier::tr(type.title)});
    }

    types->setSelectedRow(row);
    updating = false;
    if (!group.empty()) {
      configure(group[row]);
    }
  }

  void closePicker() const {
    if (picker && picker->isOpen()) {
      picker->reject();
    }
  }

  void pickObject() {
    if (!objectId || selected == nullptr) {
      return;
    }

    if (!picker) {
      picker = std::make_unique<ObjectPicker>();
      picker->accepted.connect([this] {
        if (dialog.isOpen() && selected != nullptr && objectId) {
          objectId = picker->selectedId();
          objectTarget->setText(name(*selected, *objectId));
        }
      });
    }

    ObjectPicker::Objects objects;
    for (const int value : ids) {
      objects.emplace(value, name(*selected, value));
    }

    picker->open(glacier::tr(selected->title), std::move(objects), *objectId, project->groupedObjects());
  }

  void updateTargets(const Type& type, std::optional<int> current) {
    const auto source = type.source;
    const bool reference = source == "states" || source == "skills" || source == "commonEvents";
    objectTarget->setVisible(reference);
    target->setVisible(!reference && !source.empty());
    objectId.reset();
    ids.clear();
    std::vector<std::string> options;
    const auto append = [&](int value) {
      ids.push_back(value);
      if (!reference) {
        options.push_back(name(type, value));
      }
    };

    if (!source.empty()) {
      const bool oneBased = (source == "states" && (isTrait || type.code != magic_enum::enum_integer(EffectCode::Add_State))) || source == "elements" || source.ends_with("Types") ||
                            source == "skills" || source == "commonEvents";
      const int first = oneBased ? 1 : 0;
      const auto& values = choiceNames(source);
      for (int slot = first; slot < std::ssize(values); ++slot) {
        append(slot);
      }

      if (current && std::ranges::find(ids, *current) == ids.end()) {
        append(*current);
      }

      if (ids.empty()) {
        append(first);
      }
    }

    if (reference) {
      objectId = current.value_or(ids.front());
      objectTarget->setText(name(type, *objectId));
      return;
    }

    if (options != target->items()) {
      target->setItems(std::move(options));
    }

    const auto found = current ? std::ranges::find(ids, *current) : ids.end();
    target->setCurrentIndex(found == ids.end() ? 0 : static_cast<int>(found - ids.begin()));
  }

  void configure(const Type* type) {
    if (type == nullptr) {
      return;
    }

    selected = type;
    const bool existing = index >= 0 && typeOf(entries.at(index)) == type;
    const Json empty;
    const auto& entry = existing ? entries.at(index) : empty;
    const auto source = type->source;
    const auto current = existing ? std::optional{id(field(entry, "dataId"))} : std::nullopt;
    controller.begin(*type, rpgm::EffectEntry(entry, isTrait), current);
    updateTargets(*type, current);
    edit.widget("targetLabel")->setVisible(!source.empty());
    edit.setValue("targetLabel", glacier::tr(type->title));
    const bool amount = type->unit != Unit::None;
    edit.widget("amountLabel")->setVisible(amount);
    edit.widget("amount")->parentWidget()->setVisible(amount);
    edit.widget("fixedLabel")->setVisible(type->fixed != 0);
    edit.widget("fixed")->parentWidget()->setVisible(type->fixed != 0);
    const auto label = type->unit == Unit::Percent ? glacier::tr("Rate (%)") : type->unit == Unit::Turns ? glacier::tr("Turns") : glacier::tr("Value");
    edit.setValue("amountLabel", glacier::trFormat("{}  ({} to {})", label, type->min, type->max));
    edit.setValue("fixedLabel", glacier::tr("Fixed amount"));
    const bool slide = type->unit == Unit::Percent || (isTrait && type->unit == Unit::Points);
    amountSlider->setVisible(slide);
    updating = true;
    if (slide) {
      amountSlider->setRange(static_cast<float>(type->min), static_cast<float>(type->max));
    }

    edit.setValue("amount", controller.amount());
    updating = false;
    if (slide) {
      syncSlider(controller.amount());
    }

    edit.setValue("fixed", controller.fixed());
    edit.setValue("error", "");
  }

  void syncSlider(std::string_view text) {
    const auto value = effect::EntryController::parse(text);
    if (!value) {
      return;
    }

    // Only the thumb is constrained. Preserve fractional and imported text until the user moves it.
    updating = true;
    const double low = selected->min;
    const double high = selected->max;
    amountSlider->setValue(static_cast<float>(glacier::util::clamp(*value, low, high)));
    updating = false;
  }

  void step(std::string_view key, int delta) {
    if (selected != nullptr) {
      edit.setValue(key, effect::EntryController::step(*selected, key == "fixed", edit.value(key), delta));
    }
  }

  void accept() {
    if (selected == nullptr || !dialog.isOpen()) {
      return;
    }

    const auto& type = *selected;
    const int choice = target->currentIndex();
    auto targetId = objectId;
    if (!targetId && choice >= 0 && choice < std::ssize(ids)) {
      targetId = ids.at(static_cast<std::size_t>(choice));
    }

    rpgm::EffectEntry::Changes changes;
    const auto error = controller.validate(type, targetId, edit.value("amount"), edit.value("fixed"), changes);
    if (error == effect::EntryController::Error::Amount) {
      edit.setValue("error", glacier::trFormat("Enter a value from {} to {}.", type.min, type.max));
      return;
    }

    if (error == effect::EntryController::Error::Fixed) {
      edit.setValue("error", glacier::trFormat("Enter a whole number from {} to {}.", -type.fixed, type.fixed));
      return;
    }

    if (changes.empty()) {
      dialog.accept();
      return;
    }

    const Json empty;
    const auto& original = index < 0 ? empty : entries.at(static_cast<std::size_t>(index));
    auto updated = rpgm::EffectEntry(original, isTrait).updated(type.code, changes);
    dialog.accept();
    if (original == updated) {
      return;
    }

    const int before = index < 0 ? table->selectedRow() : index;
    if (index < 0) {
      index = static_cast<int>(entries.size());
      entries.push_back(std::move(updated));
    } else {
      entries.at(static_cast<std::size_t>(index)) = std::move(updated);
    }

    commit(before, index);
  }

  void layout(glacier::Rect area) {
    dialog.layoutIn(area, {660, 392});
    auto body = dialog.contentsRect().inset(glacier::Margins::uniform(12));
    edit.setGeometry(body);
    footer.layout({body.x, body.bottom() - 30, body.width, 30}, {static_cast<glacier::PushButton*>(edit.widget("ok")), static_cast<glacier::PushButton*>(edit.widget("cancel")), nullptr});
  }

  void modal(glacier::render::Renderer& renderer, const glacier::render::InputEvent& e, glacier::Vec2 cursor) {
    using enum glacier::render::InputEventType;
    if (picker && picker->isOpen()) {
      picker->handle(e);
      return;
    }

    if (target->isPopupVisible() && target->handlePopupEvent(e)) {
      return;
    }

    const auto area = viewport(renderer);
    layout(area);
    if (dialog.handleMove(e, area)) {
      return;
    }

    if (e.type == KeyEscape) {
      dialog.reject();
      return;
    }

    if (e.type == KeyEnter) {
      if (dynamic_cast<glacier::PushButton*>(glacier::FocusChain(edit).current()) != nullptr) {
        edit.handleEvent(e);
        return;
      }

      accept();
      return;
    }

    if (e.type == MouseDown && e.button == 1 && target->isVisible() && target->geometry().contains(cursor)) {
      target->showPopup(renderer);
      return;
    }

    if (categories->handleEvent(e) || types->handleScrollBarEvent(e)) {
      return;
    }

    if (e.type == MouseWheel && types->handleWheel(e.y, cursor)) {
      return;
    }

    if (e.type == MouseDown && e.button == 1 && types->handleClick(cursor)) {
      return;
    }

    if (e.type == MouseMove) {
      types->handleMouseMove(cursor);
    }

    edit.handleEvent(e);
    if (e.type == MouseUp && e.button == 1) {
      // After clicking a stepper, keep typing and Enter in the numeric field.
      auto* button = glacier::FocusChain(edit).current();
      if (button != nullptr) {
        const auto name = button->objectName();
        if (name == "amountLess" || name == "amountMore" || name == "fixedLess" || name == "fixedMore") {
          button->setFocused(false);
          edit.widget(name.starts_with("fixed") ? "fixed" : "amount")->setFocused(true);
        }
      }
    }
  }
};

EffectList::EffectList(std::shared_ptr<EffectChoices> choices)
: m(std::make_unique<Impl>(*this, std::move(choices))) {
  setTabStop(true);
}

EffectList::~EffectList() = default;

std::shared_ptr<EffectChoices> EffectList::choices() const {
  return m->project;
}

void EffectList::setProject(const std::filesystem::path& path, const nlohmann::ordered_json* events) {
  m->project->setProject(path, events);
}

void EffectList::setEntries(bool traits, const Json& entries, bool reset) {
  if (!m->ready) {
    return;
  }

  if (!reset && m->entries == entries && m->isTrait == traits) {
    return;
  }

  m->closePicker();
  m->target->hidePopup();
  m->dialog.setOpen(false);
  m->entries = entries.is_array() ? entries : Json::array();
  m->isTrait = traits;
  m->refresh(m->entries.empty() ? -1 : 0);
}

std::optional<DatabasePages::RowHistory> EffectList::rowChange() const {
  return m->change;
}

bool EffectList::selectEntry(int row) {
  if (!m->ready || row < 0 || std::cmp_greater_equal(row, m->entries.size())) {
    return false;
  }

  m->table->setSelectedRow(row);
  m->table->scrollToRow(row);
  return true;
}

void EffectList::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  if (!m->ready) {
    return;
  }

  m->list.setGeometry(rect);
  m->table->setFirstColumnWidth(rect.width * .42f);
}

bool EffectList::isEditing() const {
  return m->dialog.isOpen();
}

void EffectList::poll() {
  if (isEditing()) {
    m->target->pollPopupEvents();
  }
}

bool EffectList::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& e, glacier::Vec2 cursor) {
  using enum glacier::render::InputEventType;
  if (!m->ready || !isEnabled() || !isVisible()) {
    return false;
  }

  if (isEditing()) {
    m->modal(renderer, e, cursor);
    return true;
  }

  if (e.type == MouseDown) {
    setFocused(geometry().contains(cursor));
  }

  auto* table = m->table;
  if (table->handleScrollBarEvent(e)) {
    return true;
  }

  if (e.type == MouseWheel && table->handleWheel(e.y, cursor)) {
    return true;
  }

  if (e.type == MouseMove) {
    table->handleMouseMove(cursor);
  }

  if (e.type == MouseDown && e.button == 1 && table->geometry().contains(cursor)) {
    for (auto* control : glacier::FocusChain(m->list).controls()) {
      control->setFocused(control == table);
    }

    const int row = table->rowAt(cursor);
    table->handleClick(cursor, e.clicks);
    if (row >= 0 && row < table->rowCount() && e.clicks >= 2) {
      m->open(row);
    }

    return true;
  }

  if (!isFocused() && (e.type == KeyTab || e.type == KeyEnter || e.type == KeySpace)) {
    return false;
  }

  if (e.type == KeyTab) {
    // The outer tab stop represents the table. Let Tab leave the embedded
    // layout at either end instead of wrapping through the buttons forever.
    const glacier::FocusChain focus(m->list);
    auto* current = focus.current();
    if (current == nullptr) {
      current = table;
      table->setFocused(true);
    }

    const auto stops = focus.tabStops();
    if (stops.empty() || current == (e.shift ? stops.front() : stops.back())) {
      current->setFocused(false);
      return false;
    }
  }

  if (isFocused()) {
    if ((e.type == KeyEnter || e.type == KeySpace) && dynamic_cast<glacier::PushButton*>(glacier::FocusChain(m->list).current()) != nullptr) {
      return m->list.handleEvent(e);
    }

    const int row = table->selectedRow();
    if (e.type == KeyDelete) {
      m->remove();
      return true;
    }

    if (e.type == KeyEnter) {
      m->open(row);
      return true;
    }

    if ((e.type == KeyUp || e.type == KeyDown) && table->rowCount()) {
      const int next = glacier::util::clamp(row + (e.type == KeyUp ? -1 : 1), 0, table->rowCount() - 1);
      table->setSelectedRow(next);
      table->scrollToRow(next);
      return true;
    }
  }

  return m->list.handleEvent(e);
}

void EffectList::paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (m->ready) {
    m->list.render(renderer, theme);
  }
}

void EffectList::renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isEditing()) {
    return;
  }

  const auto area = viewport(renderer);
  m->layout(area);
  renderer.drawRectFilled(area, glacier::Color::fromHex(0, .36f));
  m->dialog.render(renderer, theme);
  m->edit.render(renderer, theme);
  if (m->picker && m->picker->isOpen()) {
    m->picker->render(renderer, theme);
  } else if (m->target->isPopupVisible()) {
    m->target->renderPopup(renderer, theme);
  }
}
} // namespace editor
