#include "Editor/Database/EffectList.hpp"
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
using namespace glacier;
namespace {
using Json = nlohmann::ordered_json;
enum class Unit { None, Percent, Points, Turns };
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
constexpr Type effects[]{{0, 11, trNoop("Recover HP"), {}, Unit::Percent, -100, 100, 0, 999999},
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
constexpr Type traits[]{{0, 11, trNoop("Element Rate"), "elements", Unit::Percent, 0, 1000, 100},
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
int id(const Json& value) { return value.is_number_integer() && value >= INT_MIN && value <= INT_MAX ? value.get<int>() : 0; }
double number(const Json& value) { return value.is_number() ? value.get<double>() : 0; }
std::string display(double v) { return std::format("{:.10g}", v); }
Json load(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file)
    return {};
  return Json::parse(file, nullptr, false);
}
void fit(Widget& root) {
  for (auto& child : root.children()) {
    if (auto* widget = dynamic_cast<Widget*>(child.get())) {
      widget->setSizePolicy(SizePolicy::ignored());
      fit(*widget);
    }
  }
}
Rect viewport(render::Renderer& renderer) {
  const auto& dm = renderer.window().displayMetrics();
  return {0, 0, dm.logicalViewportWidth(), dm.logicalViewportHeight()};
}
bool loadForms(JsonLayout& list, JsonLayout& edit) {
  DiagnosticBag diagnostics;
  list.factory().registerType<TableView>("TableView");
  edit.factory().registerType<TableView>("TableView");
  edit.factory().registerType<ComboBox>("ComboBox");
  edit.factory().registerType<TabWidget>("TabWidget");
#if ORE_COMPILE_LAYOUTS
  return list.load(generated::EffectListForm, diagnostics) && edit.load(generated::EffectEntryForm, diagnostics);
#else
  auto read = [&](JsonLayout& form, std::string_view path) {
    auto bytes = Resource::read(path);
    return bytes && form.load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
  };
  return read(list, ":/assets/layouts/EffectListForm.json") && read(edit, ":/assets/layouts/EffectEntryForm.json");
#endif
}
} // namespace

void EffectChoices::setProject(const std::filesystem::path& path, const nlohmann::ordered_json* events) {
  if (!events && m_project == path)
    return;
  m_project = path;
  m_names.clear();
  m_mz = false;
  if (path.empty()) {
    changed.emit();
    return;
  }
  const auto system = load(path / "System.json");
  m_mz = system.contains("advanced");
  auto names = [&](const char* key, const Json& array) {
    if (!array.is_array())
      return;
    auto& values = m_names[key];
    for (auto& entry : array) {
      const auto& label = entry.is_object() ? field(entry, "name") : entry;
      values.push_back(label.is_string() ? label.get<std::string>() : std::string{});
    }
  };
  for (const auto* key : {"elements", "skillTypes", "weaponTypes", "armorTypes", "equipTypes"})
    names(key, field(system, key));
  names("states", readRecordNames(path / "States.json"));
  names("skills", readRecordNames(path / "Skills.json"));
  if (events)
    names("commonEvents", *events);
  else
    names("commonEvents", readRecordNames(path / "CommonEvents.json"));
  changed.emit();
}

struct EffectList::Impl {
  EffectList& owner;
  JsonLayout list;
  JsonLayout edit;
  Dialog dialog{""};
  DialogButtonBox footer;
  TableView* table{};
  TableView* types{};
  ComboBox* target{};
  TabWidget* categories{};
  std::map<std::string, std::vector<std::string>, std::less<>> choices;
  std::shared_ptr<EffectChoices> project;
  ScopedConnection projectChanged;
  std::vector<int> ids;
  std::vector<const Type*> group;
  Json entries;
  int index = -1;
  const Type* selected{};
  bool isTrait = false;
  bool updating = false;
  bool ready = false;
  ScopedConnection translation;
  Impl(EffectList& widget, std::shared_ptr<EffectChoices> shared)
  : owner(widget)
  , project(shared ? std::move(shared) : std::make_shared<EffectChoices>()) {
    dialog.setOpen(false);
    if (!loadForms(list, edit))
      return;
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(list, "EffectListForm");
    LiveLayouts::track(edit, "EffectEntryForm");
#endif
    fit(list);
    fit(edit);
    table = dynamic_cast<TableView*>(list.widget("entries"));
    types = dynamic_cast<TableView*>(edit.widget("types"));
    categories = dynamic_cast<TabWidget*>(edit.widget("categories"));
    target = dynamic_cast<ComboBox*>(edit.widget("target"));
    if (!table || !types || !categories || !target)
      return;
    table->setHeaders({tr("Type"), tr("Content")});
    table->setDummyRow(TableView::DummyRowMode::DoubleClick, tr("Add…"));
    table->dummyRowActivated.connect([this] { open(-1); });
    types->setHeaders({tr("Type")});
    list.action.connect([this](const JsonLayoutEvent& e) {
      if (e.id == "add")
        open(-1);
      if (e.id == "edit")
        open(table->selectedRow());
      if (e.id == "remove")
        remove();
    });
    edit.action.connect([this](const JsonLayoutEvent& e) {
      if (e.id == "ok")
        accept();
      if (e.id == "cancel")
        dialog.reject();
      if (e.id == "amountLess" || e.id == "amountMore")
        step("amount", e.id == "amountMore" ? 1 : -1);
      if (e.id == "fixedLess" || e.id == "fixedMore")
        step("fixed", e.id == "fixedMore" ? 1 : -1);
    });
    categories->currentChanged.connect([this](int category) {
      if (!updating)
        showGroup(category, nullptr);
    });
    types->rowSelected.connect([this](int row) {
      if (!updating && row >= 0 && row < int(group.size()))
        configure(group[row]);
    });
    table->rowSelected.connect([this](int) { buttons(); });
    ready = true;
    projectChanged = project->changed.connectScoped([this] { refresh(table->selectedRow()); });
    translation = translations().changed.connectScoped([this] {
      table->setHeaders({tr("Type"), tr("Content")});
      types->setHeaders({tr("Type")});
      table->setDummyRow(TableView::DummyRowMode::DoubleClick, tr("Add…"));
      refresh(table->selectedRow());
    });
  }
  std::span<const Type> schema() const { return isTrait ? std::span<const Type>(traits) : std::span<const Type>(effects); }
  const Type* typeOf(const Json& entry) const {
    const int code = id(field(entry, "code"));
    for (const auto& type : schema())
      if (type.code == code)
        return &type;
    return nullptr;
  }
  void labels() {
    choices["params"] = {tr("Max HP"), tr("Max MP"), tr("Attack"), tr("Defense"), tr("Magic Attack"), tr("Magic Defense"), tr("Agility"), tr("Luck")};
    choices["extra"] = {tr("Hit Rate"),         tr("Evasion Rate"),   tr("Critical Rate"),   tr("Critical Evasion"), tr("Magic Evasion"),
                        tr("Magic Reflection"), tr("Counter Attack"), tr("HP Regeneration"), tr("MP Regeneration"),  tr("TP Regeneration")};
    choices["specialParams"] = {tr("Target Rate"),    tr("Guard Effect"),    tr("Recovery Effect"), tr("Pharmacology"), tr("MP Cost Rate"),
                                tr("TP Charge Rate"), tr("Physical Damage"), tr("Magical Damage"),  tr("Floor Damage"), tr("Experience Rate")};
    choices["special"] = {tr("Escape")};
    choices["slot"] = {tr("Normal"), tr("Dual Wield")};
    choices["flag"] = {tr("Auto Battle"), tr("Guard"), tr("Substitute"), tr("Preserve TP")};
    choices["collapse"] = {tr("Normal"), tr("Boss"), tr("Instant"), tr("No Disappear")};
    choices["ability"] = {tr("Encounter Half"), tr("Encounter None"), tr("Cancel Surprise"), tr("Raise Preemptive"), tr("Gold Double"), tr("Drop Item Double")};
  }
  const std::vector<std::string>& choiceNames(std::string_view source) const {
    if (const auto it = choices.find(source); it != choices.end())
      return it->second;
    const auto& names = project->names();
    if (const auto it = names.find(source); it != names.end())
      return it->second;
    static const std::vector<std::string> empty;
    return empty;
  }
  std::string name(const Type& type, int dataId) const {
    if (type.source.empty())
      return {};
    if (!isTrait && type.code == 21 && dataId == 0)
      return tr("Normal Attack");
    const auto& values = choiceNames(type.source);
    if (dataId >= 0 && dataId < int(values.size()) && !values[dataId].empty())
      return values[dataId];
    return std::format("#{}", dataId);
  }
  std::string content(const Type& type, const Json& entry) const {
    auto text = name(type, id(field(entry, "dataId")));
    if (type.unit == Unit::None)
      return text;
    if (!text.empty())
      text += "  ";
    const auto value = number(field(entry, isTrait ? "value" : "value1"));
    if (type.unit == Unit::Percent)
      text += display(value * 100) + "%";
    else if (type.unit == Unit::Turns)
      text += trFormat("{} turns", display(value));
    else
      text += display(value);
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
      if (type)
        table->addRow({tr(type->title), content(*type, entry)});
      else
        table->addRow({trFormat("Code {}", id(field(entry, "code"))), entry.dump()});
    }
    table->setSelectedRow(row);
    if (row >= 0)
      table->scrollToRow(row);
    buttons();
  }
  void remove() {
    const int row = table->selectedRow();
    if (row < 0 || row >= int(entries.size()))
      return;
    entries.erase(size_t(row));
    refresh(util::min(row, int(entries.size()) - 1));
    owner.changed.emit(entries);
  }
  void open(int row) {
    if (!entries.is_array() || row >= int(entries.size()))
      return;
    index = row;
    const auto* choice = row < 0 ? &schema().front() : typeOf(entries[row]);
    if (!choice)
      return;
    updating = true;
    while (categories->count())
      categories->removeTab(0);
    if (isTrait) {
      for (auto* label : {trNoop("Rate"), trNoop("Param"), trNoop("Attack"), trNoop("Skill"), trNoop("Equip"), trNoop("Other")})
        categories->addTab(tr(label));
    } else {
      for (auto* label : {trNoop("Recover"), trNoop("State"), trNoop("Param"), trNoop("Other")})
        categories->addTab(tr(label));
    }
    categories->setCurrentIndex(choice->category);
    updating = false;
    showGroup(choice->category, choice);
    dialog.setTitle(isTrait ? tr("Traits") : tr("Effects"));
    dialog.setOpen(true);
  }
  void showGroup(int category, const Type* choice) {
    updating = true;
    types->clearRows();
    group.clear();
    int row = 0;
    for (auto& type : schema()) {
      if (category != type.category)
        continue;
      if (isTrait && type.code == 35 && !project->isMZ() && choice != &type)
        continue;
      if (choice == &type)
        row = int(group.size());
      group.push_back(&type);
      types->addRow({tr(type.title)});
    }
    types->setSelectedRow(row);
    updating = false;
    if (!group.empty())
      configure(group[row]);
  }
  void configure(const Type* type) {
    selected = type;
    const bool existing = index >= 0 && typeOf(entries[index]) == type;
    const Json empty;
    const auto& entry = existing ? entries[index] : empty;
    const auto source = type->source;
    const int dataId = id(field(entry, "dataId"));
    ids.clear();
    std::vector<std::string> options;
    auto append = [&](int value) {
      ids.push_back(value);
      options.push_back(name(*type, value));
    };
    if (!source.empty()) {
      const int first = (source == "states" && (isTrait || type->code != 21)) || source == "elements" || source.ends_with("Types") || source == "skills" || source == "commonEvents" ? 1 : 0;
      const auto& values = choiceNames(source);
      for (int i = first; i < int(values.size()); ++i)
        append(i);
      if (existing && std::ranges::find(ids, dataId) == ids.end())
        append(dataId);
      if (ids.empty())
        append(first);
    }
    target->setItems(std::move(options));
    if (auto it = std::ranges::find(ids, dataId); existing && it != ids.end())
      target->setCurrentIndex(int(it - ids.begin()));
    target->setVisible(!source.empty());
    edit.widget("targetLabel")->setVisible(!source.empty());
    edit.setValue("targetLabel", tr(type->title));
    const bool amount = type->unit != Unit::None;
    edit.widget("amountLabel")->setVisible(amount);
    edit.widget("amount")->parentWidget()->setVisible(amount);
    edit.widget("fixedLabel")->setVisible(type->fixed != 0);
    edit.widget("fixed")->parentWidget()->setVisible(type->fixed != 0);
    const auto label = type->unit == Unit::Percent ? tr("Rate (%)") : type->unit == Unit::Turns ? tr("Turns") : tr("Value");
    edit.setValue("amountLabel", trFormat("{}  ({} to {})", label, type->min, type->max));
    edit.setValue("fixedLabel", tr("Fixed amount"));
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
    if (!selected)
      return;
    double v = 0;
    if (!read(key, v))
      v = 0;
    const int min = key == "fixed" ? -selected->fixed : selected->min;
    const int max = key == "fixed" ? selected->fixed : selected->max;
    edit.setValue(key, display(util::clamp(v + delta, double(min), double(max))));
  }
  void accept() {
    if (!selected)
      return;
    const auto& type = *selected;
    double amount = 0;
    if (type.unit != Unit::None && (!read("amount", amount) || amount < type.min || amount > type.max || (type.unit != Unit::Percent && amount != std::trunc(amount)))) {
      edit.setValue("error", trFormat("Enter a value from {} to {}.", type.min, type.max));
      return;
    }
    double fixed = 0;
    if (type.fixed && (!read("fixed", fixed) || std::abs(fixed) > type.fixed || std::trunc(fixed) != fixed)) {
      edit.setValue("error", trFormat("Enter a whole number from {} to {}.", -type.fixed, type.fixed));
      return;
    }
    Json updated = index < 0 ? Json::object() : entries[index];
    const bool replace = index < 0 || typeOf(updated) != selected;
    const int choice = target->currentIndex();
    updated["code"] = type.code;
    if (choice >= 0 && choice < int(ids.size()))
      updated["dataId"] = ids[choice];
    else if (replace)
      updated["dataId"] = 0;
    const auto key = isTrait ? "value" : "value1";
    if (type.unit == Unit::Percent) {
      if (replace || display(number(field(updated, key)) * 100) != edit.value("amount"))
        updated[key] = amount / 100.;
    } else if (replace || type.unit != Unit::None)
      updated[key] = int(amount);
    if (!isTrait && (replace || type.fixed))
      updated["value2"] = int(fixed);
    dialog.accept();
    if (index >= 0 && entries[index] == updated)
      return;
    if (index < 0) {
      index = int(entries.size());
      entries.push_back(std::move(updated));
    } else
      entries[index] = std::move(updated);
    refresh(index);
    owner.changed.emit(entries);
  }
  void layout(Rect area) {
    dialog.layoutIn(area, {660, 392});
    auto body = dialog.contentsRect().inset(Margins::uniform(12));
    edit.setGeometry(body);
    footer.layout({body.x, body.bottom() - 30, body.width, 30}, {static_cast<PushButton*>(edit.widget("ok")), static_cast<PushButton*>(edit.widget("cancel")), nullptr});
  }
  void modal(render::Renderer& renderer, const render::InputEvent& e, Vec2 cursor) {
    using enum render::InputEventType;
    if (target->isPopupVisible() && target->handlePopupEvent(e))
      return;
    const auto area = viewport(renderer);
    layout(area);
    if (dialog.handleMove(e, area))
      return;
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
    if (categories->handleEvent(e) || types->handleScrollBarEvent(e))
      return;
    if (e.type == MouseWheel && types->handleWheel(e.y, cursor))
      return;
    if (e.type == MouseDown && e.button == 1 && types->handleClick(cursor))
      return;
    if (e.type == MouseMove)
      types->handleMouseMove(cursor);
    edit.handleEvent(e);
  }
};

EffectList::EffectList(std::shared_ptr<EffectChoices> choices)
: m(std::make_unique<Impl>(*this, std::move(choices))) {
  setTabStop(true);
}
EffectList::~EffectList() = default;
std::shared_ptr<EffectChoices> EffectList::choices() const { return m->project; }
void EffectList::setProject(const std::filesystem::path& path, const nlohmann::ordered_json* events) { m->project->setProject(path, events); }
void EffectList::setEntries(bool traits, const Json& entries) {
  if (!m->ready)
    return;
  if (m->entries == entries && m->isTrait == traits)
    return;
  m->target->hidePopup();
  m->dialog.setOpen(false);
  m->entries = entries.is_array() ? entries : Json::array();
  m->isTrait = traits;
  m->refresh(m->entries.empty() ? -1 : 0);
}
void EffectList::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  if (!m->ready)
    return;
  m->list.setGeometry(rect);
  m->table->setFirstColumnWidth(rect.width * .42f);
}
bool EffectList::isEditing() const { return m->dialog.isOpen(); }
void EffectList::poll() {
  if (isEditing())
    m->target->pollPopupEvents();
}
bool EffectList::handle(render::Renderer& renderer, const render::InputEvent& e, Vec2 cursor) {
  using enum render::InputEventType;
  if (!m->ready || !isEnabled() || !isVisible())
    return false;
  if (isEditing()) {
    m->modal(renderer, e, cursor);
    return true;
  }
  if (e.type == MouseDown)
    setFocused(geometry().contains(cursor));
  auto* table = m->table;
  if (table->handleScrollBarEvent(e))
    return true;
  if (e.type == MouseWheel && table->handleWheel(e.y, cursor))
    return true;
  if (e.type == MouseMove)
    table->handleMouseMove(cursor);
  if (e.type == MouseDown && e.button == 1 && table->geometry().contains(cursor)) {
    const int row = table->rowAt(cursor);
    table->handleClick(cursor, e.clicks);
    if (row >= 0 && row < table->rowCount() && e.clicks >= 2)
      m->open(row);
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
      const int next = util::clamp(row + (e.type == KeyUp ? -1 : 1), 0, table->rowCount() - 1);
      table->setSelectedRow(next);
      table->scrollToRow(next);
      return true;
    }
  }
  return m->list.handleEvent(e);
}
void EffectList::paint(render::Renderer& renderer, const Theme& theme) {
  if (m->ready)
    m->list.render(renderer, theme);
}
void EffectList::renderOverlay(render::Renderer& renderer, const Theme& theme) {
  if (!isEditing())
    return;
  const auto area = viewport(renderer);
  m->layout(area);
  renderer.drawRectFilled(area, Color::fromHex(0, .36f));
  m->dialog.render(renderer, theme);
  m->edit.render(renderer, theme);
  if (m->target->isPopupVisible())
    m->target->renderPopup(renderer, theme);
}
} // namespace editor
