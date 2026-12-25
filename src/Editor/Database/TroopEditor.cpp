#include "Editor/Database/TroopEditor.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Editor/Database/RecordCommands.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Database/TroopLayout.hpp"
#include "Editor/Project/ResourceManager.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/TroopConditions.ui.hpp"
#include "Editor/Database/TroopRecord.ui.hpp"
#endif
#include <algorithm>
#include <set>

namespace editor {
namespace {
constexpr std::array flags{"turnEnding", "turnValid", "enemyValid", "actorValid", "switchValid"};
constexpr std::array numbers{"turnA", "turnB", "enemyHp", "actorHp"};
constexpr std::array options{"enemyIndex", "actorId", "switchId"};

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

std::string conditionsSummary(const record::Json& c) {
  std::vector<std::string> parts;
  if (record::flag(c, "turnEnding")) {
    parts.push_back(glacier::tr("Turn End"));
  }

  if (record::flag(c, "turnValid")) {
    parts.push_back(glacier::trFormat("Turn {} + {} × X", record::integer(c, "turnA"), record::integer(c, "turnB")));
  }

  if (record::flag(c, "enemyValid")) {
    parts.push_back(glacier::trFormat("Enemy {} HP ≤ {}%", record::integer(c, "enemyIndex") + 1, record::integer(c, "enemyHp")));
  }

  if (record::flag(c, "actorValid")) {
    parts.push_back(glacier::trFormat("Actor {} HP ≤ {}%", record::integer(c, "actorId"), record::integer(c, "actorHp")));
  }

  if (record::flag(c, "switchValid")) {
    parts.push_back(glacier::trFormat("Switch {} ON", record::integer(c, "switchId")));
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
  int screenWidth{TroopLayout::ScreenWidth}, screenHeight{TroopLayout::ScreenHeight};
  int member{}, page{};
  glacier::Vec2 pointer{}, offset{};
  bool dragging{};
  record::Json members;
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

  glacier::ComboBox* option(int i) const {
    return conditions.get<glacier::ComboBox>(options[i]);
  }

  Impl(TroopEditor& view, DatabasePages& data)
  : owner(view)
  , selected{data, 7, {}}
  , main(view)
  , conditions(view) {
    main.layout->factory().registerType<CommandView>("CommandView");
#if ORE_COMPILE_LAYOUTS
    if (!main.load("TroopRecord", &glacier::generated::TroopRecord) || !conditions.load("TroopConditions", &glacier::generated::TroopConditions)) {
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
        selected.set("name", std::string(value));
      }
    });

    main.button("autoName")->clicked.connect([this] {
      std::vector<int> enemyIds;
      for (const auto& entry : members) {
        enemyIds.push_back(record::integer(entry, "enemyId"));
      }

      main.edit("name")->setText(TroopLayout::autoName(enemyIds, [this](int id) {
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
      members = record::Json::array();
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

    for (auto id : {"x", "y"}) {
      main.spin(id)->valueChanged.connect([this, id](int value) {
        if (!updating && record::at(members, member).is_object()) {
          members[member][id] = value;
          selected.set("members", members);
        }
      });
    }

    main.get<glacier::CheckBox>("hidden")->toggled.connect([this](bool value) {
      if (!updating && record::at(members, member).is_object()) {
        members[member]["hidden"] = value;
        selected.set("members", members);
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

      auto moved = list[source];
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
        list[page].update(blankPage(), true);
        storePages(std::move(list));
      }
    });

    main.button("pages/0/conditions")->clicked.connect([this] {
      editConditions();
    });

    span()->currentIndexChanged.connect([this](int index) {
      if (!updating && index >= 0 && currentPage().is_object()) {
        selected.set(std::format("pages/{}/span", page), index);
      }
    });

    for (auto* id : flags) {
      check(id)->toggled.connect([this](bool) {
        enableConditions();
      });
    }

    for (size_t i = 0; i < numbers.size(); ++i) {
      conditions.spin(numbers[i])->setRange(0, i < 2 ? 9999 : 100);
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
    auto enemyInput = rpgm::databaseInput(folder / "Enemies.json");
    auto system = rpgm::databaseInput(folder / "System.json");
    auto actorInput = rpgm::databaseInput(folder / "Actors.json");
    enemies.clear();
    ids.clear();
    actors.clear();
    switches.clear();
    if (enemyInput && enemyInput->value().is_array()) {
      for (const auto& entry : enemyInput->value()) {
        int id = record::integer(entry, "id");
        if (id > 0) {
          enemies[id] = {record::text(entry, "name"), record::text(entry, "battlerName"), record::integer(entry, "battlerHue")};
        }
      }
    }

    if (actorInput && actorInput->value().is_array()) {
      for (const auto& entry : actorInput->value()) {
        int id = record::integer(entry, "id");
        if (id > 0) {
          actors[id] = record::text(entry, "name");
        }
      }
    }

    if (system) {
      const auto& sys = system->value();
      const auto& list = record::field(sys, "switches");
      if (list.is_array()) {
        for (size_t i = 1; i < list.size(); ++i) {
          if (list[i].is_string()) {
            switches[int(i)] = list[i].get<std::string>();
          }
        }
      }

      sideView = record::flag(sys, "optSideView");
      screenWidth = glacier::util::clamp(record::integer(record::field(sys, "advanced"), "screenWidth", 816), 1, 16384);
      screenHeight = glacier::util::clamp(record::integer(record::field(sys, "advanced"), "screenHeight", 624), 1, 16384);
      if (project != folder) {
        background(record::text(sys, "battleback1Name"), record::text(sys, "battleback2Name"));
      }
    } else if (project != folder) {
      sideView = false;
      screenWidth = 816;
      screenHeight = 624;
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
    for (const auto& entry : members) {
      auto it = enemies.find(record::integer(entry, "enemyId"));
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
    members = record::field(obj, "members");
    if (!members.is_array()) {
      members = record::Json::array();
    }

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
    bool has = !members.empty();
    member = glacier::util::clamp(member, 0, glacier::util::max(0, int(members.size()) - 1));
    for (auto id : {"index", "x", "y", "hidden", "removeMember", "clearMembers", "alignMembers"}) {
      main.layout->widget(id)->setEnabled(has);
    }

    main.button("addMember")->setEnabled(!ids.empty() && members.size() < TroopLayout::MaxMembers);
    main.spin("index")->setRange(1, glacier::util::max(1, int(members.size())));
    main.spin("index")->setValue(member + 1);
    const auto& current = record::at(members, member);
    main.spin("x")->setValue(record::integer(current, "x"));
    main.spin("y")->setValue(record::integer(current, "y"));
    main.get<glacier::CheckBox>("hidden")->setChecked(record::flag(current, "hidden"));
    updating = false;
  }

  void storeMembers() {
    if (!selected.set("members", members)) {
      refresh();
      return;
    }

    loadSprites();
    syncMember();
  }

  void addMember() {
    int index = main.table("enemies")->selectedRow();
    if (index < 0 || size_t(index) >= ids.size() || members.size() >= TroopLayout::MaxMembers) {
      return;
    }

    member = int(members.size());
    members.push_back({{"enemyId", ids[index]}, {"hidden", false}, {"x", 0}, {"y", 0}});
    loadSprites();
    align();
  }

  void removeMember() {
    if (member < 0 || size_t(member) >= members.size()) {
      return;
    }

    members.erase(size_t(member));
    storeMembers();
  }

  void align() {
    std::vector<int> widths;
    for (const auto& image : sprites) {
      widths.push_back(image.isNull() ? 80 : int(image.width()));
    }

    auto positions = TroopLayout::alignedX(widths, screenWidth);
    for (size_t i = 0; i < members.size(); ++i) {
      if (members[i].is_object()) {
        members[i]["x"] = positions[i];
        members[i]["y"] = glacier::util::max(0, screenHeight - (TroopLayout::ScreenHeight - TroopLayout::Baseline));
      }
    }

    storeMembers();
  }

  glacier::Rect arena() const {
    const auto outer = main.layout->widget("members")->geometry();
    const float scale = glacier::util::min(outer.width / screenWidth, outer.height / screenHeight);
    return {outer.x + (outer.width - screenWidth * scale) / 2, outer.y + (outer.height - screenHeight * scale) / 2, screenWidth * scale, screenHeight * scale};
  }

  glacier::Rect spriteRect(int i) const {
    const auto frame = arena();
    float scale = frame.width / screenWidth;
    const auto& image = sprites[i];
    const float width = scale * (image.isNull() ? 80 : image.width());
    const float height = scale * (image.isNull() ? 80 : image.height());
    return {frame.x + scale * record::integer(members[i], "x") - width / 2, frame.y + scale * record::integer(members[i], "y") - height, width, height};
  }

  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    const auto frame = arena();
    renderer.drawRectFilled(frame, theme.palette.windowBg, 3);
    renderer.pushClipRect(frame);
    for (const auto* layer : {&back, &front}) {
      if (!layer->isNull()) {
        float scale = glacier::util::max(frame.width / layer->width(), frame.height / layer->height());
        float w = layer->width() * scale, h = layer->height() * scale;
        renderer.drawImage({frame.x + (frame.width - w) / 2, frame.y + (frame.height - h) / 2, w, h}, *layer);
      }
    }

    for (int i = 0; i < int(members.size()); ++i) {
      auto rect = spriteRect(i);
      if (!sprites[i].isNull()) {
        renderer.drawImage(rect, sprites[i], record::flag(members[i], "hidden") ? .45f : 1.f);
      } else {
        renderer.drawRect(rect, theme.palette.surface, theme.palette.border, 2, 1);
        renderer.drawText({rect.x + 2, rect.y}, std::to_string(i + 1), theme.palette.textPrimary);
      }

      if (i == member || rect.contains(pointer)) {
        renderer.drawRectBorder(rect, i == member ? theme.palette.accent : theme.palette.textPrimary, dragging && i == member ? 2 : 1, 2);
      }
    }

    renderer.popClipRect();
  }

  bool dragMember(const glacier::render::InputEvent& e) {
    using enum glacier::render::InputEventType;
    auto rect = arena();
    if (e.type == MouseDown && rect.contains(pointer)) {
      for (int i = int(members.size()) - 1; i >= 0; --i) {
        if (spriteRect(i).contains(pointer) && members[i].is_object()) {
          member = i;
          syncMember();
          if (e.button == 3) {
            auto* hidden = main.get<glacier::CheckBox>("hidden");
            hidden->setChecked(!hidden->isChecked());
            return true;
          }

          if (e.button != 1) {
            return false;
          }

          auto sprite = spriteRect(i);
          offset = {pointer.x - sprite.x - sprite.width / 2, pointer.y - sprite.bottom()};
          dragging = true;
          return true;
        }
      }
    }

    if (!dragging) {
      return false;
    }

    if (e.type == MouseMove && rect.width > 0 && rect.height > 0) {
      float scale = screenWidth / rect.width;
      members[member]["x"] = glacier::util::clamp(int(std::round((pointer.x - offset.x - rect.x) * scale)), 0, screenWidth);
      members[member]["y"] = glacier::util::clamp(int(std::round((pointer.y - offset.y - rect.y) * scale)), 0, screenHeight);
      syncMember();
      return true;
    }

    if (e.type == MouseUp) {
      dragging = false;
      storeMembers();
      return true;
    }

    if (e.type == KeyEscape || e.type == FocusLost) {
      dragging = false;
      members = record::field(selected.value(), "members");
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

    for (int i = 0; i < count; ++i) {
      tabs->setTabText(i, std::to_string(i + 1));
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
    for (auto* key : {"copyPage", "clearPage", "pages/0/span", "pages/0/conditions", "pages/0/list"}) {
      main.layout->widget(key)->setEnabled(enabled);
    }

    span()->setCurrentIndex(record::integer(currentPage(), "span"));
    main.button("pages/0/conditions")->setText(conditionsSummary(record::field(currentPage(), "conditions")));
    events->bind(std::format("pages/{}/list", page));
    updating = false;
  }

  void editConditions() {
    const auto& source = record::field(currentPage(), "conditions");
    for (auto id : flags) {
      check(id)->setChecked(record::flag(source, id));
    }

    for (int i = 0; i < 4; ++i) {
      conditions.spin(numbers[i])->setValue(record::integer(source, numbers[i], i < 2 ? 0 : 50));
    }

    std::map<int, std::string> names;
    for (int i = 0; i < int(members.size()); ++i) {
      names[i] = nameOf(record::integer(members[i], "enemyId"));
    }

    for (int i = 0; i < 3; ++i) {
      const auto& values = i == 0 ? names : i == 1 ? actors : switches;
      int current = record::integer(source, options[i], i == 0 ? 0 : 1);
      auto& keys = optionsIds[i];
      keys.clear();
      std::vector<std::string> labels;
      for (const auto& [id, name] : values) {
        keys.push_back(id);
        labels.push_back(std::format("{:04}  {}", i == 0 ? id + 1 : id, name));
      }

      if (!values.contains(current)) {
        keys.push_back(current);
        labels.push_back(glacier::trFormat("Missing #{}", current));
      }

      option(i)->setItems(std::move(labels));
      option(i)->setCurrentIndex(int(std::ranges::find(keys, current) - keys.begin()));
    }

    enableConditions();
    editing = true;
    main.layout->setVisible(false);
    conditions.layout->setVisible(true);
  }

  void enableConditions() {
    for (int i = 0; i < 3; ++i) {
      option(i)->setEnabled(check(flags[i + 2])->isChecked());
    }

    for (int i = 0; i < 4; ++i) {
      conditions.spin(numbers[i])->setEnabled(check(flags[i < 2 ? 1 : i])->isChecked());
    }
  }

  void applyConditions() {
    auto result = record::field(currentPage(), "conditions");
    if (!result.is_object()) {
      result = record::Json::object();
    }

    for (auto* key : flags) {
      result[key] = check(key)->isChecked();
    }

    for (auto* key : numbers) {
      result[key] = conditions.spin(key)->value();
    }

    for (int i = 0; i < 3; ++i) {
      int index = option(i)->currentIndex();
      if (index >= 0 && size_t(index) < optionsIds[i].size()) {
        result[options[i]] = optionsIds[i][index];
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

    for (int i = 0; i < (editing ? 3 : 1); ++i) {
      auto* combo = editing ? option(i) : span();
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

TroopEditor::TroopEditor(DatabasePages& pages)
: m(std::make_unique<Impl>(*this, pages)) {}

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
