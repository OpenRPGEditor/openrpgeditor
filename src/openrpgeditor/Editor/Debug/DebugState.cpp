#include "Editor/Debug/DebugState.hpp"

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
    return std::format("Array({})", value.size());
  if (!value.is_object())
    return value.dump(-1, ' ', false, Json::error_handler_t::replace);
  if (value.contains("__ref"))
    return "→ " + scalar(value, "__ref");
  if (value.contains("__type")) {
    const auto type = scalar(value, "__type");
    if (type == "undefined")
      return type;
    if (type == "truncated")
      return trFormat("… {} more", scalar(value, "remaining"));
    if (type == "array")
      return trFormat("Array of {}", scalar(value, "length"));
    if (type == "function")
      return "function " + scalar(value, "name");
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
    std::string id, path;
    const Json* value;
    bool branch;
    bool editable() const { return !path.empty() && !branch && (value->is_boolean() || value->is_string() || value->is_number()); }
  };
  DebugState& owner;
  PushButton *refresh, *apply;
  CheckBox* automatic;
  DoubleSpinBox* interval;
  Label *unit, *summary, *detail;
  LineEdit *filter, *editor;
  TableView* table;
  Json dump;
  std::vector<Row> rows;
  std::set<std::string> expanded{"globals"};
  std::string selected;
  Clock::time_point captured{}, requested{}, updated{};
  bool live{}, pending{}, rebuilding{}, dirty{};
  Vec2 pointer{};
  explicit Impl(DebugState& panel)
  : owner(panel) {
    refresh = owner.emplaceChild<PushButton>(tr("Refresh"));
    automatic = owner.emplaceChild<CheckBox>(tr("Auto"));
    interval = owner.emplaceChild<DoubleSpinBox>(0.5, 60., 2.);
    unit = owner.emplaceChild<Label>(tr("s"));
    filter = owner.emplaceChild<LineEdit>();
    filter->setPlaceholderText(tr("Filter top-level names"));
    summary = owner.emplaceChild<Label>();
    table = owner.emplaceChild<TableView>();
    table->setHeaders({tr("Name"), tr("Value")});
    detail = owner.emplaceChild<Label>();
    editor = owner.emplaceChild<LineEdit>();
    apply = owner.emplaceChild<PushButton>();
    table->setObjectName("state");
    interval->setObjectName("interval");
    automatic->setObjectName("auto");
    editor->setObjectName("value");
    filter->setObjectName("filter");
    apply->setObjectName("apply");
    refresh->setObjectName("refresh");
    refresh->clicked.connect([this] { request(); });
    apply->clicked.connect([this] { commit(); });
    table->rowSelected.connect([this](int) {
      if (!rebuilding)
        select(false);
    });
    filter->textChanged.connect([this](auto) { rebuild(); });
    editor->textChanged.connect([this](auto) { dirty = true; });
    status();
    select(false);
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
      summary->setText(tr(!live ? "No game attached." : pending ? "Loading…" : "No snapshot available."));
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
    int i = table->selectedRow();
    return i >= 0 && i < int(rows.size()) ? &rows[i] : nullptr;
  }
  void select(bool preserve) {
    const auto* row = current();
    const bool editable = live && row && row->editable();
    const bool toggle = editable && row->value->is_boolean();
    selected = row ? row->id : "";
    detail->setText(row ? row->path : "");
    editor->setEnabled(editable && !toggle);
    apply->setEnabled(editable);
    apply->setText(tr(toggle ? "Toggle" : "Apply"));
    if (!preserve || !dirty || !editor->isEnabled()) {
      editor->setText(row && !row->branch ? (row->value->is_string() ? row->value->get<std::string>() : describe(*row->value)) : "");
      dirty = false;
    }
  }
  void commit() {
    const auto* row = current();
    if (!live || !row || !row->editable())
      return;
    Json value;
    if (row->value->is_boolean())
      value = !row->value->get<bool>();
    else if (row->value->is_string())
      value = std::string(editor->text());
    else {
      value = Json::parse(editor->text(), nullptr, false);
      if (!value.is_number()) {
        detail->setText(tr("Enter a valid number."));
        return;
      }
    }
    detail->setText(row->path);
    dirty = false;
    owner.valueEdited.emit(row->path, std::move(value));
  }
  void append(const Json& value, const std::string& title, const std::string& section, const std::string& path, int depth) {
    const bool branch = value.is_array() || (value.is_object() && !value.contains("__ref") && !value.contains("__type"));
    const auto id = depth ? section + ":" + path : section;
    const bool open = branch && expanded.contains(id);
    rows.push_back({id, path, &value, branch});
    table->addRow({std::string(depth * 3, ' ') + (branch ? (open ? "▾  " : "▸  ") : "    ") + title, depth ? describe(value) : std::to_string(value.size())});
    if (!open)
      return;
    for (const auto& [key, child] : value.items()) {
      if (key == "__class" || (!depth && !matches(key, filter->text())))
        continue;
      const auto label = value.is_array() ? "[" + key + "]" : key;
      append(child, label, section, value.is_array() ? path + label : childPath(path, key), depth + 1);
    }
  }
  void rebuild() {
    rebuilding = true;
    const auto first = table->firstVisibleRow();
    table->clearRows();
    rows.clear();
    for (const std::string key : {"globals", "statics", "scene"}) {
      const auto value = dump.find(key);
      if (value != dump.end() && value->is_object())
        append(*value, tr(key == "globals" ? "Globals" : key == "statics" ? "Class state" : "Current scene"), key, key == "scene" ? "SceneManager._scene" : "", 0);
    }
    const auto match = std::ranges::find(rows, selected, &Row::id);
    if (match != rows.end())
      table->setSelectedRow(int(match - rows.begin()));
    if (!rows.empty())
      table->scrollToRow(util::min(table->rowCount() - 1, first + table->visibleRowCount() - 1));
    rebuilding = false;
    select(match != rows.end());
  }
  void toggle() {
    const auto* row = current();
    if (!row)
      return;
    if (row->branch) {
      if (!expanded.erase(row->id))
        expanded.insert(row->id);
      rebuild();
    } else if (row->value->is_boolean())
      commit();
    else if (editor->isEnabled()) {
      table->setFocused(false);
      editor->setFocused(true);
    }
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
  const auto [x, y, w, h] = contentsRect();
  m->refresh->setGeometry({x, y, 92, 30});
  m->automatic->setGeometry({x + 100, y, 72, 30});
  m->interval->setGeometry({x + 176, y, 112, 30});
  m->unit->setGeometry({x + 292, y, 20, 30});
  m->filter->setGeometry({x + 316, y, util::max(20.f, w - 316), 30});
  m->summary->setGeometry({x, y + 34, w, 24});
  m->table->setGeometry({x, y + 62, w, util::max(20.f, h - 130)});
  m->table->setFirstColumnWidth(w * .55f);
  m->detail->setGeometry({x, y + h - 64, w, 26});
  m->editor->setGeometry({x, y + h - 32, util::max(20.f, w - 108), 32});
  m->apply->setGeometry({x + w - 100, y + h - 32, 100, 32});
}
bool DebugState::handleEvent(const render::InputEvent& e) {
  using enum render::InputEventType;
  FocusChain focus(*this);
  const Vec2 p{e.x, e.y};
  if (e.type == MouseMove) {
    m->pointer = p;
    for (auto* item : focus.tabStops())
      item->setHovered(item->geometry().contains(p));
    m->interval->handleMouseMove(p);
    m->table->handleMouseMove(p);
  }
  if (e.type == MouseWheel)
    return m->table->handleWheel(e.y, m->pointer);
  if (e.type == MouseDown && e.button == 1) {
    focus.handleEvent(e);
    auto* item = focus.current();
    if (!item || !item->geometry().contains(p))
      return false;
    if (auto* button = dynamic_cast<AbstractButton*>(item))
      button->click();
    else if (item == m->interval)
      m->interval->handleClick(p);
    else if (item == m->table && m->table->rowAt(p) >= 0) {
      m->table->handleClick(p);
      if (const auto* row = m->current(); row && (row->branch || e.clicks >= 2))
        m->toggle();
    }
    return true;
  }
  auto* item = focus.current();
  if (e.type == FocusLost && item)
    item->setFocused(false);
  if (item == m->table) {
    if (e.type == KeyEnter || e.type == KeySpace) {
      m->toggle();
      return true;
    }
    if (e.type == KeyLeft || e.type == KeyRight) {
      if (const auto* row = m->current(); row && row->branch && m->expanded.contains(row->id) == (e.type == KeyLeft))
        m->toggle();
      return true;
    }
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
