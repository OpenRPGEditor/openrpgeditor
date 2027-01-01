#include "Editor/Database/RecordEditor.hpp"
#include "Database/EnemyEntries.hpp"
#include "Database/Globals.hpp"
#include "Database/StateRemoval.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/EffectController.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/EnemyDraft.hpp"
#include "Editor/Database/IconSheet.hpp"
#include "Editor/Database/NumberEditorPriv.hpp"
#include "Editor/Database/RecordCommands.hpp"
#include "Editor/Database/RecordController.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Database/ScopeChoices.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/CommonEventRecord.ui.hpp"
#include "Editor/Database/EnemyAction.ui.hpp"
#include "Editor/Database/EnemyDrop.ui.hpp"
#include "Editor/Database/EnemyRecord.ui.hpp"
#include "Editor/Database/EquipmentRecord.ui.hpp"
#include "Editor/Database/SkillRecord.ui.hpp"
#include "Editor/Database/StateRecord.ui.hpp"
#endif
#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
using glacier::tr;
using glacier::trFormat;

namespace {
using record::Picker;

struct ConditionFields {
  ActionCondition type{};
  const char* radio{};
  const char* first{};
  const char* second{};
};

constexpr std::array CONDITION_FIELDS{
    ConditionFields{.type = ActionCondition::Always, .radio = "always"},
    ConditionFields{.type = ActionCondition::Turn, .radio = "turn", .first = "turnStart", .second = "turnEnd"},
    ConditionFields{.type = ActionCondition::HP, .radio = "hp", .first = "hpStart", .second = "hpEnd"},
    ConditionFields{.type = ActionCondition::MP, .radio = "mp", .first = "mpStart", .second = "mpEnd"},
    ConditionFields{.type = ActionCondition::State, .radio = "state", .first = "stateId"},
    ConditionFields{.type = ActionCondition::Party_Level, .radio = "party", .first = "level"},
    ConditionFields{.type = ActionCondition::Switch, .radio = "switch", .first = "switchId"},
};

using record::DROP_KINDS;
constexpr std::array FORM_NAMES{"SkillRecord", "EquipmentRecord", "EnemyRecord", "StateRecord", "CommonEventRecord", "EnemyAction", "EnemyDrop"};

bool load(record::Form& form, size_t index) {
#if ORE_COMPILE_LAYOUTS
  const std::array defs{
      &glacier::generated::SKILL_RECORD,        &glacier::generated::EQUIPMENT_RECORD, &glacier::generated::ENEMY_RECORD, &glacier::generated::STATE_RECORD,
      &glacier::generated::COMMON_EVENT_RECORD, &glacier::generated::ENEMY_ACTION,     &glacier::generated::ENEMY_DROP,
  };
  return form.load(FORM_NAMES[index], defs[index]);
#else
  return form.load(FORM_NAMES[index], nullptr);
#endif
}

int formIndex(int page) {
  switch (page) {
  case categoryId(DatabaseCategory::Skill):
    return 0;
  case categoryId(DatabaseCategory::Weapon):
  case categoryId(DatabaseCategory::Armor):
    return 1;
  case categoryId(DatabaseCategory::Enemy):
    return 2;
  case categoryId(DatabaseCategory::State):
    return 3;
  case categoryId(DatabaseCategory::CommonEvent):
    return 4;
  default:
    return -1;
  }
}

void setImportedValue(glacier::SpinBox& spin, int value, int low, int high) {
  spin.setRange(glacier::util::min(low, value), glacier::util::max(high, value));
  spin.setValue(value);
}

bool displayed(const glacier::Widget& widget) {
  for (auto* current = &widget; current; current = current->parentWidget()) {
    if (!current->isVisible() || !current->isEnabled()) {
      return false;
    }
  }

  return true;
}
} // namespace

struct RecordEditor::Impl {
  RecordEditor& owner;
  record::Selection selected;
  std::shared_ptr<EffectChoices> choices;
  record::Form main, action, drop;
  record::Form* active{};
  EffectList* effects{};
  record::EffectController effectController;
  std::unique_ptr<record::RecordCommands> commands;
  bool syncing{};
  std::vector<glacier::Widget*> fields;
  std::vector<glacier::SpinBox*> numbers;
  std::map<glacier::ComboBox*, std::vector<int>> values;
  glacier::ComboBox* popup{};
  bool opening{};
  record::RecordController controller{selected};
  glacier::Vec2 pointer{};
  record::EnemyDraft draft{selected};
  glacier::ScopedConnection translation;

  Impl(RecordEditor& view, DatabasePages& data, std::shared_ptr<EffectChoices> options)
  : owner(view)
  , selected{data, -1, {}}
  , choices(options ? std::move(options) : std::make_shared<EffectChoices>())
  , main(view)
  , action(view)
  , drop(view) {
    auto& factory = main.layout->factory();
    factory.registerType<CheckerboardButton>("CheckerboardButton", "Images", "PushButton");
    factory.registerType<CommandView>("CommandView", "Database", "TableView");
    factory.registerType(
        "EffectList",
        [this](glacier::Widget& parent, const glacier::WidgetFactory::Properties&) {
          return glacier::WidgetFactory::describe(*parent.emplaceChild<EffectList>(choices));
        },
        "Database", "Widget");
    translation = glacier::translations().changed.connectScoped([this] {
      refresh();
    });
  }

  void show(record::Form* next) {
    if (popup) {
      popup->hidePopup();
    }

    popup = nullptr;
    opening = false;
    if (active) {
      active->layout->setVisible(false);
    }

    active = next;
    if (active) {
      active->layout->setVisible(true);
    }

    controller.cancel();
  }

  const auto& object() const {
    return selected.value();
  }

  int value(std::string_view key) const {
    return record::number(record::lookup(object(), key));
  }

  void choose(Picker picker, const std::string& type, int id) {
    controller.begin(picker, draft.index());
    owner.objectRequested.emit(type, id);
  }

  std::string reference(std::string_view kind, int id) const {
    if (kind == "animations" && id == -1) {
      return glacier::tr("Normal Attack");
    }

    if (id == 0) {
      return glacier::tr("None");
    }

    return controller.reference(kind, id);
  }

  void connectMain() {
    const auto* catalogue = record::EffectController::catalogue(selected.pages);
    effects = catalogue != nullptr ? main.get<EffectList>(catalogue->field()) : nullptr;
    if (effects) {
      effects->changed.connect([this](record::Json entries) {
        if (!syncing && active == &main && !effectController.apply(selected, std::move(entries), effects->rowChange())) {
          refresh();
        }
      });
    }

    if (auto* button = main.button("iconIndex")) {
      button->clicked.connect([this] {
        controller.begin(Picker::Icon);
        owner.iconRequested.emit(value("iconIndex"));
      });
    }

    if (auto* button = main.button("animationId")) {
      button->clicked.connect([this] {
        choose(Picker::Animation, "animations", value("animationId"));
      });
    }

    if (auto* button = main.button("switchId")) {
      button->clicked.connect([this] {
        choose(Picker::Trigger, "switches", value("switchId"));
      });
    }

    if (auto* button = main.button("battlerName")) {
      button->clicked.connect([this] {
        controller.begin(Picker::Battler);
        owner.imageRequested.emit(controller.graphics().sideView ? "sv_enemies" : "enemies", record::text(object(), "battlerName"));
      });
    }

    if (auto* preview = main.button("previewCommonEvent")) {
      preview->clicked.connect([this] {
        if (selected.category == categoryId(DatabaseCategory::CommonEvent) && active == &main) {
          owner.previewRequested.emit(record::field(object(), "list"));
        }
      });
    }

    if (auto* list = main.get<CommandView>("list")) {
      commands = std::make_unique<record::RecordCommands>(selected, main, *list, owner.commandRequested);
    }

    if (selected.category == categoryId(DatabaseCategory::Enemy)) {
      connectEnemies();
    }

    bind(*main.layout->rootWidget());
  }

  void bind(glacier::Widget& widget) {
    if (dynamic_cast<EffectList*>(&widget) || dynamic_cast<glacier::TableView*>(&widget)) {
      return;
    }

    const std::string key(widget.objectName());
    if (!key.empty()) {
      auto update = [this, key](auto data) {
        if (active == &main && !syncing) {
          commit(key, std::move(data));
        }
      };

      if (auto* edit = dynamic_cast<glacier::LineEdit*>(&widget)) {
        edit->textChanged.connect([update](std::string_view str) {
          update(std::string(str));
        });
      } else if (auto* textBox = dynamic_cast<glacier::TextEdit*>(&widget)) {
        textBox->textChanged.connect([update](std::string_view str) {
          update(std::string(str));
        });
      } else if (auto* spin = dynamic_cast<glacier::SpinBox*>(&widget)) {
        numbers.push_back(spin);
        spin->valueChanged.connect(update);
      } else if (auto* check = dynamic_cast<glacier::CheckBox*>(&widget)) {
        check->toggled.connect(update);
      } else if (auto* combo = dynamic_cast<glacier::ComboBox*>(&widget)) {
        combo->currentIndexChanged.connect([this, key, combo, update](int index) {
          if (syncing || active != &main || index < 0) {
            return;
          }

          if (key == "templates") {
            if (index > 0) {
              main.edit("message1")->setText((choices->isMZ() ? "" : " ") + std::string(combo->currentText()));
            }

            combo->setCurrentIndex(0);
            return;
          }

          auto it = values.find(combo);
          if (it != values.end() && size_t(index) < it->second.size()) {
            update(it->second[index]);
          }
        });
      } else {
        bindChildren(widget);
        return;
      }

      fields.push_back(&widget);
      return;
    }

    bindChildren(widget);
  }

  void bindChildren(glacier::Widget& parent) {
    for (const auto& item : parent.children()) {
      if (auto* child = dynamic_cast<glacier::Widget*>(item.get())) {
        bind(*child);
      }
    }
  }

  void commit(const std::string& key, record::Json data) {
    const auto edit = controller.commit(key, std::move(data));
    if (edit == record::RecordController::Edit::Ignored) {
      return;
    }

    if (edit == record::RecordController::Edit::RefreshTurns) {
      // Resync both controls from the accepted record, including failed edits.
      syncing = true;
      const rpgm::StateRemoval current(object());
      setImportedValue(*main.spin("minTurns"), current.minimum(), 1, 9999);
      setImportedValue(*main.spin("maxTurns"), current.maximum(), 1, 9999);
      syncing = false;
      return;
    }

    if (key == "name") {
      switch (selected.category) {
      case categoryId(DatabaseCategory::Skill):
        choices->renameRecord("skills", selected.path, record::text(object(), key));
        break;
      case categoryId(DatabaseCategory::State):
        choices->renameRecord("states", selected.path, record::text(object(), key));
        break;
      case categoryId(DatabaseCategory::CommonEvent):
        choices->renameRecord("commonEvents", selected.path, record::text(object(), key));
        break;
      default:
        break;
      }
    }

    if (key == "battlerHue") {
      showImage();
    }

    if (key == "damage/type" || key == "trigger" || key == "removeByWalking" || key == "removeByDamage" || key == "autoRemovalTiming") {
      dependencies();
    }
  }

  void dependencies() {
    switch (selected.category) {
    case categoryId(DatabaseCategory::Skill):
      for (auto* key : {"damage/variance", "damage/critical", "damage/formula", "damage/elementId"}) {
        main.layout->widget(key)->setEnabled(value("damage/type") != 0);
      }

      break;
    case categoryId(DatabaseCategory::CommonEvent): {
      const bool automatic = controller.automatic();

      auto* button = main.button("switchId");
      if (auto* label = main.layout->widget("switchLabel")) {
        label->setEnabled(automatic);
      }

      button->setEnabled(automatic);
      button->setText(automatic ? reference("switches", value("switchId")) : "");
      if (auto* preview = main.button("previewCommonEvent")) {
        preview->setEnabled(record::field(object(), "list").is_array());
      }

      break;
    }
    case categoryId(DatabaseCategory::State): {
      const rpgm::StateRemoval removal(object());
      main.spin("minTurns")->setEnabled(removal.timed());
      main.spin("maxTurns")->setEnabled(removal.timed());
      main.spin("stepsToRemove")->setEnabled(removal.byWalking());
      main.spin("chanceByDamage")->setEnabled(removal.byDamage());
      break;
    }
    default:
      break;
    }
  }

  void loadNumber(glacier::SpinBox& spin, std::string_view key, const record::Json& data) const {
    int low = 0, high = 100;
    if (key.starts_with("params/")) {
      bool hp = key.ends_with('0'), mp = key.ends_with('1');
      if (selected.category == categoryId(DatabaseCategory::Enemy)) {
        low = mp ? 0 : 1;
        high = hp ? 999999 : mp ? 9999 : 999;
      } else {
        high = hp || mp ? 9999 : 999;
        low = -high;
      }
    } else if (key == "mpCost") {
      high = 9999;
    } else if (key == "tpCost") {
      high = 999;
    } else if (key == "speed") {
      low = -2000;
      high = 2000;
    } else if (key == "repeats") {
      low = 1;
      high = 9;
    } else if (key == "price") {
      high = 999999;
    } else if (key == "exp" || key == "gold") {
      high = 9999999;
    } else if (key == "battlerHue") {
      high = 360;
    } else if (key == "minTurns" || key == "maxTurns" || key == "stepsToRemove") {
      low = 1;
      high = 9999;
    }

    setImportedValue(spin, record::number(data, glacier::util::max(0, low)), low, high);
  }

  void populate(glacier::ComboBox& combo, std::string_view key) {
    std::vector<std::string> labels;
    auto& ids = values[&combo];
    if (key == "scope") {
      populateScopes(combo, choices->isMZ(), value(key), ids);
      return;
    }

    if (key == "damage/elementId") {
      populateDamageElements(combo, *choices, value(key), ids);
      return;
    }

    ids.clear();
    auto append = [&](int index, std::string title) {
      ids.push_back(index);
      labels.push_back(std::move(title));
    };

    const auto names = [&](std::string_view type, int start) {
      auto it = choices->names().find(type);
      if (it == choices->names().end()) {
        return;
      }

      for (int i = start; i < int(it->second.size()); ++i) {
        append(i, it->second[i].empty() ? std::format("#{}", i) : it->second[i]);
      }
    };

    if (key == "templates") {
      // MV prepends the actor name and substitutes the skill. MZ formats both.
      if (choices->isMZ()) {
        combo.setItems({glacier::tr("Template"), glacier::tr("%1 casts %2!"), glacier::tr("%1 does %2!"), glacier::tr("%1 uses %2!")});
      } else {
        combo.setItems({glacier::tr("Template"), glacier::tr("casts %1!"), glacier::tr("does %1!"), glacier::tr("uses %1")});
      }

      return;
    }

    if (key == "occasion") {
      labels = {glacier::tr("Always"), glacier::tr("Battle Screen"), glacier::tr("Menu Screen"), glacier::tr("Never")};
    } else if (key == "hitType") {
      labels = {glacier::tr("Certain Hit"), glacier::tr("Physical Attack"), glacier::tr("Magical Attack")};
    } else if (key == "damage/type") {
      labels = {glacier::tr("None"), glacier::tr("HP Damage"), glacier::tr("MP Damage"), glacier::tr("HP Recovery"), glacier::tr("MP Recovery"), glacier::tr("HP Drain"), glacier::tr("MP Drain")};
    } else if (key == "trigger") {
      labels = {glacier::tr("None"), glacier::tr("Autorun"), glacier::tr("Parallel")};
    } else if (key == "restriction") {
      labels = {glacier::tr("None"), glacier::tr("Attack an Enemy"), glacier::tr("Attack Anyone"), glacier::tr("Attack an Ally"), glacier::tr("Cannot Move")};
    } else if (key == "motion") {
      labels = {glacier::tr("Normal"), glacier::tr("Abnormal"), glacier::tr("Sleep"), glacier::tr("Dead")};
    } else if (key == "overlay") {
      labels = {glacier::tr("None"),        glacier::tr("Poison"), glacier::tr("Blind"),    glacier::tr("Silence"), glacier::tr("Rage"), glacier::tr("Confusion"),
                glacier::tr("Fascination"), glacier::tr("Sleep"),  glacier::tr("Paralyze"), glacier::tr("Curse"),   glacier::tr("Fear")};
    } else if (key == "autoRemovalTiming") {
      labels = {glacier::tr("None"), glacier::tr("Action End"), glacier::tr("Turn End")};
    } else if (key == "etypeId") {
      names("equipTypes", 2);
    } else {
      append(0, glacier::tr("None"));
      if (key == "stypeId") {
        names("skillTypes", 1);
      } else {
        names(key == "atypeId" ? "armorTypes" : "weaponTypes", 1);
      }
    }

    if (ids.empty()) {
      for (int i = 0; i < int(labels.size()); ++i) {
        ids.push_back(i);
      }
    }

    int id = value(key);
    int index = int(std::ranges::find(ids, id) - ids.begin());
    if (index == int(ids.size())) {
      append(id, std::format("#{}", id));
    }

    combo.setItems(std::move(labels));
    combo.setCurrentIndex(index);
  }

  void showImage() {
    auto* resources = ResourceManager::instance();
    if (auto* button = main.get<CheckerboardButton>("iconIndex")) {
      const int index = value("iconIndex");
      const auto sheet = owner.iconSheet();
      if (index <= 0 || !sheet.contains(index)) {
        button->setImage({});
      } else {
        button->setImage(sheet.image(), sheet.source(index), sheet.previewScale());
      }
    }

    if (auto* button = main.get<CheckerboardButton>("battlerName")) {
      const auto name = record::text(object(), "battlerName");
      const int hue = value("battlerHue");
      if (name.empty()) {
        button->setImage({});
      } else if (controller.graphics().sideView) {
        button->setImage(resources->loadSVEnemyImage(name, hue));
      } else {
        button->setImage(resources->loadEnemyImage(name, hue));
      }
    }
  }

  void refresh() {
    controller.cancel();
    owner.pickersInvalidated.emit();
    show(nullptr);
    const auto page = selected.pages.category();
    const int index = formIndex(page);
    if (index < 0 || selected.path.empty()) {
      if (effects != nullptr) {
        effects->setEntries(false, record::Json::array(), true);
      }

      return;
    }

    if (selected.category != page) {
      selected.category = -1;
      commands.reset();
      effects = nullptr;
      fields.clear();
      numbers.clear();
      values.clear();
      if (!load(main, index)) {
        return;
      }

      selected.category = page;
      connectMain();
    }

    if (!object().is_object()) {
      if (effects != nullptr) {
        effects->setEntries(false, record::Json::array(), true);
      }

      return;
    }

    syncing = true;
    show(&main);
    controller.refreshGraphics();
    choices->setProject(selected.pages.file().parent_path());
    if (page == categoryId(DatabaseCategory::Weapon) || page == categoryId(DatabaseCategory::Armor)) {
      for (auto key : {"weaponTypeRow", "animationRow"}) {
        main.layout->widget(key)->setVisible(page == categoryId(DatabaseCategory::Weapon));
      }

      for (auto key : {"armorTypeRow", "equipTypeRow"}) {
        main.layout->widget(key)->setVisible(page == categoryId(DatabaseCategory::Armor));
      }
    }

    main.layout->setGeometry(owner.geometry());
    for (auto* widget : fields) {
      auto key = widget->objectName();
      const auto& data = record::lookup(object(), key);
      if (auto* edit = dynamic_cast<glacier::LineEdit*>(widget)) {
        edit->setText(data.is_string() ? data.get<std::string>() : "");
      }

      if (auto* textBox = dynamic_cast<glacier::TextEdit*>(widget)) {
        textBox->clearHistory();
        textBox->setText(record::text(object(), key));
      }

      if (auto* spin = dynamic_cast<glacier::SpinBox*>(widget)) {
        loadNumber(*spin, key, data);
      }

      if (auto* combo = dynamic_cast<glacier::ComboBox*>(widget)) {
        populate(*combo, key);
      }

      if (auto* check = dynamic_cast<glacier::CheckBox*>(widget)) {
        check->setChecked(data == true);
      }
    }

    if (auto* animation = main.button("animationId")) {
      animation->setText(reference("animations", value("animationId")));
    }

    if (effects) {
      const bool reset = effectController.bind(selected);
      effects->setEntries(effectController.traits(), effectController.entries(), reset);
    }

    if (commands) {
      commands->bind("list");
    }

    if (page == categoryId(DatabaseCategory::Enemy)) {
      showEnemy(draft.sameEnemy() ? main.table("actions")->selectedRow() : 0);
    }

    dependencies();
    showImage();
    syncing = false;
  }

  [[nodiscard]] std::string summary(const rpgm::EnemyEntries::Action& item) const {
    switch (item.condition) {
    case ActionCondition::Always:
      return tr("Always");
    case ActionCondition::Turn:
      return trFormat("Turn {} + {} × X", item.first, item.second);
    case ActionCondition::HP:
      return trFormat("HP {}% – {}%", item.first, item.second);
    case ActionCondition::MP:
      return trFormat("MP {}% – {}%", item.first, item.second);
    case ActionCondition::State:
      return reference("states", item.first);
    case ActionCondition::Party_Level:
      return trFormat("Party Level ≥ {}", item.first);
    case ActionCondition::Switch:
      return reference("switches", item.first);
    default:
      return std::format("#{}", magic_enum::enum_integer(item.condition));
    }
  }

  void connectEnemies() {
    auto* table = main.table("actions");
    table->setColumnsResizable(true);
    table->setDummyRow(glacier::TableView::DummyRowMode::DoubleClick, glacier::tr("Add action…"));
    table->dummyRowActivated.connect([this] {
      openAction(-1);
    });

    main.button("add")->clicked.connect([this] {
      openAction(-1);
    });

    table->rowSelected.connect([this](int row) {
      updateActionButtons(row);
    });

    main.button("edit")->clicked.connect([this, table] {
      editAction(table->selectedRow());
    });

    main.button("remove")->clicked.connect([this] {
      removeAction();
    });

    for (int i = 0; i < 3; ++i) {
      main.button(std::format("dropItems/{}", i))->clicked.connect([this, i] {
        openDrop(i);
      });
    }
  }

  void updateActionButtons(int row) const {
    const bool selectedRow = row >= 0 && row < main.table("actions")->rowCount();
    main.button("edit")->setEnabled(selectedRow && rpgm::EnemyEntries(object()).action(row).has_value());
    main.button("remove")->setEnabled(selectedRow);
  }

  void showEnemy(int row) {
    draft.bindActions();
    auto* table = main.table("actions");
    table->clearRows();
    table->setHeaders({glacier::tr("Skill"), glacier::tr("Condition"), glacier::tr("Rating")});
    const rpgm::EnemyEntries entries(object());
    for (std::size_t index = 0; index < entries.actionCount(); ++index) {
      if (const auto item = entries.action(static_cast<int>(index))) {
        table->addRow({reference("skills", item->skill), summary(*item), std::to_string(item->rating)});
      } else {
        table->addRow({tr("Invalid action"), "", ""});
      }
    }

    const int last = table->rowCount() - 1;
    table->setSelectedRow(row < 0 ? last : glacier::util::min(row, last));
    updateActionButtons(table->selectedRow());

    for (int index = 0; index < 3; ++index) {
      const auto item = entries.drop(index);
      auto* button = main.button(std::format("dropItems/{}", index));
      const bool valid = item && record::EnemyDraft::validKind(item->kind);
      button->setEnabled(valid);
      if (!valid) {
        button->setText(tr("Invalid drop"));
      } else {
        button->setText(item->kind > 0 ? std::format("{}  (1/{})", reference(DROP_KINDS.at(item->kind), item->id), item->denominator) : tr("None"));
      }
    }
  }

  static void resetApply(const record::Form& form) {
    auto* const apply = form.button("accept");
    apply->setEnabled(true);
    apply->setText(tr("Apply"));
    apply->setToolTip({});
  }

  void finishDraft(record::EnemyDraft::Result result) {
    if (result != record::EnemyDraft::Result::Saved) {
      auto* const apply = active->button("accept");
      apply->setText(result == record::EnemyDraft::Result::Conflict ? tr("Entry changed") : tr("Cannot apply"));
      apply->setToolTip(tr("Cancel and reopen this entry to see the latest changes."));
      apply->setEnabled(false);
      return;
    }

    const int row = active == &action ? draft.index() : main.table("actions")->selectedRow();
    show(&main);
    showEnemy(row);
  }

  void cancelDraft() {
    const bool reload = !active->button("accept")->isEnabled();
    show(&main);
    if (reload) {
      showEnemy(main.table("actions")->selectedRow());
    }
  }

  void updateDrop() {
    const bool enabled = draft.drop().kind > 0;
    drop.spin("denominator")->setEnabled(enabled);
    drop.button("dataId")->setEnabled(enabled);
    drop.button("dataId")->setText(enabled ? reference(DROP_KINDS.at(draft.drop().kind), draft.drop().id) : "");
  }

  void openDrop(int index) {
    if (!draft.openDrop(index)) {
      return;
    }

    if (!drop.layout->rootWidget()) {
      if (!load(drop, 6)) {
        return;
      }

      auto* combo = drop.get<glacier::ComboBox>("kind");
      combo->currentIndexChanged.connect([this](int type) {
        if (!syncing && draft.changeKind(type)) {
          controller.cancel();
          updateDrop();
        }
      });

      drop.button("dataId")->clicked.connect([this] {
        if (draft.drop().kind > 0) {
          choose(Picker::Drop, DROP_KINDS.at(draft.drop().kind), draft.drop().id);
        }
      });

      drop.button("accept")->clicked.connect([this] {
        finishDraft(draft.applyDrop(drop.spin("denominator")->value()));
      });

      drop.button("cancel")->clicked.connect([this] {
        cancelDraft();
      });
    }

    show(&drop);
    resetApply(drop);
    syncing = true;
    auto* combo = drop.get<glacier::ComboBox>("kind");
    combo->setItems({tr("None"), tr("Item"), tr("Weapon"), tr("Armor")});
    combo->setCurrentIndex(draft.drop().kind);
    setImportedValue(*drop.spin("denominator"), draft.drop().denominator, 1, 1000);
    syncing = false;
    updateDrop();
  }

  void editAction(int row) {
    if (row >= 0) {
      openAction(row);
    }
  }

  void removeAction() {
    const int row = main.table("actions")->selectedRow();
    if (draft.removeAction(row) != record::EnemyDraft::Result::Invalid) {
      showEnemy(row);
    }
  }

  void linkRates(const ConditionFields& fields) {
    auto* const start = action.spin(fields.first);
    auto* const end = action.spin(fields.second);
    start->valueChanged.connect([this, end](int value) {
      if (!syncing && active == &action && value > end->value()) {
        end->setValue(value);
      }
    });

    end->valueChanged.connect([this, start](int value) {
      if (!syncing && active == &action && value < start->value()) {
        start->setValue(value);
      }
    });
  }

  void updateAction(ActionCondition condition) {
    if (draft.action().condition != condition) {
      controller.changeCondition();
      draft.setCondition(condition);
    }

    for (const auto& fields : CONDITION_FIELDS) {
      const bool enabled = fields.type == condition;
      action.get<glacier::RadioButton>(fields.radio)->setChecked(enabled);
      for (const auto* id : {fields.first, fields.second}) {
        if (id != nullptr) {
          action.layout->widget(id)->setEnabled(enabled);

          if (auto* slider = action.get<glacier::Slider>(std::format("{}Slider", id))) {
            slider->setEnabled(enabled);
          }
        }
      }
    }

    action.button("skillId")->setText(reference("skills", draft.action().skill));
    action.button("stateId")->setText(condition == ActionCondition::State ? reference("states", draft.stateId()) : "");
    action.button("switchId")->setText(condition == ActionCondition::Switch ? reference("switches", draft.switchId()) : "");
  }

  void openAction(int index) {
    if (!action.layout->rootWidget()) {
      if (!load(action, 5)) {
        return;
      }

      for (const auto& fields : CONDITION_FIELDS) {
        action.get<glacier::RadioButton>(fields.radio)->clicked.connect([this, type = fields.type] {
          updateAction(type);
        });

        if (fields.type == ActionCondition::HP || fields.type == ActionCondition::MP) {
          linkRates(fields);
        }
      }

      action.button("skillId")->clicked.connect([this] {
        choose(Picker::Skill, "skills", draft.action().skill);
      });

      action.button("stateId")->clicked.connect([this] {
        choose(Picker::State, "states", draft.stateId());
      });

      action.button("switchId")->clicked.connect([this] {
        choose(Picker::Switch, "switches", draft.switchId());
      });

      action.button("accept")->clicked.connect([this] {
        applyAction();
      });

      action.button("cancel")->clicked.connect([this] {
        cancelDraft();
      });
    }

    if (!draft.openAction(index, main.table("actions")->selectedRow())) {
      return;
    }

    resetApply(action);
    const auto& item = draft.action();
    syncing = true;
    setImportedValue(*action.spin("rating"), item.rating, 1, 9);
    setImportedValue(*action.spin("level"), item.condition == ActionCondition::Party_Level ? item.first : 1, 1, 99);
    for (const auto& fields : CONDITION_FIELDS) {
      if (fields.second == nullptr) {
        continue;
      }

      const bool turn = fields.type == ActionCondition::Turn;
      const int limit = turn ? std::numeric_limits<int>::max() : 100;
      const int defaultEnd = turn ? 0 : 100;
      const bool selectedType = fields.type == item.condition;
      const auto setEndpoint = [&](const char* id, int value) {
        if (!turn) {
          auto* slider = action.get<glacier::Slider>(std::format("{}Slider", id));
          slider->setRange(static_cast<float>(glacier::util::min(0, value)), static_cast<float>(glacier::util::max(limit, value)));
        }

        setImportedValue(*action.spin(id), value, 0, limit);
      };

      setEndpoint(fields.first, selectedType ? item.first : 0);
      setEndpoint(fields.second, selectedType ? item.second : defaultEnd);
    }

    syncing = false;
    updateAction(item.condition);
    show(&action);
  }

  void applyAction() {
    record::EnemyDraft::Parameters inputs{.rating = action.spin("rating")->value(), .level = action.spin("level")->value()};
    for (const auto& fields : CONDITION_FIELDS) {
      if (fields.type == draft.action().condition && fields.second != nullptr) {
        inputs.first = action.spin(fields.first)->value();
        inputs.second = action.spin(fields.second)->value();
        break;
      }
    }

    finishDraft(draft.applyAction(inputs));
  }

  bool comboEvent(const glacier::render::InputEvent& e) {
    using enum glacier::render::InputEventType;
    if (e.type != MouseDown && e.type != KeyEnter && e.type != KeySpace) {
      return false;
    }

    auto stops = glacier::FocusChain(*active->layout).tabStops();
    for (auto* widget : stops) {
      auto* combo = dynamic_cast<glacier::ComboBox*>(widget);
      if (!combo || !displayed(*combo)) {
        continue;
      }

      if (e.type == MouseDown ? (e.button != 1 || !combo->geometry().contains(pointer)) : !combo->isFocused()) {
        continue;
      }

      for (auto* w : stops) {
        w->setFocused(w == combo);
      }

      popup = combo;
      opening = true;
      return true;
    }

    return false;
  }
};

RecordEditor::RecordEditor(DatabasePages& pages, std::shared_ptr<EffectChoices> choices)
: m(std::make_unique<Impl>(*this, pages, std::move(choices))) {}

RecordEditor::~RecordEditor() = default;

bool RecordEditor::supportsCategory(int category) {
  return formIndex(category) >= 0;
}

record::RecordCommands* RecordEditor::commandList() const {
  return m->commands.get();
}

void RecordEditor::refresh() {
  m->refresh();
}

void RecordEditor::setRecord(std::string path) {
  m->selected.path = std::move(path);
  refresh();
}

glacier::LineEdit* RecordEditor::propertyInput() const {
  return m->active == &m->main ? activeNumberEditor(m->numbers) : nullptr;
}

bool RecordEditor::hasPendingInput() const {
  return m->active == &m->main && std::ranges::any_of(m->numbers, &glacier::SpinBox::hasPendingChange);
}

void RecordEditor::commitInput() {
  if (m->active != &m->main) {
    return;
  }

  for (auto* field : m->numbers) {
    if (field->hasPendingChange()) {
      field->handleEvent({.type = glacier::render::InputEventType::FocusLost});
    }
  }
}

bool RecordEditor::selectStep(int step) {
  return m->active == &m->main && m->commands != nullptr && m->commands->selectStep(step);
}

void RecordEditor::restoreAction(int row) {
  if (m->active != &m->main || m->selected.category != categoryId(DatabaseCategory::Enemy)) {
    return;
  }

  auto* table = m->main.table("actions");
  if (row >= 0 && row < table->rowCount()) {
    table->setSelectedRow(row);
    table->scrollToRow(row);
  }
}

EffectList* RecordEditor::effects() const {
  return m->active == &m->main ? m->effects : nullptr;
}

void RecordEditor::cancelPicker() {
  m->controller.cancel();
}

void RecordEditor::setObject(int id) {
  const auto picker = m->controller.acceptObject(id);
  if (picker == Picker::Animation) {
    m->main.button("animationId")->setText(m->reference("animations", id));
  } else if (picker == Picker::Trigger) {
    m->dependencies();
  } else if (picker == Picker::Drop) {
    m->draft.setDropId(id);
    m->updateDrop();
  } else if (picker == Picker::Skill || picker == Picker::State || picker == Picker::Switch) {
    if (picker == Picker::Skill) {
      m->draft.setSkill(id);
    } else if (picker == Picker::State) {
      m->draft.setState(id);
    } else {
      m->draft.setSwitch(id);
    }

    m->updateAction(m->draft.action().condition);
  }
}

IconSheet RecordEditor::iconSheet() const {
  return {ResourceManager::instance()->loadSystemImage("IconSet"), m->controller.graphics().iconSize};
}

void RecordEditor::setIcon(int index) {
  const int size = m->controller.graphics().iconSize;
  if (m->controller.acceptIcon(index) || size != m->controller.graphics().iconSize) {
    m->showImage();
  }
}

void RecordEditor::setImage(std::string name) {
  if (!ResourceManager::validSheetName(name)) {
    cancelPicker();
    return;
  }

  const bool sideView = m->controller.graphics().sideView;
  if (m->controller.acceptImage(std::move(name)) || sideView != m->controller.graphics().sideView) {
    m->showImage();
  }
}

void RecordEditor::setGeometry(const glacier::Rect& bounds) {
  glacier::Widget::setGeometry(bounds);
  for (auto* form : {&m->main, &m->drop, &m->action}) {
    form->layout->setGeometry(bounds);
  }
}

bool RecordEditor::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isVisible() || !m->active || !m->object().is_object()) {
    return false;
  }

  if (event.type == MouseMove || event.type == MouseUp || event.type == MouseDown) {
    m->pointer = {event.x, event.y};
  }

  if (m->popup && m->popup->isPopupVisible() && m->popup->handlePopupEvent(event)) {
    return true;
  }

  if ((event.type == MouseDown || event.type == MouseWheel) && !viewport.contains(m->pointer)) {
    return false;
  }

  if (m->comboEvent(event)) {
    return true;
  }

  auto* form = m->active;
  if (form != &m->main) {
    // A field can cancel an unfinished edit without discarding the rest of the draft.
    if (form->handle(event, m->pointer)) {
      return true;
    }

    if (event.type == KeyEscape) {
      m->cancelDraft();
      return true;
    }

    return false;
  }

  if (m->commands && m->commands->handle(event, m->pointer)) {
    return true;
  }

  if (auto* table = form->table("actions")) {
    if (form->tableInput(*table, event, m->pointer)) {
      if (m->active == form && event.type == MouseDown && event.clicks == 2 && table->rowAt(m->pointer) >= 0) {
        m->editAction(table->selectedRow());
      }

      return true;
    }

    if (table->isFocused()) {
      if (event.type == KeyDelete) {
        m->removeAction();
        return true;
      }

      if (event.type == KeyEnter) {
        m->editAction(table->selectedRow());
        return true;
      }
    }
  }

  return form->handle(event, m->pointer);
}

void RecordEditor::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isVisible() || !m->active || !m->object().is_object()) {
    return;
  }

  m->active->layout->render(renderer, theme);
  if (m->popup) {
    if (m->opening) {
      m->popup->showPopup(renderer);
      m->opening = false;
    }

    m->popup->pollPopupEvents();
    m->popup->renderPopup(renderer, theme);
    if (!m->popup->isPopupVisible()) {
      m->popup = nullptr;
    }
  }
}
} // namespace editor
