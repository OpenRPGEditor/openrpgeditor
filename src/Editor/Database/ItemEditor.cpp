#include "Editor/Database/ItemEditor.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/Globals.hpp"
#include "Database/Item.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <iterator>
#include <utility>
#include <vector>
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/Translation.hpp"
#include "Editor/Database/EffectList.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "Utils/AtomicFile.hpp"

#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ItemDamage.ui.hpp"
#include "Editor/Database/ItemEffects.ui.hpp"
#include "Editor/Database/ItemForm.ui.hpp"
#include "Editor/Database/ItemGeneral.ui.hpp"
#include "Editor/Database/ItemInvocation.ui.hpp"
#include "Editor/Database/ItemNote.ui.hpp"
#endif

#include <algorithm>
#include <cctype>
#include <climits>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
namespace fs = std::filesystem;

enum class Form {
  Editor,
  General,
  Invocation,
  Damage,
  Effects,
  Note
};

Json blankItem() {
  Item item;
  item.setValid(true);
  item.setConsumable(true);
  item.setItypeId(std::to_underlying(ItemType::Regular_Item));
  item.setScope(Scope::_1_Ally);
  item.setRepeats(1);
  item.setSuccessRate(100);
  item.damage().setFormula("0");
  item.damage().setVariance(20);
  return item;
}

bool loadForm(glacier::JsonLayout& form, Form kind, glacier::DiagnosticBag& diagnostics) {
  auto& factory = form.factory();
  factory.registerType<EffectList>("EffectList");
  factory.registerNative<RecordPanel>();
#if ORE_COMPILE_LAYOUTS
  const std::array forms{&glacier::generated::ItemForm,   &glacier::generated::ItemGeneral, &glacier::generated::ItemInvocation,
                         &glacier::generated::ItemDamage, &glacier::generated::ItemEffects, &glacier::generated::ItemNote};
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
void fitCells(glacier::Widget& parent) {
  for (const auto& child : parent.children()) {
    if (auto* widget = dynamic_cast<glacier::Widget*>(child.get())) {
      widget->setSizePolicy(glacier::SizePolicy::ignored());
      if (widget->layout()) {
        fitCells(*widget);
      }
    }
  }
}

bool readFile(const fs::path& file, std::string& data) {
  std::ifstream input(file, std::ios::binary);
  if (!input) {
    return false;
  }

  data.assign(std::istreambuf_iterator<char>(input), {});
  return !input.bad();
}

const Json& field(const Json& value, std::string_view key) {
  static const Json missing;
  const auto it = value.find(key);
  return it == value.end() ? missing : *it;
}

std::string_view text(const Json& value) {
  return value.is_string() ? std::string_view(value.get_ref<const std::string&>()) : std::string_view{};
}

int integer(const Json& value, int fallback = 0) {
  return value.is_number_integer() && value >= INT_MIN && value <= INT_MAX ? value.get<int>() : fallback;
}
} // namespace

struct ItemEditor::Impl {
  static constexpr size_t HISTORY_LIMIT = 256;

  struct Change {
    int slot;
    Json item;
    int maximum = -1;
  };

  struct Control {
    glacier::Widget* widget;
    int offset;
    std::vector<const char*> options;
  };

  struct Section {
    glacier::HeaderedGroupBox* box{};
    glacier::JsonLayout* form{};
    std::vector<Control> fields;

    bool setup(glacier::JsonLayout& parent, const char* id, Form type, glacier::DiagnosticBag& diagnostics) {
      box = dynamic_cast<glacier::HeaderedGroupBox*>(parent.widget(id));
      if (!box) {
        return false;
      }

      form = box->emplaceChild<glacier::JsonLayout>();
      if (!loadForm(*form, type, diagnostics)) {
        return false;
      }
#if ORE_LIVE_LAYOUTS
      LiveLayouts::track(*form, std::array{"ItemForm", "ItemGeneral", "ItemInvocation", "ItemDamage", "ItemEffects", "ItemNote"}[size_t(type)]);
#endif
      fitCells(*form->rootWidget());
      form->setSizePolicy(glacier::SizePolicy::ignored());
      auto* layout = box->setLayout<glacier::VBoxLayout>();
      layout->setMargins({});
      layout->addWidget(form, 1);
      return true;
    }
  };

  glacier::JsonLayout* form;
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
  RecordPanel* column{};
  glacier::TableView* list{};
  Section general;
  Section invocation;
  Section damage;
  Section effectsForm;
  Section notes;
  glacier::ScriptEditor* note;
  EffectList* effects{};
  std::vector<glacier::ComboBox*> combos;
  glacier::ScopedConnection translation;

  explicit Impl(ItemEditor& editor)
  : form(editor.emplaceChild<glacier::JsonLayout>()) {
    glacier::DiagnosticBag diagnostics;
    if (!setup(diagnostics)) {
      form->setVisible(false);
      error = diagnostics.hasErrors() ? diagnostics.lastError() : glacier::tr("Missing or invalid item controls.");
      return;
    }

    ready = true;
    column->setTitle(glacier::tr("Items"));
    list->rowSelected.connect([this](int row) {
      if (!updating && row >= 0 && row < int(visible.size())) {
        populate(visible[row]);
      }
    });

    effects->changed.connect([this](Json entries) {
      update("effects", std::move(entries));
    });

    note->textChanged.connect([this](auto) {
      update("note", std::string(note->text()));
    });

    translation = glacier::translations().changed.connectScoped([this] {
      column->setTitle(glacier::tr("Items"));
      updating = true;
      for (const auto* section : {&general, &invocation, &damage}) {
        for (const auto& f : section->fields) {
          if (auto* box = dynamic_cast<glacier::ComboBox*>(f.widget)) {
            const int selected = box->currentIndex();
            std::vector<std::string> translated;
            for (const auto* option : f.options) {
              translated.push_back(glacier::tr(option));
            }

            box->setItems(std::move(translated));
            box->setCurrentIndex(selected);
          }
        }
      }

      updating = false;
    });

    populate(-1);
  }

  bool setup(glacier::DiagnosticBag& diagnostics) {
    if (!loadForm(*form, Form::Editor, diagnostics)) {
      return false;
    }
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(*form, "ItemForm");
#endif
    fitCells(*form->rootWidget());
    column = dynamic_cast<RecordPanel*>(form->widget("itemRecords"));
    list = column != nullptr ? column->bind("items") : nullptr;
    if (!list || !general.setup(*form, "general", Form::General, diagnostics) || !invocation.setup(*form, "invocation", Form::Invocation, diagnostics) ||
        !damage.setup(*form, "damage", Form::Damage, diagnostics) || !effectsForm.setup(*form, "effects", Form::Effects, diagnostics) || !notes.setup(*form, "notes", Form::Note, diagnostics)) {
      return false;
    }

    note = dynamic_cast<glacier::ScriptEditor*>(notes.form->widget("note"));
    effects = dynamic_cast<EffectList*>(effectsForm.form->widget("itemEffects"));
    if (!note || !effects) {
      return false;
    }

    if (!bind<glacier::LineEdit>(general, "name") || !bind<glacier::ScriptEditor>(general, "description") || !bind<glacier::CheckBox>(general, "consumable") ||
        !bind<glacier::SpinBox>(general, "iconIndex") || !bind<glacier::SpinBox>(general, "price")) {
      return false;
    }

    for (auto* key : {"speed", "successRate", "repeats", "tpGain", "animationId"}) {
      if (!bind<glacier::SpinBox>(invocation, key)) {
        return false;
      }
    }

    if (!bind<glacier::LineEdit>(damage, "formula") || !bind<glacier::CheckBox>(damage, "critical") || !bind<glacier::SpinBox>(damage, "variance") || !bind<glacier::SpinBox>(damage, "elementId")) {
      return false;
    }

    if (!combo(general, "itypeId", {trNoop("Regular Item"), trNoop("Key Item"), trNoop("Hidden Item A"), trNoop("Hidden Item B")}, 1)) {
      return false;
    }

    if (!combo(general, "scope",
               {trNoop("None"), trNoop("One Enemy"), trNoop("All Enemies"), trNoop("One Random Enemy"), trNoop("Two Random Enemies"), trNoop("Three Random Enemies"), trNoop("Four Random Enemies"),
                trNoop("One Ally"), trNoop("All Allies"), trNoop("One Ally (Dead)"), trNoop("All Allies (Dead)"), trNoop("The User"), trNoop("One Ally (Any)"), trNoop("All Allies (Any)"),
                trNoop("Everyone")})) {
      return false;
    }

    if (!combo(general, "occasion", {trNoop("Always"), trNoop("Battle Screen"), trNoop("Menu Screen"), trNoop("Never")})) {
      return false;
    }

    if (!combo(invocation, "hitType", {trNoop("Certain Hit"), trNoop("Physical Attack"), trNoop("Magical Attack")})) {
      return false;
    }

    return combo(damage, "type", {trNoop("None"), trNoop("HP Damage"), trNoop("MP Damage"), trNoop("HP Recovery"), trNoop("MP Recovery"), trNoop("HP Drain"), trNoop("MP Drain")});
  }

  template <class T>
  T* bind(Section& section, const char* key, int offset = 0) {
    auto* w = dynamic_cast<T*>(section.form->widget(key));
    if (!w) {
      return nullptr;
    }

    section.fields.push_back({w, offset, {}});
    const auto change = [this, key, nested = &section == &damage](Json next) {
      if (updating || slot < 0) {
        return;
      }

      if (!nested) {
        update(key, std::move(next));
        return;
      }

      auto data = field(items[slot], "damage");
      if (data.is_null()) {
        data = Json::object();
      }

      if (!data.is_object()) {
        return;
      }

      data[key] = std::move(next);
      update("damage", std::move(data));
    };

    if constexpr (std::is_same_v<T, glacier::CheckBox>) {
      w->toggled.connect([change](bool checked) {
        change(checked);
      });
    } else if constexpr (std::is_same_v<T, glacier::SpinBox>) {
      w->valueChanged.connect([change](int v) {
        change(v);
      });
    } else if constexpr (std::is_same_v<T, glacier::ComboBox>) {
      w->currentIndexChanged.connect([change, offset](int i) {
        if (i >= 0) {
          change(i + offset);
        }
      });
    } else {
      w->textChanged.connect([change, w](auto) {
        change(std::string(w->text()));
      });
    }

    return w;
  }

  bool combo(Section& section, const char* key, std::initializer_list<const char*> options, int offset = 0) {
    auto* box = bind<glacier::ComboBox>(section, key, offset);
    if (!box) {
      return false;
    }

    section.fields.back().options = options;
    combos.push_back(box);
    for (auto* option : options) {
      box->addItem(glacier::tr(option));
    }

    return true;
  }

  bool fail(std::string message) {
    error = std::move(message);
    return false;
  }

  void syncName(size_t row) const {
    rpgm::syncRecordName(file, row, text(field(items[row], "name")));
  }

  void track(int row) {
    if (std::cmp_greater_equal(row, baseline.size())) {
      return;
    }

    syncName(row);
    if (items[row] == baseline[row]) {
      changed.erase(row);
    } else {
      changed.insert(row);
    }
  }

  // A resize stores only the removed suffix. Undoing a growth captures
  // those same slots for redo, including nulls and plugin properties.
  Change resize(Change request) {
    auto& rows = items.get_ref<Json::array_t&>();
    const auto size = static_cast<size_t>(request.maximum) + 1;
    Change inverse{.slot = slot, .item = Json::array(), .maximum = static_cast<int>(rows.size() - 1)};
    if (size < rows.size()) {
      const auto first = rows.begin() + static_cast<Json::difference_type>(size);
      auto& removed = inverse.item.get_ref<Json::array_t&>();
      removed.assign(std::make_move_iterator(first), std::make_move_iterator(rows.end()));
      rows.erase(first, rows.end());
      changed.erase(changed.lower_bound(request.maximum + 1), changed.end());
    } else {
      const auto first = rows.size();
      rows.reserve(size);
      if (request.item.is_array()) {
        rows.insert(rows.end(), std::make_move_iterator(request.item.begin()), std::make_move_iterator(request.item.end()));
      } else {
        const auto blank = blankItem();
        while (rows.size() < size) {
          const auto id = rows.size();
          rows.push_back(blank);
          rows.back()["id"] = id;
        }
      }

      const auto common = glacier::util::min(size, baseline.size());
      for (auto index = first; index < common; ++index) {
        track(static_cast<int>(index));
      }
    }

    refresh(glacier::util::min(request.slot, request.maximum));
    return inverse;
  }

  std::string label(int row) const {
    return std::format("{:04}: {}", integer(field(items[row], "id"), row), text(field(items[row], "name")));
  }

  void update(const std::string& key, Json next) {
    if (updating || slot < 0 || field(items[slot], key) == next) {
      return;
    }

    if (past.size() >= HISTORY_LIMIT) {
      past.erase(past.begin());
    }

    past.push_back({slot, items[slot]});
    future.clear();
    items[slot][key] = std::move(next);
    track(slot);
    if (key == "name") {
      list->setCellText(list->selectedRow(), 0, label(slot));
    }
  }

  void populate(int row) {
    for (auto* combo : combos) {
      combo->hidePopup();
    }

    slot = row;
    if (!ready) {
      return;
    }

    for (auto* box : {general.box, invocation.box, damage.box, effectsForm.box, notes.box}) {
      box->setVisible(row >= 0);
    }

    form->setGeometry(form->geometry());
    if (row < 0) {
      return;
    }

    updating = true;
    const auto& item = items[row];
    for (const auto* section : {&general, &invocation, &damage}) {
      for (const auto& f : section->fields) {
        const auto& v = field(section == &damage ? field(item, "damage") : item, f.widget->objectName());
        if (auto* w = dynamic_cast<glacier::LineEdit*>(f.widget)) {
          w->setText(std::string(text(v)));
        } else if (auto* w = dynamic_cast<glacier::ScriptEditor*>(f.widget)) {
          w->setText(std::string(text(v)));
        } else if (auto* w = dynamic_cast<glacier::SpinBox*>(f.widget)) {
          w->setValue(integer(v));
        } else if (auto* w = dynamic_cast<glacier::CheckBox*>(f.widget)) {
          w->setChecked(v == true);
        } else if (auto* w = dynamic_cast<glacier::ComboBox*>(f.widget)) {
          w->setCurrentIndex(integer(v) - f.offset);
        }
      }
    }

    note->setText(std::string(text(field(item, "note"))));
    updating = false;
    const auto& entries = field(item, "effects");
    effects->setEnabled(entries.is_null() || entries.is_array());
    effects->setEntries(false, entries);
  }

  void refresh(int row) {
    updating = true;
    list->clearRows();
    visible.clear();
    int selected = 0;
    for (int i = 1; i < int(items.size()); ++i) {
      if (!items[i].is_object()) {
        continue;
      }

      const auto title = label(i);
      const auto haystack = nameOnly ? text(field(items[i], "name")) : std::string_view(title);
      if (!query.empty() && std::ranges::search(haystack, query, [](unsigned char a, unsigned char b) {
                              return std::tolower(a) == std::tolower(b);
                            }).empty()) {
        continue;
      }

      if (row == i) {
        selected = int(visible.size());
      }

      visible.push_back(i);
      list->addRow({title});
    }

    if (!visible.empty()) {
      list->setSelectedRow(selected);
    }

    updating = false;
    populate(visible.empty() ? -1 : visible[selected]);
  }
};

ItemEditor::ItemEditor()
: m(std::make_unique<Impl>(*this)) {}

ItemEditor::~ItemEditor() = default;

std::shared_ptr<EffectChoices> ItemEditor::effectChoices() const {
  return m->effects ? m->effects->choices() : nullptr;
}

bool ItemEditor::load(const fs::path& file, const nlohmann::ordered_json* events, bool reload) {
  if (!m->ready) {
    return false;
  }

  // A failed reload keeps this project's draft. A different project must
  // never inherit that draft, even if its own item database is unreadable.
  if (!m->file.empty() && m->file.lexically_normal() != file.lexically_normal()) {
    m->file.clear();
    m->source.clear();
    m->query.clear();
    m->past.clear();
    m->future.clear();
    m->items = nullptr;
    checkpoint();
    m->refresh(-1);
    m->effects->setEntries(false, Json::array());
    m->effects->setProject({});
  }

  const auto input = rpgm::databaseInput(file, reload);
  if (!input) {
    return m->fail(glacier::tr("Cannot read Items.json."));
  }

  const auto& parsed = input->value();
  if (!parsed.is_array() || parsed.empty() || !parsed[0].is_null() || std::ranges::any_of(parsed, [](const Json& v) {
        return !v.is_object() && !v.is_null();
      })) {
    return m->fail(glacier::tr("Invalid item database."));
  }

  m->items = parsed;
  m->file = file;
  m->effects->setProject(file.parent_path(), events);
  m->source = input->source();
  if (reload) {
    if (auto* documents = rpgm::activeDocuments(file.parent_path())) {
      documents->publish(file, input);
    }

    for (size_t row = 0; row < m->items.size(); ++row) {
      if (m->items[row].is_object()) {
        m->syncName(row);
      }
    }
  }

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

const nlohmann::ordered_json& ItemEditor::items() const {
  return m->items;
}

bool ItemEditor::save() {
  m->error.clear();
  if (m->file.empty()) {
    return m->fail(glacier::tr("No item database loaded."));
  }

  if (!isModified()) {
    return true;
  }

  auto bytes = m->items.dump(m->source.contains("\n    ") ? 4 : -1, ' ', false, Json::error_handler_t::ignore);
  if (m->source.ends_with('\n')) {
    bytes += '\n';
  }

  rpgm::AtomicFile output(m->file);
  std::string current;
  if (!readFile(m->file, current) || current != m->source) {
    return m->fail(glacier::tr("Items.json changed outside the editor. Reload before saving."));
  }

  if (Json::parse(bytes, nullptr, false) != m->items || !output.stage(bytes)) {
    return m->fail(glacier::tr("Could not write Items.json."));
  }

  if (!readFile(m->file, current) || current != m->source) {
    return m->fail(glacier::tr("Items.json changed outside the editor. Reload before saving."));
  }

  if (!output.commit()) {
    return m->fail(glacier::tr("Could not replace Items.json."));
  }

  rpgm::commitDocument(m->file, m->items, bytes);
  m->source = std::move(bytes);
  checkpoint();
  return true;
}

RecordPanel* ItemEditor::recordPanel() const {
  return m->column;
}

int ItemEditor::maximum() const {
  return m->items.empty() ? 0 : static_cast<int>(m->items.size() - 1);
}

bool ItemEditor::setMaximum(int count) {
  if (count < 1 || count == INT_MAX || !m->items.is_array() || m->items.empty() || isEditingEffect()) {
    return false;
  }

  if (count == maximum()) {
    return true;
  }

  if (m->past.size() >= Impl::HISTORY_LIMIT) {
    m->past.erase(m->past.begin());
  }

  m->past.push_back(m->resize({.slot = m->slot, .item = nullptr, .maximum = count}));
  m->future.clear();
  return true;
}

bool ItemEditor::isModified() const {
  return m->items.size() != m->baseline.size() || !m->changed.empty();
}

const std::string& ItemEditor::error() const {
  return m->error;
}

bool ItemEditor::canUndo() const {
  return !m->past.empty();
}

bool ItemEditor::canRedo() const {
  return !m->future.empty();
}

void ItemEditor::undo(bool redo) {
  auto& from = redo ? m->future : m->past;
  if (from.empty()) {
    return;
  }

  auto& to = redo ? m->past : m->future;
  if (from.back().maximum >= 0) {
    to.push_back(m->resize(std::move(from.back())));
    from.pop_back();
    return;
  }

  const int slot = from.back().slot;
  to.push_back({slot, std::move(m->items[slot])});
  m->items[slot] = std::move(from.back().item);
  from.pop_back();
  m->track(slot);
  m->refresh(slot);
}

void ItemEditor::discard() {
  if (!m->ready) {
    return;
  }

  const auto previous = m->items.size();
  m->items = m->baseline;
  for (int row : m->changed) {
    m->syncName(row);
  }

  for (auto row = previous; row < m->items.size(); ++row) {
    m->syncName(row);
  }

  m->changed.clear();
  m->past.clear();
  m->future.clear();
  m->error.clear();
  m->refresh(m->slot);
}

int ItemEditor::selectedId() const {
  return m->slot < 0 ? -1 : integer(field(m->items[m->slot], "id"), m->slot);
}

std::string_view ItemEditor::name() const {
  return m->slot < 0 ? std::string_view{} : text(field(m->items[m->slot], "name"));
}

void ItemEditor::filter(std::string_view query, bool nameOnly) {
  if (!m->ready) {
    return;
  }

  if (m->query == query && m->nameOnly == nameOnly) {
    return;
  }

  m->query = query;
  m->nameOnly = nameOnly;
  m->refresh(m->slot);
}

bool ItemEditor::selectItem(int id) {
  const auto it = std::ranges::find_if(m->visible, [&](int slot) {
    return integer(field(m->items[slot], "id"), slot) == id;
  });

  if (it == m->visible.end()) {
    return false;
  }

  const int row = int(it - m->visible.begin());
  m->list->setSelectedRow(row);
  m->list->scrollToRow(row);
  return true;
}

void ItemEditor::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  if (!m->ready) {
    return;
  }

  const auto listWidth = RecordPanel::columnWidth(rect.width);
  m->column->fit(rect.width);
  const float labelWidth = glacier::util::min(103.f, ((rect.width - listWidth - 12) * .5f - 12) * .36f);
  for (auto* section : {&m->general, &m->invocation, &m->damage}) {
    for (const auto& row : section->form->rootWidget()->children()) {
      if (!row->children().empty()) {
        if (auto* label = dynamic_cast<glacier::Label*>(row->children().front().get())) {
          label->setFixedWidth(glacier::util::max(0.f, labelWidth));
        }
      }
    }
  }

  m->form->setGeometry(rect);
}

bool ItemEditor::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
  using enum glacier::render::InputEventType;
  if (!m->ready || !isVisible()) {
    return false;
  }

  if (m->slot >= 0 && m->effects->handle(renderer, event, cursor)) {
    return true;
  }

  if (m->list->handleScrollBarEvent(event)) {
    return true;
  }

  if (event.type == MouseWheel && m->list->handleWheel(event.y, cursor)) {
    return true;
  }

  if (event.type == MouseMove) {
    m->list->handleMouseMove(cursor);
  }

  if (event.type == MouseDown && event.button == 1 && m->list->handleClick(cursor)) {
    return true;
  }

  if (m->slot < 0) {
    return false;
  }

  for (auto* widget : glacier::FocusChain(*this).tabStops()) {
    if (event.type == MouseWheel) {
      if (auto* spin = dynamic_cast<glacier::SpinBox*>(widget); spin && spin->handleWheel(event.y, cursor)) {
        return true;
      }
    }

    if (event.type == MouseMove) {
      widget->setHovered(widget->geometry().contains(cursor));
      if (auto* spin = dynamic_cast<glacier::SpinBox*>(widget)) {
        spin->handleMouseMove(cursor);
      }
    }

    if (event.type == MouseDown && event.button == 1 && widget->geometry().contains(cursor)) {
      if (auto* combo = dynamic_cast<glacier::ComboBox*>(widget)) {
        combo->showPopup(renderer);
        return true;
      }

      if (auto* spin = dynamic_cast<glacier::SpinBox*>(widget)) {
        return spin->handleClick(cursor);
      }

      if (auto* button = dynamic_cast<glacier::AbstractButton*>(widget)) {
        button->click();
        return true;
      }
    }

    if (auto* script = dynamic_cast<glacier::ScriptEditor*>(widget); script && script->isFocused() && script->handleEvent(event)) {
      return true;
    }
  }

  return false;
}

bool ItemEditor::handlePopup(const glacier::render::InputEvent& event) {
  for (auto* combo : m->combos) {
    if (combo->isPopupVisible()) {
      return combo->handlePopupEvent(event);
    }
  }

  return false;
}

void ItemEditor::hidePopup() {
  for (auto* combo : m->combos) {
    combo->hidePopup();
  }
}

bool ItemEditor::isEditingEffect() const {
  return m->ready && m->effects->isEditing();
}

void ItemEditor::renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (isEditingEffect()) {
    m->effects->renderOverlay(renderer, theme);
  }
}

void ItemEditor::pollPopups() {
  if (m->ready) {
    m->effects->poll();
  }

  for (auto* combo : m->combos) {
    combo->pollPopupEvents();
  }
}

void ItemEditor::renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  for (auto* combo : m->combos) {
    if (combo->isPopupVisible()) {
      combo->renderPopup(renderer, theme);
    }
  }
}
} // namespace editor
