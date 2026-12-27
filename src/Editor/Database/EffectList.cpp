#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#endif

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/EffectList.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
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
#include <climits>
#include <cmath>
#include <fstream>
#include <map>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
enum class Unit {
  None,
  Percent,
  Points,
  Turns
};

struct Type {
  int category;
  int code;
  const char* title;
  std::string_view source{};
  Unit unit = Unit::None;
  int min = 0;
  int max = 100;
  int initial = 0;
  int fixed = 0;
};

constexpr Type EFFECTS[]{{0, 11, trNoop("Recover HP"), {}, Unit::Percent, -100, 100, 0, 999999},
                         {0, 12, trNoop("Recover MP"), {}, Unit::Percent, -100, 100, 0, 9999},
                         {0, 13, trNoop("Gain TP"), {}, Unit::Points},
                         {1, 21, trNoop("Add State"), "states", Unit::Percent, 0, 100, 100},
                         {1, 22, trNoop("Remove State"), "states", Unit::Percent, 0, 100, 100},
                         {2, 31, trNoop("Add Buff"), "params", Unit::Turns, 1, 1000, 5},
                         {2, 32, trNoop("Add Debuff"), "params", Unit::Turns, 1, 1000, 5},
                         {2, 33, trNoop("Remove Buff"), "params"},
                         {2, 34, trNoop("Remove Debuff"), "params"},
                         {3, 41, trNoop("Special Effect"), "special"},
                         {3, 42, trNoop("Grow"), "params", Unit::Points, 1, 9999, 1},
                         {3, 43, trNoop("Learn Skill"), "skills"},
                         {3, 44, trNoop("Common Event"), "commonEvents"}};
constexpr Type TRAITS[]{{0, 11, trNoop("Element Rate"), "elements", Unit::Percent, 0, 1000, 100},
                        {0, 12, trNoop("Debuff Rate"), "params", Unit::Percent, 0, 1000, 100},
                        {0, 13, trNoop("State Rate"), "states", Unit::Percent, 0, 1000, 100},
                        {0, 14, trNoop("State Resist"), "states"},
                        {1, 21, trNoop("Parameter"), "params", Unit::Percent, 0, 1000, 100},
                        {1, 22, trNoop("Ex-Parameter"), "extra", Unit::Percent, -1000, 1000},
                        {1, 23, trNoop("Sp-Parameter"), "specialParams", Unit::Percent, 0, 1000, 100},
                        {2, 31, trNoop("Attack Element"), "elements"},
                        {2, 32, trNoop("Attack State"), "states", Unit::Percent, 0, 1000, 100},
                        {2, 33, trNoop("Attack Speed"), {}, Unit::Points, -1000, 1000},
                        {2, 34, trNoop("Attack Times +"), {}, Unit::Points, -9, 9, 1},
                        {2, 35, trNoop("Attack Skill"), "skills"},
                        {3, 41, trNoop("Add Skill Type"), "skillTypes"},
                        {3, 42, trNoop("Seal Skill Type"), "skillTypes"},
                        {3, 43, trNoop("Add Skill"), "skills"},
                        {3, 44, trNoop("Seal Skill"), "skills"},
                        {4, 51, trNoop("Equip Weapon"), "weaponTypes"},
                        {4, 52, trNoop("Equip Armor"), "armorTypes"},
                        {4, 53, trNoop("Lock Equip"), "equipTypes"},
                        {4, 54, trNoop("Seal Equip"), "equipTypes"},
                        {4, 55, trNoop("Slot Type"), "slot"},
                        {5, 61, trNoop("Action Times +"), {}, Unit::Percent, 0, 100},
                        {5, 62, trNoop("Special Flag"), "flag"},
                        {5, 63, trNoop("Collapse Effect"), "collapse"},
                        {5, 64, trNoop("Party Ability"), "ability"}};

const Json& field(const Json& value, std::string_view name) {
  static const Json missing;
  const auto it = value.find(name);
  return it == value.end() ? missing : *it;
}

int id(const Json& value) {
  return value.is_number_integer() && value >= INT_MIN && value <= INT_MAX ? value.get<int>() : 0;
}

double number(const Json& value) {
  return value.is_number() ? value.get<double>() : 0;
}

std::string display(double v) {
  return std::format("{:.10g}", v);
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
  glacier::TabWidget* categories{};
  std::map<std::string, std::vector<std::string>, std::less<>> choices;
  std::shared_ptr<EffectChoices> project;
  glacier::ScopedConnection projectChanged;
  std::vector<int> ids;
  std::vector<const Type*> group;
  Json entries;
  int index = -1;
  const Type* selected{};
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
    target = dynamic_cast<glacier::ComboBox*>(edit.widget("target"));
    if (!table || !types || !categories || !target) {
      return;
    }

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

    if (!isTrait && type.code == 21 && dataId == 0) {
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

    const auto value = number(field(entry, isTrait ? "value" : "value1"));
    if (type.unit == Unit::Percent) {
      text += display(value * 100) + "%";
    } else if (type.unit == Unit::Turns) {
      text += glacier::trFormat("{} turns", display(value));
    } else {
      text += display(value);
    }

    if (type.fixed) {
      const auto points = number(field(entry, "value2"));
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

  void remove() {
    const int row = table->selectedRow();
    if (row < 0 || row >= int(entries.size())) {
      return;
    }

    entries.erase(size_t(row));
    refresh(glacier::util::min(row, int(entries.size()) - 1));
    owner.changed.emit(entries);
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

      if (isTrait && type.code == 35 && !project->isMZ() && choice != &type) {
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

  void updateTargets(const Type& type, std::optional<int> current) {
    const auto source = type.source;
    ids.clear();
    std::vector<std::string> options;
    const auto append = [&](int value) {
      ids.push_back(value);
      options.push_back(name(type, value));
    };

    if (!source.empty()) {
      const bool oneBased = (source == "states" && (isTrait || type.code != 21)) || source == "elements" || source.ends_with("Types") || source == "skills" || source == "commonEvents";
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
    updateTargets(*type, existing ? std::optional{id(field(entry, "dataId"))} : std::nullopt);
    target->setVisible(!source.empty());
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
    const double scale = type->unit == Unit::Percent ? 100. : 1.;
    edit.setValue("amount", display(existing ? number(field(entry, isTrait ? "value" : "value1")) * scale : type->initial));
    edit.setValue("fixed", display(number(field(entry, "value2"))));
    edit.setValue("error", "");
  }

  bool read(std::string_view key, double& result) const {
    const auto text = edit.value(key);
    const auto end = text.data() + text.size();
    auto parsed = std::from_chars(text.data(), end, result);
    return parsed.ec == std::errc{} && parsed.ptr == end && std::isfinite(result);
  }

  void step(std::string_view key, int delta) {
    if (!selected) {
      return;
    }

    double v = 0;
    if (!read(key, v)) {
      v = 0;
    }

    const int min = key == "fixed" ? -selected->fixed : selected->min;
    const int max = key == "fixed" ? selected->fixed : selected->max;
    edit.setValue(key, display(glacier::util::clamp(v + delta, double(min), double(max))));
  }

  void accept() {
    if (!selected) {
      return;
    }

    const auto& type = *selected;
    double amount = 0;
    if (type.unit != Unit::None && (!read("amount", amount) || amount < type.min || amount > type.max || (type.unit != Unit::Percent && amount != std::trunc(amount)))) {
      edit.setValue("error", glacier::trFormat("Enter a value from {} to {}.", type.min, type.max));
      return;
    }

    double fixed = 0;
    if (type.fixed && (!read("fixed", fixed) || std::abs(fixed) > type.fixed || std::trunc(fixed) != fixed)) {
      edit.setValue("error", glacier::trFormat("Enter a whole number from {} to {}.", -type.fixed, type.fixed));
      return;
    }

    Json updated = index < 0 ? Json::object() : entries[index];
    const bool replace = index < 0 || typeOf(updated) != selected;
    const int choice = target->currentIndex();
    updated["code"] = type.code;
    if (choice >= 0 && choice < int(ids.size())) {
      updated["dataId"] = ids[choice];
    } else if (replace) {
      updated["dataId"] = 0;
    }

    const auto key = isTrait ? "value" : "value1";
    if (type.unit == Unit::Percent) {
      if (replace || display(number(field(updated, key)) * 100) != edit.value("amount")) {
        updated[key] = amount / 100.;
      }
    } else if (replace || type.unit != Unit::None) {
      updated[key] = int(amount);
    }

    if (!isTrait && (replace || type.fixed)) {
      updated["value2"] = int(fixed);
    }

    dialog.accept();
    if (index >= 0 && entries[index] == updated) {
      return;
    }

    if (index < 0) {
      index = int(entries.size());
      entries.push_back(std::move(updated));
    } else {
      entries[index] = std::move(updated);
    }

    refresh(index);
    owner.changed.emit(entries);
  }

  void layout(glacier::Rect area) {
    dialog.layoutIn(area, {660, 392});
    auto body = dialog.contentsRect().inset(glacier::Margins::uniform(12));
    edit.setGeometry(body);
    footer.layout({body.x, body.bottom() - 30, body.width, 30}, {static_cast<glacier::PushButton*>(edit.widget("ok")), static_cast<glacier::PushButton*>(edit.widget("cancel")), nullptr});
  }

  void modal(glacier::render::Renderer& renderer, const glacier::render::InputEvent& e, glacier::Vec2 cursor) {
    using enum glacier::render::InputEventType;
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

  m->target->hidePopup();
  m->dialog.setOpen(false);
  m->entries = entries.is_array() ? entries : Json::array();
  m->isTrait = traits;
  m->refresh(m->entries.empty() ? -1 : 0);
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
    const int row = table->rowAt(cursor);
    table->handleClick(cursor, e.clicks);
    if (row >= 0 && row < table->rowCount() && e.clicks >= 2) {
      m->open(row);
    }

    return true;
  }

  if (isFocused()) {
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
  if (m->target->isPopupVisible()) {
    m->target->renderPopup(renderer, theme);
  }
}
} // namespace editor
