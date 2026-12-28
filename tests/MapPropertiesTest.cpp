#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/Map/MapPropertiesDialog.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/views/ListWidget.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <memory>
#include <png.h>
#include <print>
#include <system_error>
#include <utility>

#define CHECK(condition)                                                                                                                                                                               \
  if (const bool passed = (condition); !passed) {                                                                                                                                                      \
    std::println(stderr, "MapPropertiesTest:{}: {}", __LINE__, #condition);                                                                                                                            \
    return 1;                                                                                                                                                                                          \
  }

namespace {
namespace fs = std::filesystem;

struct PickerFiles {
  explicit PickerFiles(fs::path path)
  : root(std::move(path)) {}

  PickerFiles(const PickerFiles&) = delete;
  PickerFiles(PickerFiles&&) = delete;
  PickerFiles& operator=(const PickerFiles&) = delete;
  PickerFiles& operator=(PickerFiles&&) = delete;

  fs::path root;

  ~PickerFiles() {
    std::error_code error;
    fs::remove_all(root, error);
  }
};
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  using Json = nlohmann::ordered_json;
  glacier::Application app("Map properties test");
  glacier::render::Renderer renderer({.vsync = false, .initialWidth = 1200, .initialHeight = 800});
  auto theme = glacier::Theme::glacier();
  theme.metrics.transitionMs = 0;
  constexpr glacier::Rect area{0, 0, 1200, 800};
  std::error_code error;
  const auto temp = fs::temp_directory_path(error);
  CHECK(!error);
  const auto root = temp / std::format("ore-map-input-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(fs::create_directory(root, error));
  const PickerFiles files(root);
  for (const auto* folder : {"bgm", "bgs"}) {
    const auto path = files.root / "audio" / folder;
    CHECK(fs::create_directories(path, error));
    // Only exercise selection. The test never starts audio playback.
    CHECK(std::ofstream(path / std::format("Forest-{}.ogg", folder)).good());
  }

  for (const auto* folder : {"battlebacks1", "battlebacks2", "parallaxes"}) {
    const auto path = files.root / "img" / folder;
    CHECK(fs::create_directories(path, error));
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = 1;
    image.height = 1;
    image.format = PNG_FORMAT_RGBA;
    constexpr std::array<unsigned char, 4> pixel{30, 90, 50, 255};
    const auto file = path / std::format("Forest-{}.png", folder);
    const auto written = png_image_write_to_file(&image, file.string().c_str(), 0, pixel.data(), 0, nullptr);
    png_image_free(&image);
    CHECK(written != 0);
  }

  ResourceManager::instance()->setBasepath(files.root.string());
  editor::Project project;
  editor::MapPropertiesDialog dialog;
  int accepted = 0, applied = 0;
  dialog.applied.connect([&] {
    ++applied;
  });

  dialog.accepted.connect([&] {
    ++accepted;
  });

  auto send = [&](glacier::render::InputEvent event) {
    dialog.handle(renderer, event, area);
    dialog.layout(area);
  };

  auto click = [&](glacier::Vec2 point, int count = 1) {
    glacier::render::InputEvent event;
    event.x = point.x;
    event.y = point.y;
    event.button = 1;
    event.clicks = count;
    event.type = MouseMove;
    send(event);
    event.type = MouseDown;
    event.leftButtonHeld = true;
    send(event);
    event.type = MouseUp;
    event.leftButtonHeld = false;
    send(event);
  };

  auto draw = [&] {
    dialog.layout(area);
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  dialog.open(project, "MAP001");
  draw();
  CHECK(dialog.isOpen());
  auto* form = dynamic_cast<glacier::JsonLayout*>(dialog.children().back().get());
  CHECK(form);
  CHECK(dynamic_cast<glacier::ScriptEditor*>(form->widget("note")) && !static_cast<glacier::ScriptEditor*>(form->widget("note"))->lineNumbersVisible());
  auto hit = [&](const char* id) {
    click(glacier::util::rectCenter(form->widget(id)->geometry()));
  };

  CHECK(dialog.result()["width"] == 17 && dialog.result()["height"] == 13 && dialog.result()["parallaxShow"] == true);
  CHECK(!form->widget("apply")->isVisible() && !form->widget("bgm")->isEnabled());
  CHECK(form->widget("battleback")->geometry().right() == form->widget("bgm")->geometry().right());
  CHECK(form->widget("disableDashing")->geometry().x == form->widget("bgs")->geometry().x);
  const auto bounds = [form](const char* id) {
    return form->widget(id)->geometry();
  };

  const auto width = bounds("width");
  CHECK(width.x == bounds("encounterStep").x && width.width == bounds("encounterStep").width);
  CHECK(bounds("height").right() == bounds("displayName").right());
  CHECK(bounds("name").width == bounds("parallaxName").width && bounds("parallaxName").right() == bounds("parallaxSx").right());
  CHECK(bounds("encounterList").x == bounds("add").x && bounds("encounterList").right() == bounds("remove").right());
  for (auto id : {"name", "displayName", "tilesetId", "height", "scrollType", "encounterStep", "bgm", "bgs", "battleback", "parallaxName", "parallaxSx", "parallaxSy"}) {
    CHECK(bounds(id).height == width.height);
  }

  CHECK(!form->widget("scrollLabelX")->isEnabled() && !form->widget("scrollLabelY")->isEnabled());
  hit("name");
  send({.type = TextInput, .text = " A"});
  CHECK(dialog.name() == "MAP001 A");
  hit("displayName");
  send({.type = TextInput, .text = "Forest"});
  CHECK(dialog.result()["displayName"] == "Forest");
  for (auto id : {"autoplayBgm", "autoplayBgs", "disableDashing", "specifyBattleback", "parallaxLoopX", "parallaxLoopY", "parallaxShow"}) {
    const auto prior = dialog.result()[id];
    hit(id);
    CHECK(dialog.result()[id] != prior);
  }

  for (auto id : {"bgm", "bgs", "battleback", "parallaxSx", "parallaxSy"}) {
    CHECK(form->widget(id)->isEnabled());
  }

  for (auto id : {"width", "height", "encounterStep", "parallaxSx", "parallaxSy"}) {
    auto* spin = dynamic_cast<glacier::SpinBox*>(form->widget(id));
    CHECK(spin);
    const int before = spin->value();
    click(glacier::util::rectCenter(spin->geometry()));
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = "12"});
    send({.type = KeyEscape});
    CHECK(dialog.isOpen() && spin->value() == before && dialog.result()[id] == before);
    send({.type = KeyUp});
    CHECK(dialog.result()[id] == before + 1);
  }

  for (auto id : {"bgm", "bgs", "battleback", "parallaxName", "tilesetId"}) {
    auto prior = dialog.result();
    hit(id);
    draw();
    send({.type = KeyEscape});
    CHECK(dialog.isOpen() && dialog.result() == prior);
  }

  const auto childHit = [&](const char* id) {
    const auto* modal = dialog.activeDialog();
    const auto* widget = modal != nullptr ? dynamic_cast<glacier::Widget*>(modal->findChild(id)) : nullptr;
    if (widget == nullptr || !widget->isVisible() || !widget->isEnabled()) {
      return false;
    }

    click(glacier::util::rectCenter(widget->geometry()));
    return true;
  };

  const auto choose = [&](const char* id) {
    const auto* modal = dialog.activeDialog();
    const auto* list = modal != nullptr ? dynamic_cast<glacier::ListWidget*>(modal->findChild(id)) : nullptr;
    if (list == nullptr || list->count() != 2) {
      return false;
    }

    click(glacier::util::rectCenter(list->rowRect(1)));
    return true;
  };

  for (const auto* id : {"bgm", "bgs"}) {
    hit(id);
    draw();
    CHECK(choose("audioFiles") && childHit("ok"));
    CHECK(dialog.activeDialog() == nullptr && dialog.result().at(id).at("name") == std::format("Forest-{}", id));
  }

  hit("battleback");
  draw();
  CHECK(choose("imageFiles") && choose("overlayFiles") && childHit("ok"));
  CHECK(dialog.result().at("battleback1Name") == "Forest-battlebacks1" && dialog.result().at("battleback2Name") == "Forest-battlebacks2");
  hit("parallaxName");
  draw();
  CHECK(choose("imageFiles") && childHit("ok"));
  CHECK(dialog.result().at("parallaxName") == "Forest-parallaxes");

  hit("scrollType");
  draw();
  send({.type = KeyDown});
  send({.type = KeyEnter});
  CHECK(dialog.isOpen() && dialog.result()["scrollType"] == 1);
  hit("note");
  send({.type = TextInput, .text = "Line"});
  send({.type = KeyEnter});
  send({.type = TextInput, .text = "Two"});
  CHECK(dialog.result()["note"] == "Line\nTwo");
  draw();
  hit("add");
  draw();
  send({.type = KeyEnter});
  draw();
  CHECK(dialog.result()["encounterList"].size() == 1);
  CHECK(dialog.result()["encounterList"][0]["weight"] == 5);
  hit("edit");
  draw();
  CHECK(childHit("regions") && childHit("region0"));
  send({.type = KeyUp});
  CHECK(childHit("weight"));
  send({.type = KeySelectAll, .control = true});
  send({.type = TextInput, .text = "25"});
  send({.type = KeyEscape});
  CHECK(dialog.isOpen() && dialog.result()["encounterList"][0]["weight"] == 5);
  send({.type = KeyUp});
  send({.type = KeyEnter});
  CHECK(dialog.result()["encounterList"][0]["regionSet"] == Json::array({1}));
  CHECK(dialog.result()["encounterList"][0]["weight"] == 6);
  hit("ok");
  CHECK(!dialog.isOpen() && accepted == 1 && applied == 0);
  auto original = dialog.result();
  original["plugin"] = 123;
  original["events"].push_back({{"id", 1}});
  original["encounterList"][0]["custom"] = true;
  original["encounterList"][0]["regionSet"] = {2, 4, 6, 8};
  {
    project.data = "resident-data";
    project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
    const auto publish = [&](std::string_view file, const Json& rows) {
      project.documents->publish(rpgm::files::dataFile(project.data, file), std::make_shared<rpgm::JsonTransaction>(rows, rows.dump()));
    };
    const auto sets = Json::array({nullptr, nullptr, {{"id", 2}, {"name", "Field"}, {"tilesetNames", {"", "", "", "", "", "", "", "", ""}}, {"flags", Json::array()}}});
    auto troops = Json::array({nullptr, {{"id", 1}, {"name", "Bats"}}, {{"id", 2}, {"name", "Wolves"}}});
    publish(rpgm::files::TILESETS, sets);
    publish(rpgm::files::TROOPS, troops);
    ProjectFiles::TilesetDocument tiles;
    if (!tiles.load(sets)) {
      return 2;
    }

    tiles.setName(0, "Meadow");
    troops.at(1).at("name") = "Owls";
    auto village = original;
    village.at("tilesetId") = 2;
    village.at("encounterList").at(0).at("troopId") = 1;
    dialog.open(project, "Village", village, {.tilesets = &tiles, .troops = &troops});
    draw();
    const auto* const button = dynamic_cast<glacier::PushButton*>(form->widget("tilesetId"));
    const auto* const table = dynamic_cast<glacier::TableView*>(form->widget("encounterList"));
    if (button == nullptr || table == nullptr || button->text() != "0002 Meadow" || table->cellText(0, 0) != "0001 Owls") {
      return 3;
    }

    dialog.open(project, "Village", village);
    draw();
    if (button->text() != "0002 Field" || table->cellText(0, 0) != "0001 Bats") {
      return 4;
    }

    auto oversized = village;
    const Json largeId = std::numeric_limits<Json::number_unsigned_t>::max();
    oversized.update({{"encounterStep", largeId}});
    oversized.at("encounterList").front().at("regionSet") = {2, largeId, 6, 8};
    dialog.open(project, "Village", oversized);
    draw();
    const auto* steps = dynamic_cast<glacier::SpinBox*>(form->widget("encounterStep"));
    CHECK(steps && steps->value() == 30);
    CHECK(table->cellText(0, 2) == std::format("2, {}, 6, 8", largeId.dump()));
    CHECK(dialog.result().dump() == oversized.dump());

    auto custom = village;
    auto& customEntry = custom.at("encounterList").front();
    customEntry.at("weight") = largeId;
    customEntry.at("regionSet") = {0, 4, 6, 8};
    dialog.open(project, "Village", custom);
    draw();
    auto selection = table->rowRect(0);
    selection.width = table->columnWidth(0);
    click(glacier::util::rectCenter(selection));
    hit("edit");
    draw();
    CHECK(dialog.activeDialog() && !dialog.activeDialog()->title().ends_with(" *"));
    CHECK(childHit("troopId"));
    draw();
    send({.type = KeyEnd});
    send({.type = KeyEnter});
    CHECK(childHit("ok"));
    draw();
    customEntry.at("troopId") = 2;
    CHECK(dialog.result().dump() == custom.dump());
    CHECK(table->cellText(0, 1) == largeId.dump());
    hit("edit");
    draw();
    CHECK(childHit("weight"));
    send({.type = KeyUp});
    CHECK(childHit("ok"));
    customEntry.at("weight") = 6;
    CHECK(dialog.result().dump() == custom.dump());

    auto imported = village;
    auto& encounter = imported.at("encounterList").front();
    encounter.at("regionSet") = {0, 4, 6, 8};
    imported.at("tilesetId") = 1;
    dialog.open(project, "Forest", imported);
    draw();
    hit("tilesetId");
    draw();
    send({.type = KeyEnd});
    send({.type = KeyEnter});
    CHECK(dialog.result().at("tilesetId") == 2 && button->text() == "0002 Field");
    imported.at("tilesetId") = 2;
    auto row = table->rowRect(0);
    row.width = table->columnWidth(0);
    click(glacier::util::rectCenter(row));
    hit("edit");
    draw();
    CHECK(childHit("all") && childHit("cancel") && dialog.result() == imported);
    hit("edit");
    draw();
    CHECK(childHit("troopId"));
    draw();
    send({.type = KeyEnd});
    send({.type = KeyEnter});
    CHECK(childHit("weight"));
    send({.type = KeyUp});
    CHECK(childHit("ok"));
    encounter.at("troopId") = 2;
    encounter.at("weight") = 7;
    CHECK(dialog.result() == imported && table->cellText(0, 0) == "0002 Wolves" && table->cellText(0, 2) == "0, 4, 6, 8");
    hit("edit");
    draw();
    CHECK(childHit("all") && childHit("ok"));
    CHECK(dialog.result().at("encounterList").front().at("regionSet").empty());
    encounter.at("regionSet") = Json::array({0});
    dialog.open(project, "Forest", imported);
    draw();
    click(glacier::util::rectCenter(row));
    hit("edit");
    draw();
    CHECK(childHit("weight"));
    send({.type = KeyUp});
    CHECK(childHit("ok"));
    encounter.at("weight") = 8;
    CHECK(dialog.result() == imported);
    hit("remove");
    CHECK(dialog.result().at("encounterList").empty() && !form->widget("remove")->isEnabled());

    project.documents.reset();
    project.data.clear();
  }

  dialog.open(project, "Village", original);
  draw();
  CHECK(!form->widget("apply")->isEnabled() && form->widget("apply")->isVisible());
  auto* encounters = dynamic_cast<glacier::TableView*>(form->widget("encounterList"));
  CHECK(encounters && encounters->rowCount() == 1 && encounters->cellText(0, 2) == "2, 4, 6, 8");
  // The row center can be a resize handle. Target the troop column instead.
  auto troop = encounters->rowRect(0);
  troop.width = encounters->columnWidth(0);
  const auto point = glacier::util::rectCenter(troop);
  click(point, 2);
  draw();
  send({.type = KeyEnter});
  CHECK(dialog.isOpen() && dialog.result() == original);
  click(point);
  CHECK(encounters->isFocused() && encounters->selectedRow() == 0);
  send({.type = KeyDelete});
  CHECK(dialog.result()["encounterList"].empty());
  dialog.setValidator([] {
    return false;
  });

  hit("apply");
  hit("ok");
  CHECK(dialog.isOpen() && applied == 0 && accepted == 1 && form->widget("apply")->isEnabled());
  dialog.setValidator({});
  hit("apply");
  CHECK(dialog.isOpen() && applied == 1 && !form->widget("apply")->isEnabled());
  CHECK(dialog.result()["plugin"] == 123 && dialog.result()["events"] == original["events"]);
  hit("disableDashing");
  hit("cancel");
  CHECK(!dialog.isOpen() && accepted == 1 && applied == 1);
  dialog.open(project, "Village", original);
  draw();
  CHECK(dialog.result() == original);
  return 0;
}
