#include "Editor/Database/TroopEditor.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/TroopFormation.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordCommands.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Database/TroopLayout.hpp"
#include "Editor/Project/ResourceManager.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/TroopConditions.ui.hpp"
#include "Editor/Database/TroopRecord.ui.hpp"
#endif
#include "glacier/core/Translation.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
constexpr std::array CONDITION_FLAGS{"turnEnding", "turnValid", "enemyValid", "actorValid", "switchValid"};
constexpr std::array CONDITION_VALUES{"turnA", "turnB", "enemyHp", "actorHp"};
constexpr std::array CONDITION_CHOICES{"enemyIndex", "actorId", "switchId"};

record::Json blankPage() {
  return {{"conditions",
           {{"actorHp", 50},
            {"actorId", 1},
            {"actorValid", false},
            {"enemyHp", 50},
            {"enemyIndex", 0},
            {"enemyValid", false},
            {"switchId", 1},
            {"switchValid", false},
            {"turnA", 0},
            {"turnB", 0},
            {"turnEnding", false},
            {"turnValid", false}}},
          {"list", record::Json::array({{{"code", 0}, {"indent", 0}, {"parameters", record::Json::array()}}})},
          {"span", 0}};
}

struct Enemy {
  std::string name;
  std::string image;
  int hue{};
};

std::string conditionsSummary(const record::Json& condition) {
  std::vector<std::string> parts;
  if (record::flag(condition, "turnEnding")) {
    parts.push_back(glacier::tr("Turn End"));
  }

  if (record::flag(condition, "turnValid")) {
    parts.push_back(glacier::trFormat("Turn {} + {} × X", record::integer(condition, "turnA"), record::integer(condition, "turnB")));
  }

  if (record::flag(condition, "enemyValid")) {
    parts.push_back(glacier::trFormat("Enemy {} HP ≤ {}%", record::integer(condition, "enemyIndex") + 1, record::integer(condition, "enemyHp")));
  }

  if (record::flag(condition, "actorValid")) {
    parts.push_back(glacier::trFormat("Actor {} HP ≤ {}%", record::integer(condition, "actorId"), record::integer(condition, "actorHp")));
  }

  if (record::flag(condition, "switchValid")) {
    parts.push_back(glacier::trFormat("Switch {} ON", record::integer(condition, "switchId")));
  }

  std::string summary;
  for (const auto& part : parts) {
    if (!summary.empty()) {
      summary += ", ";
    }

    summary += part;
  }

  return summary.empty() ? glacier::tr("Don't Run") : summary;
}
} // namespace

struct TroopEditor::Impl {
  TroopEditor& owner;
  ActorNames actorNames;
  record::Selection selected;
  record::Form main, conditions;
  bool updating{}, ready{}, editing{}, sideView{};
  std::filesystem::path project;
  std::map<int, Enemy> enemies;
  std::vector<int> ids;
  std::map<int, std::string> actors, switches;
  std::array<std::vector<int>, 3> optionsIds;
  std::vector<glacier::Image> sprites;
  std::string backName, frontName;
  glacier::Image back, front;
  int screenWidth{TroopLayout::SCREEN_WIDTH}, screenHeight{TroopLayout::SCREEN_HEIGHT};
  int member{}, page{};
  glacier::Vec2 pointer{}, offset{};
  bool dragging{};
  ProjectFiles::TroopFormation formation;
  record::Json copied;
  glacier::TabWidget* tabs{};
  std::unique_ptr<record::RecordCommands> events;
  glacier::ComboBox* popup{};
  bool opening{};
  glacier::ScopedConnection translation;

  const record::Json& pages() const {
    return record::field(selected.value(), "pages");
  }

  const record::Json& currentPage() const {
    return record::at(pages(), page);
  }

  glacier::ComboBox* span() const {
    return main.get<glacier::ComboBox>("pages/0/span");
  }

  glacier::CheckBox* check(const char* id) const {
    return conditions.get<glacier::CheckBox>(id);
  }

  [[nodiscard]] glacier::ComboBox* option(int index) const {
    return conditions.get<glacier::ComboBox>(CONDITION_CHOICES.at(index));
  }

  Impl(TroopEditor& view, DatabasePages& data, ActorNames names)
  : owner(view)
  , actorNames(std::move(names))
  , selected{data, 7, {}}
  , main(view)
  , conditions(view) {
    main.layout->factory().registerType<CommandView>("CommandView");
#if ORE_COMPILE_LAYOUTS
    if (!main.load("TroopRecord", &glacier::generated::TROOP_RECORD) || !conditions.load("TroopConditions", &glacier::generated::TROOP_CONDITIONS)) {
      return;
    }
#else
    if (!main.load("TroopRecord", nullptr) || !conditions.load("TroopConditions", nullptr)) {
      return;
    }
#endif
    tabs = main.get<glacier::TabWidget>("pages");
    auto* commands = main.get<CommandView>("pages/0/list");
    if (!commands || !tabs) {
      return;
    }

    main.edit("name")->textChanged.connect([this](std::string_view value) {
      if (!updating) {
        static_cast<void>(selected.set("name", std::string(value)));
      }
    });

    main.button("autoName")->clicked.connect([this] {
      main.edit("name")->setText(TroopLayout::autoName(formation.enemyIds(), [this](int id) {
        return nameOf(id);
      }));
    });

    main.button("changeBackground")->clicked.connect([this] {
      owner.imagePairRequested.emit("battlebacks1", "battlebacks2", backName, frontName);
    });

    main.button("battleTest")->clicked.connect([this] {
      owner.battleTestRequested.emit(record::integer(selected.value(), "id"));
    });

    main.button("addMember")->clicked.connect([this] {
      addMember();
    });

    main.button("removeMember")->clicked.connect([this] {
      removeMember();
    });

    main.button("clearMembers")->clicked.connect([this] {
      formation.clear();
      storeMembers();
    });

    main.button("alignMembers")->clicked.connect([this] {
      align();
    });

    main.table("enemies")->setColumnsResizable(true);
    main.table("enemies")->setFirstColumnWidth(65);
    main.spin("index")->valueChanged.connect([this](int index) {
      if (!updating) {
        member = index - 1;
        syncMember();
      }
    });

    for (const auto* axis : {"x", "y"}) {
      main.spin(axis)->valueChanged.connect([this, axis](int value) {
        if (!updating && formation.valid(member)) {
          const auto& entry = formation.member(member);
          if (std::string_view(axis) == "x") {
            formation.place(member, value, entry.y());
          } else {
            formation.place(member, entry.x(), value);
          }

          commitMember();
        }
      });
    }

    main.get<glacier::CheckBox>("hidden")->toggled.connect([this](bool hidden) {
      if (!updating && formation.valid(member)) {
        formation.setHidden(member, hidden);
        commitMember();
      }
    });

    tabs->setAddButtonVisible(true);
    tabs->setMovable(true);
    tabs->setScrollButtonsVisible(true);
    tabs->currentChanged.connect([this](int index) {
      if (!updating && index >= 0) {
        page = index;
        showPage();
      }
    });

    tabs->tabAddRequested.connect([this] {
      insertPage(blankPage());
    });

    tabs->tabMoved.connect([this](int source, int target) {
      auto list = pages();
      if (updating || source < 0 || target < 0 || size_t(source) >= list.size() || size_t(target) >= list.size()) {
        return;
      }

      auto moved = list.at(source);
      list.erase(size_t(source));
      list.insert(list.begin() + target, std::move(moved));
      page = tabs->currentIndex();
      storePages(std::move(list));
    });

    main.button("newPage")->clicked.connect([this] {
      insertPage(blankPage());
    });

    main.button("copyPage")->clicked.connect([this] {
      copied = currentPage();
      main.button("pastePage")->setEnabled(copied.is_object());
    });

    main.button("pastePage")->clicked.connect([this] {
      if (copied.is_object()) {
        insertPage(copied);
      }
    });

    main.button("deletePage")->clicked.connect([this] {
      auto list = pages();
      if (list.size() > 1 && size_t(page) < list.size()) {
        list.erase(size_t(page));
        storePages(std::move(list));
      }
    });

    main.button("clearPage")->clicked.connect([this] {
      if (currentPage().is_object()) {
        auto list = pages();
        list.at(page).update(blankPage(), true);
        storePages(std::move(list));
      }
    });

    main.button("pages/0/conditions")->clicked.connect([this] {
      editConditions();
    });

    span()->currentIndexChanged.connect([this](int index) {
      if (!updating && index >= 0 && currentPage().is_object()) {
        static_cast<void>(selected.set(std::format("pages/{}/span", page), index));
      }
    });

    for (const auto* id : CONDITION_FLAGS) {
      check(id)->toggled.connect([this](bool) {
        enableConditions();
      });
    }

    for (size_t index = 0; index < CONDITION_VALUES.size(); ++index) {
      conditions.spin(CONDITION_VALUES.at(index))->setRange(0, index < 2 ? 9999 : 100);
    }

    conditions.button("accept")->clicked.connect([this] {
      applyConditions();
    });

    conditions.button("cancel")->clicked.connect([this] {
      showMain();
    });

    events = std::make_unique<record::RecordCommands>(selected, main, *commands, owner.commandRequested);
    translation = glacier::translations().changed.connectScoped([this] {
      refresh();
    });

    ready = true;
  }

  std::string nameOf(int id) const {
    auto it = enemies.find(id);
    return it == enemies.end() ? std::format("#{}", id) : it->second.name;
  }

  void loadProject() {
    const auto folder = selected.pages.file().parent_path();
    const auto* enemyRows = selected.pages.modifiedDocument(rpgm::files::ENEMIES);
    const auto enemyInput = enemyRows ? nullptr : rpgm::databaseInput(folder / rpgm::files::ENEMIES);
    if (enemyInput) {
      enemyRows = &enemyInput->value();
    }

    enemies.clear();
    ids.clear();
    actors = actorNames ? actorNames() : selected.pages.constantNames("actors");
    switches.clear();
    if (enemyRows && enemyRows->is_array()) {
      for (const auto& entry : *enemyRows) {
        int id = record::integer(entry, "id");
        if (id > 0) {
          enemies[id] = {record::text(entry, "name"), record::text(entry, "battlerName"), record::integer(entry, "battlerHue")};
        }
      }
    }

    const auto* settings = selected.pages.modifiedDocument(rpgm::files::SYSTEM);
    const auto system = settings ? nullptr : rpgm::databaseInput(folder / rpgm::files::SYSTEM);
    if (system) {
      settings = &system->value();
    }

    if (settings) {
      const auto& sys = *settings;
      const auto& list = record::field(sys, "switches");
      if (list.is_array()) {
        for (size_t index = 1; index < list.size(); ++index) {
          if (list.at(index).is_string()) {
            switches[static_cast<int>(index)] = list.at(index).get<std::string>();
          }
        }
      }

      sideView = record::flag(sys, "optSideView");
      screenWidth = glacier::util::clamp(record::integer(record::field(sys, "advanced"), "screenWidth", TroopLayout::SCREEN_WIDTH), 1, 16384);
      screenHeight = glacier::util::clamp(record::integer(record::field(sys, "advanced"), "screenHeight", TroopLayout::SCREEN_HEIGHT), 1, 16384);
      if (project != folder) {
        background(record::text(sys, "battleback1Name"), record::text(sys, "battleback2Name"));
      }
    } else if (project != folder) {
      sideView = false;
      screenWidth = TroopLayout::SCREEN_WIDTH;
      screenHeight = TroopLayout::SCREEN_HEIGHT;
      background("", "");
    }

    if (project != folder) {
      copied = record::Json{};
      project = folder;
    }

    auto* list = main.table("enemies");
    int old = list->selectedRow();
    list->clearRows();
    list->setHeaders({glacier::tr("ID"), glacier::tr("Enemy")});
    for (const auto& [id, item] : enemies) {
      ids.push_back(id);
      list->addRow({std::format("{:04}", id), item.name});
    }

    if (!ids.empty()) {
      list->setSelectedRow(glacier::util::clamp(old, 0, int(ids.size()) - 1));
    }
  }

  void background(const std::string& first, const std::string& second) {
    auto* resources = ResourceManager::instance();
    backName = first;
    frontName = second;
    back = first.empty() ? glacier::Image{} : resources->loadBattlebacks1Image(first);
    front = second.empty() ? glacier::Image{} : resources->loadBattlebacks2Image(second);
  }

  void loadSprites() {
    auto* resources = ResourceManager::instance();
    sprites.clear();
    for (int index = 0; index < formation.size(); ++index) {
      const auto it = enemies.find(formation.member(index).enemyId());
      if (it == enemies.end() || it->second.image.empty()) {
        sprites.emplace_back();
        continue;
      }

      const auto& asset = it->second;
      sprites.push_back(sideView ? resources->loadSVEnemyImage(asset.image, asset.hue) : resources->loadEnemyImage(asset.image, asset.hue));
    }
  }

  void refresh() {
    if (!ready) {
      return;
    }

    showMain();
    dragging = false;
    const auto& obj = selected.value();
    main.layout->setVisible(obj.is_object());
    if (!obj.is_object()) {
      return;
    }

    updating = true;
    loadProject();
    main.edit("name")->setText(record::text(obj, "name"));
    formation.load(obj);
    loadSprites();
    main.spin("x")->setRange(0, screenWidth);
    main.spin("y")->setRange(0, screenHeight);
    span()->setItems({glacier::tr("Battle"), glacier::tr("Turn"), glacier::tr("Moment")});
    updating = false;
    syncMember();
    rebuildPages();
  }

  void syncMember() {
    updating = true;
    const bool has = !formation.empty();
    member = glacier::util::clamp(member, 0, glacier::util::max(0, formation.size() - 1));
    for (const auto* id : {"x", "y", "hidden"}) {
      main.layout->widget(id)->setEnabled(formation.valid(member));
    }

    for (const auto* id : {"index", "removeMember", "clearMembers", "alignMembers"}) {
      main.layout->widget(id)->setEnabled(has);
    }

    main.button("addMember")->setEnabled(!ids.empty() && formation.size() < TroopLayout::MAX_MEMBERS);
    main.spin("index")->setRange(1, glacier::util::max(1, formation.size()));
    main.spin("index")->setValue(member + 1);
    const auto& current = formation.member(member);
    main.spin("x")->setValue(current.x());
    main.spin("y")->setValue(current.y());
    main.get<glacier::CheckBox>("hidden")->setChecked(current.hidden());
    updating = false;
  }

  bool commitMember() {
    if (!selected.set("members", formation.records())) {
      refresh();
      return false;
    }

    return true;
  }

  void storeMembers() {
    if (!commitMember()) {
      return;
    }

    loadSprites();
    syncMember();
  }

  void addMember() {
    int index = main.table("enemies")->selectedRow();
    if (index < 0 || !std::cmp_less(index, ids.size()) || formation.size() >= TroopLayout::MAX_MEMBERS) {
      return;
    }

    member = formation.size();
    formation.append(ids.at(static_cast<std::size_t>(index)));
    loadSprites();
    align();
  }

  void removeMember() {
    if (member < 0 || member >= formation.size()) {
      return;
    }

    formation.remove(member);
    storeMembers();
  }

  void align() {
    std::vector<int> widths;
    for (const auto& image : sprites) {
      widths.push_back(image.isNull() ? 80 : static_cast<int>(image.width()));
    }

    const auto positions = TroopLayout::alignedX(widths, screenWidth);
    const auto baseline = glacier::util::max(0, screenHeight - (TroopLayout::SCREEN_HEIGHT - TroopLayout::BASELINE));
    for (int index = 0; index < formation.size(); ++index) {
      formation.place(index, positions.at(static_cast<std::size_t>(index)), baseline);
    }

    storeMembers();
  }

  glacier::Rect arena() const {
    const auto outer = main.layout->widget("members")->geometry();
    const float scale = glacier::util::min(outer.width / screenWidth, outer.height / screenHeight);
    return {outer.x + (outer.width - screenWidth * scale) / 2, outer.y + (outer.height - screenHeight * scale) / 2, screenWidth * scale, screenHeight * scale};
  }

  [[nodiscard]] glacier::Rect spriteRect(int index) const {
    const auto frame = arena();
    const float scale = frame.width / static_cast<float>(screenWidth);
    const auto& image = sprites.at(static_cast<std::size_t>(index));
    const float width = scale * (image.isNull() ? 80.F : static_cast<float>(image.width()));
    const float height = scale * (image.isNull() ? 80.F : static_cast<float>(image.height()));
    const auto& entry = formation.member(index);
    return {.x = frame.x + (scale * static_cast<float>(entry.x())) - (width / 2), .y = frame.y + (scale * static_cast<float>(entry.y())) - height, .width = width, .height = height};
  }

  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    const auto frame = arena();
    renderer.drawRectFilled(frame, theme.palette.windowBg, 3);
    renderer.pushClipRect(frame);
    for (const auto* layer : {&back, &front}) {
      if (!layer->isNull()) {
        const auto imageWidth = static_cast<float>(layer->width());
        const auto imageHeight = static_cast<float>(layer->height());
        const float scale = glacier::util::max(frame.width / imageWidth, frame.height / imageHeight);
        const float width = imageWidth * scale;
        const float height = imageHeight * scale;
        renderer.drawImage({.x = frame.x + ((frame.width - width) / 2), .y = frame.y + ((frame.height - height) / 2), .width = width, .height = height}, *layer);
      }
    }

    for (int index = 0; index < formation.size(); ++index) {
      if (!formation.valid(index)) {
        continue;
      }

      const auto rect = spriteRect(index);
      if (!sprites.at(static_cast<std::size_t>(index)).isNull()) {
        renderer.drawImage(rect, sprites.at(static_cast<std::size_t>(index)), formation.member(index).hidden() ? 0.45F : 1.F);
      } else {
        renderer.drawRect(rect, theme.palette.surface, theme.palette.border, 2, 1);
        renderer.drawText({.x = rect.x + 2, .y = rect.y}, std::to_string(index + 1), theme.palette.textPrimary);
      }

      if (index == member || rect.contains(pointer)) {
        renderer.drawRectBorder(rect, index == member ? theme.palette.accent : theme.palette.textPrimary, dragging && index == member ? 2 : 1, 2);
      }
    }

    renderer.popClipRect();
  }

  bool dragMember(const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    auto rect = arena();
    if (!dragging && event.type == MouseDown && rect.contains(pointer)) {
      for (int index = formation.size() - 1; index >= 0; --index) {
        if (formation.valid(index) && spriteRect(index).contains(pointer)) {
          member = index;
          syncMember();
          if (event.button == 3) {
            auto* hidden = main.get<glacier::CheckBox>("hidden");
            hidden->setChecked(!hidden->isChecked());
            return true;
          }

          if (event.button != 1) {
            return false;
          }

          const auto sprite = spriteRect(index);
          offset = {pointer.x - sprite.x - sprite.width / 2, pointer.y - sprite.bottom()};
          dragging = true;
          return true;
        }
      }
    }

    if (!dragging) {
      return false;
    }

    if (event.type == MouseMove && rect.width > 0 && rect.height > 0) {
      const float scale = static_cast<float>(screenWidth) / rect.width;
      const int horizontal = glacier::util::clamp(static_cast<int>(std::round((pointer.x - offset.x - rect.x) * scale)), 0, screenWidth);
      const int vertical = glacier::util::clamp(static_cast<int>(std::round((pointer.y - offset.y - rect.y) * scale)), 0, screenHeight);
      formation.place(member, horizontal, vertical);
      syncMember();
      return true;
    }

    if (event.type == MouseUp && event.button == 1) {
      dragging = false;
      storeMembers();
      return true;
    }

    if (event.type == KeyEscape || event.type == FocusLost) {
      dragging = false;
      formation.load(selected.value());
      syncMember();
      return true;
    }

    return false;
  }

  void storePages(record::Json list) {
    if (selected.set("pages", std::move(list))) {
      rebuildPages();
    }
  }

  void insertPage(const record::Json& item) {
    auto list = pages();
    if (!list.is_array()) {
      list = record::Json::array();
    }

    page = glacier::util::min(int(list.size()), page + 1);
    list.insert(list.begin() + page, item);
    storePages(std::move(list));
  }

  void rebuildPages() {
    updating = true;
    const int count = pages().is_array() ? int(pages().size()) : 0;
    while (tabs->count() > count) {
      tabs->removeTab(tabs->count() - 1);
    }

    while (tabs->count() < count) {
      tabs->addTab("");
    }

    for (int index = 0; index < count; ++index) {
      tabs->setTabText(index, std::to_string(index + 1));
    }

    page = glacier::util::clamp(page, 0, glacier::util::max(count - 1, 0));
    if (count) {
      tabs->setCurrentIndex(page);
    }

    main.button("deletePage")->setEnabled(count > 1);
    main.button("pastePage")->setEnabled(copied.is_object());
    updating = false;
    showPage();
  }

  void showPage() {
    updating = true;
    bool enabled = currentPage().is_object();
    for (const auto* key : {"copyPage", "clearPage", "pages/0/span", "pages/0/conditions", "pages/0/list"}) {
      main.layout->widget(key)->setEnabled(enabled);
    }

    span()->setCurrentIndex(record::integer(currentPage(), "span"));
    main.button("pages/0/conditions")->setText(conditionsSummary(record::field(currentPage(), "conditions")));
    events->bind(std::format("pages/{}/list", page));
    updating = false;
  }

  void editConditions() {
    const auto& source = record::field(currentPage(), "conditions");
    for (const auto* id : CONDITION_FLAGS) {
      check(id)->setChecked(record::flag(source, id));
    }

    for (int index = 0; index < 4; ++index) {
      conditions.spin(CONDITION_VALUES.at(index))->setValue(record::integer(source, CONDITION_VALUES.at(index), index < 2 ? 0 : 50));
    }

    std::map<int, std::string> names;
    for (int index = 0; index < formation.size(); ++index) {
      names[index] = nameOf(formation.member(index).enemyId());
    }

    for (int index = 0; index < 3; ++index) {
      const std::array choices{&names, &actors, &switches};
      const auto& values = *choices.at(index);
      int current = record::integer(source, CONDITION_CHOICES.at(index), index == 0 ? 0 : 1);
      auto& keys = optionsIds.at(index);
      keys.clear();
      std::vector<std::string> labels;
      for (const auto& [id, name] : values) {
        keys.push_back(id);
        labels.push_back(std::format("{:04}  {}", index == 0 ? id + 1 : id, name));
      }

      if (!values.contains(current)) {
        keys.push_back(current);
        labels.push_back(glacier::trFormat("Missing #{}", current));
      }

      option(index)->setItems(std::move(labels));
      option(index)->setCurrentIndex(static_cast<int>(std::ranges::find(keys, current) - keys.begin()));
    }

    enableConditions();
    editing = true;
    main.layout->setVisible(false);
    conditions.layout->setVisible(true);
  }

  void enableConditions() {
    for (int index = 0; index < 3; ++index) {
      option(index)->setEnabled(check(CONDITION_FLAGS.at(index + 2))->isChecked());
    }

    for (int index = 0; index < 4; ++index) {
      conditions.spin(CONDITION_VALUES.at(index))->setEnabled(check(CONDITION_FLAGS.at(index < 2 ? 1 : index))->isChecked());
    }
  }

  void applyConditions() {
    auto result = record::field(currentPage(), "conditions");
    if (!result.is_object()) {
      result = record::Json::object();
    }

    for (const auto* key : CONDITION_FLAGS) {
      result[key] = check(key)->isChecked();
    }

    for (const auto* key : CONDITION_VALUES) {
      result[key] = conditions.spin(key)->value();
    }

    for (int index = 0; index < 3; ++index) {
      const int choice = option(index)->currentIndex();
      if (choice >= 0 && std::cmp_less(choice, optionsIds.at(index).size())) {
        result[CONDITION_CHOICES.at(index)] = optionsIds.at(index).at(static_cast<std::size_t>(choice));
      }
    }

    if (selected.set(std::format("pages/{}/conditions", page), std::move(result))) {
      showMain();
      showPage();
    }
  }

  void showMain() {
    if (popup) {
      popup->hidePopup();
    }

    popup = nullptr;
    opening = false;
    editing = false;
    main.layout->setVisible(true);
    conditions.layout->setVisible(false);
  }

  bool comboEvent(const glacier::render::InputEvent& event, record::Form& form) {
    using enum glacier::render::InputEventType;
    if (event.type != MouseDown && event.type != KeyEnter && event.type != KeySpace) {
      return false;
    }

    for (int index = 0; index < (editing ? 3 : 1); ++index) {
      auto* combo = editing ? option(index) : span();
      if (!combo->isEnabled() || !(event.type == MouseDown ? event.button == 1 && combo->geometry().contains(pointer) : combo->isFocused())) {
        continue;
      }

      for (auto* widget : glacier::FocusChain(*form.layout).tabStops()) {
        widget->setFocused(widget == combo);
      }

      popup = combo;
      opening = true;
      return true;
    }

    return false;
  }
};

TroopEditor::TroopEditor(DatabasePages& pages, ActorNames names)
: m(std::make_unique<Impl>(*this, pages, std::move(names))) {}

TroopEditor::~TroopEditor() = default;

void TroopEditor::setRecord(std::string path) {
  if (path != m->selected.path) {
    m->member = 0;
    m->page = 0;
  }

  m->selected.path = std::move(path);
  refresh();
}

void TroopEditor::refresh() {
  m->refresh();
}

void TroopEditor::setImagePair(const std::string& first, const std::string& second) {
  m->background(first, second);
}

void TroopEditor::setGeometry(const glacier::Rect& bounds) {
  glacier::Widget::setGeometry(bounds);
  m->main.layout->setGeometry(bounds);
  m->conditions.layout->setGeometry(bounds);
}

bool TroopEditor::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isVisible() || !m->ready || !m->selected.value().is_object()) {
    return false;
  }

  if (event.type == MouseDown || event.type == MouseUp || event.type == MouseMove) {
    m->pointer = {event.x, event.y};
  }

  auto& form = m->editing ? m->conditions : m->main;
  if (m->popup && m->popup->isPopupVisible() && m->popup->handlePopupEvent(event)) {
    return true;
  }

  if ((event.type == MouseDown || event.type == MouseWheel) && !viewport.contains(m->pointer)) {
    return false;
  }

  if (m->comboEvent(event, form)) {
    return true;
  }

  if (m->editing) {
    if (event.type == KeyEscape) {
      m->showMain();
      return true;
    }

    return form.handle(event, m->pointer);
  }

  if (m->dragMember(event) || m->tabs->handleEvent(event) || m->events->handle(event, m->pointer)) {
    return true;
  }

  auto* enemies = form.table("enemies");
  if (form.tableInput(*enemies, event, m->pointer)) {
    if (event.type == MouseDown && event.clicks == 2 && enemies->rowAt(m->pointer) >= 0) {
      m->addMember();
    }

    return true;
  }

  if (event.type == KeyEnter && enemies->isFocused()) {
    m->addMember();
    return true;
  }

  return form.handle(event, m->pointer);
}

void TroopEditor::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isVisible() || !m->ready || !m->selected.value().is_object()) {
    return;
  }

  auto& form = m->editing ? m->conditions : m->main;
  form.layout->render(renderer, theme);
  if (!m->editing) {
    m->paint(renderer, theme);
  }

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
