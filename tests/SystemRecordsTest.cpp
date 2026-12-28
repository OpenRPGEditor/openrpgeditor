#include "Editor/Database/SystemRecords.hpp"
#include "Database/Audio.hpp"
#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Database/ProjectFiles.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/StartMaps.hpp"
#include "Editor/Database/SystemController.hpp"
#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/ListWidget.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <cstddef>
#include <filesystem>
#include <format>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <png.h>
#include <vector>

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <source_location>
#include <string>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "System records check failed at line %u\n", location.line());
    std::exit(EXIT_FAILURE);
  }
}

struct Fixture {
  fs::path path;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void exercise(bool mz) {
  using enum glacier::render::InputEventType;
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-system-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  require(!ec && fs::create_directories(root / "data", ec));
  Fixture fixture{root};
  auto document = Json::parse(R"({
    "gameoverMe":{"name":"End","pitch":93,"custom":32},"battleBgm":{"name":"Battle1"},"gameTitle":"Sample","currencyUnit":"G","menuCommands":[true,false,true,false,true,false,42],"partyMembers":[1,2],"magicSkills":[2],"optDisplayTp":true,"optSideView":false,"optDrawTitle":true,
    "battleback1Name":"Sea","battleback2Name":"Sky","title1Name":"Clouds","title2Name":"Castle","titleBgm":{"name":"Theme","pitch":100,"extra":15},"sounds":[{"name":"Cursor","volume":90}],
    "elements":["","Fire","Ice"],"armorTypes":["","Shield"],"skillTypes":["","Magic"],"weaponTypes":["","Sword","Wand","Bow","Axe","Claw"],"equipTypes":["","Weapon"],
    "terms":{"basic":["Level","Lv"],"params":["Max HP","Max MP"],"commands":["Fight",null],"messages":{"a/b~c":"Value %1","actorDamage":"%1 took %2 damage!","victory":"%1 won!","bgmVolume":"Music","alwaysDash":"Run","custom":{"line":"Text"},"pluginFlag":false}},
    "attackMotions":[{"type":0,"weaponImageId":0},{"type":1,"weaponImageId":2,"extra":9},{"type":2,"weaponImageId":6},{"type":1,"weaponImageId":88}],
    "windowTone":[-3,15,5,47,91],
    "startMapId":7,"startX":2,"startY":4,
    "boat":{"characterName":"Vehicle","characterIndex":0,"startMapId":7,"startX":2,"startY":1,"bgm":{"name":"Theme"},"extra":42},
    "ship":{"startMapId":0,"startX":0,"startY":0,"characterName":"Vehicle","characterIndex":5},
    "airship":{"startMapId":99,"startX":0,"startY":0,"characterName":"!$Solo","characterIndex":3},
    "extension":{"keep":23}
  })",
                              nullptr, false);
  constexpr std::array commonFlags{"optDisplayTp", "optDrawTitle", "optExtraExp", "optFloorDeath", "optFollowers", "optSideView", "optSlipDeath", "optTransparent"};
  constexpr std::array extraFlags{"optAutosave", "optKeyItemsNumber", "optSplashScreen", "optMessageSkip"};
  for (const auto* key : commonFlags) {
    document.emplace(key, false);
  }

  if (mz) {
    for (const auto* key : extraFlags) {
      document.emplace(key, true);
    }

    document.emplace("battleSystem", 0);
    document["advanced"] = {{"fontSize", 26}};
    document.at("terms").at("messages").emplace("touchUI", "Touch");
    document["itemCategories"] = {true, true, true, true};
  }

  const auto folder = root / "img/characters";
  require(fs::create_directories(folder, ec));
  for (const auto* name : {"Vehicle.png", "!$Solo.png"}) {
    png_image sheet{};
    sheet.version = PNG_IMAGE_VERSION;
    sheet.width = 96;
    sheet.height = 64;
    sheet.format = PNG_FORMAT_RGBA;
    const std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(sheet), 255);
    require(png_image_write_to_file(&sheet, (folder / name).string().c_str(), 0, pixels.data(), 0, nullptr) != 0);
    png_image_free(&sheet);
  }

  const auto system = root / "img/system";
  require(fs::create_directories(system, ec));
  png_image skin{};
  skin.version = PNG_IMAGE_VERSION;
  skin.width = 192;
  skin.height = 192;
  skin.format = PNG_FORMAT_RGBA;
  std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(skin));
  for (std::size_t row = 0; row < 96; ++row) {
    for (std::size_t col = 0; col < 192; ++col) {
      const auto offset = ((row * 192) + col) * 4;
      pixels.at(offset) = col < 96 ? 100 : 210;
      pixels.at(offset + 3) = 255;
    }
  }

  require(png_image_write_to_file(&skin, (system / "Window.png").string().c_str(), 0, pixels.data(), 0, nullptr) != 0);
  png_image_free(&skin);
  ResourceManager::instance()->setBasepath(root.string());
  const auto file = root / "data/System.json";
  std::ofstream(file) << document;
  editor::DatabasePages pages;
  pages.setDirectory(root / "data");
  editor::DatabasePages::Names actors{{1, "Harold"}, {2, "Therese"}, {5, "Marsha"}, {8, "Lucius"}};
  editor::SystemRecords editor(pages, [&actors] {
    return actors;
  });
  const glacier::Rect area{15, 24, 960, 625};
  editor.setGeometry(area);
  const auto open = [&](int page) {
    require(pages.select(page));
    editor.refresh();
  };

  const auto find = [&]<class T>(std::string_view name) {
    auto* widget = dynamic_cast<T*>(editor.findChild(name));
    require(widget != nullptr);
    return widget;
  };

  const auto click = [&](glacier::Rect rect, int clicks = 1) {
    const auto p = glacier::util::rectCenter(rect);
    require(area.contains(p));
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      editor.handle({.type = type, .x = p.x, .y = p.y, .button = 1, .clicks = clicks}, area);
    }
  };

  const auto selectRow = [&](glacier::TableView& table, int row) {
    // The midpoint of two equal columns is the full-height resize handle.
    auto cell = table.rowRect(row);
    cell.width = table.columnWidth(0);
    click(cell);
    require(table.selectedRow() == row);
  };

  const auto type = [&](std::string_view name, std::string text) {
    click(find.operator()<glacier::LineEdit>(name)->geometry());
    require(editor.handle({.type = TextInput, .text = std::move(text)}, area));
  };

  const editor::StartMaps maps{
      .names =
          [] {
            return editor::DatabasePages::Names{{7, "Forest"}, {42, "Port"}};
          },
      .dimensions =
          [](int id) {
            return id == 7 || id == 42 ? editor::StartMaps::Size{.width = 10, .height = 6} : editor::StartMaps::Size{};
          },
  };

  editor.setStartMaps(maps, false);
  open(editor::SystemController::SYSTEM);
  const auto* sections = find.operator()<glacier::TabWidget>("sections");
  click(sections->tabRect(1));
  auto* motions = find.operator()<glacier::TableView>("attackMotions");
  const auto* typeButton = find.operator()<editor::EllipsisButton>("motionType");
  const auto* imageButton = find.operator()<editor::EllipsisButton>("motionImage");
  selectRow(*motions, 5);
  for (const auto* button : {typeButton, imageButton}) {
    click(button->geometry());
    require(editor.handleDialog({.type = KeyEnter}) && editor.activeDialog() == nullptr);
    require(pages.document() == document && !pages.isModified());
  }

  click(sections->tabRect(0));

  const auto checkFlag = [&](const char* key, const Json& source) {
    const auto* box = find.operator()<glacier::CheckBox>(key);
    require(box->isVisible() == source.contains(key));
    if (!box->isVisible()) {
      return;
    }

    const bool original = source.at(key).get<bool>();
    const auto bounds = box->geometry();
    const auto center = glacier::util::rectCenter(bounds);
    require(area.contains(center) && box->isChecked() == original);
    auto viewport = area;
    viewport.height = center.y - area.y + 2;
    require(editor.handle({.type = MouseDown, .x = center.x, .y = center.y, .button = 1, .leftButtonHeld = true}, viewport));
    require(box->isPressed() && pages.document() == source);
    require(editor.handle({.type = MouseUp, .x = center.x, .y = bounds.bottom() - 2, .button = 1}, viewport));
    require(!box->isPressed() && box->isChecked() == original && pages.document() == source && !pages.isModified());

    auto expected = source;
    expected.at(key) = !original;
    click(bounds);
    require(pages.document() == expected && box->isChecked() != original && pages.isModified());
    require(pages.undo() && pages.document() == source);
    editor.refresh();
    require(box->isChecked() == original);
    require(pages.undo(true) && pages.document() == expected);
    editor.refresh();
    require(box->isChecked() != original && pages.undo());
    editor.refresh();
    require(pages.document() == source && !pages.isModified());
    require(editor.handle({.type = KeySpace}, area) && pages.document() == expected);
    require(pages.undo() && pages.document() == source);
    editor.refresh();
  };

  for (const auto* key : commonFlags) {
    checkFlag(key, document);
  }

  for (const auto* key : extraFlags) {
    checkFlag(key, document);
  }

  const auto* player = find.operator()<editor::EllipsisButton>("playerStart");
  require(player->text() == "Forest (2, 4)");
  for (const auto* id : {"playerStart", "boatStart", "shipStart", "airshipStart"}) {
    const auto* button = find.operator()<editor::EllipsisButton>(id);
    require(button->isEnabled() && button->geometry().height > 0);
    click(button->geometry());
    require(editor.activeStart() != nullptr && editor.handleDialog({.type = KeyEscape}));
    require(editor.activeDialog() == nullptr && !pages.isModified());
  }

  click(player->geometry());
  auto* start = editor.activeStart();
  require(start != nullptr && start->selectedId() == 7);
  require(start->handle({.type = KeyDown}) && start->selectedId() == 42);
  auto* xField = dynamic_cast<glacier::LineEdit*>(start->findChild("positionX"));
  auto* yField = dynamic_cast<glacier::LineEdit*>(start->findChild("positionY"));
  require(xField != nullptr && yField != nullptr);
  xField->setText("bad");
  require(start->handle({.type = KeyEnter}) && xField->isFocused());
  for (const auto key : {KeyHome, KeyEnd, KeyDown, KeyUp}) {
    require(start->handle({.type = key}) && start->selectedId() == 42);
  }

  require(start->handle({.type = KeyEscape}));
  click(player->geometry());
  require(editor.activeStart() == start && !xField->isFocused());
  require(start->handle({.type = TextInput, .text = "Port"}) && start->selectedId() == 42 && xField->text() == "2");
  for (const auto* invalid : {"-1", "3x", "999999999999999999", "10"}) {
    xField->setText(invalid);
    require(start->handle({.type = KeyEnter}) && start->isOpen() && !pages.isModified());
  }

  require(start->handle({.type = KeySelectAll}));
  require(start->handle({.type = TextInput, .text = "9"}) && xField->text() == "9");
  yField->setText("6");
  require(start->handle({.type = KeyEnter}) && start->isOpen() && !pages.isModified());
  yField->setText("5");
  require(start->handle({.type = KeyEnter}) && !start->isOpen());
  auto moved = document;
  moved.at("startMapId") = 42;
  moved.at("startX") = 9;
  moved.at("startY") = 5;
  require(pages.document() == moved && player->text() == "Port (9, 5)");
  require(pages.undo() && pages.document() == document);
  editor.refresh();
  click(find.operator()<editor::EllipsisButton>("boatStart")->geometry());
  require(editor.handleDialog({.type = KeyHome}) && editor.activeStart()->selectedId() == 0);
  require(!xField->isEnabled() && !yField->isEnabled() && editor.handleDialog({.type = KeyEnter}));
  moved = document;
  for (const auto* key : {"startMapId", "startX", "startY"}) {
    moved.at("boat").at(key) = 0;
  }

  require(pages.document() == moved && pages.undo());
  editor.refresh();

  require(!pages.isModified());
  const auto* boat = find.operator()<editor::CheckerboardButton>("boatImage");
  const auto* ship = find.operator()<editor::CheckerboardButton>("shipImage");
  const auto* airship = find.operator()<editor::CheckerboardButton>("airshipImage");
  require(!boat->image().isNull() && boat->image().filter() == glacier::render::TextureFilter::Nearest);
  require(editor.findChild("vehicles") == nullptr);
  const auto* members = find.operator()<glacier::TableView>("partyMembers");
  require(boat->source().x == 1.F / 12 && ship->source().y == .5F && airship->source().width == 1.F / 3);

  const auto* color = find.operator()<editor::CheckerboardButton>("windowColor");
  require(color->isEnabled() && !color->image().isNull());
  for (const auto width : {800.F, 1120.F, 1800.F, 800.F, area.width}) {
    editor.setGeometry({.x = area.x, .y = area.y, .width = width, .height = area.height});
    const auto side = find.operator()<glacier::CheckBox>("optSideView")->geometry();
    const auto display = find.operator()<glacier::CheckBox>("optDisplayTp")->geometry();
    if (width == 1800.F) {
      const auto* next = find.operator()<glacier::CheckBox>("optTransparent");
      if (next->isVisible()) {
        require(next->geometry().y == side.y && next->geometry().x >= side.right());
      }
    } else if (width == 800.F) {
      require(display.y >= side.bottom() && side.x == display.x);
    }

    for (const auto* id : {"music", "sounds"}) {
      const auto* table = find.operator()<glacier::TableView>(id);
      require(table->columnWidth(1) >= glacier::measureDefaultText("Filename").width + 10.F);
    }

    const auto frame = color->geometry();
    require(frame.width == 104.F && frame.height == frame.width);
    require(airship->geometry().right() <= frame.x && frame.bottom() <= members->geometry().y);

    for (const auto* preview : {boat, ship, airship}) {
      const auto* label = find.operator()<glacier::Label>(std::format("{}Label", preview->objectName()));
      require(label->buddyId() == preview->objectId());
      require(label->geometry().width >= label->sizeHint().width);
      require(label->geometry().bottom() <= preview->geometry().y);
      const auto bounds = preview->geometry();
      require(bounds.width > 40.F && bounds.height == bounds.width && bounds.width == boat->geometry().width);
      require(bounds.x >= label->geometry().x && bounds.right() <= label->geometry().right());
    }
  }

  const auto original = color->image();
  require(original.width() == 96 && original.height() == 96);
  const auto red = [](const glacier::Image& image, std::size_t col, std::size_t row) {
    return image.rgba8().subspan(((row * image.width()) + col) * 4).front();
  };

  require(red(original, 0, 0) == 210 && red(original, 48, 23) == 210 && red(original, 95, 95) == 210);
  require(red(original, 48, 24) == 97 && red(original, 48, 48) == 97);
  editor.refresh();
  require(color->image() == original);
  int requests = 0;
  auto expectedTone = std::array{-3, 15, 5};
  editor.toneRequested.connect([&requests, &expectedTone](std::array<int, 3> rgb) {
    require(rgb == expectedTone);
    ++requests;
  });

  selectRow(*find.operator()<glacier::TableView>("music"), 0);
  find.operator()<glacier::SpinBox>("pitch")->setValue(117);
  click(color->geometry());
  auto retuned = document;
  retuned.at("titleBgm").at("pitch") = 117;
  require(requests == 1 && pages.document() == retuned && !editor.hasPendingProperty());
  require(editor.setWindowTone({255, -255, 12}));
  auto recolored = retuned;
  recolored.at("windowTone") = {255, -255, 12, 47, 91};
  require(pages.document() == recolored && color->image() != original);
  require(red(color->image(), 48, 48) == 255 && red(color->image(), 48, 0) == 210);
  require(pages.undo() && pages.document() == retuned);
  require(pages.undo() && pages.document() == document && !pages.isModified());
  editor.refresh();

  selectRow(*find.operator()<glacier::TableView>("partyMembers"), 0);
  for (const auto* button : {boat, ship, airship}) {
    click(button->geometry());
    auto* picker = editor.activeImage();
    require(picker != nullptr && picker->selectedImage() == (button == airship ? "!$Solo" : "Vehicle"));
    require(picker->handle({.type = KeyEscape}) && editor.activeImage() == nullptr && !pages.isModified());
  }

  click(airship->geometry());
  require(editor.activeImage() != nullptr && editor.activeImage()->handle({.type = KeyEnter}));
  require(editor.activeImage() == nullptr && pages.document() == document && !pages.isModified());

  click(boat->geometry());
  auto* picker = editor.activeImage();
  require(picker != nullptr);
  auto* sheet = dynamic_cast<editor::CheckerboardButton*>(picker->findChild("imageSheet"));
  require(sheet != nullptr);
  sheet->setFocused(true);
  require(picker->handle({.type = KeyRight}) && picker->handle({.type = KeyRight}) && picker->handle({.type = KeyEnter}));
  auto changed = document;
  changed.at("boat").at("characterIndex") = 1;
  require(editor.activeImage() == nullptr && pages.document() == changed);
  require(pages.undo() && pages.document() == document && !pages.isModified());
  editor.refresh();

  editor::SystemController controller(pages);
  controller.refresh();
  require(controller.find(Json::json_pointer("/windowTone/0")) == &pages.document().at("windowTone").front());
  for (const auto* path : {"/windowTone/", "/windowTone/01", "/windowTone/99999999999999999999999"}) {
    require(controller.find(Json::json_pointer(path)) == nullptr);
  }

  require(controller.requestStart(0).has_value() && pages.set("/startX", 3));
  require(!controller.acceptStart({.mapId = 42}, maps).empty() && pages.document().at("startX") == 3);
  require(pages.undo());
  controller.refresh();
  require(controller.requestStart(2).has_value() && !controller.acceptStart({.mapId = 99}, maps).empty());
  require(!pages.isModified());
  require(controller.requestTone().has_value() && !controller.acceptTone({-256, 0, 1}));
  require(!controller.acceptTone({0, 0, 0}));
  require(controller.requestTone().has_value() && pages.set("/windowTone/0", 5));
  require(!controller.acceptTone({0, 0, 0}) && pages.document().at("windowTone").at(0) == 5);
  const auto overflow = std::numeric_limits<Json::number_unsigned_t>::max();
  require(pages.undo() && pages.set("/windowTone/0", overflow));
  controller.refresh();
  editor.refresh();
  require(!controller.requestTone() && !color->isEnabled() && color->image().isNull());
  require(pages.document().at("windowTone").front() == overflow);
  require(pages.undo() && pages.set("/windowTone", Json::array({2, 3})));
  editor.refresh();
  require(!color->isEnabled() && color->image().isNull());
  require(pages.undo() && pages.document() == document);
  editor.refresh();
  controller.refresh();
  require(controller.requestVehicle(1).has_value() && !controller.acceptVehicle("../escape", 2));
  require(!controller.acceptVehicle("Vehicle", 2));
  require(controller.requestVehicle(1).has_value() && !controller.acceptVehicle("Vehicle", 8));
  require(controller.requestVehicle(1).has_value() && pages.set("/ship/characterIndex", 4));
  require(!controller.acceptVehicle("Vehicle", 3) && pages.document().at("ship").at("characterIndex") == 4);
  require(pages.undo() && !pages.isModified());
  controller.refresh();
  require(controller.requestVehicle(0).has_value() && controller.acceptVehicle("!$Solo", 6));
  require(pages.document().at("boat").at("characterIndex") == 0 && pages.document().at("boat").at("characterName") == "!$Solo");
  require(pages.undo() && pages.document() == document);
  editor.refresh();
  const auto* modes = find.operator()<glacier::Widget>("battleModes");
  require(modes->isVisible() == mz);
  if (mz) {
    editor.setGeometry({.x = 15, .y = 24, .width = 800, .height = 625});
    for (const auto* id : {"screens", "music", "sounds"}) {
      const auto* table = find.operator()<glacier::TableView>(id);
      const auto row = table->rowRect(1);
      require(row.y + row.height <= table->geometry().y + table->geometry().height);
    }

    for (const auto* id : {"turnBased", "activeTpb", "waitTpb"}) {
      const auto* mode = find.operator()<glacier::RadioButton>(id);
      require(mode->geometry().width >= mode->sizeHint().width);
    }

    editor.setGeometry(area);
    const auto* turn = find.operator()<glacier::RadioButton>("turnBased");
    const auto* active = find.operator()<glacier::RadioButton>("activeTpb");
    const auto* wait = find.operator()<glacier::RadioButton>("waitTpb");
    require(turn->isChecked() && !active->isChecked() && !wait->isChecked());
    click(active->geometry());
    require(pages.document().at("battleSystem") == 1 && active->isChecked() && !turn->isChecked());
    click(wait->geometry());
    require(pages.document().at("battleSystem") == 2 && wait->isChecked() && !active->isChecked());
    click(turn->geometry());
    require(pages.document() == document && turn->isChecked() && !wait->isChecked());
    require(pages.undo());
    editor.refresh();
    require(wait->isChecked() && pages.undo() && pages.undo() && pages.document() == document);
    require(pages.set("/battleSystem", 7));
    editor.refresh();
    require(!modes->isVisible() && pages.document().at("battleSystem") == 7);
    require(pages.undo());
    editor.refresh();
    require(modes->isVisible() && turn->isChecked());
  }

  type("gameTitle", "!");
  require(pages.document()["gameTitle"] == "Sample!");
  click(find.operator()<glacier::CheckBox>("optDisplayTp")->geometry());
  require(pages.document()["optDisplayTp"] == false);
  require(find.operator()<glacier::CheckBox>("optAutosave")->isVisible() == mz);
  if (mz) {
    click(find.operator()<glacier::CheckBox>("optAutosave")->geometry());
    require(pages.document()["optAutosave"] == false);
  }

  auto* party = find.operator()<glacier::TableView>("partyMembers");
  const auto* add = find.operator()<glacier::PushButton>("add");
  require(party->columnCount() == 1 && party->cellText(0, 0) == "Harold" && party->cellText(1, 0) == "Therese");
  require(find.operator()<glacier::LineEdit>("value")->isReadOnly());
  click(add->geometry());
  require(editor.activeDialog() != nullptr && editor.activeStart() == nullptr && editor.handleDialog({.type = KeyEscape}));
  require(pages.document().at("partyMembers") == document.at("partyMembers"));
  click(party->rowRect(2), 2);
  require(editor.activeDialog() != nullptr && editor.handleDialog({.type = KeyDown}) && editor.handleDialog({.type = KeyEnter}));
  require(pages.document().at("partyMembers") == Json::array({1, 2, 8}));
  require(party->selectedRow() == 2 && party->cellText(2, 0) == "Lucius");
  click(add->geometry());
  actors.erase(5);
  require(editor.handleDialog({.type = KeyEnter}) && pages.document().at("partyMembers") == Json::array({1, 2, 8}));
  require(!add->isEnabled() && !party->isDummyRow(3));
  actors.emplace(5, "Marsha");
  editor.refresh();
  click(find.operator()<glacier::PushButton>("remove")->geometry());
  require(pages.document().at("partyMembers") == document.at("partyMembers"));

  editor.filter("Therese", true);
  require(party->rowCount() == 1);
  click(party->rowRect(0), 2);
  require(editor.handleDialog({.type = KeyDown}) && editor.handleDialog({.type = KeyEnter}));
  require(pages.document().at("partyMembers") == Json::array({1, 5}));
  editor.filter("", false);
  selectRow(*party, 1);
  require(editor.handle({.type = KeyEnter}, area) && editor.handleDialog({.type = KeyEscape}));
  require(editor.handle({.type = KeyDelete}, area) && pages.document().at("partyMembers") == Json::array({1}));
  require(pages.undo() && pages.undo() && pages.document().at("partyMembers") == document.at("partyMembers"));
  editor.refresh();
  selectRow(*party, 0);
  click(find.operator()<glacier::PushButton>("apply")->geometry());
  require(pages.set("/partyMembers/0", 42) && editor.handleDialog({.type = KeyEnter}));
  require(party->cellText(0, 0) == "Missing ID 42" && pages.document().at("partyMembers") == Json::array({42, 2}));
  require(pages.undo());
  editor.refresh();

  bool picked = false;
  editor.imagePairRequested.connect([&](std::string left, std::string right, std::string first, std::string second) {
    picked = left == "titles1" && right == "titles2" && first == "Clouds" && second == "Castle";
  });

  click(find.operator()<glacier::PushButton>("titleImages")->geometry());
  require(picked);
  require(pages.set("/title2Name", "Revised"));
  editor.setImagePair("Stale", "Overlay");
  require(pages.document().at("title1Name") == "Clouds" && pages.document().at("title2Name") == "Revised");
  require(pages.undo());
  editor.refresh();
  click(find.operator()<glacier::PushButton>("titleImages")->geometry());
  editor.setImagePair("Sun", "Ocean");
  editor.setImagePair("Repeated", "Callback");
  require(pages.document()["title1Name"] == "Sun" && pages.document()["title2Name"] == "Ocean");
  require(pages.undo() && pages.document()["title1Name"] == "Clouds" && pages.document()["title2Name"] == "Castle");
  editor.refresh();
  selectRow(*find.operator()<glacier::TableView>("music"), 0);
  find.operator()<glacier::SpinBox>("pitch")->setValue(117);
  click(find.operator()<glacier::PushButton>("battleImages")->geometry());
  editor.setImagePair("Forest", "Mist");
  require(pages.document().at("battleback1Name") == "Forest" && pages.document().at("battleback2Name") == "Mist");
  require(pages.document().at("titleBgm").at("pitch") == 117);
  require(pages.undo() && pages.document().at("titleBgm").at("pitch") == 117);
  require(pages.undo());
  editor.refresh();
  auto* music = find.operator()<glacier::TableView>("music");
  require(music->rowCount() == 4);
  require(music->cellText(0, 0) == "Title" && music->cellText(1, 0) == "Battle");
  require(music->cellText(2, 0) == "Game Over" && music->cellText(3, 0) == "Boat");
  require(music->cellText(2, 1) == "End" && music->cellText(3, 1) == "Theme");
  const auto beforeCues = pages.document();
  editor.filter("game over", true);
  require(music->rowCount() == 1 && music->cellText(0, 1) == "End");
  selectRow(*music, 0);
  require(editor.handle({.type = KeyEnter}, area));
  auto* effect = dynamic_cast<editor::AudioPicker*>(editor.activeDialog());
  require(effect != nullptr && effect->audio().at("name") == "End");
  auto* effectPitch = dynamic_cast<glacier::SpinBox*>(effect->findChild("pitch"));
  require(effectPitch != nullptr && effectPitch->value() == 93);
  effectPitch->setValue(119);
  effect->accept();
  auto updatedCues = beforeCues;
  updatedCues.at("gameoverMe").at("pitch") = 119;
  require(pages.document() == updatedCues);
  effectPitch->setValue(120);
  effect->accept();
  require(pages.document() == updatedCues);
  require(pages.undo() && pages.document() == beforeCues);
  editor.filter("battle1", false);
  require(music->rowCount() == 1 && music->cellText(0, 0) == "Battle");
  editor.filter("", false);
  selectRow(*music, 0);
  auto* pitch = find.operator()<glacier::SpinBox>("pitch");
  require(pitch->isEnabled() && pitch->value() == 100);
  auto cueCell = music->rowRect(0);
  cueCell.width = music->columnWidth(0);
  require(!editor.hasPendingProperty() && editor.commitProperty());
  pitch->setValue(117);
  selectRow(*music, 1);
  require(pages.document().at("titleBgm").at("pitch") == 117 && !editor.hasPendingProperty());
  require(pages.undo() && pages.document() == beforeCues);
  editor.refresh();
  selectRow(*music, 0);
  pitch->setValue(108);
  require(editor.hasPendingProperty());
  click(cueCell, 2);
  auto* audioPicker = dynamic_cast<editor::AudioPicker*>(editor.activeDialog());
  require(audioPicker != nullptr && audioPicker->audio().at("pitch") == 108);
  require(editor.handleDialog({.type = KeyEscape}, area) && editor.activeDialog() == nullptr);
  audioPicker->accept();
  require(pages.document().at("titleBgm") == document.at("titleBgm") && pitch->value() == 108);
  require(editor.handle({.type = KeyEnter}, area) && editor.activeDialog() == audioPicker);
  auto* mixerPitch = dynamic_cast<glacier::SpinBox*>(audioPicker->findChild("pitch"));
  require(mixerPitch != nullptr);
  mixerPitch->setValue(118);
  audioPicker->accept();
  auto expectedCue = document.at("titleBgm");
  expectedCue.at("pitch") = 118;
  require(pages.document().at("titleBgm") == expectedCue);
  require(pages.undo() && pages.document().at("titleBgm") == document.at("titleBgm"));
  editor.refresh();
  auto* sounds = find.operator()<glacier::TableView>("sounds");
  selectRow(*sounds, 0);
  require(editor.handle({.type = KeyEnter}, area) && editor.activeDialog() == audioPicker);
  require(audioPicker->audio().at("name") == "Cursor");
  mixerPitch->setValue(127);
  require(pages.set("/sounds/0/volume", 80));
  audioPicker->accept();
  require(!pages.document().at("sounds").at(0).contains("pitch") && pages.document().at("sounds").at(0).at("volume") == 80);
  require(pages.undo());
  editor.refresh();
  selectRow(*music, 0);
  require(editor.handle({.type = KeyEnter}, area) && editor.activeDialog() == audioPicker);
  mixerPitch->setValue(119);
  require(pages.set("/titleBgm/pitch", 91));
  editor.refresh();
  require(editor.activeDialog() == nullptr);
  audioPicker->accept();
  require(pages.document().at("titleBgm").at("pitch") == 91);
  require(pages.undo() && pages.document().at("titleBgm") == document.at("titleBgm"));
  editor.refresh();
  selectRow(*music, 0);
  require(pages.set("/titleBgm/pitch", 95));
  pitch->setValue(117);
  click(find.operator()<glacier::PushButton>("apply")->geometry());
  require(pages.document().at("titleBgm").at("pitch") == 95 && pages.undo());
  editor.refresh();
  selectRow(*music, 0);
  find.operator()<glacier::LineEdit>("value")->setText("Renamed");
  require(editor.hasPendingProperty() && editor.commitProperty());
  require(!editor.hasPendingProperty() && pages.document().at("titleBgm").at("name") == "Renamed");
  require(pages.undo() && pages.document().at("titleBgm") == document.at("titleBgm"));
  editor.refresh();
  selectRow(*music, 0);
  pitch->setValue(112);
  find.operator()<glacier::LineEdit>("value")->setText("Theme 2");
  click(find.operator()<glacier::PushButton>("apply")->geometry());
  require(pages.document()["titleBgm"]["pitch"] == 112 && pages.document()["titleBgm"]["name"] == "Theme 2");
  require(pages.undo() && pages.document()["titleBgm"] == document["titleBgm"]);
  editor.refresh();
  click(find.operator()<glacier::TabWidget>("sections")->tabRect(1));
  require(find.operator()<glacier::Widget>("categories")->isVisible() == mz);
  const auto checkGroup = [&](const std::string& key, int count, int columns) {
    const auto before = pages.document();
    const auto& flags = before.at(key);
    for (int index = 0; index < count; ++index) {
      const auto* box = find.operator()<glacier::CheckBox>(std::format("{}/{}", key, index));
      const auto* column = find.operator()<glacier::CheckBox>(std::format("{}/{}", key, index % columns));
      const auto* row = find.operator()<glacier::CheckBox>(std::format("{}/{}", key, index - (index % columns)));
      const auto bounds = box->geometry();
      const auto slot = static_cast<std::size_t>(index);
      require(box->isVisible() && box->isChecked() == flags.at(slot).get<bool>());
      require(bounds.width > 0 && bounds.height > 0 && bounds.x == column->geometry().x && bounds.y == row->geometry().y);
      click(bounds);
      auto expectedFlags = flags;
      expectedFlags.at(slot) = !flags.at(slot).get<bool>();
      require(pages.document().at(key) == expectedFlags && box->isChecked() == expectedFlags.at(slot).get<bool>());
      require(pages.undo() && pages.document() == before);
      editor.refresh();
    }
  };

  checkGroup("menuCommands", 6, mz ? 2 : 3);
  if (mz) {
    checkGroup("itemCategories", 4, 2);
    const auto* skill = find.operator()<glacier::CheckBox>("menuCommands/1");
    const auto* weapon = find.operator()<glacier::CheckBox>("itemCategories/1");
    require(skill->geometry().x == weapon->geometry().x);
    editor.setGeometry({.x = area.x, .y = area.y, .width = 800, .height = area.height});
    require(skill->geometry().x == weapon->geometry().x);
    require(weapon->geometry().right() <= find.operator()<glacier::Widget>("categories")->geometry().right());
    editor.setGeometry(area);
  }

  require(pages.set("/menuCommands", Json::array()));
  editor.refresh();
  require(!find.operator()<glacier::Widget>("menus")->isVisible());
  require(pages.undo());
  editor.refresh();
  require(find.operator()<glacier::Widget>("menus")->isVisible());
  click(find.operator()<glacier::PushButton>("add")->geometry());
  require(editor.handleDialog({.type = KeyEnter}));
  auto* skills = find.operator()<glacier::TableView>("magicSkills");
  require(skills->cellText(0, 0) == "Missing ID 2" && skills->cellText(1, 0) == "Magic");
  require(!add->isEnabled() && !skills->isDummyRow(2));
  require(pages.document().at("magicSkills") == Json::array({2, 1}));
  selectRow(*skills, 0);
  require(!find.operator()<glacier::PushButton>("apply")->isEnabled());
  require(editor.handle({.type = KeyEnter}, area) && editor.activeDialog() == nullptr);
  selectRow(*skills, 1);
  require(find.operator()<glacier::PushButton>("apply")->isEnabled());
  click(find.operator()<glacier::PushButton>("remove")->geometry());
  require(pages.document().at("magicSkills") == document.at("magicSkills"));
  require(pages.set("/magicSkills", Json::array({1, 1})));
  editor.refresh();
  selectRow(*skills, 1);
  require(!find.operator()<glacier::PushButton>("apply")->isEnabled());
  require(editor.handle({.type = KeyDelete}, area) && pages.document().at("magicSkills") == Json::array({1}));
  require(pages.undo() && pages.undo() && pages.document().at("magicSkills") == document.at("magicSkills"));
  editor.refresh();
  require(motions->rowCount() == 6 && motions->columnCount() == 3);
  require(motions->cellText(0, 0) == "Bare Hands" && motions->cellText(1, 1) == "Swing");
  require(motions->cellText(2, 2) == (mz ? "Staff" : "Cane"));
  require(motions->cellText(3, 2) == "ID 88");
  const auto beforeMotion = pages.document();
  selectRow(*motions, 1);
  require(typeButton->text() == "Swing" && imageButton->text() == "Sword");
  require(editor.handle({.type = KeyEnter}, area) && editor.activeDialog() != nullptr);
  require(editor.handleDialog({.type = KeyDown}) && editor.handleDialog({.type = KeyEnter}));
  auto afterMotion = beforeMotion;
  afterMotion.at("attackMotions").at(1).at("type") = 2;
  require(pages.document() == afterMotion && typeButton->text() == "Missile");
  require(pages.undo() && pages.document() == beforeMotion);
  editor.refresh();
  click(typeButton->geometry());
  require(editor.handleDialog({.type = KeyEscape}) && pages.document() == beforeMotion);
  click(imageButton->geometry());
  require(editor.handleDialog({.type = KeyDown}) && editor.handleDialog({.type = KeyEnter}));
  afterMotion = beforeMotion;
  afterMotion.at("attackMotions").at(1).at("weaponImageId") = 3;
  require(pages.document() == afterMotion && imageButton->text() == "Flail");
  require(pages.undo());
  editor.filter("Wand", true);
  require(motions->rowCount() == 1);
  const auto cell = motions->rowRect(0);
  const auto point = glacier::util::rectCenter(cell);
  const auto imageX = cell.right() - 18;
  require(editor.handle({.type = MouseDown, .x = imageX, .y = point.y, .button = 1, .clicks = 2}, area));
  require(editor.handleDialog({.type = KeyDown}) && editor.handleDialog({.type = KeyEnter}));
  afterMotion = beforeMotion;
  afterMotion.at("attackMotions").at(2).at("weaponImageId") = 7;
  require(pages.document() == afterMotion && imageButton->text() == "Bow");
  require(pages.undo());
  editor.filter("", false);
  selectRow(*motions, 5);
  click(typeButton->geometry());
  require(editor.handleDialog({.type = KeyEscape}) && pages.document() == beforeMotion);
  click(typeButton->geometry());
  require(editor.handleDialog({.type = KeyDown}) && editor.handleDialog({.type = KeyEnter}));
  afterMotion = beforeMotion;
  afterMotion.at("attackMotions").push_back({{"type", 0}, {"weaponImageId", 0}});
  afterMotion.at("attackMotions").push_back({{"type", 1}, {"weaponImageId", 0}});
  require(pages.document() == afterMotion && pages.undo() && pages.document() == beforeMotion);
  controller.refresh();
  using Field = editor::SystemController::MotionField;
  require(controller.requestMotion(1, Field::Image) == 2 && !controller.acceptMotion(999));
  require(!controller.requestMotion(6, Field::Type));
  require(controller.requestMotion(3, Field::Image) == 88 && controller.acceptMotion(88));
  require(pages.document() == beforeMotion);
  require(pages.set("/attackMotions/1", Json{{"type", 1}, {"extra", 9}}));
  controller.refresh();
  const auto sparse = pages.document();
  const auto image = controller.requestMotion(1, Field::Image);
  require(image && controller.acceptMotion(*image) && pages.document() == sparse);
  require(controller.requestMotion(1, Field::Image) == 0 && controller.acceptMotion(2));
  require(pages.document().at("attackMotions").at(1).at("extra") == 9);
  require(pages.undo() && pages.undo() && pages.document() == beforeMotion);
  controller.refresh();
  require(controller.requestMotion(1, Field::Type) == 1 && pages.set("/attackMotions/1/type", 2));
  require(!controller.acceptMotion(0) && pages.document().at("attackMotions").at(1).at("type") == 2);
  require(pages.undo() && pages.document() == beforeMotion);
  editor.refresh();

  controller.refresh();
  require(find.operator()<glacier::Widget>("sizes")->isVisible() == mz);
  require(!controller.setAssetSize("tileSize", 17) && !controller.setAssetSize("versionId", 32));
  if (!mz) {
    require(!controller.setAssetSize("tileSize", 32));
  }

  auto* settings = find.operator()<glacier::TableView>("editor");
  if (!mz) {
    require(settings->rowCount() == 0);
    require(controller.settingValue(Json::json_pointer("/editor/messageWidth1")) == nullptr);
  }

  if (mz) {
    const auto beforeSizes = pages.document();
    const auto radio = [&](std::string_view key, int size) {
      return find.operator()<glacier::RadioButton>(std::format("{}{}", key, size));
    };

    for (const auto& group : editor::SystemController::SIZES) {
      const auto first = group.choices.front();
      require(radio(group.key, first)->isChecked());
      click(radio(group.key, first)->geometry());
      require(pages.document() == beforeSizes);
      for (const int size : group.choices.subspan(1)) {
        click(radio(group.key, size)->geometry());
        require(pages.document().at(group.key) == size && radio(group.key, size)->isChecked() && !radio(group.key, first)->isChecked());
        require(pages.undo() && pages.document() == beforeSizes);
        require(pages.undo(true) && pages.document().at(group.key) == size);
        require(pages.undo() && pages.document() == beforeSizes);
        editor.refresh();
      }
    }

    require(pages.set("/iconSize", 20));
    require(!controller.setAssetSize("faceSize", 96));
    editor.refresh();
    require(!radio("iconSize", 32)->isChecked());
    click(radio("iconSize", 24)->geometry());
    require(pages.document().at("iconSize") == 24 && pages.undo() && pages.document().at("iconSize") == 20);
    require(pages.undo() && pages.set("/iconSize", "custom"));
    editor.refresh();
    require(!radio("iconSize", 32)->isEnabled() && pages.undo());
    editor.refresh();
    click(radio("faceSize", 96)->geometry());
    auto* advanced = find.operator()<glacier::TableView>("advanced");
    const auto beforeSettings = pages.document();
    require(settings->columnWidth(0) > settings->columnWidth(1));
    settings->setFirstColumnWidth(167);
    editor.refresh();
    require(settings->columnWidth(0) == 167);
    require(settings->rowCount() == 3 && settings->cellText(0, 1) == "60" && settings->cellText(1, 1) == "47" && settings->cellText(2, 1) == "1");
    require(advanced->cellText(0, 0) == "Screen Scale" && advanced->cellText(0, 1) == "1");
    require(advanced->cellText(2, 1) == "192" && advanced->cellText(3, 1) == "100");
    auto* value = find.operator()<glacier::LineEdit>("value");
    const auto apply = [&](std::string text) {
      value->setText(std::move(text));
      click(find.operator()<glacier::PushButton>("apply")->geometry());
    };

    selectRow(*settings, 0);
    apply("60");
    require(pages.document() == beforeSettings);
    apply("62.5");
    require(pages.document() == beforeSettings);
    click(radio("iconSize", 24)->geometry());
    require(!radio("iconSize", 24)->isChecked() && radio("iconSize", 32)->isChecked());
    require(value->text() == "62.5" && pages.document() == beforeSettings);
    settings->setSelectedRow(1);
    require(settings->selectedRow() == 0 && value->text() == "62.5");
    advanced->setSelectedRow(0);
    require(advanced->selectedRow() == -1 && settings->selectedRow() == 0 && value->text() == "62.5");
    click(sections->tabRect(0));
    require(sections->currentIndex() == 1 && value->text() == "62.5" && pages.document() == beforeSettings);
    value->setText("62");
    click(sections->tabRect(0));
    require(sections->currentIndex() == 0 && !editor.hasPendingProperty());
    click(sections->tabRect(1));
    require(pages.document().at("editor") == Json{{"messageWidth1", 62}});
    require(pages.undo() && pages.document() == beforeSettings);
    editor.refresh();
    selectRow(*settings, 0);
    apply("62");
    require(pages.document().at("editor") == Json{{"messageWidth1", 62}});
    require(pages.undo() && pages.document() == beforeSettings);
    require(pages.undo(true) && pages.document().at("editor").at("messageWidth1") == 62);
    require(pages.undo() && pages.document() == beforeSettings);
    editor.refresh();

    selectRow(*advanced, 0);
    apply("0");
    apply("-0.5");
    require(pages.document() == beforeSettings);
    apply("1.75");
    require(pages.document().at("advanced").at("screenScale") == 1.75);
    require(pages.undo() && pages.document() == beforeSettings);
    require(pages.set("/editor", Json{{"customFlag", true}, {"messageWidth2", 39}}));
    editor.refresh();
    require(settings->rowCount() == 4 && settings->cellText(1, 1) == "39" && settings->cellText(3, 0) == "Custom Flag");
    selectRow(*settings, 0);
    apply("64");
    require(pages.document().at("editor") == Json{{"customFlag", true}, {"messageWidth2", 39}, {"messageWidth1", 64}});
    require(pages.undo() && pages.undo() && pages.document() == beforeSettings);

    require(pages.set("/editor", "plugin data"));
    editor.refresh();
    require(settings->rowCount() == 1 && settings->cellText(0, 1) == "plugin data");
    require(pages.undo() && pages.document() == beforeSettings);
    editor.filter("JSON Format", true);
    require(settings->rowCount() == 1 && settings->cellText(0, 1) == "1");
    selectRow(*settings, 0);
    apply("2");
    require(pages.document().at("editor") == Json{{"jsonFormatLevel", 2}});
    editor.filter("", false);
    int row = 0;
    while (row < advanced->rowCount() && advanced->cellText(row, 0) != "Font Size") {
      ++row;
    }

    require(row < advanced->rowCount());
    selectRow(*advanced, row);
    value->setText("3.5");
    click(find.operator()<glacier::PushButton>("apply")->geometry());
    require(pages.document().at("advanced").at("fontSize") == 26);
    value->setText("32");
    click(find.operator()<glacier::PushButton>("apply")->geometry());
    require(pages.document()["advanced"]["fontSize"] == 32);
  }

  open(editor::SystemController::TYPES);
  controller.refresh();
  const auto beforeTypes = pages.document();
  for (const auto* key : {"partyMembers", "sounds", "menuCommands", "magicSkills", "attackMotions"}) {
    require(controller.resizeType(key, 0, true) == editor::SystemController::ResizeResult::Rejected);
  }

  for (const auto* path : {"/elements/0", "/elements/01", "/elements/3", "/elements/1/0", "/partyMembers/1", "/terms/basic/1", "/gameTitle", ""}) {
    require(!controller.setTypeName(Json::json_pointer(path), "Invalid"));
  }

  require(pages.document() == beforeTypes);

  for (const std::string key : {"elements", "skillTypes", "weaponTypes", "armorTypes", "equipTypes"}) {
    const auto path = "/" + key;
    const auto original = pages.document().at(key);
    const auto entries = Json::array({"", "First", "", "Last"});
    require(pages.set(path, entries));
    editor.refresh();
    auto* limit = find.operator()<glacier::SpinBox>(key + "Max");
    const auto* resize = find.operator()<glacier::PushButton>(key + "Resize");
    auto* list = find.operator()<glacier::TableView>(key);
    selectRow(*list, 2);
    type(key + "Name", "!");
    require(pages.document().at(key).at(3) == "Last!" && list->cellText(2, 0) == "03  Last!");
    require(pages.undo() && pages.document().at(key) == entries);
    editor.refresh();
    limit->setValue(1);
    click(resize->geometry());
    require(pages.document().at(key) == entries && resize->text() == "Confirm removal");
    require(editor.handle({.type = KeyEscape}, area) && resize->text() == "Set Maximum");
    click(resize->geometry());
    limit->setValue(2);
    limit->setValue(1);
    click(resize->geometry());
    require(pages.document().at(key) == entries && resize->text() == "Confirm removal");

    require(pages.set(path + "/3", "Other editor"));
    click(resize->geometry());
    require(pages.document().at(key).at(3) == "Other editor" && limit->value() == 3 && resize->text() == "Set Maximum");
    require(pages.undo());
    editor.refresh();
    limit->setValue(1);
    click(resize->geometry());
    click(resize->geometry());
    require(pages.document().at(key) == Json::array({"", "First"}) && list->rowCount() == 1 && resize->text() == "Set Maximum");
    require(pages.undo() && pages.document().at(key) == entries);
    require(pages.undo() && pages.document().at(key) == original);
    editor.refresh();
  }

  auto* elements = find.operator()<glacier::TableView>("elements");
  require(elements->columnCount() == 1 && elements->rowCount() == 2 && elements->cellText(1, 0) == "02  Ice");
  selectRow(*elements, 1);
  require(pages.set("/elements/2", "Frost"));
  find.operator()<glacier::LineEdit>("elementsName")->setText("Obsolete");
  require(pages.document().at("elements").at(2) == "Frost" && find.operator()<glacier::LineEdit>("elementsName")->text() == "Frost");
  require(pages.undo());
  editor.refresh();
  type("elementsName", "!");
  require(pages.document()["elements"] == Json::array({"", "Fire", "Ice!"}));
  auto* maximum = find.operator()<glacier::SpinBox>("elementsMax");
  maximum->setValue(123);
  click(find.operator()<glacier::PushButton>("elementsResize")->geometry());
  require(elements->rowCount() == 123 && pages.document().at("elements").size() == 124);
  require(pages.document().at("elements").front().get_ref<const std::string&>().empty() && pages.document().at("elements").at(2) == "Ice!");
  maximum->setValue(3);
  click(find.operator()<glacier::PushButton>("elementsResize")->geometry());
  require(pages.document()["elements"] == Json::array({"", "Fire", "Ice!", ""}));
  open(14);
  require(pages.undo() && pages.document().at("elements").size() == 124 && pages.undo());
  editor.refresh();
  require(pages.document()["elements"].size() == 3);
  type("terms/basic/1", ".");
  require(pages.document()["terms"]["basic"][1] == "Lv.");
  auto* tabs = find.operator()<glacier::TabWidget>("sections");
  click(tabs->tabRect(1));
  click(tabs->tabRect(0));
  require(tabs->currentIndex() == 0);
  click(tabs->tabRect(1));
  type("terms/params/0", "!");
  require(pages.document()["terms"]["params"][0] == "Max HP!");
  click(tabs->tabRect(2));
  require(!find.operator()<glacier::LineEdit>("terms/commands/1")->isEnabled());
  click(tabs->tabRect(3));
  auto* messages = find.operator()<glacier::TableView>("messageList");
  const auto* text = find.operator()<glacier::LineEdit>("messageText");
  require(messages->rowCount() == (mz ? 8 : 7) && messages->cellText(0, 0) == "Always Dash");
  if (mz) {
    require(messages->cellText(1, 0) == "Touch UI");
  }

  const int musicRow = mz ? 2 : 1;
  require(messages->cellText(musicRow, 0) == "BGM Volume" && messages->cellText(musicRow + 1, 0) == "Victory");
  require(messages->cellText(musicRow + 2, 0) == "Actor Damage" && messages->cellText(musicRow + 3, 1) == "Value %1");
  require(messages->cellText(musicRow + 4, 1) == "Text");
  selectRow(*messages, musicRow + 5);
  require(!text->isEnabled());
  controller.refresh();
  require(!controller.setMessage(Json::json_pointer("/gameTitle"), "Other"));
  require(!controller.setMessage(Json::json_pointer("/terms/messages/pluginFlag"), "true"));
  require(!controller.setMessage(Json::json_pointer("/terms/messages/absent"), "Missing"));
  const auto beforeMessages = pages.document().at("terms").at("messages");
  require(beforeMessages == document.at("terms").at("messages"));

  editor.filter("actor da", true);
  require(messages->rowCount() == 1 && text->text() == "%1 took %2 damage!");
  type("messageText", "!");
  require(messages->cellText(0, 1) == "%1 took %2 damage!!");
  require(pages.document().at("terms").at("messages").at("actorDamage") == "%1 took %2 damage!!");
  require(!controller.setMessage(Json::json_pointer("/terms/messages/actorDamage"), "Stale"));
  require(pages.undo() && pages.document().at("terms").at("messages") == beforeMessages);
  editor.refresh();
  require(text->text() == "%1 took %2 damage!");
  editor.filter("Value %1", true);
  require(messages->rowCount() == 0 && !text->isEnabled());
  editor.filter("Value %1", false);
  require(messages->rowCount() == 1 && text->isEnabled());
  type("messageText", "!");
  editor.filter("", false);
  require(messages->selectedRow() == musicRow + 3 && text->text() == "Value %1!");
  auto expected = beforeMessages;
  expected.at("a/b~c") = "Value %1!";
  require(pages.document().at("terms").at("messages") == expected);
  require(pages.save() && !pages.isModified());
  const auto saved = Json::parse(std::ifstream(file), nullptr, false);
  require(saved.at("terms").at("messages") == expected);
  require(!saved.contains("tileSize") && !saved.contains("iconSize") && saved.value("faceSize", 0) == (mz ? 96 : 0));
  require(saved.contains("editor") == mz);
  if (mz) {
    require(saved.at("editor") == Json{{"jsonFormatLevel", 2}} && saved.at("advanced") == Json{{"fontSize", 32}});
  }

  require(saved["extension"] == document["extension"] && saved.contains("advanced") == mz && saved["gameTitle"] == "Sample!");

  const auto blank = root / "Blank";
  const ProjectFiles::NewProject project{
      .directory = blank,
      .isMZ = mz,
      .version = mz ? "RPGMZ 1.10.0" : "RPGMV 1.6.1",
      .example = root / (mz ? "newdata" : "NewData"),
      .gameTitle = "Example",
      .initialData = ProjectFiles::InitialData::Blank,
  };
  require(ProjectFiles::create(project).has_value());
  pages.setDirectory(blank / "data");
  open(editor::SystemController::SYSTEM);
  const auto empty = pages.document();
  const auto checkCue = [&](glacier::TableView& table, int row, const Json::json_pointer& path) {
    require(empty.at(path) == Json(Audio{}));
    table.scrollToRow(row);
    selectRow(table, row);
    require(editor.handle({.type = KeyEnter}, area));
    auto* picker = dynamic_cast<editor::AudioPicker*>(editor.activeDialog());
    require(picker != nullptr && picker->audio().at("name").get_ref<const std::string&>().empty());
    auto* control = dynamic_cast<glacier::SpinBox*>(picker->findChild("pitch"));
    require(control != nullptr && control->value() == 100);
    control->setValue(115);
    picker->accept();
    auto expected = empty;
    expected.at(path).at("pitch") = 115;
    require(pages.document() == expected && pages.isModified());
    require(pages.undo() && pages.document() == empty && !pages.isModified());
    editor.refresh();
  };

  auto* blankMusic = find.operator()<glacier::TableView>("music");
  require(blankMusic->rowCount() == static_cast<int>(editor::SystemController::MUSIC_CUES.size()));
  for (int row = 0; row < blankMusic->rowCount(); ++row) {
    const auto& cue = editor::SystemController::MUSIC_CUES.at(static_cast<std::size_t>(row));
    require(blankMusic->cellText(row, 0) == cue.title);
    checkCue(*blankMusic, row, Json::json_pointer(cue.path));
  }

  auto* blankSounds = find.operator()<glacier::TableView>("sounds");
  require(blankSounds->rowCount() == static_cast<int>(magic_enum::enum_count<SoundType>()));
  for (const auto sound : magic_enum::enum_values<SoundType>()) {
    const int row = magic_enum::enum_integer(sound);
    require(blankSounds->cellText(row, 0) == DecodeEnumName(sound));
    checkCue(*blankSounds, row, Json::json_pointer("/sounds") / static_cast<std::size_t>(row));
  }

  for (const auto* key : commonFlags) {
    require(empty.contains(key));
    checkFlag(key, empty);
  }

  for (const auto* key : extraFlags) {
    require(empty.contains(key) == mz);
    checkFlag(key, empty);
  }

  const auto* blankTabs = find.operator()<glacier::TabWidget>("sections");
  click(blankTabs->tabRect(1));
  if (mz) {
    const auto* editorTable = find.operator()<glacier::TableView>("editor");
    auto* advancedTable = find.operator()<glacier::TableView>("advanced");
    require(editorTable->selectedRow() == 0 && advancedTable->selectedRow() == -1);
    selectRow(*advancedTable, 0);
    editor.refresh();
    require(editorTable->selectedRow() == -1 && advancedTable->selectedRow() == 0);
  }

  checkGroup("menuCommands", 6, mz ? 2 : 3);
  if (mz) {
    checkGroup("itemCategories", 4, 2);
  }

  auto omitted = empty;
  omitted.erase("optFollowers");
  omitted.erase("menuCommands");
  omitted.erase("itemCategories");
  require(pages.set("", omitted));
  editor.refresh();
  const auto* firstCommand = find.operator()<glacier::CheckBox>("menuCommands/0");
  require(firstCommand->isChecked() && pages.document() == omitted);
  click(firstCommand->geometry());
  require(pages.document().at("menuCommands") == Json::array({false, true, true, true, true, true}));
  require(pages.undo() && pages.document() == omitted);
  editor.refresh();
  click(blankTabs->tabRect(0));
  const auto* followers = find.operator()<glacier::CheckBox>("optFollowers");
  require(followers->isVisible() && !followers->isChecked());
  click(followers->geometry());
  require(pages.document().at("optFollowers") == true && pages.undo() && pages.document() == omitted);
  require(pages.undo() && pages.document() == empty && !pages.isModified());

  open(editor::SystemController::TERMS);
  const auto& terms = empty.at("terms");
  const auto* termTabs = find.operator()<glacier::TabWidget>("sections");
  constexpr std::array groups{"basic", "params", "commands"};
  for (std::size_t page = 0; page < groups.size(); ++page) {
    click(termTabs->tabRect(static_cast<int>(page)));
    const auto* group = groups.at(page);
    const auto& labels = terms.at(group);
    for (std::size_t index = 0; index < labels.size(); ++index) {
      if (labels.at(index).is_null()) {
        continue;
      }

      const auto field = std::format("terms/{}/{}", group, index);
      const auto* input = find.operator()<glacier::LineEdit>(field);
      require(input->isEnabled() && input->text() == labels.at(index).get<std::string>());
      type(field, "!");
      require(pages.document().at("terms").at(group).at(index) == input->text() && pages.undo());
      editor.refresh();
      require(pages.document() == empty && !pages.isModified());
    }
  }

  click(termTabs->tabRect(3));
  auto* messageList = find.operator()<glacier::TableView>("messageList");
  require(messageList->rowCount() == (mz ? 53 : 51));
  selectRow(*messageList, 0);
  type("messageText", "Dash");
  require(pages.document().at("terms").at("messages").at("alwaysDash") == "Dash" && pages.undo());

  auto legacy = empty;
  legacy.erase("terms");
  require(pages.set("", legacy));
  editor.refresh();
  require(pages.document() == legacy && messageList->rowCount() == (mz ? 53 : 51));
  type("messageText", "Run");
  require(pages.document().at("terms").at("messages").at("alwaysDash") == "Run");
  require(pages.undo() && pages.document() == legacy);
  editor.refresh();
  click(termTabs->tabRect(0));
  type("terms/basic/0", "!");
  require(pages.document().at("terms").at("basic").front() == "Level!");
  require(pages.undo() && pages.document() == legacy && pages.undo() && pages.document() == empty);
  open(editor::SystemController::TYPES);
  require(pages.document() == empty && !pages.isModified());
  for (const std::string key : {"elements", "skillTypes", "weaponTypes", "armorTypes", "equipTypes"}) {
    auto* limit = find.operator()<glacier::SpinBox>(key + "Max");
    const auto* resize = find.operator()<glacier::PushButton>(key + "Resize");
    auto* list = find.operator()<glacier::TableView>(key);
    require(!empty.contains(key) && limit->isEnabled() && resize->isEnabled() && list->rowCount() == 0);
    limit->setValue(2);
    click(resize->geometry());
    require(list->rowCount() == 2 && pages.document().at(key) == Json::array({"", "", ""}));
    selectRow(*list, 1);
    type(key + "Name", "Test");
    require(pages.document().at(key) == Json::array({"", "", "Test"}));
    require(pages.undo() && pages.undo() && pages.document() == empty && !pages.isModified());
    editor.refresh();
  }

  require(!pages.set("/elements", nullptr) && pages.document() == empty && !pages.isModified());
  open(editor::SystemController::SYSTEM);
  const auto* currency = find.operator()<glacier::LineEdit>("currencyUnit");
  require(currency->isEnabled() && currency->text().empty() && empty.at("currencyUnit").get_ref<const std::string&>().empty());
  type("currencyUnit", "Gold");
  require(currency->text() == "Gold" && pages.document().at("currencyUnit") == "Gold" && pages.isModified());
  require(pages.undo() && pages.document() == empty && !pages.isModified());
  editor.refresh();
  require(currency->text().empty() && currency->isEnabled());
  auto withoutCurrency = empty;
  withoutCurrency.erase("currencyUnit");
  require(pages.set("", withoutCurrency));
  editor.refresh();
  type("currencyUnit", "Gold");
  require(pages.document().at("currencyUnit") == "Gold" && pages.undo() && pages.document() == withoutCurrency);
  require(pages.undo() && pages.document() == empty && !pages.isModified());
  editor.refresh();
  require(pages.set("/currencyUnit", 17));
  editor.refresh();
  controller.refresh();
  require(!currency->isEnabled() && !controller.setFieldText("/currencyUnit", "Invalid"));
  require(pages.document().at("currencyUnit") == 17 && pages.undo());
  auto unnamed = empty;
  unnamed.erase("gameTitle");
  require(pages.set("", unnamed));
  editor.refresh();
  type("gameTitle", "Test");
  require(pages.document().at("gameTitle") == "Test" && pages.undo() && pages.document() == unnamed);
  require(pages.undo() && pages.document() == empty && !pages.isModified());
  editor.refresh();

  const auto* blankColor = find.operator()<editor::CheckerboardButton>("windowColor");
  expectedTone = {};
  require(empty.at("locale").is_string() && empty.at("windowTone") == Json::array({0, 0, 0, 0}));
  require(blankColor->isEnabled() && !blankColor->image().isNull());
  const auto neutral = blankColor->image();
  click(blankColor->geometry());
  require(requests == 2 && editor.setWindowTone(expectedTone));
  require(!pages.isModified() && pages.document() == empty);
  click(blankColor->geometry());
  require(requests == 3 && editor.setWindowTone({125, 1, 0}));
  require(pages.document().at("windowTone") == Json::array({125, 1, 0, 0}) && blankColor->image() != neutral);
  require(pages.undo() && !pages.isModified() && pages.document() == empty);
  editor.refresh();
  require(blankColor->isEnabled() && !blankColor->image().isNull());

  auto withoutTone = empty;
  withoutTone.erase("windowTone");
  require(pages.set("", withoutTone));
  editor.refresh();
  click(blankColor->geometry());
  require(editor.setWindowTone(expectedTone) && pages.document() == withoutTone);
  click(blankColor->geometry());
  require(editor.setWindowTone({125, 1, 0}) && pages.document().at("windowTone") == Json::array({125, 1, 0, 0}));
  require(pages.undo() && pages.document() == withoutTone);
  require(pages.undo() && pages.document() == empty && !pages.isModified());
  editor.refresh();

  for (const auto* category : {"titles1", "titles2", "battlebacks1", "battlebacks2"}) {
    const auto path = blank / "img" / category;
    fs::create_directories(path, ec);
    require(!ec && fs::copy_file(folder / "Vehicle.png", path / "Sample.png", ec));
  }

  ResourceManager::instance()->setBasepath(blank.string());
  editor::ImagePicker screens;
  editor.imagePairRequested.connect([&](const auto& left, const auto& right, const auto& first, const auto& second) {
    screens.openPair(left, right, first, second);
  });

  screens.accepted.connect([&] {
    editor.setImagePair(screens.selectedImage(), screens.selectedImage2());
  });

  for (const bool title : {true, false}) {
    const auto* button = find.operator()<glacier::PushButton>(title ? "titleImages" : "battleImages");
    require(button->isEnabled());
    click(button->geometry());
    require(screens.isOpen() && screens.handle({.type = KeyEscape}) && !pages.isModified());
    click(button->geometry());
    require(screens.isOpen() && screens.handle({.type = KeyEnter}) && !pages.isModified() && pages.document() == empty);
    click(button->geometry());
    require(screens.isOpen());
    for (const auto* id : {"imageFiles", "overlayFiles"}) {
      auto* list = dynamic_cast<glacier::ListWidget*>(screens.findChild(id));
      require(list != nullptr && list->count() == 2);
      list->setCurrentRow(1);
    }

    require(screens.handle({.type = KeyEnter}) && !screens.isOpen());
    require(pages.document().at(title ? "title1Name" : "battleback1Name") == "Sample");
    require(pages.document().at(title ? "title2Name" : "battleback2Name") == "Sample");
    require(pages.undo() && !pages.isModified() && pages.document() == empty);
    editor.refresh();
  }

  ResourceManager::instance()->setBasepath(root.string());
  // Older blank projects omitted vehicles until a start or image was assigned.
  auto withoutVehicles = empty;
  for (const auto* key : editor::SystemController::VEHICLES) {
    withoutVehicles.erase(key);
  }

  require(pages.set("", withoutVehicles) && pages.save() && !pages.isModified());
  editor.refresh();
  for (const auto* key : editor::SystemController::VEHICLES) {
    const auto* button = find.operator()<editor::CheckerboardButton>(std::string(key) + "Image");
    require(button->isEnabled());
    click(button->geometry());
    require(editor.activeImage() != nullptr && editor.activeImage()->handle({.type = KeyEnter}));
    require(!pages.isModified() && pages.document() == withoutVehicles);
    const auto* position = find.operator()<editor::EllipsisButton>(std::string(key) + "Start");
    require(position->isEnabled());
    click(position->geometry());
    require(editor.activeStart() != nullptr && editor.handleDialog({.type = KeyEnter}));
    require(!pages.isModified() && pages.document() == withoutVehicles);
    click(position->geometry());
    require(editor.handleDialog({.type = KeyDown}) && editor.handleDialog({.type = KeyEnter}));
    const auto& vehicle = pages.document().at(key);
    require(vehicle.at("startMapId") == 7 && vehicle.at("characterName").is_string() && vehicle.at("characterName").get_ref<const std::string&>().empty() && vehicle.contains("bgm"));
    require(pages.undo() && !pages.isModified() && pages.document() == withoutVehicles);
    editor.refresh();
  }

  type("currencyUnit", "Gold");
  controller.refresh();
  require(controller.requestVehicle(0).has_value() && controller.acceptVehicle("Vehicle", 2));
  open(editor::SystemController::TYPES);
  find.operator()<glacier::SpinBox>("elementsMax")->setValue(1);
  click(find.operator()<glacier::PushButton>("elementsResize")->geometry());
  type("elementsName", "Fire");
  require(pages.save());
  const auto result = Json::parse(std::ifstream(blank / "data/System.json"), nullptr, false);
  require(result.at("currencyUnit") == "Gold");
  require(result.at("elements") == Json::array({"", "Fire"}));
  require(!result.contains("weaponTypes") && !result.contains("armorTypes") && !result.contains("skillTypes") && !result.contains("equipTypes"));
  require(result.at("boat").at("characterIndex") == 2 && result.at("boat").at("startMapId") == 0);
  require(!result.contains("ship") && !result.contains("airship"));
}
} // namespace

int main() {
  using Controller = editor::SystemController;
  const Controller::Tone original{-255, 0, 255};
  auto command = Controller::toneCommand(original);
  require(command.at("code") == magic_enum::enum_integer(EventCode::Change_Window_Color) && command.at("indent") == 0);
  Controller::Tone selected{};
  require(Controller::readToneCommand(command, selected) == Controller::Result::Applied && selected == original);
  for (const auto& invalid : {Json::array({1, 2}), Json::array({1, 2, 3, 4}), Json::array({256, 0, 0}), Json::array({std::numeric_limits<Json::number_unsigned_t>::max(), 0, 0})}) {
    command.at("parameters").front() = invalid;
    require(Controller::readToneCommand(command, selected) == Controller::Result::InvalidNumber && selected == original);
  }

  require(Controller::readToneCommand(Json::object(), selected) == Controller::Result::Rejected);
  exercise(false);
  exercise(true);
}
