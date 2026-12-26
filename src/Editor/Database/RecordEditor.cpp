#include "Editor/Database/RecordEditor.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EnemyEntries.hpp"
#include "Database/Globals.hpp"
#include "Database/StateRemoval.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/IconSheet.hpp"
#include "Editor/Database/RecordCommands.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Database/ScopeChoices.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/CommonEventRecord.ui.hpp"
#include "Editor/Database/EnemyAction.ui.hpp"
#include "Editor/Database/EnemyDrop.ui.hpp"
#include "Editor/Database/EnemyRecord.ui.hpp"
#include "Editor/Database/EquipmentRecord.ui.hpp"
#include "Editor/Database/SkillRecord.ui.hpp"
#include "Editor/Database/StateRecord.ui.hpp"
#endif
#include <array>
#include <cstddef>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
using glacier::tr;
using glacier::trFormat;

namespace {
enum Category {
  Skill = 2,
  Weapon = 4,
  Armor = 5,
  Enemy = 6,
  State = 8,
  CommonEvent = 11
};

enum class Picker {
  None,
  Icon,
  Battler,
  Animation,
  Trigger,
  Drop,
  Skill,
  State,
  Switch
};

constexpr std::array CONDITION_IDS{"always", "turn", "hp", "mp", "state", "party", "switch"};
constexpr std::array DROP_KINDS{"", "items", "weapons", "armors"};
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
  case Skill:
    return 0;
  case Weapon:
  case Armor:
    return 1;
  case Enemy:
    return 2;
  case State:
    return 3;
  case CommonEvent:
    return 4;
  default:
    return -1;
  }
}

const record::Json& lookup(const record::Json& object, std::string_view key) {
  if (!key.contains('/')) {
    return record::field(object, key);
  }

  static const record::Json empty;
  const auto path = record::Json::json_pointer("/" + std::string(key));
  return object.contains(path) ? object[path] : empty;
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
  std::unique_ptr<record::RecordCommands> commands;
  bool syncing{}, sideView{};
  int iconSize{IconSheet::STANDARD_SIZE};
  std::filesystem::path directory;
  std::vector<glacier::Widget*> fields;
  std::map<glacier::ComboBox*, std::vector<int>> values;
  glacier::ComboBox* popup{};
  bool opening{};
  Picker pending{};
  glacier::Vec2 pointer{};
  rpgm::EnemyEntries::Drop dropValue;
  std::array<int, DROP_KINDS.size()> dropIds{};
  int slot{-1}, condition{-1};
  std::array<int, 3> references{};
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

    pending = Picker::None;
  }

  const auto& object() const {
    return selected.value();
  }

  int value(std::string_view key) const {
    return record::number(lookup(object(), key));
  }

  void choose(Picker picker, const std::string& type, int id) {
    pending = picker;
    owner.objectRequested.emit(type, id);
  }

  std::string reference(std::string_view kind, int id) const {
    if (kind == "animations" && id == -1) {
      return glacier::tr("Normal Attack");
    }

    if (id == 0) {
      return glacier::tr("None");
    }

    if (const auto* catalogue = selected.pages.editedCatalogue(kind); catalogue && id > 0) {
      if (kind == "switches" && catalogue->contains(kind)) {
        const auto& switches = (*catalogue)[kind];
        if (switches.is_array() && size_t(id) < switches.size() && switches[id].is_string()) {
          return switches[id].get<std::string>();
        }
      } else if (catalogue->is_array()) {
        if (size_t(id) < catalogue->size() && record::number(lookup((*catalogue)[id], "id")) == id) {
          return record::text((*catalogue)[id], "name");
        }

        for (const auto& row : *catalogue) {
          if (record::number(lookup(row, "id")) == id) {
            return record::text(row, "name");
          }
        }
      }

      return std::format("#{}", id);
    }

    if (auto* db = ::Database::instance(); db && db->basePath == directory.parent_path() && id > 0) {
      if (kind == "skills") {
        return db->skillNameOrId(id);
      }

      if (kind == "states") {
        return db->stateNameOrId(id);
      }

      if (kind == "switches") {
        return db->switchNameOrId(id);
      }

      if (kind == "animations") {
        return db->animationNameOrId(id);
      }

      if (kind == "items") {
        return db->itemNameOrId(id);
      }

      if (kind == "weapons") {
        return db->weaponNameOrId(id);
      }

      if (kind == "armors") {
        return db->armorNameOrId(id);
      }
    }

    const auto it = choices->names().find(kind);
    if (it != choices->names().end() && id >= 0 && size_t(id) < it->second.size() && !it->second[id].empty()) {
      return it->second[id];
    }

    return std::format("#{}", id);
  }

  void connectMain() {
    effects = main.get<EffectList>(selected.category == Skill ? "effects" : "traits");
    if (effects) {
      effects->changed.connect([this](record::Json entries) {
        if (!syncing && active == &main) {
          selected.set(selected.category == Skill ? "effects" : "traits", std::move(entries));
        }
      });
    }

    if (auto* button = main.button("iconIndex")) {
      button->clicked.connect([this] {
        pending = Picker::Icon;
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
        pending = Picker::Battler;
        owner.imageRequested.emit(sideView ? "sv_enemies" : "enemies", record::text(object(), "battlerName"));
      });
    }

    if (auto* preview = main.button("previewCommonEvent")) {
      preview->clicked.connect([this] {
        if (selected.category == CommonEvent && active == &main) {
          owner.previewRequested.emit(record::field(object(), "list"));
        }
      });
    }

    if (auto* list = main.get<CommandView>("list")) {
      commands = std::make_unique<record::RecordCommands>(selected, main, *list, owner.commandRequested);
    }

    if (selected.category == Enemy) {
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
      } else if (auto* script = dynamic_cast<glacier::ScriptEditor*>(&widget)) {
        script->textChanged.connect([update](std::string_view str) {
          update(std::string(str));
        });
      } else if (auto* spin = dynamic_cast<glacier::SpinBox*>(&widget)) {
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
    if (!object().is_object()) {
      return;
    }

    if ((selected.category == Armor && (key == "wtypeId" || key == "animationId")) || (selected.category == Weapon && (key == "atypeId" || key == "etypeId"))) {
      return;
    }

    if (selected.category == State && (key == "minTurns" || key == "maxTurns")) {
      const rpgm::StateRemoval removal(object());
      const int turns = record::number(data);
      if (removal.timed()) {
        auto next = key == "minTurns" ? removal.withMinimum(turns) : removal.withMaximum(turns);
        selected.pages.set(selected.path, std::move(next));
      }

      // Resync both controls from the accepted record, including failed edits.
      syncing = true;
      const rpgm::StateRemoval current(object());
      setImportedValue(*main.spin("minTurns"), current.minimum(), 1, 9999);
      setImportedValue(*main.spin("maxTurns"), current.maximum(), 1, 9999);
      syncing = false;
      return;
    }

    if (!selected.set(key, std::move(data))) {
      return;
    }

    if (key == "name") {
      switch (selected.category) {
      case Skill:
        choices->renameRecord("skills", selected.path, record::text(object(), key));
        break;
      case State:
        choices->renameRecord("states", selected.path, record::text(object(), key));
        break;
      case CommonEvent:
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
    case Skill:
      for (auto* key : {"damage/variance", "damage/critical", "damage/formula", "damage/elementId"}) {
        main.layout->widget(key)->setEnabled(value("damage/type") != 0);
      }

      break;
    case CommonEvent: {
      const auto trigger = value("trigger");
      const bool automatic = trigger == static_cast<int>(CommonEventTriggerType::Autorun) || trigger == static_cast<int>(CommonEventTriggerType::Parallel);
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
    case State: {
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
      if (selected.category == Enemy) {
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
      button->setImage(name.empty() ? glacier::Image{} : sideView ? resources->loadSVEnemyImage(name, hue) : resources->loadEnemyImage(name, hue));
    }
  }

  void refresh() {
    owner.pickersInvalidated.emit();
    show(nullptr);
    const auto page = selected.pages.category();
    const int index = formIndex(page);
    if (index < 0 || selected.path.empty()) {
      return;
    }

    if (selected.category != page) {
      selected.category = -1;
      commands.reset();
      effects = nullptr;
      fields.clear();
      values.clear();
      if (!load(main, index)) {
        return;
      }

      selected.category = page;
      connectMain();
      if (auto* image = main.get<CheckerboardButton>("iconIndex")) {
        image->setSizePolicy(glacier::SizePolicy::ignored());
      }
    }

    if (!object().is_object()) {
      return;
    }

    syncing = true;
    show(&main);
    const auto folder = selected.pages.file().parent_path();
    const auto updateSystem = [this](const record::Json& system) {
      sideView = record::flag(system, "optSideView");
      const auto* db = ::Database::instance();
      const bool mz = db && db->basePath == directory.parent_path() ? db->isMZ() : system.contains("advanced") || system.contains("battleSystem");
      iconSize = mz ? record::integer(system, "iconSize", IconSheet::STANDARD_SIZE) : IconSheet::STANDARD_SIZE;
    };

    if (const auto* system = selected.pages.editedCatalogue("switches")) {
      directory = folder;
      updateSystem(*system);
    } else if (folder != directory) {
      directory = folder;
      if (const auto input = rpgm::databaseInput(rpgm::files::dataFile(folder, rpgm::files::SYSTEM))) {
        updateSystem(input->value());
      } else {
        sideView = false;
        iconSize = IconSheet::STANDARD_SIZE;
      }
    }

    choices->setProject(folder);
    if (page == Weapon || page == Armor) {
      for (auto key : {"weaponTypeRow", "animationRow"}) {
        main.layout->widget(key)->setVisible(page == Weapon);
      }

      for (auto key : {"armorTypeRow", "equipTypeRow"}) {
        main.layout->widget(key)->setVisible(page == Armor);
      }
    }

    main.layout->setGeometry(owner.geometry());
    for (auto* widget : fields) {
      auto key = widget->objectName();
      const auto& data = lookup(object(), key);
      if (auto* edit = dynamic_cast<glacier::LineEdit*>(widget)) {
        edit->setText(data.is_string() ? data.get<std::string>() : "");
      }

      if (auto* script = dynamic_cast<glacier::ScriptEditor*>(widget)) {
        script->setText(record::text(object(), key));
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
      effects->setEntries(page != Skill, record::field(object(), page == Skill ? "effects" : "traits"));
    }

    if (commands) {
      commands->bind("list");
    }

    if (page == Enemy) {
      showEnemy();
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
      return std::format("#{}", std::to_underlying(item.condition));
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

    main.button("edit")->clicked.connect([this, table] {
      openAction(table->selectedRow());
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

  void showEnemy() {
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

    bool has = table->rowCount() > 0;
    main.button("edit")->setEnabled(has);
    main.button("remove")->setEnabled(has);
    if (has) {
      table->setSelectedRow(0);
    }

    for (int index = 0; index < 3; ++index) {
      const auto item = entries.drop(index);
      auto* button = main.button(std::format("dropItems/{}", index));
      const bool valid = item && item->kind >= 0 && static_cast<std::size_t>(item->kind) < DROP_KINDS.size();
      button->setEnabled(valid);
      if (!valid) {
        button->setText(tr("Invalid drop"));
      } else {
        button->setText(item->kind > 0 ? std::format("{}  (1/{})", reference(DROP_KINDS.at(item->kind), item->id), item->denominator) : tr("None"));
      }
    }
  }

  void updateDrop() {
    const bool enabled = dropValue.kind > 0;
    drop.spin("denominator")->setEnabled(enabled);
    drop.button("dataId")->setEnabled(enabled);
    drop.button("dataId")->setText(enabled ? reference(DROP_KINDS.at(dropValue.kind), dropValue.id) : "");
  }

  void openDrop(int index) {
    const auto item = rpgm::EnemyEntries(object()).drop(index);
    if (!item || item->kind < 0 || static_cast<std::size_t>(item->kind) >= DROP_KINDS.size()) {
      return;
    }

    if (!drop.layout->rootWidget()) {
      if (!load(drop, 6)) {
        return;
      }

      auto* combo = drop.get<glacier::ComboBox>("kind");
      combo->currentIndexChanged.connect([this](int type) {
        if (!syncing && type >= 0 && static_cast<std::size_t>(type) < dropIds.size()) {
          dropIds.at(dropValue.kind) = dropValue.id;
          dropValue.kind = type;
          dropValue.id = dropIds.at(type);
          updateDrop();
        }
      });

      drop.button("dataId")->clicked.connect([this] {
        if (dropValue.kind > 0) {
          choose(Picker::Drop, DROP_KINDS.at(dropValue.kind), dropValue.id);
        }
      });

      drop.button("accept")->clicked.connect([this] {
        dropValue.denominator = drop.spin("denominator")->value();
        const rpgm::EnemyEntries entries(object());
        if (entries.drop(slot) == dropValue) {
          show(&main);
          return;
        }

        auto rows = entries.withDrop(slot, dropValue);
        if (rows && selected.set("dropItems", std::move(*rows))) {
          show(&main);
          showEnemy();
        }
      });

      drop.button("cancel")->clicked.connect([this] {
        show(&main);
      });
    }

    show(&drop);
    slot = index;
    dropValue = *item;
    dropIds.fill(1);
    syncing = true;
    auto* combo = drop.get<glacier::ComboBox>("kind");
    combo->setItems({tr("None"), tr("Item"), tr("Weapon"), tr("Armor")});
    combo->setCurrentIndex(dropValue.kind);
    setImportedValue(*drop.spin("denominator"), dropValue.denominator, 1, 1000);
    syncing = false;
    updateDrop();
  }

  void removeAction() {
    auto rows = rpgm::EnemyEntries(object()).withoutAction(main.table("actions")->selectedRow());
    if (rows && selected.set("actions", std::move(*rows))) {
      showEnemy();
    }
  }

  void updateAction(int type) {
    condition = type;
    for (int i = 0; i < int(CONDITION_IDS.size()); ++i) {
      action.get<glacier::RadioButton>(CONDITION_IDS[i])->setChecked(type == i);
    }

    for (auto id : {"turnStart", "turnEnd", "hpStart", "hpEnd", "mpStart", "mpEnd", "stateId", "level", "switchId"}) {
      const std::string_view key = id;
      int group = key.starts_with("turn") ? 1 : key.starts_with("hp") ? 2 : key.starts_with("mp") ? 3 : key == "stateId" ? 4 : key == "level" ? 5 : 6;
      action.layout->widget(id)->setEnabled(type == group);
    }

    action.button("skillId")->setText(reference("skills", references[0]));
    action.button("stateId")->setText(type == 4 ? reference("states", references[1]) : "");
    action.button("switchId")->setText(type == 6 ? reference("switches", references[2]) : "");
  }

  void openAction(int index) {
    if (!action.layout->rootWidget()) {
      if (!load(action, 5)) {
        return;
      }

      for (int i = 0; i < int(CONDITION_IDS.size()); ++i) {
        action.get<glacier::RadioButton>(CONDITION_IDS[i])->clicked.connect([this, i] {
          updateAction(i);
        });
      }

      action.button("skillId")->clicked.connect([this] {
        choose(Picker::Skill, "skills", references[0]);
      });

      action.button("stateId")->clicked.connect([this] {
        choose(Picker::State, "states", references[1]);
      });

      action.button("switchId")->clicked.connect([this] {
        choose(Picker::Switch, "switches", references[2]);
      });

      action.button("accept")->clicked.connect([this] {
        applyAction();
      });

      action.button("cancel")->clicked.connect([this] {
        show(&main);
      });
    }

    const auto item = rpgm::EnemyEntries(object()).action(index);
    if (!item) {
      return;
    }

    slot = index;
    const int type = std::to_underlying(item->condition);
    references = {item->skill, item->condition == ActionCondition::State ? item->first : 1, item->condition == ActionCondition::Switch ? item->first : 1};
    setImportedValue(*action.spin("rating"), item->rating, 1, 9);
    setImportedValue(*action.spin("level"), item->condition == ActionCondition::Party_Level ? item->first : 1, 1, 99);
    for (int group = 1; group <= 3; ++group) {
      const bool turn = group == std::to_underlying(ActionCondition::Turn);
      const int limit = turn ? std::numeric_limits<int>::max() : 100;
      const int end = turn ? 0 : 100;
      const auto* const name = CONDITION_IDS.at(group);
      setImportedValue(*action.spin(std::format("{}Start", name)), group == type ? item->first : 0, 0, limit);
      setImportedValue(*action.spin(std::format("{}End", name)), group == type ? item->second : end, 0, limit);
    }

    updateAction(type);
    show(&action);
  }

  void applyAction() {
    rpgm::EnemyEntries::Action value{.condition = static_cast<ActionCondition>(condition), .skill = references.front(), .rating = action.spin("rating")->value()};
    switch (value.condition) {
    case ActionCondition::Turn:
    case ActionCondition::HP:
    case ActionCondition::MP: {
      const auto* const name = CONDITION_IDS.at(condition);
      value.first = action.spin(std::format("{}Start", name))->value();
      value.second = action.spin(std::format("{}End", name))->value();
      break;
    }
    case ActionCondition::State:
      value.first = references.at(1);
      break;
    case ActionCondition::Party_Level:
      value.first = action.spin("level")->value();
      break;
    case ActionCondition::Switch:
      value.first = references.at(2);
      break;
    default:
      break;
    }

    auto rows = rpgm::EnemyEntries(object()).withAction(slot, value);
    if (rows && selected.set("actions", std::move(*rows))) {
      show(&main);
      showEnemy();
      auto* table = main.table("actions");
      table->setSelectedRow(slot < 0 ? table->rowCount() - 1 : slot);
    }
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

void RecordEditor::refresh() {
  m->refresh();
}

void RecordEditor::setRecord(std::string path) {
  m->selected.path = std::move(path);
  refresh();
}

bool RecordEditor::selectStep(int step) {
  return m->active == &m->main && m->commands != nullptr && m->commands->selectStep(step);
}

EffectList* RecordEditor::effects() const {
  return m->active == &m->main ? m->effects : nullptr;
}

void RecordEditor::setObject(int id) {
  if (!m->object().is_object()) {
    return;
  }

  auto picker = std::exchange(m->pending, Picker::None);
  if (picker == Picker::Animation && id >= -1) {
    if (m->selected.set("animationId", id)) {
      m->main.button("animationId")->setText(m->reference("animations", id));
    }

    return;
  }

  if (id <= 0) {
    return;
  }

  if (picker == Picker::Trigger) {
    const auto* button = m->main.button("switchId");
    if (m->selected.category == CommonEvent && button != nullptr && button->isEnabled() && m->selected.set("switchId", id)) {
      m->dependencies();
    }
  } else if (picker == Picker::Drop) {
    m->dropValue.id = id;
    m->updateDrop();
  } else if (picker == Picker::Skill || picker == Picker::State || picker == Picker::Switch) {
    m->references[picker == Picker::Skill ? 0 : picker == Picker::State ? 1 : 2] = id;
    m->updateAction(m->condition);
  }
}

IconSheet RecordEditor::iconSheet() const {
  return {ResourceManager::instance()->loadSystemImage("IconSet"), m->iconSize};
}

void RecordEditor::setIcon(int index) {
  if (m->pending == Picker::Icon) {
    m->pending = Picker::None;
    if (index >= 0 && m->selected.set("iconIndex", index)) {
      m->showImage();
    }
  }
}

void RecordEditor::setImage(std::string name) {
  if (m->pending == Picker::Battler) {
    m->pending = Picker::None;
    if (ResourceManager::validSheetName(name) && m->selected.set("battlerName", std::move(name))) {
      m->showImage();
    }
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
    if (event.type == KeyEscape) {
      m->show(&m->main);
      return true;
    }

    return form->handle(event, m->pointer);
  }

  if (m->commands && m->commands->handle(event, m->pointer)) {
    return true;
  }

  if (auto* table = form->table("actions")) {
    if (form->tableInput(*table, event, m->pointer)) {
      if (m->active == form && event.type == MouseDown && event.clicks == 2 && table->rowAt(m->pointer) >= 0) {
        m->openAction(table->selectedRow());
      }

      return true;
    }

    if (table->isFocused()) {
      if (event.type == KeyDelete) {
        m->removeAction();
        return true;
      }

      if (event.type == KeyEnter) {
        m->openAction(table->selectedRow());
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
