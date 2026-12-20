#include "Editor/Database/ItemEditor.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Widgets/HeaderedGroupBox.hpp"
#include "glacier/Glacier.hpp"

#if ORE_COMPILE_LAYOUTS
#include "Editor/Forms/ItemDamage.hpp"
#include "Editor/Forms/ItemEffects.hpp"
#include "Editor/Forms/ItemForm.hpp"
#include "Editor/Forms/ItemGeneral.hpp"
#include "Editor/Forms/ItemInvocation.hpp"
#include "Editor/Forms/ItemNote.hpp"
#endif

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <climits>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>

namespace editor {
using namespace glacier;
namespace {
using Json = nlohmann::ordered_json;
using Path = Json::json_pointer;
namespace fs = std::filesystem;

enum class Form { Editor, General, Invocation, Damage, Effects, Note };
bool loadForm(JsonLayout& form, Form kind, DiagnosticBag& diagnostics) {
  auto& factory = form.factory();
  factory.registerType<TableView>("TableView");
  factory.registerType<TreeView>("TreeView");
  factory.registerType<SpinBox>("SpinBox");
  factory.registerType<ScriptEditor>("ScriptEditor");
  factory.registerType<ComboBox>("ComboBox");
  factory.registerType("HeaderedGroupBox", [](Widget& parent, const WidgetFactory::Properties& properties) {
    auto* box = parent.emplaceChild<HeaderedGroupBox>(properties.text);
    WidgetFactory::Control control;
    control.widget = box;
    control.setText = [box](std::string title) { box->setTitle(std::move(title)); };
    return control;
  });
#if ORE_COMPILE_LAYOUTS
  const std::array forms{&generated::ItemForm, &generated::ItemGeneral, &generated::ItemInvocation, &generated::ItemDamage, &generated::ItemEffects, &generated::ItemNote};
  return form.load(*forms[size_t(kind)], diagnostics);
#else
  constexpr std::array paths{":/assets/layouts/ItemForm.json",   ":/assets/layouts/ItemGeneral.json", ":/assets/layouts/ItemInvocation.json",
                             ":/assets/layouts/ItemDamage.json", ":/assets/layouts/ItemEffects.json", ":/assets/layouts/ItemNote.json"};
  const auto bytes = Resource::read(paths[size_t(kind)]);
  if (!bytes) {
    diagnostics.error("{}", trFormat("Cannot read {}", paths[size_t(kind)]));
    return false;
  }
  return form.load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
}

// The form's stretch factors determine cell sizes independently of the
// translated captions or the script editor's preferred document size.
void fitCells(Widget& parent) {
  for (const auto& child : parent.children()) {
    if (auto* widget = dynamic_cast<Widget*>(child.get())) {
      widget->setSizePolicy(SizePolicy::ignored());
      if (widget->layout())
        fitCells(*widget);
    }
  }
}

bool readFile(const fs::path& file, std::string& data) {
  std::ifstream input(file, std::ios::binary);
  if (!input)
    return false;
  data.assign(std::istreambuf_iterator<char>(input), {});
  return !input.bad();
}
const Json& field(const Json& value, std::string_view key) {
  static const Json missing;
  const auto it = value.find(key);
  return it == value.end() ? missing : *it;
}
std::string_view text(const Json& value) { return value.is_string() ? std::string_view(value.get_ref<const std::string&>()) : std::string_view{}; }
int integer(const Json& value, int fallback = 0) { return value.is_number_integer() && value >= INT_MIN && value <= INT_MAX ? value.get<int>() : fallback; }
std::string describe(const Json& v) {
  if (v.is_array())
    return trFormat("Array ({})", v.size());
  if (v.is_object())
    return trFormat("Object ({})", v.size());
  return v.is_string() ? std::string(text(v)) : v.dump();
}
std::string effectName(int code) {
  switch (code) {
  case 11:
    return tr("Recover HP");
  case 12:
    return tr("Recover MP");
  case 13:
    return tr("Gain TP");
  case 21:
    return tr("Add State");
  case 22:
    return tr("Remove State");
  case 31:
    return tr("Add Buff");
  case 32:
    return tr("Add Debuff");
  case 33:
    return tr("Remove Buff");
  case 34:
    return tr("Remove Debuff");
  case 41:
    return tr("Escape");
  case 42:
    return tr("Grow");
  case 43:
    return tr("Learn Skill");
  case 44:
    return tr("Common Event");
  default:
    return trFormat("Effect {}", code);
  }
}
} // namespace

struct ItemEditor::Impl {
  struct Change {
    int slot;
    Json item;
  };
  struct Control {
    Widget* widget;
    int offset;
    std::vector<const char*> options;
  };
  struct Section {
    HeaderedGroupBox* box{};
    JsonLayout* form{};
    std::vector<Control> fields;

    bool setup(JsonLayout& parent, const char* id, Form type, DiagnosticBag& diagnostics) {
      box = dynamic_cast<HeaderedGroupBox*>(parent.widget(id));
      if (!box)
        return false;
      form = box->emplaceChild<JsonLayout>();
      if (!loadForm(*form, type, diagnostics))
        return false;
      fitCells(*form->rootWidget());
      form->setSizePolicy(SizePolicy::ignored());
      auto* layout = box->setLayout<VBoxLayout>();
      layout->setMargins({});
      layout->addWidget(form, 1);
      return true;
    }
  };
  JsonLayout* form;
  bool ready{};
  fs::path file;
  std::string source;
  std::string error;
  Json items;
  Json baseline;
  std::set<int> changed;
  std::vector<Change> past;
  std::vector<Change> future;
  std::vector<int> visible;
  std::string query;
  bool nameOnly{};
  bool updating{};
  int slot = -1;
  TableView* list;
  Section general;
  Section invocation;
  Section damage;
  Section effectsForm;
  Section notes;
  ScriptEditor* note;
  TreeView* tree;
  LineEdit* value;
  PushButton* apply;
  PushButton* add;
  PushButton* remove;
  std::vector<ComboBox*> combos;
  std::vector<Path> paths;
  ScopedConnection translation;
  std::set<std::string> expanded{"/effects"};

  explicit Impl(ItemEditor& editor)
  : form(editor.emplaceChild<JsonLayout>()) {
    DiagnosticBag diagnostics;
    if (!setup(diagnostics)) {
      form->setVisible(false);
      error = diagnostics.hasErrors() ? diagnostics.lastError() : tr("Missing or invalid item controls.");
      return;
    }
    ready = true;
    list->setHeaders({tr("Item")});
    list->rowSelected.connect([this](int row) {
      if (!updating && row >= 0 && row < int(visible.size()))
        populate(visible[row]);
    });
    tree->setHeaders({tr("Property"), tr("Value")});
    tree->setBranchLines(TreeView::BranchLines::Solid);
    tree->setBranchRadius(3.f);
    tree->selectionChanged.connect([this](int) {
      if (!updating)
        selectProperty();
    });
    tree->expansionChanged.connect([this](int row, bool open) {
      if (updating || row < 0 || row >= int(paths.size()))
        return;
      const auto key = paths[row].to_string();
      if (open)
        expanded.insert(key);
      else
        expanded.erase(key);
      refreshTree(key);
    });
    apply->clicked.connect([this] { applyValue(); });
    add->clicked.connect([this] {
      if (slot < 0)
        return;
      auto effects = field(items[slot], "effects");
      if (effects.is_null())
        effects = Json::array();
      if (!effects.is_array())
        return;
      const auto key = std::format("/effects/{}", effects.size());
      effects.push_back(Json{{"code", 11}, {"dataId", 0}, {"value1", 0.0}, {"value2", 0.0}});
      expanded.insert("/effects");
      expanded.insert(key);
      update("effects", std::move(effects));
      refreshTree(key);
    });
    remove->clicked.connect([this] {
      const int i = effect();
      if (i < 0)
        return;
      auto effects = items[slot]["effects"];
      effects.erase(effects.begin() + i);
      update("effects", std::move(effects));
      refreshTree("/effects");
    });
    note->textChanged.connect([this](auto) { update("note", std::string(note->text())); });
    translation = translations().changed.connectScoped([this] {
      list->setHeaders({tr("Item")});
      tree->setHeaders({tr("Property"), tr("Value")});
      updating = true;
      for (const auto* section : {&general, &invocation, &damage}) {
        for (const auto& f : section->fields) {
          if (auto* box = dynamic_cast<ComboBox*>(f.widget)) {
            const int selected = box->currentIndex();
            std::vector<std::string> translated;
            for (const auto* option : f.options)
              translated.push_back(tr(option));
            box->setItems(std::move(translated));
            box->setCurrentIndex(selected);
          }
        }
      }
      updating = false;
      if (slot >= 0) {
        const auto* path = selectedPath();
        const std::string draft(value->text());
        refreshTree(path ? path->to_string() : "");
        if (value->isEnabled())
          value->setText(draft);
      }
    });
    populate(-1);
  }
  bool setup(DiagnosticBag& diagnostics) {
    if (!loadForm(*form, Form::Editor, diagnostics))
      return false;
    fitCells(*form->rootWidget());
    list = dynamic_cast<TableView*>(form->widget("items"));
    if (!list || !general.setup(*form, "general", Form::General, diagnostics) || !invocation.setup(*form, "invocation", Form::Invocation, diagnostics) ||
        !damage.setup(*form, "damage", Form::Damage, diagnostics) || !effectsForm.setup(*form, "effects", Form::Effects, diagnostics) || !notes.setup(*form, "notes", Form::Note, diagnostics))
      return false;

    note = dynamic_cast<ScriptEditor*>(notes.form->widget("note"));
    tree = dynamic_cast<TreeView*>(effectsForm.form->widget("itemProperties"));
    value = dynamic_cast<LineEdit*>(effectsForm.form->widget("propertyValue"));
    apply = dynamic_cast<PushButton*>(effectsForm.form->widget("applyProperty"));
    add = dynamic_cast<PushButton*>(effectsForm.form->widget("addEffect"));
    remove = dynamic_cast<PushButton*>(effectsForm.form->widget("removeEffect"));
    if (!note || !tree || !value || !apply || !add || !remove)
      return false;

    if (!bind<LineEdit>(general, "name") || !bind<ScriptEditor>(general, "description") || !bind<CheckBox>(general, "consumable") || !bind<SpinBox>(general, "iconIndex") ||
        !bind<SpinBox>(general, "price"))
      return false;
    for (auto* key : {"speed", "successRate", "repeats", "tpGain", "animationId"})
      if (!bind<SpinBox>(invocation, key))
        return false;
    if (!bind<LineEdit>(damage, "formula") || !bind<CheckBox>(damage, "critical") || !bind<SpinBox>(damage, "variance") || !bind<SpinBox>(damage, "elementId"))
      return false;
    if (!combo(general, "itypeId", {trNoop("Regular Item"), trNoop("Key Item"), trNoop("Hidden Item A"), trNoop("Hidden Item B")}, 1))
      return false;
    if (!combo(general, "scope",
               {trNoop("None"), trNoop("One Enemy"), trNoop("All Enemies"), trNoop("One Random Enemy"), trNoop("Two Random Enemies"), trNoop("Three Random Enemies"), trNoop("Four Random Enemies"),
                trNoop("One Ally"), trNoop("All Allies"), trNoop("One Ally (Dead)"), trNoop("All Allies (Dead)"), trNoop("The User"), trNoop("One Ally (Any)"), trNoop("All Allies (Any)"),
                trNoop("Everyone")}))
      return false;
    if (!combo(general, "occasion", {trNoop("Always"), trNoop("Battle Screen"), trNoop("Menu Screen"), trNoop("Never")}))
      return false;
    if (!combo(invocation, "hitType", {trNoop("Certain Hit"), trNoop("Physical Attack"), trNoop("Magical Attack")}))
      return false;
    return combo(damage, "type", {trNoop("None"), trNoop("HP Damage"), trNoop("MP Damage"), trNoop("HP Recovery"), trNoop("MP Recovery"), trNoop("HP Drain"), trNoop("MP Drain")});
  }
  template <class T>
  T* bind(Section& section, const char* key, int offset = 0) {
    auto* w = dynamic_cast<T*>(section.form->widget(key));
    if (!w)
      return nullptr;
    section.fields.push_back({w, offset, {}});
    const auto change = [this, key, nested = &section == &damage](Json next) {
      if (updating || slot < 0)
        return;
      if (!nested) {
        update(key, std::move(next));
        return;
      }
      auto data = field(items[slot], "damage");
      if (data.is_null())
        data = Json::object();
      if (!data.is_object())
        return;
      data[key] = std::move(next);
      update("damage", std::move(data));
    };
    if constexpr (std::is_same_v<T, CheckBox>)
      w->toggled.connect([change](bool checked) { change(checked); });
    else if constexpr (std::is_same_v<T, SpinBox>)
      w->valueChanged.connect([change](int v) { change(v); });
    else if constexpr (std::is_same_v<T, ComboBox>)
      w->currentIndexChanged.connect([change, offset](int i) {
        if (i >= 0)
          change(i + offset);
      });
    else
      w->textChanged.connect([change, w](auto) { change(std::string(w->text())); });
    return w;
  }
  bool combo(Section& section, const char* key, std::initializer_list<const char*> options, int offset = 0) {
    auto* box = bind<ComboBox>(section, key, offset);
    if (!box)
      return false;
    section.fields.back().options = options;
    combos.push_back(box);
    for (auto* option : options)
      box->addItem(tr(option));
    return true;
  }
  bool fail(std::string message) {
    error = std::move(message);
    return false;
  }
  void track(int row) {
    if (items[row] == baseline[row])
      changed.erase(row);
    else
      changed.insert(row);
  }
  std::string label(int row) const { return std::format("{:04}: {}", integer(field(items[row], "id"), row), text(field(items[row], "name"))); }
  void update(const std::string& key, Json next) {
    if (updating || slot < 0 || field(items[slot], key) == next)
      return;
    if (past.size() >= 256)
      past.erase(past.begin());
    past.push_back({slot, items[slot]});
    future.clear();
    items[slot][key] = std::move(next);
    track(slot);
    if (key == "name")
      list->setCellText(list->selectedRow(), 0, label(slot));
  }
  void populate(int row) {
    for (auto* combo : combos)
      combo->hidePopup();
    slot = row;
    if (!ready)
      return;
    for (auto* box : {general.box, invocation.box, damage.box, effectsForm.box, notes.box})
      box->setVisible(row >= 0);
    form->setGeometry(form->geometry());
    if (row < 0)
      return;
    updating = true;
    const auto& item = items[row];
    for (const auto* section : {&general, &invocation, &damage}) {
      for (const auto& f : section->fields) {
        const auto& v = field(section == &damage ? field(item, "damage") : item, f.widget->objectName());
        if (auto* w = dynamic_cast<LineEdit*>(f.widget))
          w->setText(std::string(text(v)));
        else if (auto* w = dynamic_cast<ScriptEditor*>(f.widget))
          w->setText(std::string(text(v)));
        else if (auto* w = dynamic_cast<SpinBox*>(f.widget))
          w->setValue(integer(v));
        else if (auto* w = dynamic_cast<CheckBox*>(f.widget))
          w->setChecked(v == true);
        else if (auto* w = dynamic_cast<ComboBox*>(f.widget))
          w->setCurrentIndex(integer(v) - f.offset);
      }
    }
    note->setText(std::string(text(field(item, "note"))));
    updating = false;
    refreshTree("/effects");
  }
  void refresh(int row) {
    updating = true;
    list->clearRows();
    visible.clear();
    int selected = 0;
    for (int i = 1; i < int(items.size()); ++i) {
      if (!items[i].is_object())
        continue;
      const auto title = label(i);
      const auto haystack = nameOnly ? text(field(items[i], "name")) : std::string_view(title);
      if (!query.empty() && std::ranges::search(haystack, query, [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }).empty())
        continue;
      if (row == i)
        selected = int(visible.size());
      visible.push_back(i);
      list->addRow({title});
    }
    if (!visible.empty())
      list->setSelectedRow(selected);
    updating = false;
    populate(visible.empty() ? -1 : visible[selected]);
  }
  void append(TreeNode& node, const Path& path, const Json& data, bool shown) {
    if (shown)
      paths.push_back(path);
    node.expanded = expanded.contains(path.to_string());
    node.columns.push_back(describe(data));
    if (!data.is_structured())
      return;
    for (const auto& [key, child] : data.items()) {
      auto& entry = node.children.emplace_back();
      if (path.to_string() == "/effects")
        entry.label = key + ": " + effectName(integer(field(child, "code")));
      else if (data.is_array())
        entry.label = "[" + key + "]";
      else if (key == "formula")
        entry.label = tr("formula");
      else if (key == "critical")
        entry.label = tr("Critical");
      else if (key == "type")
        entry.label = tr("Type");
      else if (key == "variance")
        entry.label = tr("Variance");
      else if (key == "code")
        entry.label = tr("Code");
      else if (key == "elementId")
        entry.label = tr("Element");
      else if (key == "dataId")
        entry.label = tr("Data ID");
      else if (key == "value1")
        entry.label = tr("Value 1");
      else if (key == "value2")
        entry.label = tr("Value 2");
      else
        entry.label = key;
      append(entry, path / key, child, shown && node.expanded);
    }
  }
  void refreshTree(const std::string& key) {
    updating = true;
    tree->clear();
    paths.clear();
    const auto& item = items[slot];
    if (item.contains("effects"))
      append(tree->addRootItem(tr("Effects")), Path("/effects"), item["effects"], true);
    const auto found = std::ranges::find(paths, Path(key));
    if (found != paths.end())
      tree->setSelectedRow(int(found - paths.begin()));
    updating = false;
    selectProperty();
  }
  const Path* selectedPath() const {
    const int row = tree->selectedRow();
    return slot >= 0 && row >= 0 && row < int(paths.size()) ? &paths[row] : nullptr;
  }
  int effect() const {
    const auto* path = selectedPath();
    if (!path || !field(items[slot], "effects").is_array())
      return -1;
    const auto key = path->to_string();
    if (!key.starts_with("/effects/"))
      return -1;
    int i = -1;
    const auto parsed = std::from_chars(key.data() + 9, key.data() + key.size(), i);
    return parsed.ec == std::errc{} && i >= 0 && i < int(items[slot]["effects"].size()) ? i : -1;
  }
  void selectProperty() {
    const auto* path = selectedPath();
    static const Json missing;
    const auto& data = path ? items[slot][*path] : missing;
    const bool editable = data.is_number() || data.is_string() || data.is_boolean();
    value->setEnabled(editable && !data.is_boolean());
    value->setText(editable ? describe(data) : "");
    apply->setText(data.is_boolean() ? tr("Toggle") : tr("Apply"));
    apply->setEnabled(editable);
    remove->setEnabled(effect() >= 0);
    add->setEnabled(!items[slot].contains("effects") || items[slot]["effects"].is_array() || items[slot]["effects"].is_null());
  }
  void applyValue() {
    const auto* path = selectedPath();
    if (!path || !apply->isEnabled())
      return;
    const auto& original = items[slot][*path];
    Json next;
    if (original.is_boolean())
      next = !original.get<bool>();
    else if (original.is_string())
      next = std::string(value->text());
    else {
      next = Json::parse(value->text(), nullptr, false);
      if (!next.is_number() || (original.is_number_integer() && !next.is_number_integer())) {
        fail(tr("Enter a valid number."));
        return;
      }
    }
    const auto selected = path->to_string();
    constexpr auto key = "effects";
    auto copy = items[slot];
    copy[*path] = std::move(next);
    update(key, std::move(copy[key]));
    error.clear();
    refreshTree(selected);
  }
};
ItemEditor::ItemEditor()
: m(std::make_unique<Impl>(*this)) {}
ItemEditor::~ItemEditor() = default;
bool ItemEditor::load(const fs::path& file) {
  std::string source;
  if (!m->ready)
    return false;
  if (!readFile(file, source))
    return m->fail(tr("Cannot read Items.json."));
  auto parsed = Json::parse(source, nullptr, false);
  if (!parsed.is_array() || parsed.empty() || !parsed[0].is_null() || std::ranges::any_of(parsed, [](const Json& v) { return !v.is_object() && !v.is_null(); }))
    return m->fail(tr("Invalid item database."));
  m->items = std::move(parsed);
  m->file = file;
  m->source = std::move(source);
  m->query.clear();
  m->error.clear();
  m->past.clear();
  m->future.clear();
  checkpoint();
  m->refresh(1);
  return true;
}
void ItemEditor::checkpoint() {
  m->baseline = m->items;
  m->changed.clear();
}
bool ItemEditor::save() {
  m->error.clear();
  if (m->file.empty())
    return m->fail(tr("No item database loaded."));
  if (!isModified())
    return true;
  auto temporary = m->file;
  temporary += std::format(".saving-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  std::ofstream output(temporary, std::ios::binary | std::ios::noreplace);
  if (!output)
    return m->fail(tr("Cannot create a temporary item file."));
  auto bytes = m->items.dump(m->source.contains("\n    ") ? 4 : -1, ' ', false, Json::error_handler_t::ignore);
  if (m->source.ends_with('\n'))
    bytes += '\n';
  output << bytes;
  output.close();
  std::error_code ec;
  std::string current;
  if (!output || Json::parse(bytes, nullptr, false) != m->items)
    m->error = tr("Could not write Items.json.");
  else if (!readFile(m->file, current) || current != m->source)
    m->error = tr("Items.json changed outside the editor. Reload before saving.");
  else if (fs::rename(temporary, m->file, ec); ec)
    m->error = tr("Could not replace Items.json.");
  if (!m->error.empty()) {
    fs::remove(temporary, ec);
    return false;
  }
  m->source = std::move(bytes);
  checkpoint();
  return true;
}
bool ItemEditor::isModified() const { return !m->changed.empty(); }
const std::string& ItemEditor::error() const { return m->error; }
bool ItemEditor::canUndo() const { return !m->past.empty(); }
bool ItemEditor::canRedo() const { return !m->future.empty(); }
void ItemEditor::undo(bool redo) {
  auto& from = redo ? m->future : m->past;
  if (from.empty())
    return;
  auto& to = redo ? m->past : m->future;
  const int slot = from.back().slot;
  to.push_back({slot, std::move(m->items[slot])});
  m->items[slot] = std::move(from.back().item);
  from.pop_back();
  m->track(slot);
  m->refresh(slot);
}
void ItemEditor::discard() {
  if (!m->ready)
    return;
  m->items = m->baseline;
  m->changed.clear();
  m->past.clear();
  m->future.clear();
  m->error.clear();
  m->refresh(m->slot);
}
int ItemEditor::selectedId() const { return m->slot < 0 ? -1 : integer(field(m->items[m->slot], "id"), m->slot); }
std::string_view ItemEditor::name() const { return m->slot < 0 ? std::string_view{} : text(field(m->items[m->slot], "name")); }
void ItemEditor::filter(std::string_view query, bool nameOnly) {
  if (!m->ready)
    return;
  if (m->query == query && m->nameOnly == nameOnly)
    return;
  m->query = query;
  m->nameOnly = nameOnly;
  m->refresh(m->slot);
}
bool ItemEditor::selectItem(int id) {
  const auto it = std::ranges::find_if(m->visible, [&](int slot) { return integer(field(m->items[slot], "id"), slot) == id; });
  if (it == m->visible.end())
    return false;
  const int row = int(it - m->visible.begin());
  m->list->setSelectedRow(row);
  m->list->scrollToRow(row);
  return true;
}
void ItemEditor::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  if (!m->ready)
    return;
  const auto listWidth = util::clamp(rect.width * .24f, 145.f, 260.f);
  m->list->setFixedWidth(listWidth);
  const float labelWidth = util::min(103.f, ((rect.width - listWidth - 12) * .5f - 12) * .36f);
  for (auto* section : {&m->general, &m->invocation, &m->damage}) {
    for (const auto& row : section->form->rootWidget()->children())
      if (!row->children().empty())
        if (auto* label = dynamic_cast<Label*>(row->children().front().get()))
          label->setFixedWidth(util::max(0.f, labelWidth));
  }
  m->form->setGeometry(rect);
  m->tree->setFirstColumnWidth(m->tree->geometry().width * .58f);
}
bool ItemEditor::handle(render::Renderer& renderer, const render::InputEvent& event, Vec2 cursor) {
  using enum render::InputEventType;
  if (!m->ready || !isVisible())
    return false;
  if (m->list->handleScrollBarEvent(event))
    return true;
  if (event.type == MouseWheel && m->list->handleWheel(event.y, cursor))
    return true;
  if (event.type == MouseMove)
    m->list->handleMouseMove(cursor);
  if (event.type == MouseDown && event.button == 1 && m->list->handleClick(cursor))
    return true;
  if (m->slot < 0)
    return false;
  if (event.type == KeyEnter && m->value->isFocused()) {
    m->applyValue();
    return true;
  }
  if (m->tree->handleEvent(event))
    return true;
  for (auto* widget : FocusChain(*this).tabStops()) {
    if (event.type == MouseMove) {
      widget->setHovered(widget->geometry().contains(cursor));
      if (auto* spin = dynamic_cast<SpinBox*>(widget))
        spin->handleMouseMove(cursor);
    }
    if (event.type == MouseDown && event.button == 1 && widget->geometry().contains(cursor)) {
      if (auto* combo = dynamic_cast<ComboBox*>(widget)) {
        combo->showPopup(renderer);
        return true;
      }
      if (auto* spin = dynamic_cast<SpinBox*>(widget))
        return spin->handleClick(cursor);
      if (auto* button = dynamic_cast<AbstractButton*>(widget)) {
        button->click();
        return true;
      }
    }
    if (auto* script = dynamic_cast<ScriptEditor*>(widget); script && script->isFocused() && script->handleEvent(event))
      return true;
  }
  return false;
}
bool ItemEditor::handlePopup(const render::InputEvent& event) {
  for (auto* combo : m->combos)
    if (combo->isPopupVisible())
      return combo->handlePopupEvent(event);
  return false;
}
void ItemEditor::hidePopup() {
  for (auto* combo : m->combos)
    combo->hidePopup();
}
void ItemEditor::pollPopups() {
  for (auto* combo : m->combos)
    combo->pollPopupEvents();
}
void ItemEditor::renderPopups(render::Renderer& renderer, const Theme& theme) {
  for (auto* combo : m->combos)
    if (combo->isPopupVisible())
      combo->renderPopup(renderer, theme);
}
} // namespace editor
