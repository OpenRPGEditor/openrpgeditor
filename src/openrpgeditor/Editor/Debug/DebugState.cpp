#include "Editor/Debug/DebugState.hpp"
#include "Editor/Debug/DebugValue.hpp"

#include "glacier/core/ClipboardManager.hpp"
#include "glacier/Glacier.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <set>

namespace editor {
using namespace glacier;
namespace {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
double elapsed(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }

std::string scalar(const Json& data, std::string_view key) {
  auto it = data.find(key);
  if (it == data.end())
    return {};
  if (it->is_string())
    return it->get<std::string>();
  return it->is_number() ? it->dump() : std::string{};
}

std::string describe(const Json& value) {
  if (value.is_array())
    return trFormat("Array({})", value.size());
  if (!value.is_object())
    return value.dump(-1, ' ', false, Json::error_handler_t::replace);
  if (value.contains("__ref"))
    return trFormat("Reference to {}", scalar(value, "__ref"));
  if (value.contains("__type")) {
    const auto type = scalar(value, "__type");
    if (type == "undefined")
      return type;
    if (type == "truncated")
      return trFormat("… {} more", scalar(value, "remaining"));
    if (type == "array")
      return trFormat("Array of {}", scalar(value, "length"));
    if (type == "function")
      return trFormat("function {}", scalar(value, "name"));
    if (type == "object")
      return scalar(value, "class") + (value.contains("truncated") && value.at("truncated") == true ? tr(" (truncated)") : "");
    return type + " " + scalar(value, "value");
  }
  return value.contains("__class") ? scalar(value, "__class") : std::format("{{{}}}", value.size());
}

std::string childPath(const std::string& path, const std::string& name) {
  if (path.empty())
    return name;
  if (!name.empty() && !std::isdigit(static_cast<unsigned char>(name.front())) && std::ranges::all_of(name, [](unsigned char c) { return std::isalnum(c) || c == '$' || c == '_'; }))
    return path + "." + name;
  return path + "[" + Json(name).dump(-1, ' ', false, Json::error_handler_t::replace) + "]";
}
bool matches(std::string_view name, std::string_view filter) {
  return filter.empty() || !std::ranges::search(name, filter, [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }).empty();
}
} // namespace

struct DebugState::Impl {
  struct Row {
    std::string id;
    std::string path;
    const Json* value;
    bool branch;
    size_t nextSibling{};
    bool editable() const { return !path.empty() && !branch && debug::editable(*value); }
  };
  DebugState& owner;
  PushButton* refresh;
  PushButton* apply;
  CheckBox* automatic;
  DoubleSpinBox* interval;
  Label* unit;
  Label* summary;
  Label* detail;
  LineEdit* filter;
  LineEdit* editor;
  TreeView* tree;
  Json dump;
  std::vector<Row> rows;
  std::vector<size_t> visible;
  std::set<std::string> expanded{"globals"};
  std::string selected;
  Clock::time_point captured{};
  Clock::time_point requested{};
  Clock::time_point updated{};
  bool live{};
  bool pending{};
  bool rebuilding{};
  bool dirty{};
  ScopedConnection language;
  explicit Impl(DebugState& panel)
  : owner(panel) {
    refresh = owner.emplaceChild<PushButton>();
    automatic = owner.emplaceChild<CheckBox>();
    interval = owner.emplaceChild<DoubleSpinBox>(0.5, 60., 2.);
    unit = owner.emplaceChild<Label>();
    filter = owner.emplaceChild<LineEdit>();
    summary = owner.emplaceChild<Label>();
    tree = owner.emplaceChild<TreeView>();
    tree->setTabStop(true);
    tree->setBranchLines(TreeView::BranchLines::Solid);
    tree->setBranchRadius(3.f);
    detail = owner.emplaceChild<Label>();
    editor = owner.emplaceChild<LineEdit>();
    apply = owner.emplaceChild<PushButton>();
    tree->setObjectName("state");
    interval->setObjectName("interval");
    automatic->setObjectName("auto");
    editor->setObjectName("value");
    filter->setObjectName("filter");
    apply->setObjectName("apply");
    refresh->setObjectName("refresh");
    refresh->clicked.connect([this] { request(); });
    apply->clicked.connect([this] { commit(); });
    tree->selectionChanged.connect([this](int) {
      if (!rebuilding)
        select(false);
    });
    tree->expansionChanged.connect([this](int row, bool open) {
      if (rebuilding || row < 0 || row >= int(visible.size()))
        return;
      const auto& id = rows[visible[row]].id;
      if (open)
        expanded.insert(id);
      else
        expanded.erase(id);
      indexRows();
      select(true);
    });
    filter->textChanged.connect([this](auto) { rebuild(); });
    editor->textChanged.connect([this](auto) { dirty = true; });
    language = translations().changed.connectScoped([this] {
      labels();
      rebuild();
    });
    labels();
    select(false);
  }
  void labels() {
    refresh->setText(tr("Refresh"));
    automatic->setText(tr("Auto"));
    unit->setText(tr("s"));
    filter->setPlaceholderText(tr("Filter top-level names"));
    tree->setHeaders({tr("Name"), tr("Value")});
    status();
  }
  void request() {
    if (!live || pending)
      return;
    requested = Clock::now();
    pending = true;
    status();
    owner.refreshRequested.emit();
  }
  void status() {
    updated = Clock::now();
    refresh->setEnabled(live && !pending);
    if (!dump.is_object()) {
      summary->setText(!live ? tr("No game attached.") : pending ? tr("Loading…") : tr("No snapshot available."));
      return;
    }
    const auto meta = dump.find("meta");
    const auto age = elapsed(captured);
    if (meta == dump.end())
      summary->setText(trFormat("Captured {:.1f}s ago", age));
    else {
      const auto truncated = meta->find("truncated");
      summary->setText(trFormat("{} objects, captured {:.1f}s ago in {} ms", scalar(*meta, "objects"), age, scalar(*meta, "milliseconds")) +
                       (truncated != meta->end() && truncated->is_number() && *truncated > 0 ? tr(", some values truncated") : ""));
    }
  }
  const Row* current() const {
    const int i = tree->selectedRow();
    return i >= 0 && i < int(visible.size()) ? &rows[visible[i]] : nullptr;
  }
  void select(bool preserve) {
    const auto* row = current();
    const bool editable = live && row && row->editable();
    const bool toggle = editable && row->value->is_boolean();
    selected = row ? row->id : "";
    detail->setText(row ? row->path : "");
    editor->setEnabled(editable && !toggle);
    apply->setEnabled(editable);
    apply->setText(toggle ? tr("Toggle") : tr("Apply"));
    if (!preserve || !dirty || !editor->isEnabled()) {
      editor->setText(row && !row->branch ? (row->value->is_string() ? row->value->get<std::string>() : describe(*row->value)) : "");
      dirty = false;
    }
  }
  void commit() {
    const auto* row = current();
    if (!live || !row || !row->editable())
      return;
    auto value = debug::edited(*row->value, editor->text());
    if (value.is_null()) {
      detail->setText(tr("Enter a valid number."));
      return;
    }
    detail->setText(row->path);
    dirty = false;
    owner.valueEdited.emit(row->path, std::move(value));
  }
  // Keep debugger metadata in tree order. A collapsed branch skips all of
  // its descendants, so expanding it never requires reparsing the snapshot.
  void indexRows() {
    visible.clear();
    for (size_t i = 0; i < rows.size();) {
      visible.push_back(i);
      const auto& row = rows[i];
      i = row.branch && !expanded.contains(row.id) ? row.nextSibling : i + 1;
    }
  }

  void populate(TreeNode& node, const Json& value, const std::string& section, const std::string& path, bool root = false) {
    const bool branch = value.is_array() || (value.is_object() && !value.contains("__ref") && !value.contains("__type"));
    const auto index = rows.size();
    rows.push_back({root ? section : section + ":" + path, path, &value, branch});
    node.expanded = branch && expanded.contains(rows.back().id);
    node.columns.push_back(root ? std::to_string(value.size()) : describe(value));
    if (!branch)
      node.columnColors.push_back(debug::color(value));
    else {
      for (const auto& [key, child] : value.items()) {
        if (key == "__class" || (root && !matches(key, filter->text())))
          continue;
        auto& item = node.children.emplace_back();
        item.label = value.is_array() ? "[" + key + "]" : key;
        populate(item, child, section, value.is_array() ? path + item.label : childPath(path, key));
      }
    }
    rows[index].nextSibling = rows.size();
  }

  void rebuild() {
    rebuilding = true;
    const auto first = tree->firstVisibleRow();
    const auto anchor = first >= 0 && first < int(visible.size()) ? rows[visible[first]].id : std::string{};
    tree->clear();
    rows.clear();
    for (const std::string key : {"globals", "statics", "scene"}) {
      const auto value = dump.find(key);
      if (value == dump.end() || !value->is_object())
        continue;
      auto& root = tree->addRootItem(key == "globals" ? tr("Globals") : key == "statics" ? tr("Class state") : tr("Current scene"));
      populate(root, *value, key, key == "scene" ? "SceneManager._scene" : "", true);
    }
    indexRows();
    int top = 0;
    for (int row = 0; row < int(visible.size()); ++row) {
      const auto& id = rows[visible[row]].id;
      if (id == selected)
        tree->setSelectedRow(row);
      if (id == anchor)
        top = row;
    }
    if (!visible.empty()) {
      tree->scrollToRow(top);
      tree->scrollToRow(util::min(int(visible.size()) - 1, top + tree->visibleRowCount() - 1));
    }
    rebuilding = false;
    select(current() != nullptr);
  }
  bool editLeaf() {
    const auto* row = current();
    if (!row || row->branch)
      return false;
    if (row->value->is_boolean())
      commit();
    else if (editor->isEnabled()) {
      tree->setFocused(false);
      editor->setFocused(true);
    }
    return true;
  }
};
DebugState::DebugState()
: Widget(nullptr, "DebugState")
, m(std::make_unique<Impl>(*this)) {}
DebugState::~DebugState() = default;

void DebugState::setLive(bool live) {
  if (m->live == live)
    return;
  m->live = live;
  if (live)
    m->request();
  else
    setDump(nullptr);
}
void DebugState::setDump(const Json& dump) {
  m->pending = false;
  m->captured = Clock::now();
  m->dump = dump;
  m->rebuild();
  m->status();
}
void DebugState::poll() {
  if (!m->live)
    return;
  if (m->pending && elapsed(m->requested) > 10)
    m->pending = false;
  if (m->automatic->isChecked() && elapsed(m->requested) >= m->interval->value())
    m->request();
  if (elapsed(m->updated) >= .1)
    m->status();
}
void DebugState::setGeometry(const Rect& area) {
  Widget::setGeometry(area);
  const auto rect = contentsRect();
  m->refresh->setGeometry({rect.x, rect.y, 92, 30});
  m->automatic->setGeometry({rect.x + 100, rect.y, 72, 30});
  m->interval->setGeometry({rect.x + 176, rect.y, 112, 30});
  m->unit->setGeometry({rect.x + 292, rect.y, 20, 30});
  m->filter->setGeometry({rect.x + 316, rect.y, util::max(20.f, rect.width - 316), 30});
  m->summary->setGeometry({rect.x, rect.y + 34, rect.width, 24});
  m->tree->setGeometry({rect.x, rect.y + 62, rect.width, util::max(20.f, rect.height - 130)});
  m->tree->setFirstColumnWidth(rect.width * .55f);
  m->detail->setGeometry({rect.x, rect.y + rect.height - 64, rect.width, 26});
  m->editor->setGeometry({rect.x, rect.y + rect.height - 32, util::max(20.f, rect.width - 108), 32});
  m->apply->setGeometry({rect.x + rect.width - 100, rect.y + rect.height - 32, 100, 32});
}
bool DebugState::handleEvent(const render::InputEvent& e) {
  using enum render::InputEventType;
  FocusChain focus(*this);
  const Vec2 p{e.x, e.y};
  if (e.type == MouseMove) {

    for (auto* item : focus.tabStops())
      item->setHovered(item->geometry().contains(p));
    m->interval->handleMouseMove(p);
    m->tree->handleEvent(e);
  }
  if (e.type == MouseWheel)
    return m->tree->handleEvent(e);
  if (e.type == MouseDown && e.button == 1) {
    focus.handleEvent(e);
    auto* item = focus.current();
    if (!item || !item->geometry().contains(p))
      return false;
    if (auto* button = dynamic_cast<AbstractButton*>(item))
      button->click();
    else if (item == m->interval)
      m->interval->handleClick(p);
    else if (item == m->tree) {
      if (!m->tree->handleEvent(e))
        return false;
      if (e.clicks >= 2 && m->tree->rowAt(p) >= 0)
        m->editLeaf();
    }
    return true;
  }
  auto* item = focus.current();
  if (e.type == FocusLost && item)
    item->setFocused(false);
  if (item == m->tree) {
    if ((e.type == KeyEnter || e.type == KeySpace) && m->editLeaf())
      return true;
    if (e.type != MouseMove && m->tree->handleEvent(e))
      return true;
  }
  if (auto* field = dynamic_cast<LineEdit*>(item)) {
    std::string text(field->text());
    if (e.type == TextInput)
      text += e.text;
    else if (e.type == KeyDelete)
      text.clear();
    else if (e.type == KeyCopy || e.type == KeyCut) {
      if (!ClipboardManager::instance().setText(text) || e.type == KeyCopy)
        return true;
      text.clear();
    } else if (e.type == KeyPaste)
      text += ClipboardManager::instance().text().value_or("");
    else if (e.type == KeyBackspace && !text.empty()) {
      auto i = text.size() - 1;
      while (i && (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80)
        --i;
      text.resize(i);
    } else if (e.type == KeyEnter && field == m->editor) {
      m->commit();
      return true;
    } else
      return focus.handleEvent(e);
    field->setText(std::move(text));
    return true;
  }
  return focus.handleEvent(e);
}
} // namespace editor
