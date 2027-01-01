#include "Editor/Database/TroopEditor.hpp"
#include "Database/SearchResult.hpp"
#include "Database/TroopFormation.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordCommands.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Database/TroopController.hpp"
#include "Editor/Database/TroopLayout.hpp"
#include "Editor/Map/Commands/CommandMenu.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Action.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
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

std::string conditionsSummary(const record::Json& condition) {
  std::vector<std::string> parts;
  if (record::flag(condition, "turnEnding")) {
    parts.push_back(glacier::tr("Turn End"));
  }

  if (record::flag(condition, "turnValid")) {
    parts.push_back(glacier::trFormat("Turn {} + {} × X", record::integer(condition, "turnA"), record::integer(condition, "turnB")));
  }

  if (record::flag(condition, "enemyValid")) {
    parts.push_back(glacier::trFormat("Enemy {} HP ≤ {}%", static_cast<long long>(record::integer(condition, "enemyIndex")) + 1, record::integer(condition, "enemyHp")));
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
  std::map<int, std::string> actors;
  std::array<std::vector<int>, 3> optionsIds;
  std::vector<glacier::Image> sprites;
  record::TroopController::Battleback loaded;
  glacier::Image back, front;
  int screenWidth{TroopLayout::SCREEN_WIDTH}, screenHeight{TroopLayout::SCREEN_HEIGHT};
  int member{};
  glacier::Vec2 pointer{}, offset{};
  bool dragging{};
  int memberLimit{TroopLayout::MAX_MEMBERS};
  ProjectFiles::TroopFormation formation;
  record::TroopController controller{selected};
  record::Json draft;
  glacier::TabWidget* tabs{};
  std::unique_ptr<record::RecordCommands> events;
  glacier::MenuBar memberMenu;
  glacier::Action halfway{""};
  glacier::Action remove{""};
  glacier::ComboBox* popup{};
  bool opening{};
  glacier::ScopedConnection translation;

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
  , selected{.pages = data, .category = categoryId(DatabaseCategory::Troop), .path = {}}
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
        controller.rename(value);
      }
    });

    main.button("autoName")->clicked.connect([this] {
      main.edit("name")->setText(TroopLayout::autoName(formation.enemyIds(), [this](int id) {
        return nameOf(id);
      }));
    });

    main.button("changeBackground")->clicked.connect([this] {
      const auto& images = controller.preview();
      owner.imagePairRequested.emit("battlebacks1", "battlebacks2", images.back, images.front);
    });

    main.button("battleTest")->clicked.connect([this] {
      if (const auto slot = controller.battleTestSlot()) {
        owner.battleTestRequested.emit(*slot);
      } else {
        refresh();
      }
    });

    main.button("addMember")->clicked.connect([this] {
      addMember();
    });

    auto* menu = memberMenu.addMenu("");
    halfway.setCheckable(true);
    menu->addAction(&halfway);
    menu->addAction(&remove);
    halfway.triggered.connect([this](bool hidden) {
      main.get<glacier::CheckBox>("hidden")->setChecked(hidden);
    });

    remove.triggered.connect([this](bool) {
      removeMember();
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
        controller.select(index);
        showPage();
      }
    });

    const auto addPage = [this] {
      if (controller.insert()) {
        rebuildPages();
      }
    };
    tabs->tabAddRequested.connect(addPage);
    main.button("newPage")->clicked.connect(addPage);
    tabs->tabMoved.connect([this](int source, int target) {
      if (!updating) {
        static_cast<void>(controller.move(source, target, tabs->currentIndex()));
        rebuildPages();
      }
    });

    main.button("copyPage")->clicked.connect([this] {
      controller.copy();
      main.button("pastePage")->setEnabled(controller.canPaste());
    });

    main.button("pastePage")->clicked.connect([this] {
      if (controller.paste()) {
        rebuildPages();
      }
    });

    main.button("deletePage")->clicked.connect([this] {
      if (controller.remove()) {
        rebuildPages();
      }
    });

    main.button("clearPage")->clicked.connect([this] {
      if (controller.clear()) {
        rebuildPages();
      }
    });

    main.button("pages/0/conditions")->clicked.connect([this] {
      editConditions();
    });

    span()->currentIndexChanged.connect([this](int index) {
      if (!updating) {
        controller.setSpan(index);
      }
    });

    for (const auto* id : CONDITION_FLAGS) {
      check(id)->toggled.connect([this](bool) {
        enableConditions();
      });
    }

    conditions.button("accept")->clicked.connect([this] {
      applyConditions();
    });

    conditions.button("cancel")->clicked.connect([this] {
      cancelConditions();
    });

    events = std::make_unique<record::RecordCommands>(selected, main, *commands, owner.commandRequested);
    translation = glacier::translations().changed.connectScoped([this] {
      refresh();
    });

    ready = true;
  }

  std::string nameOf(int id) const {
    const auto* enemy = controller.enemy(id);
    return enemy == nullptr ? std::format("#{}", id) : enemy->name;
  }

  void loadProject() {
    const auto folder = selected.pages.file().parent_path();
    auto* list = main.table("enemies");
    const int row = controller.loadCatalog(project == folder ? list->selectedRow() : -1);
    actors = actorNames ? actorNames() : selected.pages.constantNames("actors");
    const auto& settings = controller.settings();
    sideView = settings.sideView;
    screenWidth = settings.width;
    screenHeight = settings.height;
    if (project != folder || loaded != controller.preview()) {
      project = folder;
      loadBackground();
    }

    list->clearRows();
    list->setHeaders({glacier::tr("ID"), glacier::tr("Enemy")});
    for (const auto& enemy : controller.enemies()) {
      list->addRow({std::format("{:04}", enemy.slot), enemy.name});
    }

    if (row >= 0) {
      list->setSelectedRow(row);
      list->scrollToRow(row);
    }
  }

  void loadBackground() {
    auto* resources = ResourceManager::instance();
    loaded = controller.preview();
    back = loaded.back.empty() ? glacier::Image{} : resources->loadBattlebacks1Image(loaded.back);
    front = loaded.front.empty() ? glacier::Image{} : resources->loadBattlebacks2Image(loaded.front);
  }

  void loadSprites() {
    auto* resources = ResourceManager::instance();
    sprites.clear();
    for (int index = 0; index < formation.size(); ++index) {
      const auto* asset = controller.enemy(formation.member(index).enemyId());
      if (asset == nullptr || asset->image.empty()) {
        sprites.emplace_back();
        continue;
      }

      sprites.push_back(sideView ? resources->loadSVEnemyImage(asset->image, asset->hue) : resources->loadEnemyImage(asset->image, asset->hue));
    }
  }

  void refresh() {
    if (!ready) {
      return;
    }

    memberMenu.closeMenus();
    showMain();
    dragging = false;
    const auto& obj = selected.value();
    main.layout->setVisible(obj.is_object());
    if (!obj.is_object()) {
      return;
    }

    updating = true;
    controller.load();
    loadProject();
    main.edit("name")->setText(record::text(obj, "name"));
    memberLimit = ObjectLimits(selected.pages.file().parent_path()).maximum("troopMembers", TroopLayout::MAX_MEMBERS);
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

    main.button("addMember")->setEnabled(!controller.enemies().empty() && formation.size() < memberLimit);
    main.spin("index")->setRange(1, glacier::util::max(1, formation.size()));
    main.spin("index")->setValue(member + 1);
    const auto& current = formation.member(member);
    main.spin("x")->setValue(current.x());
    main.spin("y")->setValue(current.y());
    main.get<glacier::CheckBox>("hidden")->setChecked(current.hidden());
    updating = false;
  }

  bool commitMember() {
    if (!controller.commitMembers(formation)) {
      refresh();
      return false;
    }

    return true;
  }

  [[nodiscard]] std::vector<std::string> memberNames() const {
    std::vector<std::string> names;
    names.reserve(static_cast<std::size_t>(formation.size()));
    for (int slot = 0; slot < formation.size(); ++slot) {
      names.push_back(nameOf(formation.member(slot).enemyId()));
    }

    return names;
  }

  void storeMembers() {
    if (!commitMember()) {
      return;
    }

    events->setTroopMembers(memberNames());
    loadSprites();
    syncMember();
  }

  void addMember() {
    const auto* enemy = controller.enemyAt(main.table("enemies")->selectedRow());
    if (enemy == nullptr || formation.size() >= memberLimit) {
      return;
    }

    member = formation.size();
    formation.append(enemy->slot);
    loadSprites();
    align();
  }

  void removeMember() {
    if (member < 0 || member >= formation.size()) {
      return;
    }

    static_cast<void>(controller.removeMember(member));
    refresh();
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

  bool dragMember(const glacier::render::InputEvent& event, glacier::Rect viewport) {
    using enum glacier::render::InputEventType;
    auto rect = arena();
    const bool lost = (event.type == MouseMove || event.type == MouseLeave) && event.leftButtonHeld == false;
    const bool restart = event.type == MouseDown && event.button == 1;
    if (dragging && (lost || restart || event.type == KeyEscape || event.type == FocusLost)) {
      dragging = false;
      formation.load(selected.value());
      syncMember();
      if (!restart) {
        return true;
      }
    }

    if (!dragging && event.type == MouseDown && rect.contains(pointer)) {
      for (int index = formation.size() - 1; index >= 0; --index) {
        if (formation.valid(index) && spriteRect(index).contains(pointer)) {
          member = index;
          syncMember();
          if (event.button == 3) {
            halfway.setText(glacier::tr("Appear Halfway"));
            halfway.setChecked(formation.member(index).hidden());
            remove.setText(glacier::tr("Remove"));
            memberMenu.setLayoutDirection(owner.layoutDirection());
            CommandMenu::popup(memberMenu, event, spriteRect(index), viewport);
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

    return false;
  }

  void rebuildPages() {
    updating = true;
    const int count = controller.count();
    while (tabs->count() > count) {
      tabs->removeTab(tabs->count() - 1);
    }

    while (tabs->count() < count) {
      tabs->addTab("");
    }

    for (int index = 0; index < count; ++index) {
      tabs->setTabText(index, std::to_string(index + 1));
    }

    if (count) {
      tabs->setCurrentIndex(controller.index());
    }

    main.button("deletePage")->setEnabled(count > 1);
    main.button("pastePage")->setEnabled(controller.canPaste());
    updating = false;
    showPage();
  }

  void showPage() {
    updating = true;
    const bool enabled = controller.page().is_object();
    for (const auto* key : {"copyPage", "clearPage", "pages/0/span", "pages/0/conditions", "pages/0/list"}) {
      main.layout->widget(key)->setEnabled(enabled);
    }

    span()->setCurrentIndex(record::integer(controller.page(), "span"));
    main.button("pages/0/conditions")->setText(conditionsSummary(controller.conditions()));
    events->setTroopMembers(memberNames());
    events->bind(std::format("pages/{}/list", controller.index()));
    updating = false;
  }

  void editConditions() {
    draft = controller.openConditions();
    const auto& source = draft;
    auto* const apply = conditions.button("accept");
    apply->setEnabled(true);
    apply->setText(glacier::tr("Apply"));
    apply->setToolTip({});
    for (const auto* id : CONDITION_FLAGS) {
      check(id)->setChecked(record::flag(source, id));
    }

    for (int index = 0; index < 4; ++index) {
      const auto* const key = CONDITION_VALUES.at(index);
      const int value = record::integer(source, key);
      auto* const spin = conditions.spin(key);
      spin->setRange(glacier::util::min(0, value), glacier::util::max(index < 2 ? 9999 : 100, value));
      spin->setValue(value);
    }

    std::map<int, std::string> names;
    for (int index = 0; index < formation.size(); ++index) {
      names[index] = nameOf(formation.member(index).enemyId());
    }

    for (int index = 0; index < 3; ++index) {
      const std::array<const DatabasePages::Names*, 3> choices{&names, &actors, &controller.settings().switches};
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
        labels.push_back(glacier::trFormat("Missing #{}", index == 0 ? static_cast<long long>(current) + 1 : current));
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
    for (const auto* key : CONDITION_FLAGS) {
      draft.at(key) = check(key)->isChecked();
    }

    for (const auto* key : CONDITION_VALUES) {
      draft.at(key) = conditions.spin(key)->value();
    }

    for (int index = 0; index < 3; ++index) {
      const int choice = option(index)->currentIndex();
      if (choice >= 0 && std::cmp_less(choice, optionsIds.at(index).size())) {
        draft.at(CONDITION_CHOICES.at(index)) = optionsIds.at(index).at(static_cast<std::size_t>(choice));
      }
    }

    if (!controller.applyConditions(draft)) {
      auto* const apply = conditions.button("accept");
      apply->setText(glacier::tr("Cannot apply"));
      apply->setToolTip(glacier::tr("Cancel and reopen this entry to see the latest changes."));
      apply->setEnabled(false);
      return;
    }

    showMain();
    showPage();
  }

  void cancelConditions() {
    if (!conditions.button("accept")->isEnabled()) {
      refresh();
      return;
    }

    showMain();
  }

  void showMain() {
    controller.closeConditions();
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
  }

  m->selected.path = std::move(path);
  refresh();
}

bool TroopEditor::selectReference(const SearchResult& result) {
  if (!m->ready) {
    return false;
  }

  if (result.resultSource() == SearchResult::ResultSource::TroopMember) {
    if (!m->formation.valid(result.getDataId())) {
      return false;
    }

    m->member = result.getDataId();
    m->syncMember();
    return true;
  }

  const int page = result.getPage();
  if (result.resultSource() != SearchResult::ResultSource::TroopPage || page < 0 || page >= m->tabs->count()) {
    return false;
  }

  m->tabs->setCurrentIndex(page);
  if (result.getStep() < 0) {
    m->main.button("pages/0/conditions")->setFocused(true);
    return true;
  }

  return m->events->selectStep(result.getStep());
}

record::RecordCommands* TroopEditor::commandList() const {
  return m->events.get();
}

std::vector<std::string> TroopEditor::memberNames() const {
  return m->memberNames();
}

void TroopEditor::refresh() {
  m->refresh();
}

void TroopEditor::setImagePair(const std::string& first, const std::string& second) {
  m->controller.setPreview({.back = first, .front = second});
  if (m->loaded != m->controller.preview()) {
    m->loadBackground();
  }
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
  if (CommandMenu::dispatch(m->memberMenu, event)) {
    return true;
  }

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
      m->cancelConditions();
      return true;
    }

    return form.handle(event, m->pointer);
  }

  if (m->dragMember(event, viewport) || m->tabs->handleEvent(event) || m->events->handle(event, m->pointer)) {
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
    m->memberMenu.renderOpenPopup(renderer, theme);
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
