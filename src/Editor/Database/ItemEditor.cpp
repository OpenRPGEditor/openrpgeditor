#include "Editor/Database/ItemEditor.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/ItemDocument.hpp"
#include "Editor/Database/IconPicker.hpp"
#include "Editor/Database/IconSheet.hpp"
#include "Editor/Database/ItemController.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#include "glacier/core/Translation.hpp"
#endif
#include "glacier/widgets/views/TableView.hpp"
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <utility>
#include <vector>
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/Translation.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/ScopeChoices.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"

#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ItemDamage.ui.hpp"
#include "Editor/Database/ItemEffects.ui.hpp"
#include "Editor/Database/ItemForm.ui.hpp"
#include "Editor/Database/ItemGeneral.ui.hpp"
#include "Editor/Database/ItemInvocation.ui.hpp"
#include "Editor/Database/ItemNote.ui.hpp"
#endif

#include "Database/ItemFields.hpp"
#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>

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

bool loadForm(glacier::JsonLayout& form, Form kind, glacier::DiagnosticBag& diagnostics) {
  auto& factory = form.factory();
  factory.registerType<EffectList>("EffectList");
  factory.registerNative<RecordPanel, CheckerboardButton>();
#if ORE_COMPILE_LAYOUTS
  const std::array forms{
      &glacier::generated::ITEM_FORM,   &glacier::generated::ITEM_GENERAL, &glacier::generated::ITEM_INVOCATION,
      &glacier::generated::ITEM_DAMAGE, &glacier::generated::ITEM_EFFECTS, &glacier::generated::ITEM_NOTE,
  };
  return form.load(*forms[size_t(kind)], diagnostics);
#else
  constexpr std::array paths{":/assets/layouts/ItemForm.json",   ":/assets/layouts/ItemGeneral.json", ":/assets/layouts/ItemInvocation.json",
                             ":/assets/layouts/ItemDamage.json", ":/assets/layouts/ItemEffects.json", ":/assets/layouts/ItemNote.json"};
  const auto* path = paths.at(static_cast<size_t>(kind));
  const auto bytes = glacier::Resource::read(path);
  if (!bytes) {
    diagnostics.error("{}", glacier::trFormat("Cannot read {}", path));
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

} // namespace

struct ItemEditor::Impl {
  struct Control {
    glacier::Widget* widget;
    int offset;
    std::vector<const char*> options;
    int minimum{};
    int maximum{};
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
  ItemController controller;
  std::string error;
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
  IconPicker icons;
  CheckerboardButton* preview{};
  glacier::SpinBox* iconIndex{};
  std::vector<glacier::ComboBox*> combos;
  glacier::ComboBox* scope{};
  std::vector<int> scopeIds;
  glacier::ComboBox* element{};
  std::vector<int> elementIds;
  glacier::ScopedConnection catalogue;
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

    iconIndex->valueChanged.connect([this](int) {
      if (!updating) {
        refreshIcon();
      }
    });

    preview->clicked.connect([this] {
      if (slot < 0 || effects->isEditing() || icons.isOpen()) {
        return;
      }

      // Commit a pending number before using it as the initial selection.
      iconIndex->handleEvent({.type = glacier::render::InputEventType::FocusLost});
      icons.setLayoutDirection(form->layoutDirection());
      icons.open(iconSheet(), iconIndex->value());
    });

    icons.accepted.connect([this] {
      const int index = icons.selected();
      if (slot < 0 || index < 0) {
        return;
      }

      if (index > iconIndex->maximum()) {
        iconIndex->setRange(iconIndex->minimum(), index);
      }

      iconIndex->setValue(index);
    });

    catalogue = effects->choices()->changed.connectScoped([this] {
      refreshChoices();
      refreshIcon();
    });

    translation = glacier::translations().changed.connectScoped([this] {
      column->setTitle(glacier::tr("Items"));
      updating = true;
      for (const auto* section : {&general, &invocation, &damage}) {
        for (const auto& f : section->fields) {
          if (auto* box = dynamic_cast<glacier::ComboBox*>(f.widget)) {
            if (box == scope || box == element) {
              refreshChoice(box);
              continue;
            }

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

    preview = dynamic_cast<CheckerboardButton*>(general.form->widget("iconPreview"));
    if (preview == nullptr || bind<glacier::LineEdit>(general, "name") == nullptr || bind<glacier::ScriptEditor>(general, "description") == nullptr ||
        bind<glacier::CheckBox>(general, "consumable") == nullptr || bind<glacier::SpinBox>(general, "price") == nullptr) {
      return false;
    }

    iconIndex = bind<glacier::SpinBox>(general, "iconIndex");
    if (iconIndex == nullptr) {
      return false;
    }

    for (auto* key : {"speed", "successRate", "repeats", "tpGain", "animationId"}) {
      if (!bind<glacier::SpinBox>(invocation, key)) {
        return false;
      }
    }

    if (bind<glacier::LineEdit>(damage, "formula") == nullptr || bind<glacier::CheckBox>(damage, "critical") == nullptr || bind<glacier::SpinBox>(damage, "variance") == nullptr) {
      return false;
    }

    element = bind<glacier::ComboBox>(damage, "elementId");
    if (element == nullptr) {
      return false;
    }

    combos.push_back(element);
    if (!combo(general, "itypeId", {trNoop("Regular Item"), trNoop("Key Item"), trNoop("Hidden Item A"), trNoop("Hidden Item B")}, 1)) {
      return false;
    }

    scope = bind<glacier::ComboBox>(general, "scope");
    if (scope == nullptr) {
      return false;
    }

    combos.push_back(scope);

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
    if constexpr (std::is_same_v<T, glacier::SpinBox>) {
      auto& control = section.fields.back();
      control.minimum = w->minimum();
      control.maximum = w->maximum();
    }

    const auto change = [this, key, nested = &section == &damage](Json next) {
      if (updating || slot < 0) {
        return;
      }

      if (!nested) {
        update(key, std::move(next));
        return;
      }

      auto data = rpgm::ItemFields(controller.document(), slot).withDamageField(key, std::move(next));
      if (!data.is_null()) {
        update("damage", std::move(data));
        if (std::string_view(key) == "type") {
          syncDamage();
        }
      }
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
      w->currentIndexChanged.connect([this, change, offset, w](int index) {
        if (updating || index < 0) {
          return;
        }

        if (w == element || w == scope) {
          const auto& ids = w == scope ? scopeIds : elementIds;
          const auto row = static_cast<std::size_t>(index);
          if (row < ids.size()) {
            change(ids.at(row));
          }
        } else {
          change(index + offset);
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

  [[nodiscard]] std::string label(int row) const {
    const auto& data = controller.document();
    return std::format("{:04}: {}", data.id(row), data.name(row));
  }

  void update(const std::string& key, Json next) {
    if (!updating && controller.update(slot, key, std::move(next)) && key == "name") {
      list->setCellText(list->selectedRow(), 0, label(slot));
    }
  }

  [[nodiscard]] IconSheet iconSheet() const {
    return {ResourceManager::instance()->loadSystemImage("IconSet"), effects->choices()->iconSize()};
  }

  void refreshIcon() const {
    const int index = iconIndex->value();
    if (slot < 0 || index <= 0) {
      preview->setImage({});
      return;
    }

    const auto sheet = iconSheet();
    if (sheet.contains(index)) {
      preview->setImage(sheet.image(), sheet.source(index), sheet.previewScale());
    } else {
      preview->setImage({});
    }
  }

  void closePicker() {
    if (icons.isOpen()) {
      icons.reject();
    }
  }

  void refreshChoices() {
    refreshChoice(scope);
    refreshChoice(element);
  }

  void refreshChoice(glacier::ComboBox* box) {
    if (slot < 0) {
      return;
    }

    const bool previous = std::exchange(updating, true);
    const rpgm::ItemFields item(controller.document(), slot);
    if (box == scope) {
      populateScopes(*scope, effects->choices()->isMZ(), item.number("scope"), scopeIds);
    } else {
      populateDamageElements(*element, *effects->choices(), item.damage().number("elementId"), elementIds);
    }

    updating = previous;
  }

  void syncDamage() {
    const rpgm::ItemFields item(controller.document(), slot);
    for (const auto& control : damage.fields) {
      control.widget->setEnabled(item.acceptsDamageField(control.widget->objectName()));
    }
  }

  void populate(int row) {
    closePicker();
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
      preview->setImage({});
      return;
    }

    updating = true;
    const rpgm::ItemFields item(controller.document(), row);
    for (const auto* section : {&general, &invocation, &damage}) {
      const auto fields = section == &damage ? item.damage() : item;
      for (const auto& control : section->fields) {
        const auto key = control.widget->objectName();
        if (auto* line = dynamic_cast<glacier::LineEdit*>(control.widget)) {
          line->setText(std::string(fields.text(key)));
        } else if (auto* script = dynamic_cast<glacier::ScriptEditor*>(control.widget)) {
          script->setText(std::string(fields.text(key)));
        } else if (auto* spin = dynamic_cast<glacier::SpinBox*>(control.widget)) {
          const int shown = fields.number(key, glacier::util::max(0, control.minimum));
          spin->setRange(glacier::util::min(control.minimum, shown), glacier::util::max(control.maximum, shown));
          spin->setValue(shown);
        } else if (auto* check = dynamic_cast<glacier::CheckBox*>(control.widget)) {
          check->setChecked(fields.flag(key));
        } else if (auto* comboBox = dynamic_cast<glacier::ComboBox*>(control.widget)) {
          if (comboBox == scope || comboBox == element) {
            refreshChoice(comboBox);
            continue;
          }

          const int choice = fields.number(key);
          comboBox->setCurrentIndex(choice < control.offset ? 0 : choice - control.offset);
        }
      }
    }

    refreshIcon();
    syncDamage();
    note->setText(std::string(item.text("note")));
    updating = false;
    const auto& entries = item.effects();
    effects->setEnabled(entries.is_null() || entries.is_array());
    effects->setEntries(false, entries);
  }

  void refresh(int row) {
    updating = true;
    list->clearRows();
    visible.clear();
    int selected = 0;
    const auto& data = controller.document();
    for (int i = 1; i <= data.maximum(); ++i) {
      if (!rpgm::ItemFields(data, i).valid()) {
        continue;
      }

      const auto title = label(i);
      const auto haystack = nameOnly ? data.name(i) : std::string_view(title);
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

  m->closePicker();
  // A failed reload keeps this project's draft. A different project must
  // never inherit that draft, even if its own item database is unreadable.
  const auto& previous = m->controller.file();
  if (!previous.empty() && previous.lexically_normal() != file.lexically_normal()) {
    m->controller = {};
    m->query.clear();
    m->refresh(-1);
    m->effects->setEntries(false, Json::array());
    m->effects->setProject({});
  }

  if (!m->controller.load(file, reload, m->error)) {
    return false;
  }

  m->effects->setProject(file.parent_path(), events);
  m->query.clear();
  m->refresh(1);
  return true;
}

void ItemEditor::checkpoint() {
  m->controller.checkpoint();
}

const nlohmann::ordered_json& ItemEditor::items() const {
  return m->controller.document().rows();
}

bool ItemEditor::stage(rpgm::DatabaseSave& batch) {
  return m->controller.stage(batch, m->error);
}

bool ItemEditor::save() {
  rpgm::DatabaseSave batch;
  if (!stage(batch)) {
    return false;
  }

  if (!batch.commit()) {
    m->error = glacier::tr("Cannot replace Items.json. Check for external changes or write errors.");
    return false;
  }

  return true;
}

RecordPanel* ItemEditor::recordPanel() const {
  return m->column;
}

int ItemEditor::maximum() const {
  return m->controller.document().maximum();
}

bool ItemEditor::setMaximum(int count) {
  if (count < 1 || editingOverlay()) {
    return false;
  }

  if (count == maximum()) {
    return true;
  }

  if (!m->controller.resize(count, m->slot)) {
    return false;
  }

  m->refresh(std::min(m->slot, count));
  return true;
}

bool ItemEditor::isModified() const {
  return m->controller.document().modified();
}

const std::string& ItemEditor::error() const {
  return m->error;
}

bool ItemEditor::canUndo() const {
  return m->controller.canUndo();
}

bool ItemEditor::canRedo() const {
  return m->controller.canRedo();
}

void ItemEditor::undo(bool redo) {
  if (const auto slot = m->controller.undo(redo, m->slot)) {
    m->refresh(*slot);
  }
}

void ItemEditor::discard() {
  if (!m->ready) {
    return;
  }

  m->controller.discard();
  m->error.clear();
  m->refresh(m->slot);
}

int ItemEditor::selectedId() const {
  return m->controller.document().id(m->slot);
}

std::string_view ItemEditor::name() const {
  return m->controller.document().name(m->slot);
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

bool ItemEditor::hasEffectReference(int id, int effect) const {
  if (!m->ready || id <= 0 || effect < 0) {
    return false;
  }

  const auto& document = m->controller.document();
  const auto matches = [&](int slot) {
    const rpgm::ItemFields item(document, slot);
    if (!item.valid() || document.id(slot) != id) {
      return false;
    }

    const auto& effects = item.effects();
    return effects.is_array() && std::cmp_less(effect, effects.size());
  };

  if (matches(id)) {
    return true;
  }

  // Imported records can have a different ID from their array slot.
  const int count = document.maximum();
  for (int index = 0; index < count; ++index) {
    if (matches(index + 1)) {
      return true;
    }
  }

  return false;
}

bool ItemEditor::selectItem(int id, int effect) {
  const auto& document = m->controller.document();
  const auto found = std::ranges::find_if(m->visible, [&](int slot) {
    return document.id(slot) == id;
  });

  if (found == m->visible.end() || effect < -1) {
    return false;
  }

  if (effect >= 0) {
    const rpgm::ItemFields item(document, *found);
    const auto& effects = item.effects();
    if (!effects.is_array() || std::cmp_greater_equal(effect, effects.size())) {
      return false;
    }
  }

  const int row = static_cast<int>(found - m->visible.begin());
  m->list->setSelectedRow(row);
  m->list->scrollToRow(row);
  return effect < 0 || m->effects->selectEntry(effect);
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

  if (m->icons.isOpen()) {
    m->icons.handle(event);
    return true;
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
  m->closePicker();
  for (auto* combo : m->combos) {
    combo->hidePopup();
  }
}

bool ItemEditor::editingOverlay() const {
  return m->icons.isOpen() || isEditingEffect();
}

bool ItemEditor::isEditingEffect() const {
  return m->ready && m->effects->isEditing();
}

void ItemEditor::renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (m->icons.isOpen()) {
    m->icons.setLayoutDirection(layoutDirection());
    m->icons.layout(renderer.currentClipRect());
    m->icons.render(renderer, theme);
  } else if (isEditingEffect()) {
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
