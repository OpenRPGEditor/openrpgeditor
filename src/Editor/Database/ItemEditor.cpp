#include "Editor/Database/ItemEditor.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/ItemDocument.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/IconPicker.hpp"
#include "Editor/Database/IconSheet.hpp"
#include "Editor/Database/ItemController.hpp"
#include "Editor/Database/NumberEditorPriv.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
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
  factory.registerNative<RecordPanel, CheckerboardButton, EllipsisButton>();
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
// translated captions or the textBox editor's preferred document size.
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
  bool updating{};
  RecordPanel* column{};
  glacier::TableView* list{};
  Section general;
  Section invocation;
  Section damage;
  Section effectsForm;
  Section notes;
  glacier::TextEdit* note;
  EffectList* effects{};
  int effectRow{-1};
  IconPicker icons;
  ObjectPicker animations;
  ObjectPicker::Objects animationNames;
  EllipsisButton* animation{};
  bool grouped{};
  CheckerboardButton* preview{};
  glacier::SpinBox* iconIndex{};
  std::vector<glacier::SpinBox*> numbers;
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
      if (!updating && controller.select(row)) {
        populate(controller.slot());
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

    animation->clicked.connect([this] {
      if (controller.slot() < 0 || effects->isEditing() || icons.isOpen() || animations.isOpen()) {
        return;
      }

      const int current = controller.animation();
      auto names = animationNames;
      names[-1] = glacier::tr("Normal Attack");
      names[0] = glacier::tr("None");
      names.try_emplace(current, std::format("#{}", current));
      animations.setLayoutDirection(form->layoutDirection());
      animations.open(glacier::tr("Animations"), std::move(names), current, grouped);
    });

    animations.accepted.connect([this] {
      if (controller.setAnimation(animations.selectedId())) {
        refreshAnimation();
      }
    });

    preview->clicked.connect([this] {
      if (controller.slot() < 0 || effects->isEditing() || icons.isOpen()) {
        return;
      }

      // Commit a pending number before using it as the initial selection.
      iconIndex->handleEvent({.type = glacier::render::InputEventType::FocusLost});
      const auto initial = controller.beginIcon(effects->choices()->iconSize());
      if (!initial) {
        return;
      }

      icons.setLayoutDirection(form->layoutDirection());
      icons.open(iconSheet(), *initial);
      if (!icons.isOpen()) {
        controller.cancelIcon();
      }
    });

    icons.rejected.connect([this] {
      controller.cancelIcon();
    });

    icons.accepted.connect([this] {
      const int index = icons.selected();
      if (!controller.acceptIcon(index, effects->choices()->iconSize())) {
        return;
      }

      const bool previous = std::exchange(updating, true);
      if (index > iconIndex->maximum()) {
        iconIndex->setRange(iconIndex->minimum(), index);
      }

      iconIndex->setValue(index);
      updating = previous;
      refreshIcon();
    });

    catalogue = effects->choices()->changed.connectScoped([this] {
      refreshChoices();
      refreshIcon();
    });

    translation = glacier::translations().changed.connectScoped([this] {
      column->setTitle(glacier::tr("Items"));
      refreshAnimation();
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

    note = dynamic_cast<glacier::TextEdit*>(notes.form->widget("note"));
    effects = dynamic_cast<EffectList*>(effectsForm.form->widget("itemEffects"));
    if (!note || !effects) {
      return false;
    }

    preview = dynamic_cast<CheckerboardButton*>(general.form->widget("iconPreview"));
    if (preview == nullptr || bind<glacier::LineEdit>(general, "name") == nullptr || bind<glacier::TextEdit>(general, "description") == nullptr ||
        bind<glacier::CheckBox>(general, "consumable") == nullptr || bind<glacier::SpinBox>(general, "price") == nullptr) {
      return false;
    }

    iconIndex = bind<glacier::SpinBox>(general, "iconIndex");
    if (iconIndex == nullptr) {
      return false;
    }

    animation = dynamic_cast<EllipsisButton*>(invocation.form->widget("animationId"));
    if (animation == nullptr) {
      return false;
    }

    for (const auto* key : {"speed", "successRate", "repeats", "tpGain"}) {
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
      numbers.push_back(w);
      auto& control = section.fields.back();
      control.minimum = w->minimum();
      control.maximum = w->maximum();
    }

    const auto change = [this, key, nested = &section == &damage](Json next) {
      if (updating || controller.slot() < 0) {
        return;
      }

      if (!nested) {
        update(key, std::move(next));
        return;
      }

      auto data = rpgm::ItemFields(controller.document(), controller.slot()).withDamageField(key, std::move(next));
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

  void update(const std::string& key, Json next) {
    if (!updating && controller.update(controller.slot(), key, std::move(next)) && key == "name") {
      list->setCellText(list->selectedRow(), 0, controller.label(controller.slot()));
    }
  }

  [[nodiscard]] IconSheet iconSheet() const {
    return {ResourceManager::instance()->loadSystemImage("IconSet"), effects->choices()->iconSize()};
  }

  void refreshAnimation() const {
    if (controller.slot() < 0) {
      return;
    }

    const int id = controller.animation();
    if (id == -1) {
      animation->setText(glacier::tr("Normal Attack"));
    } else if (id == 0) {
      animation->setText(glacier::tr("None"));
    } else {
      const auto entry = animationNames.find(id);
      animation->setText(entry == animationNames.end() || entry->second.empty() ? std::format("#{}", id) : entry->second);
    }
  }

  void refreshIcon() const {
    const int index = iconIndex->value();
    if (controller.slot() < 0 || index <= 0) {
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
    if (const auto* active = glacier::FocusChain(*form).current(); active != nullptr && active->isPressed()) {
      form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
    }

    if (animations.isOpen()) {
      animations.reject();
    }

    if (icons.isOpen()) {
      icons.reject();
    }
  }

  void refreshChoices() {
    refreshChoice(scope);
    refreshChoice(element);
  }

  void refreshChoice(glacier::ComboBox* box) {
    if (controller.slot() < 0) {
      return;
    }

    const bool previous = std::exchange(updating, true);
    const rpgm::ItemFields item(controller.document(), controller.slot());
    if (box == scope) {
      populateScopes(*scope, effects->choices()->isMZ(), item.number("scope"), scopeIds);
    } else {
      populateDamageElements(*element, *effects->choices(), item.damage().number("elementId"), elementIds);
    }

    updating = previous;
  }

  void syncDamage() {
    const rpgm::ItemFields item(controller.document(), controller.slot());
    for (const auto& control : damage.fields) {
      control.widget->setEnabled(item.acceptsDamageField(control.widget->objectName()));
    }
  }

  void populate(int row) {
    closePicker();
    for (auto* combo : combos) {
      combo->hidePopup();
    }

    if (!ready) {
      return;
    }

    for (auto* box : {general.box, invocation.box, damage.box, effectsForm.box, notes.box}) {
      box->setVisible(row >= 0);
    }

    form->setGeometry(form->geometry());
    const bool reset = std::exchange(effectRow, row) != row;
    if (row < 0) {
      effects->setEntries(false, Json::array(), true);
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
        } else if (auto* textBox = dynamic_cast<glacier::TextEdit*>(control.widget)) {
          if (reset) {
            textBox->clearHistory();
            textBox->setCursorPosition(0);
          }

          textBox->setText(std::string(fields.text(key)));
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
    refreshAnimation();
    syncDamage();
    if (reset) {
      note->clearHistory();
      note->setCursorPosition(0);
    }

    note->setText(std::string(item.text("note")));
    updating = false;
    const auto& entries = item.effects();
    effects->setEnabled(entries.is_null() || entries.is_array());
    effects->setEntries(false, entries, reset);
  }

  void refresh(int preferred) {
    updating = true;
    list->clearRows();
    const int selected = controller.rebuild(preferred, [this](std::string title) {
      list->addRow({std::move(title)});
    });
    if (selected >= 0) {
      list->setSelectedRow(selected);
      list->scrollToRow(selected);
    }

    updating = false;
    populate(controller.slot());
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

  if (!m->controller.load(file, reload, m->error)) {
    if (m->controller.file().empty()) {
      m->refresh(-1);
      m->effects->setProject({});
    }

    return false;
  }

  m->animationNames.clear();
  m->effectRow = -1;
  m->effects->setProject(file.parent_path(), events);
  m->refresh(1);
  return true;
}

void ItemEditor::setAnimations(const DatabasePages& pages, bool grouped) {
  m->grouped = grouped;
  m->animationNames = pages.constantNames("animations");
  m->refreshAnimation();
}

void ItemEditor::checkpoint() {
  m->controller.checkpoint();
}

const nlohmann::ordered_json& ItemEditor::items() const {
  return m->controller.document().rows();
}

glacier::LineEdit* ItemEditor::propertyInput() const {
  return m->ready && isVisible() ? activeNumberEditor(m->numbers) : nullptr;
}

bool ItemEditor::hasPendingInput() const {
  return m->ready && isVisible() && m->controller.slot() >= 0 && std::ranges::any_of(m->numbers, &glacier::SpinBox::hasPendingChange);
}

void ItemEditor::commitInput() {
  if (auto* spin = dynamic_cast<glacier::SpinBox*>(glacier::FocusChain(*m->form).current())) {
    spin->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  }
}

bool ItemEditor::stage(rpgm::DatabaseSave& batch) {
  commitInput();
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

  if (!m->controller.resize(count, m->controller.preferred())) {
    return false;
  }

  m->refresh(std::min(m->controller.preferred(), count));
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
  if (const auto slot = m->controller.undo(redo, m->controller.preferred())) {
    m->refresh(*slot);
  }
}

void ItemEditor::discard() {
  if (!m->ready) {
    return;
  }

  m->controller.discard();
  m->effectRow = -1;
  m->error.clear();
  m->refresh(m->controller.preferred());
}

int ItemEditor::selectedSlot() const {
  return m->controller.slot();
}

int ItemEditor::selectedId() const {
  return m->controller.document().id(m->controller.slot());
}

std::string_view ItemEditor::name() const {
  return m->controller.document().name(m->controller.slot());
}

void ItemEditor::filter(std::string_view query, bool nameOnly) {
  if (m->ready && m->controller.filter(query, nameOnly)) {
    m->refresh(m->controller.preferred());
  }
}

bool ItemEditor::hasEffectReference(int id, int effect) const {
  return m->ready && m->controller.hasEffectReference(id, effect);
}

bool ItemEditor::selectItem(int id, int effect) {
  const int row = m->controller.visibleRow(id, effect);
  if (!m->ready || row < 0) {
    return false;
  }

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

  if (m->animations.isOpen()) {
    m->animations.handle(event);
    return true;
  }

  if (m->icons.isOpen()) {
    m->icons.handle(event);
    return true;
  }

  // Keep the press with the form until release, even if the pointer
  // moves onto the record list or another section.
  glacier::FocusChain focus(*m->form);
  const auto controls = focus.tabStops();
  if (std::ranges::any_of(controls, [](const auto* control) {
        return control->isPressed() && control->isFocused();
      })) {
    return m->form->handleEvent(event);
  }

  if (m->controller.slot() >= 0 && m->effects->handle(renderer, event, cursor)) {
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

  if (event.type == MouseDown && event.button == 1 && m->list->geometry().contains(cursor)) {
    // Finish the old row's spin edit before selection repopulates its controls.
    focus.handleEvent(renderer, event);
    return m->list->handleClick(cursor, event.clicks);
  }

  if (m->controller.slot() < 0) {
    return false;
  }

  for (auto* widget : controls) {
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
        focus.handleEvent(renderer, event);
        combo->showPopup(renderer);
        return true;
      }

      if (dynamic_cast<glacier::SpinBox*>(widget) != nullptr || dynamic_cast<glacier::AbstractButton*>(widget) != nullptr) {
        return m->form->handleEvent(event);
      }
    }

    if (auto* textBox = dynamic_cast<glacier::TextEdit*>(widget); textBox != nullptr && textBox->isFocused() && textBox->handleEvent(event)) {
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
  return m->animations.isOpen() || m->icons.isOpen() || isEditingEffect();
}

bool ItemEditor::isEditingEffect() const {
  return m->ready && m->effects->isEditing();
}

void ItemEditor::renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (m->animations.isOpen()) {
    m->animations.setLayoutDirection(layoutDirection());
    m->animations.render(renderer, theme);
  } else if (m->icons.isOpen()) {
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
