#include "Editor/Database/RecordEditor.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/RecordCommands.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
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
#include <cmath>
#include <format>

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

int actionValue(const record::Json& obj, const char* key, bool percentage = false) {
  const auto& value = record::field(obj, key);
  if (!value.is_number()) {
    return 0;
  }

  return int(glacier::util::clamp(std::round(value.get<double>() * (percentage ? 100. : 1.)), 0., double(std::numeric_limits<int>::max())));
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
  std::filesystem::path directory;
  std::vector<glacier::Widget*> fields;
  std::map<glacier::ComboBox*, std::vector<int>> values;
  glacier::ComboBox* popup{};
  bool opening{};
  Picker pending{};
  glacier::Vec2 pointer{};
  record::Json draft;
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

    if ((key == "minTurns" && data > value("maxTurns")) || (key == "maxTurns" && data < value("minTurns"))) {
      auto next = object();
      next["minTurns"] = data;
      next["maxTurns"] = data;
      if (selected.pages.set(selected.path, std::move(next))) {
        syncing = true;
        main.spin(key == "minTurns" ? "maxTurns" : "minTurns")->setValue(value(key));
        syncing = false;
      }

      return;
    }

    if (!selected.set(key, std::move(data))) {
      return;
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
      auto* button = main.button("switchId");
      button->setEnabled(value("trigger") != 0);
      button->setText(button->isEnabled() ? reference("switches", value("switchId")) : "");
      break;
    }
    case State:
      for (auto* key : {"minTurns", "maxTurns"}) {
        main.spin(key)->setEnabled(value("autoRemovalTiming") != 0);
      }

      main.spin("stepsToRemove")->setEnabled(record::flag(object(), "removeByWalking"));
      main.spin("chanceByDamage")->setEnabled(record::flag(object(), "removeByDamage"));
      break;
    default:
      break;
    }
  }

  void range(glacier::SpinBox& spin, std::string_view key) {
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

    spin.setRange(low, high);
  }

  void populate(glacier::ComboBox& combo, std::string_view key) {
    std::vector<std::string> labels;
    auto& ids = values[&combo];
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

    if (key == "scope") {
      labels = {glacier::tr("None"),
                glacier::tr("1 Enemy"),
                glacier::tr("All Enemies"),
                glacier::tr("1 Random Enemy"),
                glacier::tr("2 Random Enemies"),
                glacier::tr("3 Random Enemies"),
                glacier::tr("4 Random Enemies"),
                glacier::tr("1 Ally"),
                glacier::tr("All Allies"),
                glacier::tr("1 Ally (Dead)"),
                glacier::tr("All Allies (Dead)"),
                glacier::tr("The User")};
      if (choices->isMZ()) {
        labels.insert(labels.end(), {glacier::tr("1 Ally (Any)"), glacier::tr("All Allies (Any)"), glacier::tr("Everyone")});
      }
    } else if (key == "occasion") {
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
      if (key == "damage/elementId") {
        append(-1, glacier::tr("Normal Attack"));
      }

      append(0, glacier::tr("None"));
      names(key == "damage/elementId" ? "elements" : key == "stypeId" ? "skillTypes" : key == "atypeId" ? "armorTypes" : "weaponTypes", 1);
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
      const auto sheet = resources->loadSystemImage("IconSet").withFilter(glacier::render::TextureFilter::Nearest);
      const int columns = int(sheet.width()) / 32;
      const int rows = int(sheet.height()) / 32;
      if (index <= 0 || columns <= 0 || rows <= 0 || index / columns >= rows) {
        button->setImage({});
      } else {
        button->setImage(sheet, {float(index % columns) / columns, float(index / columns) / rows, 1.f / columns, 1.f / rows});
      }
    }

    if (auto* button = main.get<CheckerboardButton>("battlerName")) {
      const auto name = record::text(object(), "battlerName");
      const int hue = value("battlerHue");
      button->setImage(name.empty() ? glacier::Image{} : sideView ? resources->loadSVEnemyImage(name, hue) : resources->loadEnemyImage(name, hue));
    }
  }

  void refresh() {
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
    if (folder != directory) {
      directory = folder;
      auto system = rpgm::databaseInput(folder / "System.json");
      sideView = system && record::flag(system->value(), "optSideView");
    }

    if (const auto* system = selected.pages.editedCatalogue("switches")) {
      sideView = record::flag(*system, "optSideView");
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
        range(*spin, key);
        spin->setValue(record::number(data));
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

  std::string summary(const record::Json& item) {
    int type = record::integer(item, "conditionType");
    const bool percent = type == 2 || type == 3;
    const int a = actionValue(item, "conditionParam1", percent);
    const int b = actionValue(item, "conditionParam2", percent);
    switch (type) {
    case 0:
      return glacier::tr("Always");
    case 1:
      return glacier::trFormat("Turn {} + {} × X", a, b);
    case 2:
      return glacier::trFormat("HP {}% – {}%", a, b);
    case 3:
      return glacier::trFormat("MP {}% – {}%", a, b);
    case 4:
      return reference("states", a);
    case 5:
      return glacier::trFormat("Party Level ≥ {}", a);
    case 6:
      return reference("switches", a);
    default:
      return std::format("#{}", type);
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
    for (const auto& item : record::field(object(), "actions")) {
      table->addRow({reference("skills", record::integer(item, "skillId")), summary(item), std::to_string(record::integer(item, "rating"))});
    }

    bool has = table->rowCount() > 0;
    main.button("edit")->setEnabled(has);
    main.button("remove")->setEnabled(has);
    if (has) {
      table->setSelectedRow(0);
    }

    for (int i = 0; i < 3; ++i) {
      const auto& entry = record::at(record::field(object(), "dropItems"), i);
      int kind = record::integer(entry, "kind");
      main.button(std::format("dropItems/{}", i))
          ->setText(kind > 0 && kind < 4 ? std::format("{}  (1/{})", reference(DROP_KINDS[kind], record::integer(entry, "dataId")), record::integer(entry, "denominator", 1)) : glacier::tr("None"));
    }
  }

  void saveEntry(std::string_view key) {
    auto list = record::field(object(), key);
    if (!list.is_array()) {
      list = record::Json::array();
    }

    if (slot < 0) {
      list.push_back(draft);
    } else {
      while (size_t(slot) >= list.size()) {
        list.push_back({{"kind", 0}, {"dataId", 1}, {"denominator", 1}});
      }

      list[slot] = draft;
    }

    if (selected.set(key, std::move(list))) {
      show(&main);
      showEnemy();
      if (key == "actions") {
        main.table("actions")->setSelectedRow(slot < 0 ? main.table("actions")->rowCount() - 1 : slot);
      }
    }
  }

  void updateDrop() {
    int kind = drop.get<glacier::ComboBox>("kind")->currentIndex();
    bool enabled = kind > 0 && kind < 4;
    drop.spin("denominator")->setEnabled(enabled);
    drop.button("dataId")->setEnabled(enabled);
    drop.button("dataId")->setText(enabled ? reference(DROP_KINDS[kind], record::integer(draft, "dataId", 1)) : "");
  }

  void openDrop(int index) {
    if (!drop.layout->rootWidget()) {
      if (!load(drop, 6)) {
        return;
      }

      drop.spin("denominator")->setRange(1, 1000);
      auto* combo = drop.get<glacier::ComboBox>("kind");
      combo->currentIndexChanged.connect([this](int type) {
        if (!syncing) {
          draft["kind"] = type;
          draft["dataId"] = 1;
          updateDrop();
        }
      });

      drop.button("dataId")->clicked.connect([this, combo] {
        int kind = combo->currentIndex();
        if (kind > 0 && kind < 4) {
          choose(Picker::Drop, DROP_KINDS[kind], record::integer(draft, "dataId", 1));
        }
      });

      drop.button("accept")->clicked.connect([this] {
        draft["denominator"] = drop.spin("denominator")->value();
        saveEntry("dropItems");
      });

      drop.button("cancel")->clicked.connect([this] {
        show(&main);
      });
    }

    show(&drop);
    slot = index;
    draft = record::at(record::field(object(), "dropItems"), index);
    if (!draft.is_object()) {
      draft = {{"kind", 0}, {"dataId", 1}, {"denominator", 1}};
    }

    syncing = true;
    auto* combo = drop.get<glacier::ComboBox>("kind");
    combo->setItems({glacier::tr("None"), glacier::tr("Item"), glacier::tr("Weapon"), glacier::tr("Armor")});
    combo->setCurrentIndex(record::integer(draft, "kind"));
    drop.spin("denominator")->setValue(record::integer(draft, "denominator", 1));
    syncing = false;
    updateDrop();
  }

  void removeAction() {
    auto list = record::field(object(), "actions");
    int index = main.table("actions")->selectedRow();
    if (!list.is_array() || index < 0 || size_t(index) >= list.size()) {
      return;
    }

    list.erase(size_t(index));
    if (selected.set("actions", std::move(list))) {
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

      action.spin("rating")->setRange(1, 9);
      action.spin("level")->setRange(1, 99);
      for (auto id : {"turnStart", "turnEnd"}) {
        action.spin(id)->setRange(0, std::numeric_limits<int>::max());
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

    slot = index;
    draft = record::at(record::field(object(), "actions"), index);
    if (index >= 0 && !draft.is_object()) {
      return;
    }

    if (index < 0) {
      draft = {{"skillId", 1}, {"rating", 5}, {"conditionType", 0}, {"conditionParam1", 0}, {"conditionParam2", 0}};
    }

    int type = record::integer(draft, "conditionType");
    const int a = actionValue(draft, "conditionParam1", type == 2 || type == 3);
    const int b = actionValue(draft, "conditionParam2", type == 2 || type == 3);
    references = {record::integer(draft, "skillId", 1), type == 4 ? a : 1, type == 6 ? a : 1};
    action.spin("rating")->setValue(record::integer(draft, "rating", 5));
    action.spin("level")->setValue(type == 5 ? a : 1);
    for (int i = 1; i <= 3; ++i) {
      action.spin(std::format("{}Start", CONDITION_IDS[i]))->setValue(i == type ? a : 0);
      action.spin(std::format("{}End", CONDITION_IDS[i]))->setValue(i == type ? b : i == 1 ? 0 : 100);
    }

    updateAction(type);
    show(&action);
  }

  void applyAction() {
    draft["skillId"] = references[0];
    draft["rating"] = action.spin("rating")->value();
    if (condition >= 0 && condition < int(CONDITION_IDS.size())) {
      int a = 0, b = 0;
      if (condition >= 1 && condition <= 3) {
        a = action.spin(std::format("{}Start", CONDITION_IDS[condition]))->value();
        b = action.spin(std::format("{}End", CONDITION_IDS[condition]))->value();
      } else if (condition == 4) {
        a = references[1];
      } else if (condition == 5) {
        a = action.spin("level")->value();
      } else if (condition == 6) {
        a = references[2];
      }

      const bool percent = condition == 2 || condition == 3;
      const bool changed = condition != record::integer(draft, "conditionType");
      if (changed || actionValue(draft, "conditionParam1", percent) != a) {
        draft["conditionParam1"] = percent ? record::Json(a / 100.) : record::Json(a);
      }

      if (changed || actionValue(draft, "conditionParam2", percent) != b) {
        draft["conditionParam2"] = percent ? record::Json(b / 100.) : record::Json(b);
      }

      draft["conditionType"] = condition;
    }

    saveEntry("actions");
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
    if (m->selected.set("switchId", id)) {
      m->dependencies();
    }
  } else if (picker == Picker::Drop) {
    m->draft["dataId"] = id;
    m->updateDrop();
  } else if (picker == Picker::Skill || picker == Picker::State || picker == Picker::Switch) {
    m->references[picker == Picker::Skill ? 0 : picker == Picker::State ? 1 : 2] = id;
    m->updateAction(m->condition);
  }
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
