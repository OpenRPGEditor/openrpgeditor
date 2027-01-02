#include "Editor/Map/ReferenceSearchDialog.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EditStamp.hpp"
#include "Database/Enums.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/ControlSwitches.hpp"
#include "Database/EventCommands/GetLocationInfo.hpp"
#include "Database/EventCommands/ShowAnimation.hpp"
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/SearchResult.hpp"
#include "Database/Serializable/FileQueue.hpp"
#include "Editor/Map/ReferenceSearchSource.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "Utils/AtomicFile.hpp"
#include <chrono>
#include <filesystem>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

namespace {
bool check(bool passed, int line, std::string_view condition) {
  if (!passed) {
    std::println(stderr, "ReferenceSearchDialogTest:{}: {}", line, condition);
  }

  return passed;
}
} // namespace

#define CHECK(condition)                                                                                                                                                                               \
  if (!check(static_cast<bool>(condition), __LINE__, #condition)) {                                                                                                                                    \
    return 1;                                                                                                                                                                                          \
  }

namespace fs = std::filesystem;
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::Application;
using glacier::ComboBox;
using glacier::Label;
using glacier::LayoutDirection;
using glacier::LineEdit;
using glacier::PushButton;
using glacier::Rect;
using glacier::SpinBox;
using glacier::TableView;
using glacier::Theme;
using glacier::Vec2;

namespace {
int testResultNavigation(editor::ReferenceSearchDialog& dialog, Rect& area, TableView& results, LineEdit& filter, ComboBox& kind, PushButton& clear, PushButton& open, const auto& send,
                         const auto& click) {
  using enum render::InputEventType;
  area.height = 274;
  dialog.layout(area);
  CHECK(results.visibleRowCount() < results.rowCount());
  const auto point = util::rectCenter(results.geometry());

  for (const auto leave : {MouseLeave, FocusLost}) {
    send({.type = MouseMove, .x = point.x, .y = point.y});
    send({.type = MouseWheel, .y = -1});
    const int first = results.firstVisibleRow();
    CHECK(first > 0);
    send({.type = leave});
    send({.type = MouseWheel, .y = 1});
    CHECK(results.firstVisibleRow() == first && results.hoveredRow() < 0);
    send({.type = MouseMove, .x = point.x, .y = point.y});
    send({.type = MouseWheel, .y = 1});
    CHECK(results.firstVisibleRow() == 0);
  }

  area.height = 670;
  dialog.layout(area);
  send({.type = KeyFindNext, .shift = true});
  CHECK(results.selectedRow() == 4);
  send({.type = KeyFindNext});
  CHECK(results.selectedRow() == 0);
  send({.type = KeyFind});
  send({.type = TextInput, .text = "mErChAnT"});
  CHECK(filter.isFocused() && results.rowCount() == 2);
  send({.type = KeyDelete});
  CHECK(filter.text() == "mErChAnT");
  send({.type = KeyLeft, .shift = true});
  send({.type = KeyLeft, .shift = true});
  send({.type = KeyDelete});
  CHECK(filter.text() == "mErChA" && results.rowCount() == 2);
  send({.type = TextInput, .text = "nT"});
  send({.type = KeyFindNext});
  CHECK(results.selectedRow() == 1 && filter.isFocused());
  send({.type = KeySelectAll});
  click(util::rectCenter(results.rowRect(0)), 1);
  CHECK(results.isFocused() && !filter.hasSelectedText());
  send({.type = KeyDelete});
  send({.type = KeyFindNext});
  CHECK(filter.text() == "mErChAnT" && results.selectedRow() == 1);
  kind.setCurrentIndex(2);
  CHECK(results.rowCount() == 1 && results.cellText(0, 0) == "Command" && clear.isEnabled());
  click(util::rectCenter(clear.geometry()), 1);
  CHECK(results.rowCount() == 5 && !clear.isEnabled());
  send({.type = TextInput, .text = "missing"});
  CHECK(results.rowCount() == 0 && !open.isEnabled());
  send({.type = KeyEscape});
  CHECK(results.rowCount() == 5 && dialog.isOpen());
  return 0;
}
} // namespace

int main() {
  using enum render::InputEventType;
  Application app("Reference search test");
  render::Renderer renderer({.vsync = false, .initialWidth = 1000, .initialHeight = 670});
  Rect area{.width = 1000, .height = 670};
  auto theme = Theme::glacier();
  theme.metrics.transitionMs = 0;
  editor::ReferenceSearchDialog dialog;
  dialog.setLayoutDirection(LayoutDirection::LeftToRight);
  dialog.setGroupedObjects(true);
  std::optional<SearchResult> opened;
  dialog.navigate.connect([&](const SearchResult& result) {
    opened = result;
  });

  const auto send = [&](const render::InputEvent& event) {
    dialog.handle(renderer, event, area);
    dialog.layout(area);
  };

  const auto click = [&](Vec2 position, int clicks = 1) {
    send({.type = MouseMove, .x = position.x, .y = position.y});
    send({.type = MouseDown, .x = position.x, .y = position.y, .button = 1, .clicks = clicks, .leftButtonHeld = true});
    send({.type = MouseUp, .x = position.x, .y = position.y, .button = 1, .clicks = clicks, .leftButtonHeld = false});
  };

  const auto draw = [&] {
    dialog.layout(area);
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  CHECK(!dialog.isOpen());
  dialog.open();
  CHECK(dialog.isOpen() && !dialog.search(SearchType::Map, 1));
  dialog.close();
  auto* results = dynamic_cast<TableView*>(dialog.findChild("results"));
  auto* target = dynamic_cast<ComboBox*>(dialog.findChild("type"));
  auto* id = dynamic_cast<SpinBox*>(dialog.findChild("targetId"));
  auto* object = dynamic_cast<PushButton*>(dialog.findChild("object"));
  auto* query = dynamic_cast<LineEdit*>(dialog.findChild("query"));
  auto* kind = dynamic_cast<ComboBox*>(dialog.findChild("kind"));
  auto* filter = dynamic_cast<LineEdit*>(dialog.findChild("filter"));
  auto* scope = dynamic_cast<Label*>(dialog.findChild("scope"));
  auto* status = dynamic_cast<Label*>(dialog.findChild("status"));
  auto* open = dynamic_cast<PushButton*>(dialog.findChild("open"));
  auto* clear = dynamic_cast<PushButton*>(dialog.findChild("clear"));
  CHECK(results && target && id && object && query && kind && filter && scope && status && open && clear);

  for (const int column : {3, 4, 5}) {
    CHECK(results->columnAlignment(column) == glacier::Alignment::Trailing);
  }

  {
    Database database("", "", "");
    database.system.emplace().setSwitches({"", "Gate unlocked", "Door closed"});
    auto& mapInfos = database.mapInfos.emplace();
    auto& maps = mapInfos.mapInfos();
    maps.resize(4);
    auto& cavern = maps.at(3).emplace();
    cavern.setId(3);
    cavern.setName("Cavern");

    const auto transfer = std::make_shared<TransferPlayerCommand>();
    transfer->mapId = 3;

    for (const int mapId : {1, 2}) {
      auto& info = maps.at(mapId).emplace();
      info.setId(mapId);
      info.setName(mapId == 1 ? "West gate" : "Courtyard");
      info.createMap(20, 10);
      auto* event = info.map()->createNewEvent();
      event->setName(mapId == 1 ? "Guard" : "Merchant");
      event->setX(3 * mapId);
      event->setY(1 + mapId);
      auto& page = event->pages().front();
      page.conditions().setSwitch1Id(1);
      page.conditions().setSwitch1Valid(true);
      const auto switches = std::make_shared<ControlSwitches>();
      switches->start = switches->end = 1;
      const auto animation = std::make_shared<ShowAnimationCommand>();
      animation->character = 1;
      page.list().clear();
      page.list().push_back(switches);
      page.list().push_back(animation);
      page.list().push_back(nullptr);
      page.list().push_back(transfer->clone());
    }

    CHECK(maps.at(1).has_value() && maps.at(2).has_value());
    mapInfos.setCurrentMap(&maps.at(1).value());
    auto& commons = database.commonEvents.emplace().events();
    commons.resize(4);
    auto& bell = commons.at(3).emplace();
    bell.setId(3);
    bell.setName("Ring bell");
    bell.setSwitchId(1);
    bell.setTrigger(CommonEventTriggerType::Parallel);
    bell.commands().push_back(transfer);
    const auto queued = FileQueue::instance().totalTasks();
    dialog.open();
    draw();
    CHECK(id->value() == 1 && object->text() == "#0001 Gate unlocked" && !query->isVisible() && !open->isEnabled());
    CHECK(scope->text().contains("2 of 3"));
    const auto press = [&](std::string_view name) {
      const auto* button = dynamic_cast<const PushButton*>(dialog.findChild(name));
      if (button == nullptr || !button->isEnabled() || !button->isVisible()) {
        return false;
      }

      click(util::rectCenter(button->geometry()));
      return true;
    };

    CHECK(press("search"));
    draw();
    CHECK(results->rowCount() == 5 && results->columnCount() == 7 && results->selectedRow() == 0 && results->isFocused());
    CHECK(results->cellText(0, 1) == "#001 West gate" && results->cellText(0, 2) == "#001 Guard" && results->cellText(0, 3) == "1" && results->cellText(0, 5) == "3, 2");
    CHECK(results->cellText(2, 4) == "1" && results->cellText(4, 6) == "Trigger");
    CHECK(!cavern.mapLoaded() && FileQueue::instance().totalTasks() == queued);
    CHECK(results->geometry().bottom() <= status->geometry().y && object->geometry().right() <= results->geometry().right());
    CHECK(press("previous") && results->selectedRow() == 4);
    CHECK(press("next") && results->selectedRow() == 0);
    CHECK(press("next") && press("next") && results->selectedRow() == 2);
    CHECK(press("open") && !dialog.isOpen() && opened && opened->getMapId() == 1 && opened->getPage() == 0 && opened->getStep() == 0);
    opened.reset();
    dialog.open();
    draw();
    CHECK(press("close") && !dialog.isOpen() && !opened);
    dialog.open();
    draw();
    send({.type = KeyEnter});
    CHECK(results->rowCount() == 5 && results->isFocused());
    CHECK(testResultNavigation(dialog, area, *results, *filter, *kind, *clear, *open, send, click) == 0);
    click(util::rectCenter(results->rowRect(2)), 2);
    CHECK(!dialog.isOpen() && opened && opened->getMapId() == 1 && opened->getPage() == 0 && opened->getStep() == 0);
    opened.reset();

    CHECK(dialog.search(SearchType::Map, 3));
    draw();
    CHECK(results->rowCount() == 3 && results->cellText(0, 4) == "4" && object->text().contains("Cavern") && !cavern.mapLoaded());
    send({.type = KeyEnd});
    send({.type = KeyEnter});
    CHECK(opened && opened->getCommonEventId() == 3 && opened->getCommand() == transfer);
    opened.reset();
    CHECK(dialog.search(SearchType::Event, 1) && results->rowCount() == 1 && results->cellText(0, 1).contains("West gate"));
    using editor::Json;
    const auto location = std::make_shared<GetLocationInfoCommand>(0, Json::array({4, 1, 0, 3, 2}));
    const auto condition = std::make_shared<ConditionalBranchCommand>(0, Json::array({1, 4, 0, 1, 0}));
    auto& guard = maps.at(1).value().event(1)->pages().front().list();
    guard.push_back(location);
    guard.push_back(condition);
    CHECK(dialog.search(SearchType::Event, 1) && results->rowCount() == 2 && results->cellText(1, 4) == "6");
    send({.type = KeyEnd});
    send({.type = KeyEnter});
    CHECK(opened && opened->getCommand() == condition && opened->getStep() == 5);
    opened.reset();
    CHECK(dialog.search(SearchType::Event, 1) && results->rowCount() == 2);
    send({.type = KeyEnd});
    location->variable = 5;
    send({.type = KeyEnter});
    CHECK(!opened && dialog.isOpen() && status->text().contains("changed"));
    CHECK(dialog.search(SearchType::Event, 1) && results->rowCount() == 1);
    mapInfos.setCurrentMap(&maps.at(2).value());
    send({.type = KeyEnter});
    CHECK(!opened && !open->isEnabled() && results->rowCount() == 0);
    CHECK(dialog.search(SearchType::EventName, "Merch") && results->rowCount() == 1 && query->isVisible() && !id->isVisible());
    dialog.setLayoutDirection(LayoutDirection::RightToLeft);
    CHECK(dialog.handle(renderer, {.type = MouseMove}, area));
    CHECK(target->geometry().x > query->geometry().right() && kind->geometry().x > filter->geometry().right());
    click(util::rectCenter(query->geometry()));
    send({.type = KeyHome});
    send({.type = KeyDelete, .shift = true});
    CHECK(query->text() == "erch" && results->rowCount() == 0);
    send({.type = KeySelectAll});
    send({.type = TextInput, .text = "Merch"});
    send({.type = KeyEnter});
    CHECK(results->rowCount() == 1 && results->isFocused() && query->text() == "Merch");
    CHECK(!dialog.search(SearchType::EventName, "") && results->rowCount() == 0);
    CHECK(!dialog.search(SearchType::Map, 0) && !dialog.search(SearchType::EventName, 1));
    CHECK(dialog.search(SearchType::Map, 3));
    maps.at(1).value().event(1)->pages().front().list().at(3) = transfer->clone();
    send({.type = KeyEnter});
    CHECK(!opened && dialog.isOpen() && status->text().contains("changed"));
    CHECK(dialog.search(SearchType::Switch, 1));
    click(util::rectCenter(object->geometry()));
    draw();
    send({.type = KeyDown});
    send({.type = KeyEnter});
    CHECK(id->value() == 2 && results->rowCount() == 0);
    click(util::rectCenter(id->geometry()));
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = "17"});
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = "2"});
    send({.type = KeyEnter});
    CHECK(id->value() == 2 && object->text().contains("Door closed"));

    click(util::rectCenter(id->geometry()));
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = "17"});
    send({.type = KeyBackspace});
    send({.type = TextInput, .text = "4"});
    send({.type = KeyTab});
    CHECK(id->value() == 14);
    click(util::rectCenter(id->geometry()));
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = "23"});
    send({.type = KeyLeft});
    send({.type = KeyDelete});
    send({.type = KeyEnter});
    CHECK(id->value() == 2);
    click(util::rectCenter(id->geometry()));
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = "1"});
    send({.type = KeyEscape});
    CHECK(dialog.isOpen() && id->value() == 2 && !id->hasPendingChange());
    send({.type = TextInput, .text = "1"});
    CHECK(press("search") && id->value() == 1 && results->rowCount() == 5);
    click(util::rectCenter(id->geometry()));
    send({.type = TextInput, .text = "17"});
    send({.type = KeyEnter});
    CHECK(id->value() == 17 && results->rowCount() == 0);

    auto& item = database.items.emplace().items().emplace_back();
    item.setId(4);
    item.setName("Antidote");
    auto& effect = item.effects().emplace_back();
    effect.setCode(EffectCode::Remove_State);
    effect.setDataId(7);
    auto& actor = database.actors.emplace().actorList().emplace_back();
    actor.setId(8);
    actor.setName("Knight");
    auto& trait = actor.traits().emplace_back();
    trait.setCode(TraitCode::State_Resist);
    trait.setDataId(7);
    CHECK(dialog.search(SearchType::State, 7) && results->rowCount() == 2);
    CHECK(results->cellText(0, 0) == "Effect" && results->cellText(1, 0) == "Trait");
    send({.type = KeyDown});
    send({.type = KeyEnter});
    CHECK(opened && opened->getParentId() == 8 && opened->getParentType() == SpecialDataParent::Actors && opened->getDataId() == 0);
    opened.reset();
    CHECK(dialog.search(SearchType::State, 7));
    item.effects().clear();
    send({.type = KeyEnter});
    CHECK(!opened && !open->isEnabled());
    CHECK(dialog.search(SearchType::Map, 3));
    CHECK(!cavern.mapLoaded() && FileQueue::instance().totalTasks() == queued);
  }

  send({.type = KeyEnter});
  CHECK(!dialog.isOpen() && !opened);
  CHECK(!dialog.handle(renderer, {.type = KeyEnter}, area));

  {
    // The editor stores the active canvas separately from published and staged maps.
    using editor::Json;
    using Clock = std::chrono::steady_clock;
    std::error_code error;
    const auto root = fs::temp_directory_path(error) / ("ore-search-" + std::to_string(Clock::now().time_since_epoch().count()));
    CHECK(!error && fs::create_directory(root, error));

    struct Directory {
      explicit Directory(fs::path root)
      : path(std::move(root)) {}

      Directory(const Directory&) = delete;
      Directory& operator=(const Directory&) = delete;
      Directory(Directory&&) = delete;
      Directory& operator=(Directory&&) = delete;
      fs::path path;

      ~Directory() {
        std::error_code error;
        fs::remove_all(path, error);
      }
    };

    const Directory cleanup{root};

    editor::Project project;
    project.data = root / "data";
    CHECK(fs::create_directory(project.data, error));
    project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
    project.database = std::make_shared<Database>("", "", "", false, Database::Purpose::CommandFormatting);
    project.database->documents = project.documents;

    {
      using Progress = editor::ReferenceSearchSource::Progress;
      const editor::MapState emptyCanvas{};
      const auto scan = [&](std::string_view lateFile, int missingReads) {
        int reads{};
        const Json rows = Json::array({nullptr});
        const auto draft = [&](std::string_view file, Json&) -> const Json* {
          return file == lateFile && ++reads > missingReads ? &rows : nullptr;
        };

        editor::ReferenceSearchSource search(project, emptyCanvas, {}, draft);
        const auto snapshot = search.begin(SearchType::State);
        const auto deadline = Clock::now() + std::chrono::seconds(5);
        auto progress = search.advance();

        while (progress == Progress::Working && Clock::now() < deadline) {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
          progress = search.advance();
        }

        return progress;
      };

      // Common events also get a second lookup when the asynchronous read finishes.

      if (scan({}, 0) != Progress::Complete || scan(rpgm::files::ITEMS, 1) != Progress::Changed || scan(rpgm::files::COMMON_EVENTS, 2) != Progress::Changed) {
        std::println(stderr, "Reference search failed to distinguish absent catalogues from newly available drafts");
        return 1;
      }
    }

    project.maps = {{.id = 1, .name = "West gate"}, {.id = 2, .name = "Courtyard"}, {.id = 3, .name = "Cavern"}, {.id = 4, .name = "Castle"}};
    const auto publish = [&](std::string_view file, Json value) {
      project.documents->publish(project.data / file, std::make_shared<rpgm::JsonTransaction>(std::move(value), "original"));
    };

    const auto command = [](EventCode code, Json parameters) -> Json {
      return {{"code", magic_enum::enum_integer(code)}, {"indent", 0}, {"parameters", std::move(parameters)}};
    };

    const auto transfer = command(EventCode::Transfer_Player, {0, 3, 0, 0, 0, 0});

    const auto event = [&](std::string name, Json list) -> Json {
      const Json page = {{"conditions", {{"switch1Valid", true}, {"switch1Id", 7}}}, {"list", std::move(list)}};
      return {{"id", 1}, {"x", 1}, {"y", 1}, {"name", std::move(name)}, {"pages", Json::array({page})}};
    };

    const auto map = [&](Json row) -> Json {
      return {{"width", 2}, {"height", 2}, {"tilesetId", 1}, {"events", Json::array({nullptr, std::move(row)})}, {"data", std::vector<int>(24)}};
    };
    auto cached = map(event("Merchant", Json::array({command(EventCode::Transfer_Player, {"broken"}), transfer})));
    publish(rpgm::files::mapName(2), cached);
    publish(rpgm::files::mapName(3), map(nullptr));
    auto staged = map(event("Miner", Json::array({transfer})));
    const Json common = {
        {"id", 2},
        {"name", "Ring bell"},
        {"trigger", magic_enum::enum_integer(CommonEventTriggerType::Parallel)},
        {"switchId", 7},
        {"list", Json::array({command(EventCode::Comment, {"Bell"}), command(EventCode::Next_Comment, {"first"}), command(EventCode::Next_Comment, {"continued"}), transfer})},
    };
    const auto commonPath = project.data / rpgm::files::COMMON_EVENTS;
    CHECK(rpgm::writeFileAtomic(commonPath, Json::array({nullptr, nullptr, common}).dump()));
    editor::MapState canvas;
    canvas.documents = project.documents;
    canvas.entry = project.maps.front();
    canvas.document.reset(2, 2, editor::MapDocument::Layer(4));

    for (auto& layer : canvas.layers) {
      layer.reset(2, 2, editor::MapDocument::Layer(4));
    }

    canvas.checkpoint(map(nullptr));
    CHECK(canvas.editEvent(1, event("Guard", Json::array({command(EventCode::Show_Text, {"", 0, 0, 2}), command(EventCode::Next_Text, {"Door"}), command(EventCode::Next_Text, {"Open"}), transfer,
                                                          command(EventCode::Show_Animation, {1, 2, true}), command(EventCode::Get_Location_Info, {4, 1, 0, 1, 1}),
                                                          command(EventCode::Conditional_Branch, {1, 4, 0, 2, 5}), command(EventCode::End, Json::array())}))));
    CHECK(canvas.isModified());
    int probes{};
    auto edits = Json::object();
    const auto overlay = [&](std::string_view file, Json& scratch) -> const Json* {
      const auto found = edits.find(file);

      if (found == edits.end()) {
        return nullptr;
      }

      if (file == rpgm::files::ACTORS) {
        scratch = *found;
        return &scratch;
      }

      return &*found;
    };

    dialog.setSource(
        project, canvas,
        [&](int id) -> const Json* {
          ++probes;
          return id == 3 ? &staged : nullptr;
        },
        overlay);
    const auto stamp = EditStamp::current();
    const auto queued = FileQueue::instance().totalTasks();
    dialog.open();
    draw();
    const auto finish = [&] {
      const auto limit = Clock::now() + std::chrono::seconds(5);

      while (dialog.searching() && Clock::now() < limit) {
        dialog.advanceSearch();

        if (dialog.searching()) {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
      }

      return !dialog.searching() && dialog.isOpen();
    };

    const auto request = [&](SearchType type, auto value) {
      return dialog.search(type, value) && finish();
    };
    auto* search = dynamic_cast<PushButton*>(dialog.findChild("search"));
    CHECK(search && probes == 0 && !project.documents->find(commonPath));
    CHECK(request(SearchType::Event, 2) && results->rowCount() == 1 && results->cellText(0, 4) == "7");
    send({.type = KeyEnter});
    CHECK(opened && opened->getCommand() && opened->getCommand()->code() == EventCode::Conditional_Branch && opened->getStep() == 6);
    opened.reset();
    CHECK(request(SearchType::Event, 1) && results->rowCount() == 1 && results->cellText(0, 4) == "5" && !project.documents->find(commonPath));
    CHECK(dialog.search(SearchType::Map, 3) && dialog.searching() && search->text() == "Cancel" && !open->isEnabled());
    send({.type = KeyEscape});
    CHECK(!dialog.searching() && dialog.isOpen() && search->text() == "Search" && status->text().contains("canceled"));
    CHECK(!project.documents->find(commonPath) && probes == 0);
    CHECK(dialog.search(SearchType::Map, 3) && dialog.searching());
    const auto cancel = util::rectCenter(search->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      dialog.handle(renderer, {.type = type, .x = cancel.x, .y = cancel.y, .button = 1}, area);
    }

    CHECK(!dialog.searching() && dialog.isOpen() && status->text().contains("canceled") && !open->isEnabled());
    CHECK(request(SearchType::Map, 3) && results->rowCount() == 4 && scope->text().contains("3 of 4"));
    CHECK(project.documents->find(commonPath) && status->text().contains("skipped"));
    CHECK(results->cellText(0, 2) == "#001 Guard" && results->cellText(0, 4) == "4");
    CHECK(results->cellText(1, 2) == "#001 Merchant" && results->cellText(1, 4) == "2");
    CHECK(results->cellText(2, 2) == "#001 Miner" && results->cellText(3, 2).contains("Ring bell") && results->cellText(3, 4) == "4");
    CHECK(!project.database->commonEvents && !project.database->mapInfos && !project.documents->find(project.data / rpgm::files::mapName(4)));
    CHECK(canvas.isModified() && canvas.source().at("events").at(1).is_null() && EditStamp::current() == stamp && FileQueue::instance().totalTasks() == queued);
    send({.type = KeyEnter});
    CHECK(opened && opened->getStep() == 3 && opened->getTile() == 3 && opened->getEvent()->name() == "Guard");
    opened.reset();

    edits.emplace(rpgm::files::TROOPS, Json::array({nullptr, {{"id", 7}, {"name", "Slimes"}}}));
    edits.emplace(rpgm::files::TILESETS, Json::array({nullptr, {{"id", 7}, {"name", "Forest"}}}));
    staged.at("tilesetId") = 7;
    staged.emplace("encounterList", Json::array({nullptr, {{"troopId", 7}}}));
    auto& commands = staged.at("events").at(1).at("pages").at(0).at("list");
    commands.push_back(command(EventCode::Battle_Processing, {magic_enum::enum_integer(BattleProcessType::Direct_designation), 7, true, false}));
    commands.push_back(command(EventCode::Change_Tileset, {7}));
    CHECK(request(SearchType::Troop, 7) && object->text().contains("Slimes") && results->rowCount() == 2);
    CHECK(results->cellText(0, 4) == "2" && results->cellText(0, 6) == "Encounter");
    staged.at("encounterList").at(1).at("troopId") = 8;
    send({.type = KeyEnter});
    CHECK(!opened && dialog.isOpen() && results->rowCount() == 0);
    CHECK(request(SearchType::Troop, 7) && results->rowCount() == 1 && results->cellText(0, 0) == "Command");
    CHECK(request(SearchType::Tileset, 7) && object->text().contains("Forest") && results->rowCount() == 2);
    send({.type = KeyEnter});
    CHECK(opened && opened->resultSource() == SearchResult::ResultSource::MapProperty && opened->getMapId() == 3);
    opened.reset();
    staged.at("tilesetId") = 1;
    CHECK(request(SearchType::Tileset, 7) && results->rowCount() == 1 && results->cellText(0, 0) == "Command");
    commands = Json::array({transfer});
    staged.erase("encounterList");
    auto& troop = edits.at(rpgm::files::TROOPS).at(1);
    troop.emplace("members", Json::array({nullptr, {{"enemyId", 7}}}));
    troop.emplace("pages", Json::array({nullptr, {{"conditions", {{"switchValid", true}, {"switchId", 87}}}, {"list", Json::array({command(EventCode::Change_Tileset, {7})})}}}));
    CHECK(request(SearchType::Switch, 87) && results->rowCount() == 1 && results->cellText(0, 0) == "Troop" && results->cellText(0, 3) == "2" && results->cellText(0, 6) == "Condition");
    troop.at("pages").at(1).at("conditions").at("switchValid") = false;
    send({.type = KeyEnter});
    CHECK(!opened && results->rowCount() == 0 && status->text().contains("changed"));
    CHECK(request(SearchType::Switch, 87) && results->rowCount() == 0);
    CHECK(request(SearchType::Enemy, 7) && results->rowCount() == 1 && results->cellText(0, 6) == "Member 2");
    send({.type = KeyEnter});
    CHECK(opened && opened->getDataId() == 1 && opened->troopSlot(edits.at(rpgm::files::TROOPS)) == 1);
    opened.reset();
    CHECK(request(SearchType::Tileset, 7) && results->rowCount() == 1 && results->cellText(0, 2).contains("Slimes") && results->cellText(0, 4) == "1");
    send({.type = KeyEnter});
    CHECK(opened && opened->getPage() == 1 && opened->getParentId() == 7 && opened->getStep() == 0 && opened->getCommand() && opened->getCommand()->code() == EventCode::Change_Tileset);
    opened.reset();
    edits.clear();

    CHECK(request(SearchType::Text, "Open") && results->rowCount() == 1 && results->cellText(0, 4) == "3");
    send({.type = KeyEnter});
    CHECK(opened && opened->getStep() == 2 && opened->getCommand() && opened->getCommand()->code() == EventCode::Next_Text);
    opened.reset();

    CHECK(request(SearchType::Text, "continued") && results->rowCount() == 1 && results->cellText(0, 4) == "3");
    send({.type = KeyEnter});
    CHECK(opened && opened->getCommonEventId() == 2 && opened->getStep() == 2 && opened->getCommand() && opened->getCommand()->code() == EventCode::Next_Comment);
    opened.reset();

    CHECK(request(SearchType::EventName, "Merch") && results->rowCount() == 1);
    CHECK(request(SearchType::Switch, 7) && results->rowCount() == 4 && results->cellText(3, 6) == "Trigger");
    const int before = probes;
    CHECK(request(SearchType::Event, 1) && results->rowCount() == 1 && probes == before && object->text().contains("Guard"));
    CHECK(canvas.editEvent(1, event("Guard", Json::array({transfer}))));
    send({.type = KeyEnter});
    CHECK(!opened && dialog.isOpen() && status->text().contains("changed"));
    CHECK(request(SearchType::Map, 3));
    results->setSelectedRow(2);
    auto& switchId = staged.at("events").at(1).at("pages").at(0).at("conditions").at("switch1Id");
    switchId = 7.0;
    send({.type = KeyEnter});
    CHECK(!opened && dialog.isOpen() && status->text().contains("changed"));
    CHECK(request(SearchType::Switch, 7) && results->rowCount() == 3);
    switchId = 7;
    CHECK(request(SearchType::Switch, 7) && results->rowCount() == 4);
    CHECK(request(SearchType::Map, 3));
    results->setSelectedRow(2);
    staged.at("events").at(1) = nullptr;
    send({.type = KeyEnter});
    CHECK(!opened && dialog.isOpen() && status->text().contains("changed"));
    CHECK(request(SearchType::Map, 3) && results->rowCount() == 3);
    results->setSelectedRow(1);
    publish(rpgm::files::mapName(2), map(nullptr));
    send({.type = KeyEnter});
    CHECK(!opened && dialog.isOpen() && status->text().contains("changed"));
    CHECK(request(SearchType::Map, 3) && results->rowCount() == 2);

    const auto file = project.data / rpgm::files::mapName(4);
    const auto onDisk = map(event("Castle guard", Json::array({transfer})));
    CHECK(!project.documents->find(file) && rpgm::writeFileAtomic(file, onDisk.dump()));
    CHECK(request(SearchType::Map, 3) && results->rowCount() == 3 && scope->text().contains("Searched 4 maps"));
    CHECK(results->cellText(1, 1) == "#004 Castle" && results->cellText(1, 2) == "#001 Castle guard");
    const auto published = project.documents->find(file);
    CHECK(published && published->value() == onDisk);
    CHECK(request(SearchType::EventName, "Castle guard") && results->rowCount() == 1 && project.documents->find(file) == published);
    CHECK(request(SearchType::Map, 3));
    results->setSelectedRow(1);
    send({.type = KeyEnter});
    CHECK(opened && opened->getMapId() == 4 && opened->getTile() == 3 && opened->getStep() == 0);
    opened.reset();

    // Edits overlay immutable managed inputs. Sparse property rows retain their
    // original slot even when malformed plugin data precedes a valid entry.
    const auto originalCommon = project.documents->find(commonPath);
    CHECK(originalCommon);
    edits.emplace(std::string(rpgm::files::COMMON_EVENTS), Json(originalCommon->value()));
    const auto set = magic_enum::enum_integer(VariableControlOperation::Set);
    const auto constant = magic_enum::enum_integer(VariableControlOperand::Constant);
    const auto variable = magic_enum::enum_integer(VariableControlOperand::Variable);
    const auto mode = magic_enum::enum_integer(TransferMode::Variable_Designation);
    auto& route = edits.at(rpgm::files::COMMON_EVENTS).at(2).at("list");
    route = Json::array({
        command(EventCode::Control_Variables, {156, 156, set, constant, 4}),
        command(EventCode::Control_Variables, {157, 158, set, variable, 156}),
        command(EventCode::Transfer_Player, {mode, 158, 159, 160, 0, 0}),
    });
    CHECK(request(SearchType::Map, 4) && results->rowCount() == 1 && results->cellText(0, 4) == "3");
    send({.type = KeyEnter});
    CHECK(opened && opened->getCommonEventId() == 2 && opened->getStep() == 2 && opened->getCommand() && opened->getCommand()->code() == EventCode::Transfer_Player);
    opened.reset();
    route.at(0).at("parameters").at(4) = 1;
    CHECK(request(SearchType::Map, 4) && results->rowCount() == 0);
    CHECK(project.documents->find(commonPath) == originalCommon);

    edits.at(rpgm::files::COMMON_EVENTS).at(2).at("name") = "Edited bell";
    edits.at(rpgm::files::COMMON_EVENTS).at(2).at("list") = Json::array({command(EventCode::Comment, {"pending comment"})});
    const Json effects = Json::array(
        {nullptr, {{"code", magic_enum::enum_integer(EffectCode::Remove_State)}, {"dataId", 7}, {"value1", "plugin"}}, {{"code", magic_enum::enum_integer(EffectCode::Common_Event)}, {"dataId", 2}}});
    const Json traits = Json::array({{{"code", magic_enum::enum_integer(TraitCode::State_Resist)}, {"dataId", 7}}});
    edits.emplace(std::string(rpgm::files::ITEMS), Json::array({nullptr, {{"id", 1}, {"name", "Edited cure"}, {"effects", effects}}}));
    edits.emplace(std::string(rpgm::files::ACTORS), Json::array({nullptr, nullptr, {{"id", 2}, {"name", "Edited hero"}, {"traits", traits}}}));
    publish(rpgm::files::ITEMS, Json::array({nullptr, {{"id", 1}, {"name", "Cure"}, {"effects", Json::array()}}}));
    const auto originalItems = project.documents->find(project.data / rpgm::files::ITEMS);
    CHECK(request(SearchType::CommonEvent, 2) && results->rowCount() == 1 && object->text().contains("Edited bell") && results->cellText(0, 2).contains("Edited cure"));
    CHECK(request(SearchType::Text, "pending") && results->rowCount() == 1 && results->cellText(0, 2).contains("Edited bell"));
    edits.at(rpgm::files::COMMON_EVENTS).at(2).at("name") = "Renamed again";
    send({.type = KeyEnter});
    CHECK(!opened && status->text().contains("changed") && results->rowCount() == 0);
    edits.erase(rpgm::files::COMMON_EVENTS);
    CHECK(request(SearchType::Text, "continued") && results->rowCount() == 1 && results->cellText(0, 2).contains("Ring bell"));
    CHECK(project.documents->find(commonPath) == originalCommon && project.documents->find(project.data / rpgm::files::ITEMS) == originalItems);
    CHECK(request(SearchType::State, 7) && results->rowCount() == 2);
    CHECK(results->cellText(0, 0) == "Effect" && results->cellText(0, 2).contains("Edited cure") && results->cellText(0, 4) == "2");
    CHECK(results->cellText(1, 0) == "Trait" && results->cellText(1, 2).contains("Edited hero"));
    auto& target = edits.at(rpgm::files::ITEMS).at(1).at("effects").at(1).at("dataId");
    target = 7.0;
    send({.type = KeyEnter});
    CHECK(!opened && status->text().contains("changed") && results->rowCount() == 0);
    CHECK(request(SearchType::State, 7) && results->rowCount() == 1 && results->cellText(0, 2).contains("Edited hero"));
    target = 7;
    CHECK(request(SearchType::State, 7) && results->rowCount() == 2);
    target = 8;
    send({.type = KeyEnter});
    CHECK(!opened && status->text().contains("changed") && results->rowCount() == 0);
    CHECK(request(SearchType::State, 7) && results->rowCount() == 1);
    send({.type = KeyEnter});
    CHECK(opened && opened->getParentType() == SpecialDataParent::Actors && opened->getParentId() == 2 && opened->getDataId() == 0);
    opened.reset();

    // Imported actors may have no explicit ID. Saving keeps the original slot.
    auto savedActors = edits.at(rpgm::files::ACTORS);
    savedActors.at(2).erase("id");
    publish(rpgm::files::ACTORS, savedActors);
    edits.erase(rpgm::files::ACTORS);

    const editor::ReferenceSearchSource publishedActors(project, canvas, {}, overlay);
    std::map<int, std::string> actorNames;
    publishedActors.addNames(SearchType::Actor, actorNames);
    CHECK(actorNames.size() == 1 && actorNames.contains(2) && actorNames.at(2) == "Edited hero");
    CHECK(request(SearchType::State, 7) && results->rowCount() == 1);
    send({.type = KeyEnter});
    CHECK(opened && opened->getParentType() == SpecialDataParent::Actors && opened->getParentId() == 2);
    CHECK(project.documents->find(project.data / rpgm::files::ACTORS)->value() == savedActors);
    opened.reset();

    publish(rpgm::files::ITEMS, edits.at(rpgm::files::ITEMS));
    edits.clear();
    CHECK(request(SearchType::State, 8) && results->rowCount() == 1 && EditStamp::current() == stamp && canvas.isModified());
    publish(rpgm::files::ITEMS, originalItems->value());
    send({.type = KeyEnter});
    CHECK(!opened && status->text().contains("changed") && results->rowCount() == 0);
    CHECK(request(SearchType::State, 8) && results->rowCount() == 0);

    // Sparse imported records can omit the ID. Keep both the database slot and
    // the original effect position, even when an earlier operand is missing.
    edits.emplace(std::string(rpgm::files::ITEMS), Json::array({nullptr, nullptr, nullptr, {{"name", "Imported cure"}, {"effects", effects}}}));
    edits.emplace(std::string(rpgm::files::CLASSES), Json::array({nullptr, nullptr, nullptr, nullptr, {{"name", "Imported knight"}, {"traits", traits}}}));
    CHECK(request(SearchType::Items, 3) && object->text().contains("Imported cure"));
    CHECK(request(SearchType::Class, 4) && object->text().contains("Imported knight"));
    CHECK(request(SearchType::State, 7) && results->rowCount() == 3);
    CHECK(results->cellText(0, 2).contains("Imported cure") && results->cellText(0, 4) == "2");
    send({.type = KeyEnter});
    CHECK(opened && opened->getParentType() == SpecialDataParent::Items && opened->getParentId() == 3 && opened->getDataId() == 1);
    const auto itemHit = opened->property(7, SearchType::State);
    CHECK(itemHit && itemHit->name == "Imported cure");
    const auto* itemCode = std::get_if<EffectCode>(&itemHit->code);
    CHECK(itemCode != nullptr && *itemCode == EffectCode::Remove_State);
    CHECK(!opened->property(8, SearchType::State));
    opened.reset();

    publish(rpgm::files::CLASSES, edits.at(rpgm::files::CLASSES));
    edits.clear();
    CHECK(request(SearchType::State, 7) && results->rowCount() == 2);
    CHECK(results->cellText(1, 2).contains("Imported knight"));
    results->setSelectedRow(1);
    send({.type = KeyEnter});
    CHECK(opened && opened->getParentType() == SpecialDataParent::Classes && opened->getParentId() == 4 && opened->getDataId() == 0);
    const auto classHit = opened->property(7, SearchType::State);
    CHECK(classHit && classHit->name == "Imported knight");
    const auto* classCode = std::get_if<TraitCode>(&classHit->code);
    CHECK(classCode != nullptr && *classCode == TraitCode::State_Resist);
    CHECK(!opened->property(8, SearchType::State));
    opened.reset();
    publish(rpgm::files::CLASSES, Json::array({nullptr}));

    // A scan of many cached maps must still yield to the user. It cannot
    // retain callbacks into a replaced project or navigate to a partial row.

    for (int mapId = 5; mapId < 90; ++mapId) {
      project.maps.push_back({.id = mapId, .name = "Empty"});
      publish(rpgm::files::mapName(mapId), map(nullptr));
    }

    CHECK(dialog.search(SearchType::Map, 3));
    dialog.layout(area);
    CHECK(dialog.searching() && results->rowCount() == 0 && !open->isEnabled());
    search->click();
    CHECK(!dialog.searching() && dialog.isOpen() && !opened);
    CHECK(dialog.search(SearchType::Map, 3));
    dialog.advanceSearch();
    const auto originalDocuments = project.documents;
    project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
    dialog.advanceSearch();
    CHECK(!dialog.searching() && status->text().contains("changed") && !project.documents->find(file));
    project.documents = originalDocuments;

    CHECK(dialog.search(SearchType::Map, 3));
    dialog.advanceSearch();
    CHECK(dialog.searching());
    CHECK(canvas.editEvent(1, event("Edited during search", Json::array({transfer}))));
    CHECK(finish() && results->rowCount() == 0 && status->text().contains("changed"));

    edits.emplace(std::string(rpgm::files::ITEMS), Json::array({nullptr, {{"id", 1}, {"name", "Edited cure"}, {"effects", effects}}}));
    CHECK(dialog.search(SearchType::State, 7));
    dialog.advanceSearch();
    dialog.advanceSearch();
    CHECK(dialog.searching());
    edits.at(rpgm::files::ITEMS).at(1).at("effects") = Json::array();
    CHECK(finish() && results->rowCount() == 0 && status->text().contains("changed"));
    edits.clear();

    const Json learning{{"skillId", 174}, {"level", 15}};
    edits.emplace(std::string(rpgm::files::CLASSES), Json::array({nullptr, Json{{"id", 1}, {"name", "Swordsman"}, {"learnings", Json::array({nullptr, learning})}}}));
    CHECK(request(SearchType::Skill, 174) && results->rowCount() == 1);
    CHECK(results->cellText(0, 0) == "Learning" && results->cellText(0, 4) == "2" && results->cellText(0, 6).contains("15"));
    opened.reset();
    send({.type = KeyEnter});
    CHECK(opened && opened->learningSkill() == 174 && opened->getDataId() == 1 && opened->getParentId() == 1);
    opened.reset();
    edits.clear();

    // Reuse the same typed snapshot for subsequent queries until the cache changes.
    editor::ReferenceSearchSource source(project, canvas, {}, overlay);
    const auto collect = [&](SearchType type) {
      const auto data = source.begin(type);
      const auto limit = Clock::now() + std::chrono::seconds(5);
      auto state = source.advance();

      while (state == editor::ReferenceSearchSource::Progress::Working && Clock::now() < limit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        state = source.advance();
      }

      return state == editor::ReferenceSearchSource::Progress::Complete ? data : nullptr;
    };

    const auto first = collect(SearchType::Map);
    CHECK(first && first->records.empty());
    const auto states = collect(SearchType::State);
    const auto skills = collect(SearchType::Skill);
    CHECK(states && skills && states->records.contains(SpecialDataParent::Items) && skills->records.contains(SpecialDataParent::Items));
    CHECK(states->records.at(SpecialDataParent::Items) == skills->records.at(SpecialDataParent::Items));
    const auto second = collect(SearchType::Switch);
    CHECK(first && second && first->maps.at(4).events == second->maps.at(4).events && first->commonEvents == second->commonEvents);
    publish(rpgm::files::mapName(4), map(nullptr));
    const auto third = collect(SearchType::Map);
    CHECK(third && third->maps.at(4).events != first->maps.at(4).events && third->maps.at(4).events->empty());
    CHECK(request(SearchType::Map, 3) && results->rowCount() == 2 && EditStamp::current() == stamp);
    results->setSelectedRow(1);
    send({.type = KeyEnter});
    CHECK(opened && opened->getCommonEvent() && opened->getCommonEvent()->name() == "Ring bell" && opened->getStep() == 3);
    CHECK(!dialog.isOpen() && FileQueue::instance().totalTasks() == queued);
  }

  CHECK(opened && !opened->getCommonEvent());
  return 0;
}
