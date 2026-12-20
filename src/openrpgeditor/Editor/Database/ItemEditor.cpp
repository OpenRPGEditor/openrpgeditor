#include "Editor/Database/ItemEditor.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Widgets/HeaderedGroupBox.hpp"
#include "glacier/Glacier.hpp"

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
    Label* caption;
    Widget* widget;
    int offset;
    const char* title;
    std::vector<const char*> options;
  };
  struct Section {
    HeaderedGroupBox* box{};
    std::vector<Control> fields;
    void layout(const Rect& rect) {
      box->setGeometry(rect);
      const auto g = box->contentsRect();
      const float step = g.height / (fields.size() + (fields.size() == 8 ? 1 : 0));
      const float width = util::min(103.f, g.width * .36f);
      float y = g.y;
      for (auto& f : fields) {
        const auto height = step * (f.widget->objectName() == "description" ? 2 : 1);
        f.caption->setGeometry({g.x, y, width, util::min(step, 30.f)});
        f.widget->setGeometry({g.x + width, y, g.width - width, height - 3});
        y += height;
      }
    }
  };
  ItemEditor& host;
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
  HeaderedGroupBox* details;
  HeaderedGroupBox* notes;
  ScriptEditor* note;
  TreeView* tree;
  LineEdit* value;
  PushButton* apply;
  PushButton* add;
  PushButton* remove;
  std::vector<ComboBox*> combos;
  std::vector<Path> paths;
  ScopedConnection translation;
  std::set<std::string> expanded{"/damage", "/effects"};

  explicit Impl(ItemEditor& editor)
  : host(editor) {
    list = host.emplaceChild<TableView>();
    list->setObjectName("items");
    list->setHeaders({tr("Item")});
    list->rowSelected.connect([this](int row) {
      if (!updating && row >= 0 && row < int(visible.size()))
        populate(visible[row]);
    });
    general.box = host.emplaceChild<HeaderedGroupBox>(tr("General Settings"));
    control<LineEdit>(general, trNoop("Name"), "name");
    spin(general, trNoop("Icon"), "iconIndex", 0, 999999);
    control<ScriptEditor>(general, trNoop("Description"), "description");
    combo(general, trNoop("Item Type"), "itypeId", {trNoop("Regular Item"), trNoop("Key Item"), trNoop("Hidden Item A"), trNoop("Hidden Item B")}, 1);
    spin(general, trNoop("Price"), "price", 0, 999999);
    control<CheckBox>(general, trNoop("Consumable"), "consumable");
    combo(general, trNoop("Scope"), "scope",
          {trNoop("None"), trNoop("One Enemy"), trNoop("All Enemies"), trNoop("One Random Enemy"), trNoop("Two Random Enemies"), trNoop("Three Random Enemies"), trNoop("Four Random Enemies"),
           trNoop("One Ally"), trNoop("All Allies"), trNoop("One Ally (Dead)"), trNoop("All Allies (Dead)"), trNoop("The User"), trNoop("One Ally (Any)"), trNoop("All Allies (Any)"),
           trNoop("Everyone")});
    combo(general, trNoop("Occasion"), "occasion", {trNoop("Always"), trNoop("Battle Screen"), trNoop("Menu Screen"), trNoop("Never")});
    invocation.box = host.emplaceChild<HeaderedGroupBox>(tr("Invocation"));
    spin(invocation, trNoop("Speed"), "speed", -2000, 2000);
    spin(invocation, trNoop("Success (%)"), "successRate", 0, 100);
    spin(invocation, trNoop("Repeat"), "repeats", 1, 9);
    spin(invocation, trNoop("TP Gain"), "tpGain", 0, 100);
    combo(invocation, trNoop("Hit Type"), "hitType", {trNoop("Certain Hit"), trNoop("Physical Attack"), trNoop("Magical Attack")});
    spin(invocation, trNoop("Animation"), "animationId", -1, 99999);
    details = host.emplaceChild<HeaderedGroupBox>(tr("Damage and Effects"));
    tree = details->emplaceChild<TreeView>();
    tree->setObjectName("itemProperties");
    tree->setHeaders({tr("Property"), tr("Value")});
    tree->setBranchLines(TreeView::BranchLines::Solid);
    tree->setBranchRadius(3.f);
    tree->setTabStop(true);
    value = details->emplaceChild<LineEdit>();
    value->setObjectName("propertyValue");
    apply = details->emplaceChild<PushButton>(tr("Apply"));
    apply->setObjectName("applyProperty");
    add = details->emplaceChild<PushButton>(tr("Add Effect"));
    add->setObjectName("addEffect");
    remove = details->emplaceChild<PushButton>(tr("Remove Effect"));
    remove->setObjectName("removeEffect");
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
    notes = host.emplaceChild<HeaderedGroupBox>(tr("Note"));
    note = notes->emplaceChild<ScriptEditor>();
    note->setObjectName("note");
    note->textChanged.connect([this](auto) { update("note", std::string(note->text())); });
    translation = translations().changed.connectScoped([this] {
      list->setHeaders({tr("Item")});
      general.box->setTitle(tr("General Settings"));
      invocation.box->setTitle(tr("Invocation"));
      details->setTitle(tr("Damage and Effects"));
      notes->setTitle(tr("Note"));
      tree->setHeaders({tr("Property"), tr("Value")});
      add->setText(tr("Add Effect"));
      remove->setText(tr("Remove Effect"));
      updating = true;
      for (const auto* section : {&general, &invocation}) {
        for (const auto& f : section->fields) {
          f.caption->setText(tr(f.title));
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
  template <class T>
  T* control(Section& section, const char* title, const char* key, int offset = 0) {
    auto* label = section.box->emplaceChild<Label>(tr(title));
    auto* w = section.box->emplaceChild<T>();
    w->setObjectName(key);
    label->setBuddy(w);
    section.fields.push_back({label, w, offset, title, {}});
    if constexpr (std::is_same_v<T, CheckBox>)
      w->toggled.connect([this, key](bool checked) { update(key, checked); });
    else if constexpr (std::is_same_v<T, SpinBox>)
      w->valueChanged.connect([this, key](int v) { update(key, v); });
    else if constexpr (std::is_same_v<T, ComboBox>)
      w->currentIndexChanged.connect([this, key, offset](int i) {
        if (i >= 0)
          update(key, i + offset);
      });
    else
      w->textChanged.connect([this, key, w](auto) { update(key, std::string(w->text())); });
    return w;
  }
  void spin(Section& section, const char* title, const char* key, int low, int high) { control<SpinBox>(section, title, key)->setRange(low, high); }
  void combo(Section& section, const char* title, const char* key, std::initializer_list<const char*> options, int offset = 0) {
    auto* box = control<ComboBox>(section, title, key, offset);
    section.fields.back().options = options;
    combos.push_back(box);
    for (auto* option : options)
      box->addItem(tr(option));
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
    for (auto* box : {general.box, invocation.box, details, notes})
      box->setVisible(row >= 0);
    if (row < 0)
      return;
    updating = true;
    const auto& item = items[row];
    for (const auto* section : {&general, &invocation}) {
      for (const auto& f : section->fields) {
        const auto& v = field(item, f.widget->objectName());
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
    refreshTree("/damage");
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
    if (item.contains("damage"))
      append(tree->addRootItem(tr("Damage")), Path("/damage"), item["damage"], true);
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
    const auto key = selected.starts_with("/damage") ? "damage" : "effects";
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
  const float listWidth = util::clamp(rect.width * .24f, 145.f, 260.f);
  m->list->setGeometry({rect.x, rect.y, listWidth, rect.height});
  const float left = rect.x + listWidth + 6;
  const float width = (rect.width - listWidth - 12) * .5f;
  const float general = rect.height * .59f;
  m->general.layout({left, rect.y, width, general});
  m->invocation.layout({left, rect.y + general + 6, width, rect.height - general - 6});
  const float x = left + width + 6;
  const float height = rect.height * .69f;
  m->details->setGeometry({x, rect.y, width, height});
  const auto area = m->details->contentsRect();
  m->tree->setGeometry({area.x, area.y, area.width, area.height - 65});
  m->tree->setFirstColumnWidth(area.width * .58f);
  m->value->setGeometry({area.x, area.bottom() - 61, area.width - 84, 28});
  m->apply->setGeometry({area.right() - 80, area.bottom() - 61, 80, 28});
  m->add->setGeometry({area.x, area.bottom() - 28, area.width * .5f - 2, 28});
  m->remove->setGeometry({area.x + area.width * .5f + 2, area.bottom() - 28, area.width * .5f - 2, 28});
  m->notes->setGeometry({x, rect.y + height + 6, width, rect.height - height - 6});
  m->note->setGeometry(m->notes->contentsRect());
}
bool ItemEditor::handle(render::Renderer& renderer, const render::InputEvent& event, Vec2 cursor) {
  using enum render::InputEventType;
  if (!isVisible())
    return false;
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
