#include "Editor/Debug/DebugState.hpp"
#include "Editor/Debug/DebugForm.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Debug/DebugState.ui.hpp"
#endif
#include "Editor/Debug/DebugValue.hpp"

#include "glacier/core/ClipboardManager.hpp"
#include "glacier/Glacier.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <set>

namespace editor {
namespace {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;

double elapsed(Clock::time_point start) {
  return std::chrono::duration<double>(Clock::now() - start).count();
}

std::string scalar(const Json& data, std::string_view key) {
  auto it = data.find(key);
  if (it == data.end()) {
    return {};
  }

  if (it->is_string()) {
    return it->get<std::string>();
  }

  return it->is_number() ? it->dump() : std::string{};
}

std::string describe(const Json& value) {
  if (value.is_array()) {
    return glacier::trFormat("Array({})", value.size());
  }

  if (!value.is_object()) {
    return value.dump(-1, ' ', false, Json::error_handler_t::replace);
  }

  if (value.contains("__ref")) {
    return glacier::trFormat("Reference to {}", scalar(value, "__ref"));
  }

  if (value.contains("__type")) {
    const auto type = scalar(value, "__type");
    if (type == "undefined") {
      return type;
    }

    if (type == "truncated") {
      return glacier::trFormat("… {} more", scalar(value, "remaining"));
    }

    if (type == "array") {
      return glacier::trFormat("Array of {}", scalar(value, "length"));
    }

    if (type == "function") {
      return glacier::trFormat("function {}", scalar(value, "name"));
    }

    if (type == "object") {
      return scalar(value, "class") + (value.contains("truncated") && value.at("truncated") == true ? glacier::tr(" (truncated)") : "");
    }

    return type + " " + scalar(value, "value");
  }

  return value.contains("__class") ? scalar(value, "__class") : std::format("{{{}}}", value.size());
}

std::string childPath(const std::string& path, const std::string& name) {
  if (path.empty()) {
    return name;
  }

  if (!name.empty() && !std::isdigit(static_cast<unsigned char>(name.front())) && std::ranges::all_of(name, [](unsigned char c) {
        return std::isalnum(c) || c == '$' || c == '_';
      })) {
    return path + "." + name;
  }

  return path + "[" + Json(name).dump(-1, ' ', false, Json::error_handler_t::replace) + "]";
}

bool matches(std::string_view name, std::string_view filter) {
  return filter.empty() || !std::ranges::search(name, filter, [](unsigned char a, unsigned char b) {
                              return std::tolower(a) == std::tolower(b);
                            }).empty();
}
} // namespace

struct DebugState::Impl {
  struct Row {
    std::string id;
    std::string path;
    const Json* value;
    bool branch;
    size_t nextSibling{};

    bool editable() const {
      return !path.empty() && !branch && debug::editable(*value);
    }
  };

  DebugState& owner;
  glacier::PushButton* refresh;
  glacier::PushButton* apply;
  glacier::CheckBox* automatic;
  glacier::DoubleSpinBox* interval;
  debug::DebugForm form;
  glacier::Label* summary;
  glacier::Label* detail;
  glacier::LineEdit* filter;
  glacier::LineEdit* editor;
  glacier::TreeView* tree;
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
  glacier::ScopedConnection language;

  explicit Impl(DebugState& panel)
  : owner(panel)
  , form(panel) {
#if ORE_COMPILE_LAYOUTS
    form.load(glacier::generated::DEBUG_STATE);
#else
    form.load(":/assets/layouts/DebugState.json");
#endif

    refresh = form.get<glacier::PushButton>("refresh");
    automatic = form.get<glacier::CheckBox>("auto");
    interval = form.get<glacier::DoubleSpinBox>("interval");
    filter = form.get<glacier::LineEdit>("filter");
    summary = form.get<glacier::Label>("summary");
    tree = form.get<glacier::TreeView>("state");
    tree->setMinimumSize({0, 20});
    tree->setBranchLines(glacier::TreeView::BranchLines::Solid);
    tree->setBranchRadius(3.f);
    detail = form.get<glacier::Label>("detail");
    editor = form.get<glacier::LineEdit>("value");
    apply = form.get<glacier::PushButton>("apply");
    refresh->clicked.connect([this] {
      request();
    });

    apply->clicked.connect([this] {
      commit();
    });

    tree->selectionChanged.connect([this](int) {
      if (!rebuilding) {
        select(false);
      }
    });

    tree->expansionChanged.connect([this](int row, bool open) {
      if (rebuilding || row < 0 || row >= int(visible.size())) {
        return;
      }

      const auto& id = rows[visible[row]].id;
      if (open) {
        expanded.insert(id);
      } else {
        expanded.erase(id);
      }

      indexRows();
      select(true);
    });

    filter->textChanged.connect([this](auto) {
      rebuild();
    });

    editor->textChanged.connect([this](auto) {
      dirty = true;
    });

    language = glacier::translations().changed.connectScoped([this] {
      labels();
      rebuild();
    });

    labels();
    select(false);
  }

  void labels() {
    filter->setPlaceholderText(glacier::tr("Filter top-level names"));
    tree->setHeaders({glacier::tr("Name"), glacier::tr("Value")});
    status();
  }

  void request() {
    if (!live || pending) {
      return;
    }

    requested = Clock::now();
    pending = true;
    status();
    owner.refreshRequested.emit();
  }

  void status() {
    updated = Clock::now();
    refresh->setEnabled(live && !pending);
    if (!dump.is_object()) {
      summary->setText(!live ? glacier::tr("No game attached.") : pending ? glacier::tr("Loading…") : glacier::tr("No snapshot available."));
      return;
    }

    const auto meta = dump.find("meta");
    const auto age = elapsed(captured);
    if (meta == dump.end()) {
      summary->setText(glacier::trFormat("Captured {:.1f}s ago", age));
    } else {
      const auto truncated = meta->find("truncated");
      summary->setText(glacier::trFormat("{} objects, captured {:.1f}s ago in {} ms", scalar(*meta, "objects"), age, scalar(*meta, "milliseconds")) +
                       (truncated != meta->end() && truncated->is_number() && *truncated > 0 ? glacier::tr(", some values truncated") : ""));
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
    apply->setText(toggle ? glacier::tr("Toggle") : glacier::tr("Apply"));
    if (!preserve || !dirty || !editor->isEnabled()) {
      editor->setText(row && !row->branch ? (row->value->is_string() ? row->value->get<std::string>() : describe(*row->value)) : "");
      dirty = false;
    }
  }

  void commit() {
    const auto* row = current();
    if (!live || !row || !row->editable()) {
      return;
    }

    auto value = debug::edited(*row->value, editor->text());
    if (value.is_null()) {
      detail->setText(glacier::tr("Enter a valid number."));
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

  void populate(glacier::TreeNode& node, const Json& value, const std::string& section, const std::string& path, bool root = false) {
    const bool branch = value.is_array() || (value.is_object() && !value.contains("__ref") && !value.contains("__type"));
    const auto index = rows.size();
    rows.push_back({root ? section : section + ":" + path, path, &value, branch});
    node.expanded = branch && expanded.contains(rows.back().id);
    node.columns.push_back(root ? std::to_string(value.size()) : describe(value));
    if (!branch) {
      node.columnColors.push_back(debug::color(value));
    } else {
      for (const auto& [key, child] : value.items()) {
        if (key == "__class" || (root && !matches(key, filter->text()))) {
          continue;
        }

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
      if (value == dump.end() || !value->is_object()) {
        continue;
      }

      auto& root = tree->addRootItem(key == "globals" ? glacier::tr("Globals") : key == "statics" ? glacier::tr("Class state") : glacier::tr("Current scene"));
      populate(root, *value, key, key == "scene" ? "SceneManager._scene" : "", true);
    }

    indexRows();
    int top = 0;
    for (int row = 0; row < int(visible.size()); ++row) {
      const auto& id = rows[visible[row]].id;
      if (id == selected) {
        tree->setSelectedRow(row);
      }

      if (id == anchor) {
        top = row;
      }
    }

    if (!visible.empty()) {
      tree->scrollToRow(top);
      tree->scrollToRow(glacier::util::min(int(visible.size()) - 1, top + tree->visibleRowCount() - 1));
    }

    rebuilding = false;
    select(current() != nullptr);
  }

  bool editLeaf() {
    const auto* row = current();
    if (!row || row->branch) {
      return false;
    }

    if (row->value->is_boolean()) {
      commit();
    } else if (editor->isEnabled()) {
      tree->setFocused(false);
      editor->setFocused(true);
    }

    return true;
  }
};

DebugState::DebugState()
: glacier::Widget(nullptr, "DebugState")
, m(std::make_unique<Impl>(*this)) {}

DebugState::~DebugState() = default;

void DebugState::setLive(bool live) {
  if (m->live == live) {
    return;
  }

  m->live = live;
  if (live) {
    m->request();
  } else {
    setDump(nullptr);
  }
}

void DebugState::setDump(const Json& dump) {
  m->pending = false;
  m->captured = Clock::now();
  m->dump = dump;
  m->rebuild();
  m->status();
}

void DebugState::poll() {
  if (!m->live) {
    return;
  }

  if (m->pending && elapsed(m->requested) > 10) {
    m->pending = false;
  }

  if (m->automatic->isChecked() && elapsed(m->requested) >= m->interval->value()) {
    m->request();
  }

  if (elapsed(m->updated) >= .1) {
    m->status();
  }
}

void DebugState::setGeometry(const glacier::Rect& area) {
  glacier::Widget::setGeometry(area);
  const auto rect = contentsRect();
  m->form.setGeometry(rect);
  m->tree->setFirstColumnWidth(rect.width * .55f);
}

bool DebugState::handleEvent(const glacier::render::InputEvent& e) {
  using enum glacier::render::InputEventType;
  glacier::FocusChain focus(*this);
  const glacier::Vec2 p{e.x, e.y};
  if (e.type == MouseMove) {

    for (auto* item : focus.tabStops()) {
      item->setHovered(item->geometry().contains(p));
    }

    m->interval->handleMouseMove(p);
    m->tree->handleEvent(e);
  }

  if (e.type == MouseWheel) {
    return m->tree->handleEvent(e);
  }

  if (e.type == MouseDown && e.button == 1) {
    focus.handleEvent(e);
    auto* item = focus.current();
    if (!item || !item->geometry().contains(p)) {
      return false;
    }

    if (auto* button = dynamic_cast<glacier::AbstractButton*>(item)) {
      button->click();
    } else if (item == m->interval) {
      m->interval->handleClick(p);
    } else if (item == m->tree) {
      if (!m->tree->handleEvent(e)) {
        return false;
      }

      if (e.clicks >= 2 && m->tree->rowAt(p) >= 0) {
        m->editLeaf();
      }
    }

    return true;
  }

  auto* item = focus.current();
  if (e.type == FocusLost && item) {
    item->setFocused(false);
  }

  if (item == m->tree) {
    if ((e.type == KeyEnter || e.type == KeySpace) && m->editLeaf()) {
      return true;
    }

    if (e.type != MouseMove && m->tree->handleEvent(e)) {
      return true;
    }
  }

  if (auto* field = dynamic_cast<glacier::LineEdit*>(item)) {
    std::string text(field->text());
    if (e.type == TextInput) {
      text += e.text;
    } else if (e.type == KeyDelete) {
      text.clear();
    } else if (e.type == KeyCopy || e.type == KeyCut) {
      if (!glacier::ClipboardManager::instance().setText(text) || e.type == KeyCopy) {
        return true;
      }

      text.clear();
    } else if (e.type == KeyPaste) {
      text += glacier::ClipboardManager::instance().text().value_or("");
    } else if (e.type == KeyBackspace && !text.empty()) {
      auto i = text.size() - 1;
      while (i && (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80) {
        --i;
      }

      text.resize(i);
    } else if (e.type == KeyEnter && field == m->editor) {
      m->commit();
      return true;
    } else {
      return focus.handleEvent(e);
    }

    field->setText(std::move(text));
    return true;
  }

  return focus.handleEvent(e);
}
} // namespace editor
