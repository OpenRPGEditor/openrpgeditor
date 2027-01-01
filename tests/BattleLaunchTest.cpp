#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/Globals.hpp"
#include "Database/SearchResult.hpp"
#include "Database/SystemFields.hpp"
#include "Editor/App/EditorExit.hpp"
#include "Editor/Database/ActorEditor.hpp"
#include "Editor/Database/AnimationDetails.hpp"
#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Database/BattleTest.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabaseEditor.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/ItemEditor.hpp"
#include "Editor/Database/TileFlags.hpp"
#include "Editor/Database/TileMarkerGlow.hpp"
#include "Editor/Database/TilesetController.hpp"
#include "Editor/Database/TilesetEditor.hpp"
#include "Editor/Database/TilesetViewport.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Object.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

void require(bool ok, std::source_location line = std::source_location::current()) {
  if (!ok) {
    std::fprintf(stderr, "Battle test failed at line %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}

Json read(const fs::path& path) {
  std::ifstream file(path);
  return Json::parse(file, nullptr, false);
}

void checkAdvancedDraft(editor::DatabaseEditor& editor, const editor::DatabasePageEditor& page, glacier::render::Renderer& renderer, const fs::path& db) {
  using enum glacier::render::InputEventType;
  const auto file = db.parent_path() / "Skills.json";
  auto expected = read(file);
  require(editor.showCategory(2));
  auto* advanced = dynamic_cast<glacier::CheckBox*>(page.findChild("advanced"));
  auto* value = dynamic_cast<glacier::LineEdit*>(page.findChild("value"));
  require(advanced != nullptr && value != nullptr);
  advanced->setChecked(true);
  require(value->text() == "Heal" && !editor.isModified());
  const auto focusValue = [&] {
    const auto point = glacier::util::rectCenter(value->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      editor.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1});
    }

    require(value->isFocused());
  };

  focusValue();
  value->selectAll();
  require(value->handleEvent({.type = TextInput, .text = "Cure"}));
  require(editor.isModified() && editor.canUndo() && !editor.canRedo() && !editor.reload());
  editor.undo();
  require(value->text() == "Heal" && !editor.isModified() && editor.canRedo());
  editor.undo(true);
  require(value->text() == "Cure" && editor.isModified() && read(file) == expected);
  require(editor.save(db));
  expected.at(1).at("name") = "Cure";
  require(read(file) == expected && !editor.isModified() && !value->canUndo());

  focusValue();
  value->selectAll();
  require(value->handleEvent({.type = TextInput, .text = "Discard"}));
  editor.handle(renderer, {.type = KeyEscape});
  require(!editor.isModified() && value->text() == "Cure");

  auto* fields = dynamic_cast<glacier::TreeView*>(page.findChild("fields"));
  auto* clear = dynamic_cast<glacier::PushButton*>(page.findChild("clear"));
  require(fields != nullptr && clear != nullptr);
  const int name = fields->selectedRow();
  clear->click();
  require(editor.isModified() && value->text().empty());
  editor.undo();
  require(!editor.isModified() && value->text() == "Cure");

  fields->setSelectedRow(name + 1);
  require(value->text() == "4" && !value->canRedo());
  focusValue();
  value->selectAll();
  require(value->handleEvent({.type = TextInput, .text = "invalid"}));
  for (const bool reverse : {false, true}) {
    editor.handle(renderer, {.type = KeyTab, .shift = reverse});
    require(value->isFocused() && value->text() == "invalid" && fields->selectedRow() == name + 1);
  }

  auto* filter = dynamic_cast<glacier::LineEdit*>(editor.findChild("databaseFilter"));
  require(filter != nullptr && filter->text().empty());
  filter->setText("Spark");
  require(value->text() == "invalid" && fields->selectedRow() == name + 1);
  filter->setText("");
  require(!editor.save(db) && read(file) == expected && value->text() == "invalid");
  require(!editor.showCategory(9) && editor.currentCategory() == 2 && editor.isModified());
  editor.handle(renderer, {.type = KeyEscape});
  require(value->text() == "4" && !editor.isModified());
  fields->setSelectedRow(name);
  focusValue();
  value->selectAll();
  require(value->handleEvent({.type = TextInput, .text = "Heal"}));
  editor.handle(renderer, {.type = KeyTab, .shift = true});
  require(fields->isFocused() && !value->isFocused() && !page.hasPendingProperty());
  editor.handle(renderer, {.type = KeyDown});
  require(fields->selectedRow() == name + 1 && value->text() == "4");
  editor.handle(renderer, {.type = KeyUp});
  require(fields->selectedRow() == name && value->text() == "Heal");
  focusValue();
  value->selectAll();
  require(value->handleEvent({.type = TextInput, .text = "Cure"}));
  editor.handle(renderer, {.type = KeyTab});
  require(clear->isFocused() && !page.hasPendingProperty() && value->text() == "Cure");
  focusValue();
  value->selectAll();
  require(value->handleEvent({.type = TextInput, .text = "Heal"}));
  require(editor.showCategory(9) && editor.isModified() && read(file) == expected);
  expected.at(1).at("name") = "Heal";
  require(editor.save(db) && read(file) == expected);
}

void checkTimelineSave(editor::DatabaseEditor& editor, editor::DatabasePageEditor& page, glacier::render::Renderer& renderer, const fs::path& db) {
  using enum glacier::render::InputEventType;
  const auto file = db.parent_path() / "Animations.json";
  auto expected = read(file);
  editor.showCategory(9);
  auto* const timeline = dynamic_cast<editor::AnimationTimeline*>(page.findChild("animationTimeline"));
  auto* const panel = dynamic_cast<editor::AnimationDetails*>(page.findChild("frameDetails"));
  auto* const toggle = dynamic_cast<glacier::PushButton*>(page.findChild("toggleFrameDetails"));
  require(timeline != nullptr && panel != nullptr && toggle != nullptr);
  toggle->click();
  const auto openColor = [&] {
    int row = 0;
    while (row < panel->rowCount() && panel->rowLabel(row) != "Initial color") {
      ++row;
    }

    require(row < panel->rowCount() && timeline->scrollToProperty(row));
    const auto point = glacier::util::rectCenter(panel->fieldBounds(row));
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      editor.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1});
    }

    auto* dialog = page.commandEditor();
    require(dialog != nullptr && dialog->isOpen() && editor.editingOverlay());
    dialog->layout({.width = 1024, .height = 768});
    auto* slider = dynamic_cast<glacier::Slider*>(dialog->findChild("toneSlider"));
    auto* red = dynamic_cast<glacier::SpinBox*>(dialog->findChild("field0"));
    auto* intensity = dynamic_cast<glacier::SpinBox*>(dialog->findChild("field3"));
    const auto* preview = dynamic_cast<const glacier::Widget*>(dialog->findChild("windowPreview"));
    require(slider != nullptr && red != nullptr && intensity != nullptr && preview != nullptr && preview->isVisible() && slider->isVisible());
    require(red->value() == 1 && intensity->value() == 4);
    slider->setValue(220);
    require(red->value() == 220);
    red->setValue(194);
    require(slider->value() == 194.F);
    intensity->setValue(150);
    require(page.pages().document() == expected);
    return dialog;
  };

  openColor();
  editor.handle(renderer, {.type = KeyEscape});
  require(!editor.editingOverlay() && !editor.isModified() && page.pages().document() == expected);
  auto* ok = dynamic_cast<glacier::PushButton*>(openColor()->findChild("ok"));
  require(ok != nullptr && ok->isEnabled());
  ok->click();
  auto changed = expected;
  changed.at(1).at("flashTimings").front().at("color") = nlohmann::ordered_json::array({194, 2, 3, 150, 97});
  require(!editor.editingOverlay() && editor.isModified() && page.pages().document() == changed && read(file) == expected);
  editor.undo();
  require(!editor.isModified() && page.pages().document() == expected);

  const auto edit = [&](std::string value) {
    const bool modified = editor.isModified();
    int row = 0;
    while (row < panel->rowCount() && panel->rowLabel(row) != "Duration") {
      ++row;
    }

    require(row < panel->rowCount() && timeline->scrollToProperty(row));
    const auto point = glacier::util::rectCenter(panel->fieldBounds(row));
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      editor.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1});
    }

    require(page.editingProperty() && editor.isModified() == modified);
    editor.handle(renderer, {.type = TextInput, .text = std::move(value)});
  };

  edit("17");
  require(editor.save(db));
  expected.at(1).at("flashTimings").front().at("duration") = 17;
  require(read(file) == expected && !page.editingProperty() && !editor.isModified());

  edit("0");
  require(editor.isModified() && !editor.save(db) && !editor.error().empty());
  require(page.editingProperty() && read(file) == expected);
  editor.handle(renderer, {.type = KeyEscape});
  require(!page.editingProperty() && !editor.isModified());

  edit("17");
  require(!editor.isModified());
  editor.handle(renderer, {.type = KeyEscape});
  edit("22");
  require(editor.isModified());
  editor.handle(renderer, {.type = KeyEscape});
  require(!editor.isModified() && read(file) == expected);

  edit("0");
  require(!editor.showReference(2, 1, 0));
  require(editor.currentCategory() == 9 && page.editingProperty() && editor.isModified());
  require(!editor.showCategory(2) && !editor.showItems(1));
  require(editor.currentCategory() == 9 && page.editingProperty());
  editor.handle(renderer, {.type = KeyEscape});

  edit("23");
  require(editor.canUndo() && !editor.canRedo() && !editor.reload());
  editor.undo();
  require(page.editingProperty() && !editor.isModified() && !editor.canUndo() && editor.canRedo());
  editor.undo(true);
  require(page.editingProperty() && editor.isModified() && editor.canUndo() && !editor.canRedo());
  editor.handle(renderer, {.type = KeyEnter});
  require(!page.editingProperty() && editor.canUndo());

  // A reused field starts clean even if the last draft has identical text.
  edit("31");
  editor.undo();
  require(page.editingProperty() && !page.hasPendingProperty() && editor.isModified() && !editor.canUndo());
  editor.undo();
  require(page.editingProperty() && editor.isModified() && editor.canRedo());
  editor.handle(renderer, {.type = KeyEscape});
  editor.undo();
  require(!editor.isModified() && editor.canRedo() && read(file) == expected);

  edit("23");
  require(!editor.showReference(2, 3, 0) && page.editingProperty());
  require(editor.showReference(2, 1, 0) && editor.name().contains("Heal"));
  require(!page.editingProperty() && editor.isModified() && read(file) == expected);
  require(editor.save(db));
  expected.at(1).at("flashTimings").front().at("duration") = 23;
  require(read(file) == expected && !editor.isModified());
}

void checkCombinedSave(editor::DatabaseEditor& panel, editor::DatabasePageEditor& page, const fs::path& folder) {
  const auto tiles = folder / rpgm::files::TILESETS;
  const auto actorFile = folder / rpgm::files::ACTORS;
  const auto itemFile = folder / rpgm::files::ITEMS;
  const auto classFile = folder / rpgm::files::CLASSES;
  const auto input = rpgm::DatabaseDocuments::read(tiles);
  require(input != nullptr && panel.tilesets().loadTilesets(tiles, {}, input));
  editor::ActorEditor* actors = nullptr;
  editor::ItemEditor* items = nullptr;
  for (const auto& child : panel.children()) {
    if (auto* actorEditor = dynamic_cast<editor::ActorEditor*>(child.get())) {
      actors = actorEditor;
    }

    if (auto* itemEditor = dynamic_cast<editor::ItemEditor*>(child.get())) {
      items = itemEditor;
    }
  }

  require(actors != nullptr && items != nullptr);
  const auto oldActors = read(actorFile);
  const auto oldItems = read(itemFile);
  const auto oldClasses = read(classFile);
  auto hero = actors->document().records().front();
  hero.name = "Alina";
  require(actors->document().update(0, hero) && items->setMaximum(2));
  Json scratch;
  const auto* projected = panel.stagedRecords(rpgm::files::ACTORS, scratch);
  require(projected == &scratch && scratch.at(1).at("name") == "Alina" && scratch.at(1).at("traits") == hero.traits());
  require(panel.stagedRecords(rpgm::files::ITEMS, scratch) == &items->items());

  constexpr int systemPage = 12;
  panel.showCategory(systemPage);
  const auto* party = dynamic_cast<glacier::TableView*>(page.findChild("partyMembers"));
  require(party != nullptr && party->cellText(0, 0) == "Alina");

  constexpr int classes = 1;
  panel.showCategory(classes);
  require(page.pages().set("/1/name", "Guardian"));
  const auto& document = panel.tilesets().document();
  panel.tilesets().selectMode(editor::Mode::Passage);
  panel.tilesets().edit(1, false, 0);
  require(document.isModified());

  require(page.pages().constantNames("actors").at(1) == "Alina");
  require(page.pages().constantNames("items").contains(2));
  require(page.pages().constantNames("classes").at(1) == "Guardian");

  // The last tab conflicts. The other three must retain both their drafts and original files.
  std::ofstream(tiles) << "[]";
  require(!panel.save(tiles) && !panel.error().empty());
  require(page.pages().constantNames("actors").at(1) == "Alina" && page.pages().constantNames("items").contains(2));
  require(document.isModified() && page.pages().currentModified() && actors->document().isModified() && items->isModified());
  require(read(actorFile) == oldActors && read(itemFile) == oldItems && read(classFile) == oldClasses && read(tiles).empty());

  std::ofstream(tiles) << input->source();
  require(panel.save(tiles) && !panel.isModified());
  require(read(actorFile).at(1).at("name") == "Alina" && read(itemFile).size() == 3);
  require(read(classFile).at(1).at("name") == "Guardian" && read(tiles).at(1).at("flags").at(1) == document.flag(0, 1));
}

void checkActorCatalogues(editor::DatabaseEditor& panel, editor::DatabasePageEditor& page, glacier::render::Renderer& renderer) {
  constexpr int classes = 1;
  constexpr int weapons = 4;
  constexpr int armors = 5;
  panel.showActors(true);
  editor::ActorEditor* actors = nullptr;
  for (const auto& child : panel.children()) {
    if (auto* form = dynamic_cast<editor::ActorEditor*>(child.get())) {
      actors = form;
      break;
    }
  }

  require(actors != nullptr);
  const auto* job = dynamic_cast<glacier::ComboBox*>(actors->findChild("classId"));
  auto* const equipment = dynamic_cast<glacier::TableView*>(actors->findChild("equips"));
  require(job != nullptr && equipment != nullptr);
  const auto check = [&](std::string_view label, std::string_view weapon, std::string_view armor) {
    panel.showActors(true);
    const auto theme = glacier::Theme::defaultTheme();
    renderer.beginFrame(theme);
    actors->render(renderer, theme);
    renderer.endFrame(false);
    require(job->currentText() == label);
    require(equipment->rowCount() == 2);
    require(equipment->cellText(0, 1) == weapon && equipment->cellText(1, 1) == armor);
    require(actors->document().records().front().classId == 1);
  };

  check("0001: Knight", "Sword", "Shield");
  auto hero = actors->document().records().front();
  hero.name = "Draft Hero";
  require(actors->document().update(0, hero));
  require(panel.canUndo());
  equipment->setFocused(true);
  equipment->setSelectedRow(0);
  panel.handle(renderer, {.type = glacier::render::InputEventType::KeyEnter});
  require(actors->editingOverlay() && panel.editingOverlay() && !panel.canUndo());
  panel.undo();
  require(actors->document().records().front().name == "Draft Hero");
  require(!panel.showReference(2, 1, 0) && !panel.reload());
  panel.handle(renderer, {.type = glacier::render::InputEventType::KeyEscape});
  require(!panel.editingOverlay() && panel.canUndo());

  const auto rename = [&](int category, std::string_view label) {
    panel.showCategory(category);
    require(page.pages().category() == category && page.pages().set("/1/name", std::string(label)));
  };

  rename(classes, "Draft Knight");
  rename(weapons, "Draft Sword");
  rename(armors, "Draft Shield");
  check("0001: Draft Knight", "Draft Sword", "Draft Shield");
  require(actors->document().records().front().name == "Draft Hero");
  for (const int category : {classes, weapons, armors}) {
    panel.showCategory(category);
    require(page.pages().undo());
  }

  check("0001: Knight", "Sword", "Shield");
  require(actors->document().isModified() && actors->document().undo() == 0);
  require(actors->document().records().front().name == "Hero" && !panel.isModified());
}

void checkTileFlags(editor::TilesetEditor& page) {
  using editor::Mode;
  // First and last tiles on all nine sheets. Zero is the blank B tile.
  constexpr std::array bases{1, 255, 256, 511, 512, 767, 768, 1023, 1536, 1663, 2048, 2768, 2816, 4304, 4352, 5840, 5888, 8144};

  struct Case {
    Mode mode;
    int mask;
  };

  constexpr std::array cases{
      Case{.mode = Mode::Passage, .mask = 15},  Case{.mode = Mode::Direction, .mask = 1},  Case{.mode = Mode::Direction, .mask = 2}, Case{.mode = Mode::Direction, .mask = 4},
      Case{.mode = Mode::Direction, .mask = 8}, Case{.mode = Mode::Ladder, .mask = 32},    Case{.mode = Mode::Bush, .mask = 64},     Case{.mode = Mode::Counter, .mask = 128},
      Case{.mode = Mode::Damage, .mask = 256},  Case{.mode = Mode::Terrain, .mask = 4096},
  };
  for (const auto base : bases) {
    const int last = base >= 2048 ? base + 47 : base;
    for (const auto& test : cases) {
      page.selectMode(test.mode);
      page.edit(last, false, test.mode == Mode::Direction ? test.mask : 0);
      if (test.mode == Mode::Direction && base >= 2048 && base < 4352) {
        require(!page.document().isModified());
        continue;
      }

      for (int tile = base; tile <= last; ++tile) {
        require(std::cmp_equal(page.flag(tile), test.mask));
      }

      require(page.flag(base - 1) == 0 && page.flag(last + 1) == 0);
      page.undo();
      require(!page.document().isModified() && page.flag(base) == 0 && page.flag(last) == 0);
    }

    page.selectMode(Mode::Passage);
    page.edit(base, true, 0);
    require(page.flag(base) == (base < 1536 ? 16 : 15));
    page.undo();
  }

  page.edit(0, false, 0);
  require(!page.document().isModified());
  page.discard();
}

void checkSheets(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const fs::path& file) {
  using enum glacier::render::InputEventType;
  const auto root = file.parent_path().parent_path();
  const auto folder = root / "img" / "tilesets";
  std::error_code error;
  require(fs::create_directories(folder, error));

  // One opaque red pixel.
  constexpr std::array<unsigned char, 70> png{
      0x89, 0x50, 0x4e, 0x47, 0xd, 0xa,  0x1a, 0xa,  0x0,  0x0,  0x0, 0xd, 0x49, 0x48, 0x44, 0x52, 0x0,  0x0,  0x0,  0x1,  0x0,  0x0,  0x0,  0x1,
      0x8,  0x6,  0x0,  0x0,  0x0, 0x1f, 0x15, 0xc4, 0x89, 0x0,  0x0, 0x0, 0xd,  0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0,
      0x1f, 0x0,  0x5,  0x0,  0x1, 0xff, 0x89, 0x99, 0x3d, 0x1d, 0x0, 0x0, 0x0,  0x0,  0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
  };
  {
    std::ofstream image(folder / "Town.v2.png", std::ios::binary);
    for (const auto byte : png) {
      image.put(static_cast<char>(byte));
    }

    require(image.good());
  }

  ResourceManager::instance()->setBasepath(root.string());
  const auto key = [&](glacier::render::InputEventType type) {
    panel.handle(renderer, {.type = type});
  };
  const auto button = [&](std::string_view name) {
    auto* control = dynamic_cast<glacier::PushButton*>(panel.findChild(name));
    require(control != nullptr);
    return control;
  };

  const auto click = [&](glacier::PushButton* control) {
    require(control->isEnabled() && control->isVisible());
    const auto point = glacier::util::rectCenter(control->geometry());
    const auto press = [&] {
      panel.handle(renderer, {.type = MouseMove, .x = point.x, .y = point.y});
      panel.handle(renderer, {.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true});
      require(control->isPressed() && !panel.editingOverlay());
    };

    const bool checked = control->isChecked();
    press();
    const auto outside = glacier::util::rectCenter(panel.tilesets().grid());
    panel.handle(renderer, {.type = MouseMove, .x = outside.x, .y = outside.y, .leftButtonHeld = true});
    panel.handle(renderer, {.type = MouseUp, .x = outside.x, .y = outside.y, .button = 1});
    require(!control->isPressed() && control->isChecked() == checked && !panel.editingOverlay());
    press();
    key(KeyEscape);
    panel.handle(renderer, {.type = MouseUp, .x = point.x, .y = point.y, .button = 1});
    require(!control->isPressed() && control->isChecked() == checked && !panel.editingOverlay());
    press();
    panel.handle(renderer, {.type = MouseUp, .x = point.x, .y = point.y, .button = 1});
    require(!control->isPressed());
  };

  click(button("tilesetMaximum"));
  require(panel.editingOverlay());
  key(KeyEscape);
  const auto original = read(file);
  for (const auto* slot : {"A1", "A2", "A3", "A4", "A5", "B", "C", "D", "E"}) {
    auto* field = button(std::format("tileset{}", slot));
    require(field->isEnabled() && field->text().empty());
    click(field);
    require(panel.editingOverlay());
    key(KeyDown);
    key(KeyEscape);
    require(!panel.editingOverlay() && !panel.isModified());
  }

  for (const auto* slot : {"A1", "B", "C", "D", "E"}) {
    auto* field = button(std::format("tileset{}", slot));
    click(field);
    key(KeyDown);
    key(KeyEnter);
    require(field->text() == "Town.v2");
  }

  for (const auto* slot : {"A", "B", "C", "D", "E"}) {
    auto* tab = button(std::format("tilesetPage{}", slot));
    click(tab);
    require(tab->isChecked());
  }

  for (int sheet = 0; sheet < 5; ++sheet) {
    panel.undo();
  }

  require(!panel.isModified());
  auto* field = button("tilesetE");
  const auto* page = button("tilesetPageE");
  require(!page->isVisible());
  click(field);
  key(KeyDown);
  panel.tilesets().selectSet(1);
  require(!panel.editingOverlay() && !panel.isModified() && field->text().empty());
  panel.tilesets().selectSet(0);
  click(field);
  key(KeyDown);
  key(KeyEnter);
  require(!panel.editingOverlay() && field->text() == "Town.v2" && page->isVisible() && page->isChecked());
  require(panel.isModified() && panel.canUndo());
  auto expected = original;
  expected.at(1).at("tilesetNames").at(8) = "Town.v2";
  auto staged = original;
  panel.overlayBattleData("Tilesets.json", staged);
  require(staged == expected && read(file) == original);

  // The newly assigned E sheet should supply the first visible flag.
  struct Flag {
    const char* name;
    int mask;
  };

  constexpr std::array flags{
      Flag{.name = "directions", .mask = 2},    Flag{.name = "ladder", .mask = 32},       Flag{.name = "bush", .mask = 64},    Flag{.name = "counter", .mask = 128},
      Flag{.name = "damageFloor", .mask = 256}, Flag{.name = "terrainTag", .mask = 4096}, Flag{.name = "passage", .mask = 15},
  };
  for (const auto& flag : flags) {
    auto* mode = button(flag.name);
    click(mode);
    require(mode->isChecked());
    const auto bounds = panel.tilesets().grid();
    const float middle = bounds.y + (bounds.width / 16);
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      panel.handle(renderer, {.type = type, .x = bounds.x + 1, .y = middle, .button = 1});
    }

    require(std::cmp_equal(panel.tilesets().flag(768), flag.mask));
    panel.undo();
    require(panel.tilesets().flag(768) == 0 && field->text() == "Town.v2");
  }

  const auto grid = panel.tilesets().grid();
  // Drag from both rails across an editable sheet through the complete
  // database event path. Releasing over a tile must not change its flag.
  panel.handle(renderer, {.type = MouseMove, .x = grid.x + 1, .y = grid.y + 1});
  panel.handle(renderer, {.type = MouseWheel, .y = 12, .control = true});
  require(panel.tilesets().zoomPercent() == 400);
  const auto zoomed = panel.tilesets().grid();
  const auto middleCell = glacier::util::rectCenter(zoomed);
  const auto dragRail = [&](float startX, float startY) {
    panel.handle(renderer, {.type = MouseDown, .x = startX, .y = startY, .button = 1});
    panel.handle(renderer, {.type = MouseMove, .x = middleCell.x, .y = middleCell.y, .leftButtonHeld = true});
    panel.handle(renderer, {.type = MouseUp, .x = middleCell.x, .y = middleCell.y, .button = 1});
    auto afterDrag = original;
    panel.overlayBattleData("Tilesets.json", afterDrag);
    require(afterDrag == expected);
  };

  dragRail(zoomed.x + 4, zoomed.bottom() + 4);
  dragRail(zoomed.right() + 4, zoomed.y + 4);
  panel.handle(renderer, {.type = MouseMove, .x = grid.x + 1, .y = grid.y + 1});
  panel.handle(renderer, {.type = MouseWheel, .y = 32, .shift = true});
  panel.handle(renderer, {.type = MouseWheel, .y = 32});
  panel.handle(renderer, {.type = KeyInput, .control = true, .key = glacier::Key::Digit0});
  panel.handle(renderer, {.type = MouseWheel, .y = 32});
  require(panel.tilesets().zoomPercent() == 100);

  panel.handle(renderer, {.type = MouseDown, .x = grid.x + 1, .y = grid.y + 1, .button = 1});
  require(panel.tilesets().flag(768) == 15);
  panel.undo();
  require(panel.tilesets().flag(768) == 0 && field->text() == "Town.v2");

  const auto frame = panel.geometry();
  const auto image = field->geometry();
  const auto tab = page->geometry();
  panel.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  panel.handle(renderer, {.type = MouseMove, .x = 1, .y = 1});
  const auto sheet = panel.tilesets().grid();
  const auto mirrored = [frame](glacier::Rect before, glacier::Rect after) {
    return glacier::util::abs(before.x + after.right() - frame.x - frame.right()) < .01f && before.y == after.y && before.width == after.width;
  };

  require(mirrored(grid, sheet) && mirrored(image, field->geometry()) && mirrored(tab, page->geometry()));
  panel.tilesets().selectMode(editor::Mode::Direction);
  const float middle = sheet.y + (sheet.width / 16);
  panel.handle(renderer, {.type = MouseDown, .x = sheet.x + 1, .y = middle, .button = 1});
  require(panel.tilesets().flag(768) == 2 && panel.tilesets().flag(775) == 0);
  panel.handle(renderer, {.type = MouseDown, .x = sheet.right() - 1, .y = middle, .button = 1});
  require(panel.tilesets().flag(768) == 2 && panel.tilesets().flag(775) == 4);
  panel.undo();
  panel.undo();
  panel.tilesets().selectMode(editor::Mode::Passage);

  panel.setGeometry({.x = 41, .y = 19, .width = 600, .height = 430});
  const float narrow = panel.tilesets().grid().x;
  panel.handle(renderer, {.type = MouseMove, .x = 635, .y = 420});
  panel.handle(renderer, {.type = MouseWheel, .y = -1, .shift = true});
  require(glacier::util::abs(panel.tilesets().grid().x - narrow - 36) < .01f);
  panel.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  panel.setGeometry(frame);
  require(panel.tilesets().grid().x == grid.x && panel.tilesets().flag(768) == 0 && panel.tilesets().flag(775) == 0);
  panel.undo();
  require(!panel.isModified() && field->text().empty() && field->isEnabled() && !page->isVisible());
  panel.undo(true);
  require(panel.isModified() && field->text() == "Town.v2" && page->isVisible());
  require(panel.save(file) && !panel.isModified() && read(file) == expected);

  field->click();
  key(KeyEnter);
  require(!panel.isModified());
  field->click();
  key(KeyHome);
  key(KeyEnter);
  require(field->text().empty() && field->isEnabled() && !page->isVisible() && panel.isModified());
  require(panel.save(file) && read(file) == original);
}

void checkTilesetForm(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const fs::path& file) {
  using enum glacier::render::InputEventType;
  const auto* navigation = dynamic_cast<glacier::JsonLayout*>(panel.findChild("databaseNavigation"));
  const auto* record = dynamic_cast<glacier::JsonLayout*>(panel.findChild("tilesetRecord"));
  require(navigation != nullptr && record != nullptr);
  auto* filter = dynamic_cast<glacier::LineEdit*>(navigation->widget("databaseFilter"));
  auto* byHeader = dynamic_cast<glacier::CheckBox*>(navigation->widget("byHeader"));
  const auto* records = dynamic_cast<glacier::TableView*>(record->findChild("tilesets"));
  const auto* sheet = dynamic_cast<editor::EllipsisButton*>(record->widget("tilesetA1"));
  const auto* label = dynamic_cast<glacier::Label*>(record->widget("tilesetA1Label"));
  auto* note = dynamic_cast<glacier::TextEdit*>(record->widget("tilesetNote"));
  auto* directions = dynamic_cast<glacier::PushButton*>(record->widget("directions"));
  const auto* grid = record->widget("tilesetGrid");
  require(filter != nullptr && byHeader != nullptr && records != nullptr && sheet != nullptr && label != nullptr && note != nullptr && directions != nullptr && grid != nullptr);
  require(records->rowCount() == 2 && label->text() == "A1 (Animation)" && note->wordWrap() && note->geometry().height > 100);
  require(grid->geometry() == panel.tilesets().grid() && sheet->geometry().right() < grid->geometry().x);
  const auto click = [&](glacier::Widget* control) {
    require(control != nullptr && control->isEnabled() && control->isVisible());
    const auto point = glacier::util::rectCenter(control->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      panel.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1});
    }
  };

  const auto frame = panel.geometry();
  panel.setGeometry({.x = 41, .y = 19, .width = 600, .height = 430});
  require(label->text() == "A1" && sheet->geometry().width > 0);
  panel.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  panel.setGeometry(frame);
  require(label->text() == "A1 (Animation)" && label->geometry().x >= sheet->geometry().right() - .01f);
  require(navigation->geometry().x > record->geometry().right() && sheet->geometry().x > panel.tilesets().grid().right());
  require(note->geometry().right() < panel.tilesets().grid().x && grid->geometry() == panel.tilesets().grid());
  filter->setText("0002");
  require(records->rowCount() == 1 && records->selectedRow() == 0 && panel.tilesets().name() == "Town");
  click(byHeader);
  require(byHeader->isChecked() && records->rowCount() == 0);
  require(panel.tilesets().selectedId() == 0 && panel.tilesets().name().empty());
  require(!record->widget("tilesetFields")->isVisible() && !record->widget("tilesetPalette")->isVisible() && !record->widget("tilesetOptions")->isVisible());
  auto* name = dynamic_cast<glacier::LineEdit*>(record->widget("tilesetName"));
  require(name != nullptr);
  panel.tilesets().edit(1, false, 0);
  name->setText("Hidden");
  note->setText("Hidden edit");
  require(!panel.isModified());
  filter->setText("town");
  require(records->rowCount() == 1 && panel.tilesets().selectedId() == 2 && note->text().empty());
  name->setText("C");
  name->setText("City");
  require(panel.tilesets().selectedId() == 2 && panel.tilesets().name() == "City" && records->cellText(0, 0) == "0002: City");
  name->setText("Town");
  require(!panel.isModified());
  click(byHeader);
  filter->setText("");
  require(records->rowCount() == 2 && records->selectedRow() == 1 && panel.tilesets().selectedId() == 2);
  require(record->widget("tilesetFields")->isVisible() && record->widget("tilesetPalette")->isVisible() && record->widget("tilesetOptions")->isVisible());
  click(navigation->widget("categoryTroops"));
  require(panel.showingPage() && !record->isVisible());
  click(navigation->widget("categoryTilesets"));
  require(record->isVisible() && !panel.showingPage());
  click(directions);
  require(directions->isChecked());
  panel.handle(renderer, {.type = MouseLeave});
  require(!directions->isHovered());
  click(record->widget("passage"));
  require(!directions->isChecked() && !panel.isModified());

  auto* kind = dynamic_cast<glacier::ComboBox*>(record->widget("tilesetKind"));
  require(kind != nullptr);
  const int originalKind = kind->currentIndex();
  const int otherKind = originalKind == 0 ? 1 : 0;
  name->setText("Village");
  kind->setCurrentIndex(otherKind);
  panel.undo();
  require(kind->currentIndex() == originalKind && name->text() == "Village" && panel.canRedo());
  panel.tilesets().selectSet(0);
  panel.undo();
  require(panel.tilesets().selectedId() == 2 && name->text() == "Town" && records->cellText(1, 0) == "0002: Town" && !panel.isModified());
  panel.undo(true);
  panel.undo(true);
  require(name->text() == "Village" && kind->currentIndex() == otherKind && panel.isModified());
  panel.undo();
  panel.undo();
  require(!panel.isModified());

  panel.tilesets().selectSet(0);
  click(note);
  require(note->isFocused());
  panel.handle(renderer, {.type = TextInput, .text = "First"});
  panel.handle(renderer, {.type = KeyEnter});
  panel.handle(renderer, {.type = TextInput, .text = "Second"});
  require(note->text() == "First\nSecond" && panel.isModified() && panel.canUndo());
  panel.undo();
  require(note->text() == "First\n" && panel.canRedo());
  panel.undo(true);
  auto expected = read(file);
  expected.at(1).emplace("note", "First\nSecond");
  require(panel.save(file) && !panel.isModified() && read(file) == expected);
  require(panel.reload() && note->text() == "First\nSecond" && !note->canUndo());

  // Identical text in two different records must not carry undo history across.
  click(note);
  panel.handle(renderer, {.type = KeySelectAll});
  panel.handle(renderer, {.type = KeyDelete});
  require(note->text().empty() && note->canUndo());
  panel.tilesets().selectSet(1);
  require(note->text().empty() && !note->canUndo() && !note->canRedo());
  panel.undo();
  require(note->text().empty());
  panel.tilesets().selectSet(0);
  click(dynamic_cast<glacier::PushButton*>(panel.findChild("tilesetCancel")));
  require(note->text() == "First\nSecond" && !panel.isModified());
  panel.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  panel.setGeometry(frame);
}

void checkActorButtons(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const fs::path& fixture) {
  using enum glacier::render::InputEventType;
  panel.showActors(true);
  require(panel.showingActors());
  editor::ActorEditor* actors{};
  for (const auto& child : panel.children()) {
    if (auto* form = dynamic_cast<editor::ActorEditor*>(child.get())) {
      actors = form;
      break;
    }
  }

  require(actors != nullptr && actors->maximum() == 1);
  const auto original = actors->document().copy(0);
  const auto pointer = [&](glacier::render::InputEventType action, glacier::Vec2 point) {
    panel.handle(renderer, {.type = action, .x = point.x, .y = point.y, .button = 1, .clicks = 1, .leftButtonHeld = action == MouseDown});
  };

  const auto press = [&](const char* id) {
    const auto* button = dynamic_cast<glacier::PushButton*>(actors->findChild(id));
    require(button != nullptr && button->isEnabled() && button->isVisible());
    const auto center = glacier::util::rectCenter(button->geometry());
    pointer(MouseMove, center);
    pointer(MouseDown, center);
    require(!panel.editingOverlay() && button->isPressed());
    return center;
  };

  struct Graphic {
    const char* button;
    const char* folder;
    const char* field;
  };

  const auto images = fixture.parent_path() / "img";
  for (const auto& graphic : {
           Graphic{.button = "face", .folder = "faces", .field = "faceName"},
           Graphic{.button = "character", .folder = "characters", .field = "characterName"},
           Graphic{.button = "battler", .folder = "sv_actors", .field = "battlerName"},
       }) {
    std::error_code error;
    const auto folder = images / graphic.folder;
    require(fs::create_directories(folder, error));
    const auto asset = std::string("Preview-") + graphic.button;
    require(fs::copy_file(images / "tilesets/Town.v2.png", folder / (asset + ".png"), error));
    press(graphic.button);
    pointer(MouseUp, {});
    require(!panel.editingOverlay());
    const auto point = press(graphic.button);
    panel.handle(renderer, {.type = FocusLost});
    pointer(MouseUp, point);
    require(!panel.editingOverlay());

    pointer(MouseUp, press(graphic.button));
    require(panel.editingOverlay());
    panel.handle(renderer, {.type = KeyEscape});
    require(!panel.editingOverlay() && actors->document().copy(0) == original);
    pointer(MouseUp, press(graphic.button));
    require(panel.editingOverlay());
    panel.handle(renderer, {.type = TextInput, .text = "Preview"});
    panel.handle(renderer, {.type = KeyDown});
    panel.handle(renderer, {.type = KeyEnter});
    require(!panel.editingOverlay() && panel.isModified());
    require(actors->document().copy(0).at(0).at(graphic.field) == asset);
    panel.undo();
    require(!panel.isModified() && actors->document().copy(0) == original);
  }

  pointer(MouseUp, press("actorListMaximum"));
  require(panel.editingOverlay());
  panel.handle(renderer, {.type = TextInput, .text = "1001"});
  panel.handle(renderer, {.type = KeyEnter});
  require(!panel.editingOverlay() && actors->maximum() == 1001);
  panel.undo();
  require(actors->maximum() == 1 && actors->document().copy(0) == original && !panel.isModified());
}

void checkRecordDrafts(const fs::path& data, glacier::render::Renderer& renderer) {
  using enum glacier::render::InputEventType;
  std::error_code error;
  require(fs::create_directories(data, error) && !error);
  const auto tiles = data / rpgm::files::TILESETS;
  std::ofstream(tiles) << R"([null,{"id":1,"name":"Field","tilesetNames":["","","","","","","","",""],"flags":[]}])";
  std::ofstream(data / rpgm::files::ITEMS) << R"([null,{"id":1,"name":"Herb","price":10,"effects":[]},{"id":2,"name":"Potion","price":50,"effects":[{"code":11,"dataId":0,"value1":0,"value2":50}]}])";
  std::ofstream(data / rpgm::files::ACTORS)
      << R"([null,{"id":1,"name":"Hero","classId":1,"initialLevel":1,"maxLevel":99},{"id":2,"name":"Mage","classId":1,"initialLevel":3,"maxLevel":99,"traits":[{"code":11,"dataId":1,"value":1}]}])";
  rpgm::DatabaseDocuments documents(data);
  editor::DatabaseEditor panel;
  require(panel.tilesets().loadTilesets(tiles, {}, documents.open(tiles)));
  panel.bindDatabase(tiles, nullptr);
  panel.setGeometry({.x = 0, .y = 0, .width = 1280, .height = 720});

  const auto click = [&](glacier::Rect bounds) {
    const auto point = glacier::util::rectCenter(bounds);
    for (const auto action : {MouseMove, MouseDown, MouseUp}) {
      panel.handle(renderer, {.type = action, .x = point.x, .y = point.y, .button = 1, .clicks = 1, .leftButtonHeld = action == MouseDown});
    }
  };

  const auto check = [&](editor::DatabaseCategory category, const char* fieldName, const char* listName, int destination) {
    const int tab = editor::categoryId(category);
    require(panel.showCategory(tab));
    const auto* field = dynamic_cast<const glacier::SpinBox*>(panel.findChild(fieldName));
    const auto* list = dynamic_cast<const glacier::TableView*>(panel.findChild(listName));
    require(field != nullptr && list != nullptr && list->selectedRow() == 0);
    const int original = field->value();
    click(field->geometry());
    panel.handle(renderer, {.type = KeySelectAll, .control = true});
    panel.handle(renderer, {.type = TextInput, .text = "8"});
    require(field->hasPendingChange());
    require(!panel.showReference(tab, 2, 1));
    require(field->hasPendingChange() && field->previewValue() == 8 && list->selectedRow() == 0);
    require(panel.showReference(tab, 2, 0));
    require(field->value() == destination && list->selectedRow() == 1 && panel.isModified());
    click(list->rowRect(0));
    require(list->selectedRow() == 0 && field->value() == 8 && panel.canUndo());
    panel.undo();
    require(!panel.isModified() && field->value() == original);
    panel.undo(true);
    require(panel.isModified() && field->value() == 8);
    panel.undo();

    const auto* maximum = dynamic_cast<const glacier::PushButton*>(panel.findChild(std::string(listName) + "Maximum"));
    require(maximum != nullptr && list->rowCount() == 2);
    click(field->geometry());
    panel.handle(renderer, {.type = KeySelectAll, .control = true});
    panel.handle(renderer, {.type = TextInput, .text = "8"});
    require(field->hasPendingChange());
    click(maximum->geometry());
    require(panel.editingOverlay());
    panel.handle(renderer, {.type = KeyEscape});
    require(!panel.editingOverlay() && field->hasPendingChange() && field->previewValue() == 8 && list->rowCount() == 2);

    click(maximum->geometry());
    require(panel.editingOverlay());
    panel.handle(renderer, {.type = TextInput, .text = "3"});
    panel.handle(renderer, {.type = KeyEnter});
    require(!panel.editingOverlay() && !field->hasPendingChange() && field->value() == 8 && list->rowCount() == 3);
    panel.undo();
    require(list->rowCount() == 2 && panel.isModified());
    click(list->rowRect(0));
    require(list->selectedRow() == 0 && field->value() == 8);
    panel.undo();
    require(field->value() == original && !panel.isModified());
    panel.undo(true);
    panel.undo(true);
    require(list->rowCount() == 3 && panel.isModified());
    click(list->rowRect(0));
    require(list->selectedRow() == 0 && field->value() == 8);
    panel.undo();
    panel.undo();
    require(!panel.isModified());
  };

  check(editor::DatabaseCategory::Actor, "initialLevel", "actorList", 3);
  check(editor::DatabaseCategory::Item, "price", "items", 50);
}

void checkFilteredSlots(const fs::path& data) {
  std::error_code error;
  require(fs::create_directories(data, error) && !error);
  const auto tiles = data / rpgm::files::TILESETS;
  std::ofstream(tiles) << R"([null,{"id":1,"name":"Field","tilesetNames":["","","","","","","","",""],"flags":[]}])";
  std::ofstream(data / rpgm::files::ACTORS) << R"([null,{"name":"Hero","classId":1,"initialLevel":1},null,{"name":"Mage","classId":1,"initialLevel":1}])";
  std::ofstream(data / rpgm::files::ITEMS) << R"([null,{"name":"Herb"},null,{"id":71,"name":"Tonic"},{"id":71,"name":"Potion"}])";
  std::ofstream(data / rpgm::files::SKILLS) << R"([null,{"id":1,"name":"Heal"},null,{"name":"Spark"}])";
  rpgm::DatabaseDocuments documents(data);
  editor::DatabaseEditor panel;
  require(panel.tilesets().loadTilesets(tiles, {}, documents.open(tiles)));
  panel.bindDatabase(tiles, nullptr);
  auto* filter = dynamic_cast<glacier::LineEdit*>(panel.findChild("databaseFilter"));
  require(filter != nullptr);
  const auto check = [&]<class Form>(editor::DatabaseCategory category, const char* query, int slot) {
    require(panel.showCategory(editor::categoryId(category)));
    for (const auto& child : panel.children()) {
      if (const auto* form = dynamic_cast<const Form*>(child.get())) {
        filter->setText(query);
        require(form->selectedSlot() == slot);
        filter->setText("missing record");
        require(form->selectedSlot() == -1);
        filter->setText("");
        return;
      }
    }

    require(false);
  };

  check.operator()<editor::ActorEditor>(editor::DatabaseCategory::Actor, "Mage", 3);
  check.operator()<editor::ItemEditor>(editor::DatabaseCategory::Item, "Potion", 4);
  check.operator()<editor::DatabasePageEditor>(editor::DatabaseCategory::Skill, "Spark", 3);
  require(!panel.isModified());
}

void checkObjectLimits(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const fs::path& data) {
  using enum glacier::render::InputEventType;
  const auto folder = data.parent_path() / "oreconfig";
  std::error_code error;
  fs::create_directories(folder, error);
  require(!error);
  std::ofstream(folder / "config.json")
      << R"({"objectLimits":{"actors":2,"classes":3,"items":2,"tilesets":1,"skills":1,"commonEvents":9,"states":0,"troops":"5","armors":-1,"enemies":18446744073709551615}})";
  const editor::ObjectLimits limits(data);
  require(limits.records(rpgm::files::COMMON_EVENTS) == 9);
  for (const auto file : {rpgm::files::STATES, rpgm::files::TROOPS, rpgm::files::ARMORS, rpgm::files::ENEMIES, rpgm::files::WEAPONS}) {
    require(limits.records(file) == editor::ObjectLimits::UNLIMITED);
  }

  editor::DatabasePages pages;
  pages.setDirectory(data);
  require(pages.select(1) && !pages.setMaximum(4, false) && pages.setMaximum(3, false) && pages.undo());
  require(pages.select(2) && pages.maximum() == 3);
  const auto original = pages.document();
  require(!pages.setMaximum(4, true) && pages.setMaximum(2, true) && !pages.setMaximum(3, true));
  require(pages.undo() && pages.document() == original);

  for (const auto& child : panel.children()) {
    if (auto* actors = dynamic_cast<editor::ActorEditor*>(child.get())) {
      require(!actors->setMaximum(3));
    } else if (auto* items = dynamic_cast<editor::ItemEditor*>(child.get())) {
      require(!items->setMaximum(3));
    }
  }

  const int previous = panel.tilesets().document().maximum();
  panel.tilesets().resizeSets(previous + 1);
  require(panel.tilesets().document().maximum() == previous);
  require(panel.showItems());
  const auto* button = dynamic_cast<const glacier::PushButton*>(panel.findChild("itemsMaximum"));
  require(button != nullptr);
  const auto point = glacier::util::rectCenter(button->geometry());
  for (const auto type : {MouseMove, MouseDown, MouseUp}) {
    panel.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1});
  }

  require(panel.editingOverlay());
  panel.handle(renderer, {.type = TextInput, .text = "3"});
  panel.handle(renderer, {.type = KeyEnter});
  require(panel.editingOverlay());
  panel.handle(renderer, {.type = TextInput, .text = "2"});
  panel.handle(renderer, {.type = KeyEnter});
  require(!panel.editingOverlay() && panel.isModified());
  panel.undo();
}

void checkFilteredNumber(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const glacier::SpinBox& field, const std::string& query, int expected) {
  auto* filter = dynamic_cast<glacier::LineEdit*>(panel.findChild("databaseFilter"));
  require(filter != nullptr && filter->text().empty() && field.hasPendingChange());
  using enum glacier::render::InputEventType;
  const int original = field.value();
  require(panel.canUndo() && !panel.canRedo());
  panel.undo();
  require(!panel.isModified() && field.previewValue() == original && panel.canRedo());
  panel.undo(true);
  require(panel.isModified() && field.previewValue() == expected);

  filter->setText(query);
  require(!field.hasPendingChange() && field.value() == expected && panel.isModified() && panel.canUndo());
  filter->setText("");
  filter->setFocused(true);
  require(filter->handleEvent({.type = TextInput, .text = query}));
  panel.undo();
  require(filter->text().empty() && field.value() == expected && panel.canRedo());
  panel.undo(true);
  require(filter->text() == query && field.value() == expected);
  filter->setFocused(false);
  filter->setText("");

  // Floating docks dispatch shortcuts directly to the editor.
  panel.handle(renderer, {.type = KeyUndo, .control = true});
  require(!panel.isModified() && field.value() == original);
  panel.handle(renderer, {.type = KeyRedo, .control = true});
  require(panel.isModified() && field.value() == expected);
  panel.undo();
  require(!panel.isModified() && field.value() == original);
}

void checkTypeDraft(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer) {
  using enum glacier::render::InputEventType;
  const auto previous = panel.currentCategory();
  require(panel.showCategory(editor::categoryId(editor::DatabaseCategory::Types)));
  auto* name = dynamic_cast<glacier::LineEdit*>(panel.findChild("elementsName"));
  require(name != nullptr && name->text() == "Fire");
  name->setText("Flame");
  require(panel.isModified());

  for (const std::string key : rpgm::SystemTypeList::KEYS) {
    const auto* limit = dynamic_cast<const glacier::SpinBox*>(panel.findChild(key + "Max"));
    require(limit != nullptr && limit->isEnabled());
    const auto original = limit->value();
    const auto point = glacier::util::rectCenter(limit->geometry());
    for (const auto action : {MouseMove, MouseDown, MouseUp}) {
      panel.handle(renderer, {.type = action, .x = point.x, .y = point.y, .button = 1, .clicks = 1, .leftButtonHeld = action == MouseDown});
    }

    require(limit->isFocused());
    panel.handle(renderer, {.type = KeySelectAll, .control = true});
    panel.handle(renderer, {.type = TextInput, .text = "117"});
    require(limit->previewValue() == 117 && panel.canUndo());
    panel.handle(renderer, {.type = KeyUndo, .control = true});
    require(name->text() == "Flame" && limit->previewValue() == original && panel.canRedo());
    panel.handle(renderer, {.type = KeyRedo, .control = true});
    require(name->text() == "Flame" && limit->previewValue() == 117);
    panel.handle(renderer, {.type = KeyEscape});
    require(limit->previewValue() == original && panel.isModified());
  }

  panel.undo();
  require(name->text() == "Fire" && !panel.isModified());
  require(panel.showCategory(previous));
}

void checkSystemDraft(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const fs::path& file) {
  using enum glacier::render::InputEventType;
  const auto previous = panel.currentCategory();
  require(panel.showCategory(editor::categoryId(editor::DatabaseCategory::System)));
  const auto systemFile = file.parent_path() / rpgm::files::SYSTEM;
  auto expected = read(systemFile);
  const auto* pitch = dynamic_cast<const glacier::SpinBox*>(panel.findChild("pitch"));
  require(pitch != nullptr && pitch->value() == 100 && !panel.isModified());
  const auto point = glacier::util::rectCenter(pitch->geometry());
  for (const auto action : {MouseMove, MouseDown, MouseUp}) {
    panel.handle(renderer, {.type = action, .x = point.x, .y = point.y, .button = 1, .clicks = 1, .leftButtonHeld = action == MouseDown});
  }

  require(pitch->isFocused());
  panel.handle(renderer, {.type = KeySelectAll, .control = true});
  panel.handle(renderer, {.type = TextInput, .text = "117"});
  require(pitch->hasPendingChange() && panel.isModified() && read(systemFile) == expected);
  require(panel.canUndo() && !panel.canRedo());
  panel.undo();
  require(!panel.isModified() && pitch->previewValue() == 100 && panel.canRedo());
  panel.undo(true);
  require(panel.isModified() && pitch->previewValue() == 117);
  require(panel.save(file));
  expected.at("titleBgm").at("pitch") = 117;
  require(!panel.isModified() && read(systemFile) == expected);
  const auto* form = pitch->parentWidget();
  while (form != nullptr && form->findChild("value") == nullptr) {
    form = form->parentWidget();
  }

  require(form != nullptr);
  const auto* name = dynamic_cast<const glacier::LineEdit*>(form->findChild("value"));
  require(name != nullptr && name->text() == "Theme");
  const auto center = glacier::util::rectCenter(name->geometry());
  for (const auto action : {MouseMove, MouseDown, MouseUp}) {
    panel.handle(renderer, {.type = action, .x = center.x, .y = center.y, .button = 1, .clicks = 1, .leftButtonHeld = action == MouseDown});
  }

  panel.handle(renderer, {.type = KeySelectAll, .control = true});
  panel.handle(renderer, {.type = TextInput, .text = "Opening"});
  require(panel.isModified() && panel.canUndo() && name->text() == "Opening");
  panel.undo();
  require(!panel.isModified() && name->text() == "Theme" && panel.canRedo());
  panel.undo(true);
  require(name->text() == "Opening");
  panel.handle(renderer, {.type = KeyEscape});
  require(!panel.isModified() && name->text() == "Theme" && !name->canRedo());
  panel.undo();
  require(panel.isModified() && pitch->value() == 100);
  panel.undo(true);
  require(!panel.isModified() && pitch->value() == 117 && read(systemFile) == expected);
  require(panel.showCategory(previous));
}

void checkSkillDraft(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const fs::path& file) {
  using enum glacier::render::InputEventType;
  require(panel.showCategory(2));
  const auto* cost = dynamic_cast<const glacier::SpinBox*>(panel.findChild("mpCost"));
  require(cost != nullptr && cost->value() == 4);
  const auto skills = file.parent_path() / rpgm::files::SKILLS;
  auto expected = read(skills);
  const auto click = [&](glacier::Rect bounds) {
    const auto point = glacier::util::rectCenter(bounds);
    for (const auto action : {MouseMove, MouseDown, MouseUp}) {
      panel.handle(renderer, {.type = action, .x = point.x, .y = point.y, .button = 1, .clicks = 1, .leftButtonHeld = action == MouseDown});
    }
  };

  const auto typeCost = [&](const char* value) {
    click(cost->geometry());
    require(cost->isFocused());
    panel.handle(renderer, {.type = KeySelectAll, .control = true});
    panel.handle(renderer, {.type = TextInput, .text = value});
  };

  typeCost("412");
  checkFilteredNumber(panel, renderer, *cost, "Heal", 412);
  typeCost("004");
  require(!panel.isModified());
  typeCost("412");
  require(cost->hasPendingChange() && cost->value() == 4 && panel.isModified());
  panel.handle(renderer, {.type = KeyEscape});
  require(!panel.isModified() && read(skills) == expected);

  typeCost("412");
  editor::EditorExit prompt;
  prompt.inspect = [&] {
    return editor::EditorExit::State{.project = "Skill Test", .modified = panel.isModified()};
  };
  prompt.save = [&] {
    require(panel.save(file));
    return std::string{};
  };

  require(prompt.handle({.type = Quit}, panel.geometry(), false) && prompt.active());
  require(prompt.handle({.type = KeyEscape}, panel.geometry()));
  require(panel.isModified() && cost->hasPendingChange() && read(skills) == expected);
  require(prompt.handle({.type = Quit}, panel.geometry(), false) && prompt.active());
  require(prompt.handle({.type = KeyEnter}, panel.geometry()) && prompt.confirmed());
  expected.at(1).at("mpCost") = 412;
  require(!panel.isModified() && read(skills) == expected);

  typeCost("413");
  const auto* records = dynamic_cast<const glacier::TableView*>(panel.findChild("records"));
  require(records != nullptr && records->rowCount() == 2);
  click(records->rowRect(1));
  require(records->selectedRow() == 1 && panel.isModified() && panel.save(file));
  expected.at(1).at("mpCost") = 413;
  require(read(skills) == expected && !panel.isModified());
}

void checkItemDraft(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const fs::path& file) {
  using enum glacier::render::InputEventType;
  require(panel.showItems(1));
  const auto* price = dynamic_cast<const glacier::SpinBox*>(panel.findChild("price"));
  require(price != nullptr && price->value() == 10);
  const auto items = file.parent_path() / rpgm::files::ITEMS;
  auto expected = read(items);
  const auto click = [&](const glacier::Object* object) {
    const auto* widget = dynamic_cast<const glacier::Widget*>(object);
    require(widget != nullptr && widget->isVisible());
    const auto point = glacier::util::rectCenter(widget->geometry());
    for (const auto action : {MouseMove, MouseDown, MouseUp}) {
      panel.handle(renderer, {.type = action, .x = point.x, .y = point.y, .button = 1, .clicks = 1, .leftButtonHeld = action == MouseDown});
    }
  };

  const auto typePrice = [&](const char* value) {
    click(price);
    require(price->isFocused());
    panel.handle(renderer, {.type = KeySelectAll, .control = true});
    panel.handle(renderer, {.type = TextInput, .text = value});
  };

  int saves = 0;
  const auto connection = panel.applied.connectScoped([&] {
    require(panel.isModified() && panel.save(file));
    ++saves;
  });

  typePrice("412");
  checkFilteredNumber(panel, renderer, *price, "Herb", 412);
  typePrice("010");
  require(!panel.isModified());
  typePrice("412");
  require(panel.isModified() && price->value() == 10 && read(items) == expected);
  panel.handle(renderer, {.type = KeyEscape});
  require(!panel.isModified());
  typePrice("412");
  click(panel.findChild("databaseApply"));
  expected.at(1).at("price") = 412;
  require(saves == 1 && read(items) == expected && !panel.isModified());

  typePrice("413");
  click(panel.findChild("categoryTroops"));
  require(!panel.showingItems() && panel.isModified() && read(items) == expected);
  require(panel.showItems(1) && price->value() == 413);
  typePrice("414");
  click(panel.findChild("tilesetCancel"));
  require(!panel.isModified() && price->value() == 412 && read(items) == expected);

  typePrice("415");
  editor::EditorExit prompt;
  prompt.inspect = [&] {
    return editor::EditorExit::State{.project = "Herb Garden", .modified = panel.isModified()};
  };
  prompt.save = [&] {
    require(panel.isModified() && panel.save(file));
    return std::string{};
  };

  require(prompt.handle({.type = Quit}, panel.geometry(), false) && prompt.active());
  require(prompt.handle({.type = KeyEscape}, panel.geometry()));
  require(!prompt.active() && !prompt.confirmed() && panel.isModified() && price->value() == 412 && read(items) == expected);
  require(prompt.handle({.type = Quit}, panel.geometry(), false) && prompt.active());
  require(prompt.handle({.type = KeyEnter}, panel.geometry()) && prompt.confirmed());
  expected.at(1).at("price") = 415;
  require(!panel.isModified() && read(items) == expected);

  typePrice("416");
  panel.handle(renderer, {.type = KeySave, .control = true});
  expected.at(1).at("price") = 416;
  require(saves == 2 && read(items) == expected);

  typePrice("417");
  click(panel.findChild("databaseAccept"));
  expected.at(1).at("price") = 417;
  require(saves == 3 && read(items) == expected && !panel.isModified());

  panel.showActors(true);
  require(panel.showingActors());
  const auto actors = file.parent_path() / rpgm::files::ACTORS;
  const auto hero = read(actors);
  for (const auto* id : {"initialLevel", "maxLevel", "faceIndex"}) {
    const auto* field = dynamic_cast<const glacier::SpinBox*>(panel.findChild(id));
    require(field != nullptr && field->isEnabled());
    const auto original = field->value();
    click(field);
    panel.handle(renderer, {.type = KeySelectAll, .control = true});
    panel.handle(renderer, {.type = TextInput, .text = "5"});
    require(panel.isModified() && field->value() == original && read(actors) == hero);
    click(panel.findChild("tilesetCancel"));
    require(!panel.isModified() && field->value() == original && read(actors) == hero);
  }

  const auto* level = dynamic_cast<const glacier::SpinBox*>(panel.findChild("initialLevel"));
  require(level != nullptr);
  click(level);
  panel.handle(renderer, {.type = KeySelectAll, .control = true});
  panel.handle(renderer, {.type = TextInput, .text = "6"});
  checkFilteredNumber(panel, renderer, *level, "Hero", 6);
  click(level);
  panel.handle(renderer, {.type = KeySelectAll, .control = true});
  panel.handle(renderer, {.type = TextInput, .text = "6"});
  panel.handle(renderer, {.type = KeySave, .control = true});
  require(saves == 4 && !panel.isModified() && read(actors).at(1).at("initialLevel") == 6);
}

void checkNavigation(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const fs::path& file) {
  using enum glacier::render::InputEventType;
  constexpr std::array categories{
      "categoryActors", "categoryClasses",       "categorySkills",     "categoryItems",    "categoryWeapons",       "categoryArmors", "categoryEnemies",
      "categoryTroops", "categoryStates",        "categoryAnimations", "categoryTilesets", "categoryCommonEvents",  "categorySystem", "categoryTypes",
      "categoryTerms",  "categoryGameConstants", "categoryTemplates",  "categoryMappings", "categoryDocumentation", "categoryLocale",
  };

  const auto* navigation = dynamic_cast<const glacier::JsonLayout*>(panel.findChild("databaseNavigation"));
  require(navigation != nullptr);
  const auto send = [&](glacier::render::InputEventType type, glacier::Vec2 point) {
    panel.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = type != MouseUp});
  };

  const auto press = [&](const glacier::Widget& widget) {
    const auto center = glacier::util::rectCenter(widget.geometry());
    send(MouseMove, center);
    send(MouseDown, center);
    require(widget.isPressed());
    return center;
  };

  const auto outside = glacier::util::rectCenter(panel.geometry());
  for (const bool extensions : {false, true}) {
    if (extensions) {
      std::error_code error;
      require(fs::create_directory(file.parent_path().parent_path() / "oreconfig", error));
      panel.bindDatabase(file, nullptr);
    }

    for (const auto direction : {glacier::LayoutDirection::LeftToRight, glacier::LayoutDirection::RightToLeft}) {
      panel.setLayoutDirection(direction);
      panel.setGeometry({.x = 0, .y = 0, .width = 1280, .height = 780});
      for (std::size_t index = 0; index < categories.size(); ++index) {
        const auto* tab = dynamic_cast<const glacier::PushButton*>(navigation->widget(categories.at(index)));
        const int category = static_cast<int>(index);
        const bool visible = extensions || category < editor::DatabasePages::STANDARD_CATEGORIES;
        require(tab != nullptr && tab->isVisible() == visible && panel.categoryAvailable(category) == visible);
        if (!visible) {
          continue;
        }

        const int previous = panel.currentCategory();
        (void)press(*tab);
        require(panel.currentCategory() == previous);
        send(MouseMove, outside);
        send(MouseUp, outside);
        require(!tab->isPressed() && panel.currentCategory() == previous);
        const auto hit = press(*tab);
        send(MouseUp, hit);
        require(!tab->isPressed() && tab->isChecked() && tab->isFocused() && panel.currentCategory() == category);
        require(panel.categoryTitle() == tab->text() && !panel.isModified());
      }

      const auto* header = dynamic_cast<const glacier::CheckBox*>(navigation->widget("byHeader"));
      require(header != nullptr && !header->isChecked());
      (void)press(*header);
      send(MouseUp, outside);
      require(!header->isChecked() && !header->isPressed());
      const auto hit = press(*header);
      panel.handle(renderer, {.type = FocusLost});
      send(MouseUp, hit);
      require(!header->isChecked() && !header->isPressed());
      (void)press(*header);
      panel.handle(renderer, {.type = KeyEscape});
      send(MouseUp, hit);
      require(!header->isChecked() && !header->isPressed());
      (void)press(*header);
      panel.handle(renderer, {.type = MouseMove, .x = hit.x, .y = hit.y, .leftButtonHeld = false});
      send(MouseUp, hit);
      require(!header->isChecked() && !header->isPressed());
      send(MouseUp, press(*header));
      require(header->isChecked());
      panel.handle(renderer, {.type = KeySpace});
      require(!header->isChecked());

      const auto* group = dynamic_cast<const glacier::HeaderedGroupBox*>(navigation->widget("filterGroup"));
      const auto* field = navigation->widget("databaseFilter");
      require(group != nullptr && field != nullptr && group->isChecked());
      const auto title = group->geometry();
      const glacier::Vec2 toggle{.x = title.x + 24, .y = title.y + 10};
      for (const bool enabled : {false, true}) {
        send(MouseDown, toggle);
        send(MouseUp, toggle);
        require(group->isChecked() == enabled && field->isEnabled() == enabled && header->isEnabled() == enabled);
      }
    }
  }
}

void checkBattlebacks(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer, const fs::path& fixture) {
  using enum glacier::render::InputEventType;
  std::error_code error;
  const auto system = fixture / rpgm::files::SYSTEM;
  const auto original = read(system);
  const auto troops = read(fixture / rpgm::files::TROOPS);
  for (const auto* folder : {"battlebacks1", "battlebacks2"}) {
    const auto path = fixture.parent_path() / "img" / folder;
    require(fs::create_directories(path, error));
    require(fs::copy_file(fixture.parent_path() / "img/tilesets/Town.v2.png", path / (std::string_view(folder) == "battlebacks1" ? "Floor.png" : "Sky.png"), error));
  }

  editor::DatabasePageEditor* page{};
  for (const auto& child : panel.children()) {
    if (auto* candidate = dynamic_cast<editor::DatabasePageEditor*>(child.get())) {
      page = candidate;
      break;
    }
  }

  require(page != nullptr);
  std::string back;
  std::string front;
  const auto connection = page->imagePairRequested.connectScoped([&](const std::string& floor, const std::string& overlay, std::string first, std::string second) {
    require(floor == "battlebacks1" && overlay == "battlebacks2");
    back = std::move(first);
    front = std::move(second);
  });

  const auto open = [&](std::string_view id) {
    const auto* button = dynamic_cast<glacier::PushButton*>(panel.findChild(id));
    require(button != nullptr && button->isVisible() && button->isEnabled());
    const auto point = glacier::util::rectCenter(button->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      panel.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1});
    }

    require(panel.editingOverlay());
  };

  const auto key = [&](glacier::render::InputEventType type) {
    panel.handle(renderer, {.type = type});
  };

  require(panel.showCategory(7));
  open("changeBackground");
  key(KeyEscape);
  require(!panel.editingOverlay() && !panel.isModified());

  require(panel.showCategory(12));
  open("battleImages");
  key(KeyDown);
  key(KeyTab);
  key(KeyDown);
  key(KeyEnter);
  require(!panel.editingOverlay());
  auto expected = original;
  expected.at("battleback1Name") = "Floor";
  expected.at("battleback2Name") = "Sky";
  require(page->pages().document() == expected && panel.isModified());

  require(panel.showCategory(7));
  open("changeBackground");
  require(back == "Floor" && front == "Sky");
  key(KeyUp);
  key(KeyEscape);
  open("changeBackground");
  require(back == "Floor" && front == "Sky");
  key(KeyEnter);

  require(panel.showCategory(12));
  panel.undo();
  require(!panel.isModified() && page->pages().document() == original);

  require(panel.showCategory(7));
  open("changeBackground");
  require(back.empty() && front.empty());
  key(KeyDown);
  key(KeyEnter);
  require(!panel.isModified() && page->pages().document() == troops);

  require(panel.showCategory(12));
  panel.undo(true);
  require(page->pages().document() == expected);

  require(panel.showCategory(7));
  open("changeBackground");
  require(back == "Floor" && front.empty());
  key(KeyTab);
  key(KeyDown);
  key(KeyEnter);

  require(panel.showCategory(12));
  panel.undo();

  require(panel.showCategory(7));
  open("changeBackground");
  require(back.empty() && front.empty());
  key(KeyEscape);
  require(!panel.isModified() && read(system) == original && read(fixture / rpgm::files::TROOPS) == troops);
}

void checkClippedOption(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer) {
  using enum glacier::render::InputEventType;
  panel.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  require(panel.showCategory(12));
  panel.setGeometry({.x = 0, .y = 0, .width = 680, .height = 720});
  const auto* followers = dynamic_cast<const glacier::CheckBox*>(panel.findChild("optFollowers"));
  require(followers != nullptr && followers->isVisible() && !followers->isChecked());
  const auto bounds = followers->geometry();
  const auto point = glacier::util::rectCenter(bounds);
  const float edge = panel.geometry().right();
  require(bounds.x < edge - 10 && bounds.right() > edge + 10);
  panel.handle(renderer, {.type = MouseDown, .x = edge - 10, .y = point.y, .button = 1, .leftButtonHeld = true});
  require(followers->isPressed());
  panel.handle(renderer, {.type = MouseUp, .x = edge + 10, .y = point.y, .button = 1});
  require(!followers->isPressed() && !followers->isChecked() && !panel.isModified());
  panel.handle(renderer, {.type = MouseDown, .x = edge - 10, .y = point.y, .button = 1, .leftButtonHeld = true});
  panel.handle(renderer, {.type = MouseUp, .x = edge - 10, .y = point.y, .button = 1});
  require(followers->isChecked() && panel.isModified());
  panel.undo();
  require(!followers->isChecked() && !panel.isModified());
}

void checkDatabaseFrame(editor::DatabaseEditor& panel, glacier::render::Renderer& renderer) {
  using enum glacier::render::InputEventType;
  const auto* frame = dynamic_cast<const glacier::JsonLayout*>(panel.findChild("databaseFrame"));
  const auto* navigation = dynamic_cast<const glacier::JsonLayout*>(panel.findChild("databaseNavigation"));
  const auto* record = &panel.tilesets();
  require(frame != nullptr && navigation != nullptr);
  const auto* columns = frame->widget("databaseColumns");
  const auto* divider = frame->widget("databaseDivider");
  const auto* footer = frame->widget("databaseFooter");
  const auto* sidebar = frame->widget("navigationArea");
  const auto* editorArea = frame->widget("editorArea");
  require(columns != nullptr && divider != nullptr && footer != nullptr && sidebar != nullptr && editorArea != nullptr);
  const auto* apply = dynamic_cast<const glacier::PushButton*>(frame->widget("databaseApply"));
  const auto* ok = dynamic_cast<const glacier::PushButton*>(frame->widget("databaseAccept"));
  const auto* cancel = dynamic_cast<const glacier::PushButton*>(frame->widget("tilesetCancel"));
  require(apply != nullptr && ok != nullptr && cancel != nullptr);

  const auto check = [&] {
    require(columns->geometry().bottom() <= divider->geometry().y && divider->geometry().bottom() <= footer->geometry().y);
    require(navigation->geometry() == sidebar->geometry() && record->geometry() == editorArea->geometry());
    require(panel.isRightToLeft() ? record->geometry().right() < navigation->geometry().x : navigation->geometry().right() < record->geometry().x);
    const auto row = footer->geometry();
    for (const auto* button : {ok, apply, cancel}) {
      const auto rect = button->geometry();
      require(rect.width > 0 && rect.height > 0 && !button->text().empty());
      require(row.contains(rect.pos()) && row.contains({.x = rect.right(), .y = rect.bottom()}));
    }
  };

  const auto full = panel.geometry();
  check();
  int applied = 0;
  const auto connection = panel.applied.connectScoped([&applied] {
    ++applied;
  });
  for (const auto direction : {glacier::LayoutDirection::RightToLeft, glacier::LayoutDirection::LeftToRight}) {
    panel.setGeometry({.x = 41, .y = 19, .width = 600, .height = 430});
    panel.setLayoutDirection(direction);
    panel.handle(renderer, {.type = MouseMove, .x = 45, .y = 30});
    check();
    const auto original = sidebar->geometry();
    const auto action = apply->geometry();
    const auto point = glacier::util::rectCenter(original);
    panel.handle(renderer, {.type = MouseMove, .x = point.x, .y = point.y});
    panel.handle(renderer, {.type = MouseWheel, .y = -1, .shift = true});
    panel.handle(renderer, {.type = MouseWheel, .y = -1});
    check();
    const float scroll = panel.isRightToLeft() ? 36.F : -36.F;
    require(glacier::util::abs(sidebar->geometry().x - original.x - scroll) < .01F && sidebar->geometry().y == original.y - 36);
    require(apply->geometry() == action);
    const auto hit = glacier::util::rectCenter(action);
    panel.handle(renderer, {.type = MouseMove, .x = hit.x, .y = hit.y});
    require(apply->isHovered());
    panel.handle(renderer, {.type = MouseDown, .x = hit.x, .y = hit.y, .button = 1});
    panel.handle(renderer, {.type = MouseUp, .x = hit.x, .y = hit.y, .button = 1});
    panel.handle(renderer, {.type = MouseLeave});
    require(!apply->isHovered());
    panel.setGeometry(full);
    check();
  }

  require(applied == 2 && !panel.isModified());
  int accepted = 0;
  int rejected = 0;
  const auto finished = panel.finished.connectScoped([&](bool saved) {
    if (saved) {
      ++accepted;
    } else {
      ++rejected;
    }
  });

  const auto click = [&](const glacier::PushButton& button) {
    const auto point = glacier::util::rectCenter(button.geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      panel.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1});
    }
  };

  panel.tilesets().edit(1, false, 0);
  require(panel.isModified());
  click(*ok);
  require(panel.isModified() && applied == 3 && accepted == 0 && rejected == 0);
  click(*cancel);
  require(!panel.isModified() && applied == 3 && accepted == 0 && rejected == 1);
  click(*ok);
  require(applied == 4 && accepted == 1 && rejected == 1);
}

void checkMarkerGlow() {
  // One opaque point beside a solid neighbour. Only the point should glow.
  std::vector<std::uint8_t> pixels(40UZ * 50 * 4);
  pixels.at((((5 * 40) + 5) * 4) + 3) = 255;
  for (size_t row = 0; row < 10; ++row) {
    pixels.at(((((row * 40) + 10) * 4) + 3)) = 255;
  }

  const auto atlas = glacier::Image::fromRGBA8(40, 50, pixels);
  const auto glow = editor::TileMarkerGlow::trace(atlas, 0, 3, {});
  require(glow.width() == 16 && glow.height() == 16);
  const auto alpha = [&](size_t column, size_t row) {
    return glow.rgba8().subspan((((row * 16) + column) * 4) + 3).front();
  };
  require(alpha(8, 8) > alpha(8, 9) && alpha(8, 9) > alpha(8, 10));
  require(alpha(8, 9) == alpha(9, 8) && alpha(8, 9) == alpha(7, 8));
  require(alpha(0, 0) == 0 && alpha(13, 8) == 0);
}

void checkTileScrollBars() {
  using enum glacier::render::InputEventType;
  constexpr glacier::Rect frame{.x = 20, .y = 10, .width = 320, .height = 200};
  editor::TilesetViewport view;
  const auto& horizontal = view.horizontal();
  const auto& vertical = view.vertical();
  view.layout(frame, 2);
  require(!horizontal.isVisible() && !vertical.isVisible());
  view.layout(frame, 32);
  require(!horizontal.isVisible() && vertical.isVisible());
  require(view.grid().right() == vertical.geometry().x);
  const auto center = glacier::util::rectCenter(view.grid());
  require(view.handle({.type = MouseWheel, .y = 12, .control = true}, center));
  require(view.percent() == 400 && horizontal.isVisible() && vertical.isVisible());
  view.scroll(-128, -128);

  const auto drag = [&](const glacier::ScrollBar& bar, glacier::Vec2 end) {
    const auto start = glacier::util::rectCenter(bar.thumbRect());
    require(!view.grid().contains(start));
    require(view.handleBar({.type = MouseDown, .x = start.x, .y = start.y, .button = 1}) && bar.isPressed());
    require(view.handleBar({.type = MouseMove, .x = center.x, .y = center.y, .leftButtonHeld = true}));
    require(bar.value() > 0 && bar.isPressed());
    require(view.handleBar({.type = MouseUp, .x = end.x, .y = end.y, .button = 1}));
    require(!bar.isPressed() && bar.value() == bar.maximum());
  };

  drag(horizontal, {.x = frame.right() + 100, .y = center.y});
  require(vertical.value() == 0);
  drag(vertical, {.x = center.x, .y = frame.bottom() + 100});
  require(std::abs(view.tile({.x = view.grid().right(), .y = view.grid().bottom()}).y - 32.F) < .001F);
  view.layout(frame, 32, true);
  require(vertical.geometry().x == frame.x && view.grid().x == vertical.geometry().right());
  require(std::abs(horizontal.thumbRect().right() - view.grid().right()) < .001F);

  const auto thumb = glacier::util::rectCenter(vertical.thumbRect());
  require(view.handleBar({.type = MouseDown, .x = thumb.x, .y = thumb.y, .button = 1}));
  require(view.handleBar({.type = KeyEscape}) && !vertical.isPressed());
  require(view.handleBar({.type = MouseDown, .x = thumb.x, .y = thumb.y, .button = 1}));
  require(view.handleBar({.type = MouseMove, .x = center.x, .y = center.y, .leftButtonHeld = false}) && !vertical.isPressed());
  view.layout(frame, 1, true);
  require(!vertical.isVisible() && vertical.value() == 0 && horizontal.isVisible());
  require(view.handle({.type = KeyInput, .control = true, .key = glacier::Key::Digit0}, center));
  require(!horizontal.isVisible() && horizontal.value() == 0 && !vertical.isVisible());
  view.layout(frame, 0);
  require(!horizontal.isVisible() && !vertical.isVisible());
}

void checkTileZoom() {
  using enum glacier::render::InputEventType;
  editor::TilesetViewport view;
  view.layout({.x = 20, .y = 10, .width = 320, .height = 200}, 32);
  constexpr glacier::Vec2 point{.x = 132, .y = 78};
  const auto original = view.tile(point);
  require(view.handle({.type = MouseWheel, .y = .5F, .control = true}, point) && view.percent() == 100);
  require(view.handle({.type = MouseWheel, .y = .5F, .control = true}, point) && view.percent() == 125);
  require(std::abs(view.tile(point).x - original.x) < .001F && std::abs(view.tile(point).y - original.y) < .001F);
  require(view.handle({.type = MouseWheel, .y = -1, .shift = true}, point) && view.tile(point).x > original.x);
  require(view.handle({.type = MouseWheel, .y = -1}, point) && view.tile(point).y > original.y);
  require(view.handle({.type = MouseWheel, .y = 32, .control = true}, point) && view.percent() == 400);
  require(view.handle({.type = MouseWheel, .y = .5F, .control = true}, point));
  require(view.handle({.type = MouseWheel, .y = -1, .control = true}, point) && view.percent() == 375);
  require(view.handle({.type = MouseWheel, .y = -32, .control = true}, point) && view.percent() == 25);
  require(view.handle({.type = MouseWheel, .y = -.5F, .control = true}, point));
  require(view.handle({.type = MouseWheel, .y = 1, .control = true}, point) && view.percent() == 50);
  require(view.handle({.type = KeyInput, .control = true, .key = glacier::Key::Digit0}, point) && view.percent() == 100);
  require(!view.handle({.type = MouseWheel, .y = 1, .control = true}, {}));

  for (const auto interruption : {MouseWheel, FocusLost, MouseLeave}) {
    require(view.handle({.type = MouseWheel, .y = .5F, .control = true}, point));
    if (interruption == MouseWheel) {
      require(view.handle({.type = MouseWheel, .y = -1}, point));
    } else {
      require(!view.handleBar({.type = interruption}));
    }

    require(view.handle({.type = MouseWheel, .y = .5F, .control = true}, point) && view.percent() == 100);
    require(view.handle({.type = KeyInput, .control = true, .key = glacier::Key::Digit0}, point));
  }
}

} // namespace

namespace {
void checkTilesetNames(const fs::path& root) {
  const auto file = rpgm::files::dataFile(root, rpgm::files::TILESETS);
  std::ofstream(file)
      << R"([null,null,{"id":7,"name":"Coast","tilesetNames":["","","","","","","","",""],"flags":[]},{"id":7,"name":"Second","tilesetNames":["","","","","","","","",""],"flags":[]}])";
  Database database(root.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(root);
  editor::TilesetController controller;
  require(controller.load(file, database.documents->open(file)));
  require(database.tilesetName(7) == "Coast" && database.tilesetName(2) == Database::INVALID_DATA_NAME);
  auto& imported = controller.document();
  imported.setName(0, "Shore");
  imported.setName(1, "Other");
  require(database.tilesetName(7) == "Shore");
  imported.undo(1);
  imported.undo(0);
  require(database.tilesetName(7) == "Coast");
  imported.undo(0, true);
  require(database.tilesetName(7) == "Shore");
  imported.discard();
  require(database.tilesetName(7) == "Coast");

  std::ofstream(file) << R"([null,{"id":1,"name":"Town","tilesetNames":["","","","","","","","",""],"flags":[]}])";
  require(controller.reload() && database.tilesetName(7) == Database::INVALID_DATA_NAME && database.tilesetName(1) == "Town");
  auto& current = controller.document();
  current.setMaximum(2, 0);
  current.setName(1, "Field");
  require(database.tilesetName(2) == "Field");
  current.setMaximum(1, 1);
  require(database.tilesetName(2) == Database::INVALID_DATA_NAME);
  current.undo(0);
  require(database.tilesetName(2) == "Field");
  current.discard();
  require(database.tilesetName(2) == Database::INVALID_DATA_NAME);
}

void checkTilesetController(const fs::path& root) {
  const auto file = rpgm::files::dataFile(root, rpgm::files::TILESETS);
  constexpr std::string_view original = R"([null,{"name":"Field","tilesetNames":["","","","","","","","",""],"flags":[],"plugin":7}])";
  std::ofstream(file) << original;
  rpgm::DatabaseDocuments documents(root);
  const auto input = documents.open(file);
  std::ofstream(file) << "[]";
  editor::TilesetController controller;
  require(controller.load(file, input));
  controller.document().setName(0, "Forest");
  require(!controller.reload() && controller.document().isModified());
  require(controller.document().records().front().name == "Forest");

  std::string error;
  {
    rpgm::DatabaseSave conflict;
    require(!controller.stage(conflict, error) && !error.empty() && read(file).empty());
  }

  std::ofstream(file) << original;
  {
    rpgm::DatabaseSave aborted;
    require(controller.stage(aborted, error));
    require(controller.document().isModified() && read(file).at(1).at("name") == "Field");
    std::ofstream(file) << "[]";
    require(!aborted.commit() && controller.document().isModified() && read(file).empty());
  }

  std::ofstream(file) << original;
  {
    rpgm::DatabaseSave abandoned;
    require(controller.stage(abandoned, error));
  }

  require(controller.document().isModified() && read(file).at(1).at("name") == "Field");
  std::ofstream(file) << " " << original;
  rpgm::DatabaseSave batch;
  require(controller.stage(batch, error) && batch.commit());
  const auto saved = read(file);
  require(!controller.document().isModified() && saved.at(1).at("name") == "Forest" && saved.at(1).at("plugin") == 7);
  controller.document().setName(0, "Hill");
  rpgm::DatabaseSave again;
  require(controller.stage(again, error) && again.commit() && read(file).at(1).at("name") == "Hill");
  std::ofstream(file) << original;
  require(controller.reload() && controller.document().records().front().name == "Field");

  auto& model = controller.document();
  model.setNote(0, "Staged");
  model.setFlags(0, 7, 1, 32);
  rpgm::DatabaseSave staged;
  require(controller.stage(staged, error));
  model.setFlags(0, 7, 1, 0);
  require(staged.commit() && model.isModified() && model.flag(0, 7) == 0);
  const auto written = read(file).at(1);
  require(written.at("flags").at(7) == 32 && written.at("note") == "Staged" && written.at("plugin") == 7);
  model.undo(0);
  require(!model.isModified() && model.flag(0, 7) == 32);
  model.undo(0, true);
  require(model.isModified() && model.flag(0, 7) == 0);
  model.discard();
  require(!model.isModified() && model.flag(0, 7) == 32);

  model.setMaximum(3, 0);
  model.setSheet(2, 1, "Trees");
  rpgm::DatabaseSave grown;
  require(controller.stage(grown, error));
  model.setMaximum(1, 0);
  require(grown.commit() && model.isModified() && model.savedMaximum() == 3);
  model.undo(0);
  require(!model.isModified() && model.records().back().sheets.at(1) == "Trees");

  model.setName(0, "Staged");
  rpgm::DatabaseSave previous;
  require(controller.stage(previous, error) && controller.reload());
  controller.document().setName(0, "Replacement");
  require(previous.commit() && controller.document().isModified());
  require(controller.document().records().front().name == "Replacement" && read(file).at(1).at("name") == "Staged");
  rpgm::DatabaseSave stale;
  require(!controller.stage(stale, error));
}

} // namespace

int main() {
  checkMarkerGlow();
  checkTileZoom();
  checkTileScrollBars();
  using enum glacier::render::InputEventType;
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-battle-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto data = root / "data";
  require(!ec && fs::create_directories(data, ec));
  checkTilesetNames(root);
  checkTilesetController(root);
  checkFilteredSlots(root / "slots" / "data");
  rpgm::DatabaseDocuments documents(data);
  require(rpgm::files::mapName(1) == "Map001.json" && rpgm::files::mapName(1000) == "Map1000.json");
  require(root / rpgm::files::projectRelative(rpgm::files::SYSTEM) == data / "System.json");
  editor::BattleTest test;
  require(!test.prepare(documents, 1) && !test.error().empty() && test.directory().empty());
  require(fs::create_directory(root / "js", ec));
  std::ofstream(root / "index.html") << "<!doctype html>";
  for (auto name : {"Actors", "Classes", "Skills", "Items", "Weapons", "Armors", "Enemies", "States", "Animations", "CommonEvents", "MapInfos"}) {
    std::ofstream(data / std::format("{}.json", name)) << "[null]";
  }

  std::ofstream(data / "System.json") << R"({"partyMembers":[1],"testTroopId":7,"testBattlers":[{"actorId":1,"level":8,"equips":[]}],"advanced":{"screenScale":2},"custom":"preserved"})";
  std::ofstream(data / "Troops.json")
      << R"([null,{"id":1,"name":"Bats","members":[{"enemyId":1,"x":408,"y":312,"hidden":false},{"enemyId":1,"x":312,"y":312,"hidden":false}],"pages":[{"span":0,"conditions":{},"list":[]},{"span":1,"conditions":{"switchValid":true,"switchId":3},"list":[{"code":108,"indent":0,"parameters":["Setup"]},{"code":282,"indent":0,"parameters":[1]},{"code":0,"indent":0,"parameters":[]}]}]}])";
  std::ofstream(data / rpgm::files::TILESETS) << R"([null,{"id":1,"name":"Field","tilesetNames":["","","","","","","","",""],"flags":[]},null])";
  std::ofstream(data / "Skills.json") << R"([null,{"id":1,"name":"Heal","mpCost":4,"effects":[{"code":11,"dataId":0,"value1":1,"value2":0}]},null,{"id":3,"name":"Spark","effects":[]}])";
  std::ofstream(data / "CommonEvents.json") << R"([null,{"id":1,"name":"Opening","list":[{"code":0,"indent":0,"parameters":[]}]}])";
  std::ofstream(data / "Animations.json") << R"([null,{"id":1,"name":"Spark","flashTimings":[{"frame":0,"duration":3,"color":[1,2,3,4,97],"custom":123}],"soundTimings":[]}])";
  std::ofstream(data / "Enemies.json") << R"([null,{"id":1,"name":"Bat"}])";
  std::ofstream(data / "Actors.json") << R"([null,{"id":1,"name":"Hero"}])";
  std::ofstream(data / "Test_System.json") << "{}";
  require(!test.prepare(documents, 8) && test.directory().empty());
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null});
  checkRecordDrafts(root / "references" / "data", renderer);
  {
    const auto fixture = root / "sheets" / "data";
    require(fs::create_directories(fixture, ec) && !ec);
    fs::copy(data, fixture, fs::copy_options::recursive, ec);
    require(!ec);
    const auto file = fixture / rpgm::files::TILESETS;
    std::ofstream(file)
        << R"([null,{"id":1,"name":"Field","tilesetNames":["","","","","","","","",""],"flags":[],"plugin":42},{"id":2,"name":"Town","tilesetNames":["","","","","","","","",""],"flags":[16]}])";
    std::ofstream(fixture / rpgm::files::ITEMS) << R"([null,{"id":1,"name":"Herb","price":10,"effects":[],"plugin":{"tag":"rare"}}])";
    std::ofstream(fixture / rpgm::files::ACTORS) << R"([null,{"id":1,"name":"Hero","classId":1,"initialLevel":1,"maxLevel":99,"faceName":"Actor1","faceIndex":0}])";
    std::ofstream(fixture / rpgm::files::CLASSES) << R"([null,{"id":1,"name":"Knight"}])";
    std::ofstream(fixture / rpgm::files::SYSTEM)
        << R"({"elements":["","Fire","Ice"],"gameTitle":"Sample","titleBgm":{"name":"Theme","pitch":100,"pan":0,"volume":90,"extra":7},"optFollowers":false,"battleback1Name":"","battleback2Name":""})";
    rpgm::DatabaseDocuments sheets(fixture);
    editor::DatabaseEditor panel;
    require(panel.isEnabled() && panel.tilesets().loadTilesets(file, {}, sheets.open(file)));
    panel.bindDatabase(file, nullptr);
    panel.setGeometry({.x = 0, .y = 0, .width = 1280, .height = 720});
    checkSystemDraft(panel, renderer, file);
    checkTypeDraft(panel, renderer);
    checkSheets(panel, renderer, file);
    checkTilesetForm(panel, renderer, file);
    checkActorButtons(panel, renderer, fixture);
    checkSkillDraft(panel, renderer, file);
    checkItemDraft(panel, renderer, file);
    checkNavigation(panel, renderer, file);
    panel.setGeometry({.x = 0, .y = 0, .width = 1280, .height = 720});
    checkBattlebacks(panel, renderer, fixture);
    checkClippedOption(panel, renderer);
    checkObjectLimits(panel, renderer, fixture);
    ResourceManager::instance()->setBasepath(root.string());
  }

  editor::DatabaseEditor editor;
  const auto db = data / "Tilesets.json";
  {
    editor::TilesetEditor page;
    require(page.loadTilesets(db, {}, documents.open(db)));
    checkTileFlags(page);
    require(page.name() == "Field" && page.findChild("categoryTroops") == nullptr);
    page.edit(1, false, 0);
    require(page.document().isModified() && !editor.isModified());
    page.undo();
    require(!page.document().isModified());
  }

  require(editor.tilesets().loadTilesets(db, {}, documents.open(db)));
  editor.setGroupedObjects(true);
  editor.bindDatabase(db, nullptr);
  editor.setGeometry({0, 0, 1280, 720});
  checkDatabaseFrame(editor, renderer);
  const auto* navigation = dynamic_cast<const glacier::JsonLayout*>(editor.findChild("databaseNavigation"));
  require(navigation != nullptr && editor.isEnabled());
  const auto* common = navigation->widget("categoryCommonEvents");
  const auto* constants = navigation->widget("categoryGameConstants");
  const auto* byHeader = dynamic_cast<glacier::CheckBox*>(navigation->widget("byHeader"));
  require(common != nullptr && common->isVisible() && constants != nullptr && !constants->isVisible());
  require(byHeader != nullptr && !byHeader->isChecked());
  const auto* troops = dynamic_cast<glacier::PushButton*>(navigation->widget("categoryTroops"));
  require(troops != nullptr);
  auto& translations = glacier::translations();
  const bool pseudo = translations.pseudoTranslationEnabled();
  const std::string caption(troops->text());
  translations.setPseudoTranslationEnabled(!pseudo);
  require(troops->text() != caption && navigation->widget("categoryCommonEvents") == common);
  translations.setPseudoTranslationEnabled(pseudo);
  require(troops->text() == caption);

  const auto frame = editor.geometry();
  editor.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  editor.setGeometry({.x = 41, .y = 19, .width = 600, .height = 350});
  require(navigation->geometry().right() <= editor.geometry().right());
  require(navigation->geometry().x > editor.tilesets().geometry().right());
  const auto clipped = glacier::util::rectCenter(common->geometry());
  const int selected = editor.currentCategory();
  require(!editor.geometry().contains(clipped));
  editor.handle(renderer, {.type = MouseDown, .x = clipped.x, .y = clipped.y, .button = 1});
  require(editor.currentCategory() == selected && !common->isHovered());
  const auto inside = glacier::util::rectCenter(troops->geometry());
  editor.handle(renderer, {.type = MouseMove, .x = inside.x, .y = inside.y});
  editor.handle(renderer, {.type = MouseWheel, .y = -6});
  require(!troops->isHovered());
  const auto scrolled = glacier::util::rectCenter(common->geometry());
  require(editor.geometry().contains(scrolled) && scrolled.y < clipped.y);
  editor.handle(renderer, {.type = MouseMove, .x = scrolled.x, .y = scrolled.y});
  require(common->isHovered());
  editor.handle(renderer, {.type = MouseLeave});
  require(!common->isHovered());
  editor.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  editor.setGeometry(frame);
  require(navigation->geometry().right() < editor.tilesets().geometry().x);
  const auto point = glacier::util::rectCenter(troops->geometry());
  for (const auto type : {MouseMove, MouseDown, MouseUp}) {
    editor.handle(renderer, {.type = type, .x = point.x, .y = point.y, .button = 1});
  }

  require(troops->isFocused() && troops->isChecked() && editor.currentCategory() == 7);
  require(!editor.tilesets().isVisible());
  editor.handle(renderer, {.type = KeyDown});
  require(!troops->isChecked() && editor.currentCategory() == 8);
  editor.handle(renderer, {.type = KeyEnd});
  require(editor.currentCategory() == editor::DatabasePages::STANDARD_CATEGORIES - 1);
  editor.handle(renderer, {.type = KeyHome});
  // The incomplete actor fixture disables Actors. Home skips it.
  require(!editor.categoryAvailable(0) && editor.currentCategory() == 1);
  const int originalCategory = editor.currentCategory();
  auto* filter = dynamic_cast<glacier::LineEdit*>(editor.findChild("databaseFilter"));
  auto* group = dynamic_cast<glacier::HeaderedGroupBox*>(editor.findChild("filterGroup"));
  require(filter != nullptr && group != nullptr);
  const bool wasChecked = group->isChecked();
  group->setChecked(true);
  filter->setText("Heal");
  require(!editor.showReference(SearchResult{SpecialDataParent::Skills, 3, 0}) && editor.currentCategory() == originalCategory && group->isChecked());
  require(editor.showReference(SearchResult{SpecialDataParent::Skills, 1, 0}) && editor.name().contains("Heal") && group->isChecked());
  const int skillCategory = editor.currentCategory();
  require(!editor.showReference(SearchResult{SpecialDataParent::Skills, 3, 0}) && editor.name().contains("Heal") && group->isChecked());
  require(!editor.showReference(SearchResult{SpecialDataParent::Items, 1, 5}) && editor.currentCategory() == skillCategory && group->isChecked());
  require(!editor.showReference(SearchResult{1, 3}) && editor.currentCategory() == skillCategory && group->isChecked());
  require(editor.showReference(SearchResult{1, 0}) && editor.name().contains("Opening"));
  require(!group->isChecked() && filter->text() == "Heal" && !editor.isModified());

  editor::DatabasePageEditor* page{};
  for (const auto& child : editor.children()) {
    if (auto* candidate = dynamic_cast<editor::DatabasePageEditor*>(child.get())) {
      page = candidate;
      break;
    }
  }

  require(page != nullptr);
  require(page->pages().set("/1/name", "Draft opening"));
  page->refresh();
  require(editor.canUndo());
  auto* commands = dynamic_cast<glacier::TableView*>(page->findChild("list"));
  require(commands != nullptr);
  commands->setFocused(true);
  commands->setSelectedRow(0);
  page->handle({.type = KeyEnter}, {});
  require(page->editingEffects());
  editor.handle(renderer, {.type = KeyUndo});
  editor.handle(renderer, {.type = KeyRedo});
  require(page->editingEffects() && !editor.canChangeDocument());
  editor.undo();
  require(page->pages().document().at(1).at("name") == "Draft opening");
  require(editor.editingOverlay() && !editor.canUndo() && !editor.canRedo());
  require(!editor.reload() && page->editingEffects());
  require(!editor.showReference(2, 1, 0) && editor.currentCategory() == editor::DatabasePages::COMMON_EVENTS_CATEGORY && page->editingEffects());
  editor.handle(renderer, {.type = KeyEscape});
  require(!page->editingEffects() && !editor.editingOverlay() && editor.canUndo());
  editor.undo();
  require(!editor.isModified() && editor.canRedo());
  require(editor.showReference(2, 1, 0) && editor.name().contains("Heal"));

  filter->setText("");
  group->setChecked(wasChecked);
  checkAdvancedDraft(editor, *page, renderer, db);
  checkTimelineSave(editor, *page, renderer, db);
  editor.showCategory(originalCategory);

  ore::script::PluginUi weather;
  ore::script::PluginUi other;
  constexpr auto source = R"(
    void buildUi() {
      ui::registerDatabaseTab("weather", "Weather", "weather");
    }

    void weather() {
      ui::lineEdit("state", "Clear");
      ui::button("change", "Change");
    }

    void onUiEvent(const string &in id, const string &in action, const string &in value) {
      if (id == "change") {
        ui::setValue("state", "Rain");
      }
    }
  )";
  require(weather.loadScript(source) && other.loadScript(source));
  editor.updatePluginTabs(weather);
  const auto* tabButton = dynamic_cast<glacier::PushButton*>(editor.findChild("pluginCategory.weather"));
  require(tabButton != nullptr);
  const auto click = [&](const glacier::Widget& widget) {
    const auto center = glacier::util::rectCenter(widget.geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      editor.handle(renderer, {.type = type, .x = center.x, .y = center.y, .button = 1});
    }
  };

  click(*byHeader);
  require(byHeader->isChecked());
  click(*byHeader);
  require(!byHeader->isChecked());
  require(tabButton->geometry().y >= navigation->widget("categoryTerms")->geometry().bottom());
  float recordWidth{};
  for (const int category : {3, 5, 6, 7, 10}) {
    editor.showCategory(category);
    require(editor.hasActiveDocument());
    const char* id = "recordsMaximum";
    if (category == 3) {
      id = "itemsMaximum";
    } else if (category == 10) {
      id = "tilesetMaximum";
    }

    const auto* maximum = dynamic_cast<glacier::PushButton*>(editor.findChild(id));
    require(maximum != nullptr && maximum->isVisible() && maximum->isEnabled());
    const auto area = maximum->geometry();
    require(area.height > 0 && area.width > 0);
    if (recordWidth != 0) {
      require(std::abs(recordWidth - area.width) < .01F);
    }

    recordWidth = area.width;
    click(*maximum);
    require(editor.editingOverlay());
    editor.handle(renderer, {.type = TextInput, .text = category == 5 ? "10001" : "3"});
    editor.handle(renderer, {.type = KeyEnter});
    require(!editor.editingOverlay() && editor.isModified());
    editor.undo();
    require(!editor.isModified() && editor.canRedo());
    click(*maximum);
    require(editor.editingOverlay() && !editor.canRedo());
    editor.undo(true);
    require(!editor.isModified() && !editor.reload() && editor.editingOverlay());
    editor.handle(renderer, {.type = KeyEscape});
    require(!editor.editingOverlay() && !editor.isModified() && editor.canRedo());
  }

  const auto* resize = dynamic_cast<glacier::PushButton*>(editor.findChild("tilesetMaximum"));
  require(resize != nullptr && resize->isEnabled());
  auto& tiles = editor.tilesets();
  const auto original = read(db);
  std::optional<std::string> result;
  int checks{};
  int cancellations{};
  tiles.checkTilesetLimit = [&](int limit) {
    require(limit == 1);
    ++checks;
    return result;
  };

  tiles.cancelTilesetCheck = [&] {
    ++cancellations;
  };

  const auto pollLimit = [&] {
    const auto theme = glacier::Theme::defaultTheme();
    renderer.beginFrame(theme);
    editor.render(renderer, theme);
    renderer.endFrame(false);
  };

  const auto shrink = [&] {
    click(*resize);
    editor.handle(renderer, {.type = TextInput, .text = "1"});
    editor.handle(renderer, {.type = KeyEnter});
    require(editor.editingOverlay() && checks == 0);
    editor.handle(renderer, {.type = KeyEnter});
    require(editor.editingOverlay() && checks == 1 && !editor.isModified());
  };

  shrink();
  editor.handle(renderer, {.type = KeyEscape});
  require(!editor.editingOverlay() && cancellations == 1 && tiles.document().maximum() == 2);

  checks = 0;
  shrink();
  result = "In use";
  pollLimit();
  require(checks == 2 && editor.editingOverlay() && !editor.isModified());
  editor.handle(renderer, {.type = KeyEscape});
  require(!editor.editingOverlay() && cancellations == 2);

  checks = 0;
  result.reset();
  shrink();
  result = "";
  pollLimit();
  require(checks == 2 && !editor.editingOverlay() && tiles.document().maximum() == 1);
  result.reset();
  require(!editor.save(db) && editor.checkingReferences() && editor.isModified() && read(db) == original);
  editor.cancelReferenceCheck();
  require(!editor.checkingReferences() && cancellations == 3 && editor.isModified() && read(db) == original);
  require(!editor.save(db) && editor.checkingReferences());
  result = "In use";
  require(!editor.save(db) && !editor.checkingReferences() && editor.error() == *result && read(db) == original);
  editor.undo();
  require(!editor.isModified() && tiles.document().maximum() == 2);
  tiles.checkTilesetLimit = {};
  tiles.cancelTilesetCheck = {};

  auto* const tilesetName = dynamic_cast<glacier::LineEdit*>(editor.findChild("tilesetName"));
  require(tilesetName != nullptr && tilesetName->text() == "Field");
  tilesetName->setText("Meadow");
  require(page->pages().constantNames("tilesets").at(1) == "Meadow");
  require(editor.isModified() && editor.canUndo());
  const auto weatherTab = glacier::util::rectCenter(tabButton->geometry());
  editor.handle(renderer, {.type = MouseDown, .x = weatherTab.x, .y = weatherTab.y, .button = 1, .leftButtonHeld = true});
  require(tabButton->isPressed() && editor.activePluginTab() == nullptr);
  editor.handle(renderer, {.type = MouseUp, .x = 0, .y = 0, .button = 1});
  require(!tabButton->isPressed() && editor.activePluginTab() == nullptr);
  click(*tabButton);
  require(editor.activePluginTab() != nullptr);
  require(!editor.hasActiveDocument() && !editor.reload());
  require(editor.activePluginTab() != nullptr && !editor.canUndo() && !editor.canRedo());
  editor.showCategory(10);
  require(editor.hasActiveDocument() && editor.isModified() && editor.canUndo() && tilesetName->text() == "Meadow");
  editor.undo();
  require(!editor.isModified() && tilesetName->text() == "Field" && editor.canRedo());
  require(page->pages().constantNames("tilesets").at(1) == "Field");
  editor.undo(true);
  require(editor.isModified() && tilesetName->text() == "Meadow");
  require(editor.reload() && !editor.isModified() && tilesetName->text() == "Field");
  require(!editor.canUndo() && !editor.canRedo() && read(db) == original);

  click(*tabButton);
  const auto* form = editor.activePluginTab();
  require(form != nullptr && editor.categoryTitle() == "Weather" && !editor.showingPage());
  const auto* change = form->view().widget("change");
  require(change != nullptr);
  click(*change);
  require(form->view().value("state") == "Rain" && !editor.isModified());
  editor.updatePluginTabs(other);
  require(editor.activePluginTab() == form);
  require(weather.loadScript(R"(void buildUi() { ui::registerDatabaseTab("weather", "Bad", "empty"); } void empty() {})"));
  editor.updatePluginTabs(weather);
  require(editor.activePluginTab() == form && form->view().value("state") == "Rain");
  require(weather.loadScript(source));
  editor.updatePluginTabs(weather);
  require(editor.activePluginTab() != nullptr && editor.activePluginTab()->view().value("state") == "Clear");
  editor.removePluginTabs(other);
  require(editor.activePluginTab() != nullptr && editor.categoryTitle() == "Weather");
  const auto* refreshed = dynamic_cast<glacier::PushButton*>(editor.findChild("pluginCategory.weather"));
  require(refreshed != nullptr);
  const auto location = glacier::util::rectCenter(refreshed->geometry());
  editor.handle(renderer, {.type = MouseDown, .x = location.x, .y = location.y, .button = 1, .leftButtonHeld = true});
  require(refreshed->isPressed());
  editor.removePluginTabs(weather);
  editor.handle(renderer, {.type = MouseUp, .x = location.x, .y = location.y, .button = 1});
  require(editor.activePluginTab() == nullptr && editor.currentCategory() == 10 && !editor.isModified());

  editor.showCategory(7);
  require(troops->isChecked() && !editor.isModified());
  require(page && page->groupedObjects());
  editor.setGroupedObjects(false);
  require(!page->groupedObjects());
  int requested{};
  editor.battleTestRequested.connect([&](int id) {
    requested = id;
  });

  auto* button = dynamic_cast<glacier::PushButton*>(editor.findChild("battleTest"));
  require(button);
  const auto pos = glacier::util::rectCenter(button->geometry());
  for (auto type : {MouseMove, MouseDown, MouseUp}) {
    editor.handle(renderer, {.type = type, .x = pos.x, .y = pos.y, .button = 1});
  }

  require(requested == 1);
  require(editor.showReference(SearchResult::troopMember(1, 1)));
  const auto* memberIndex = dynamic_cast<const glacier::SpinBox*>(page->findChild("index"));
  require(memberIndex != nullptr && memberIndex->value() == 2);
  require(!editor.showReference(SearchResult::troopMember(1, 2)) && memberIndex->value() == 2);
  require(editor.showReference(SearchResult::troopPage(1, 1)));
  const auto* battlePages = dynamic_cast<const glacier::TabWidget*>(page->findChild("pages"));
  require(battlePages != nullptr && battlePages->currentIndex() == 1);
  require(editor.showReference(SearchResult::troopPage(1, 1, {}, 1)));
  const auto* battleCommands = dynamic_cast<const editor::CommandView*>(page->findChild("pages/0/list"));
  require(battleCommands != nullptr && battleCommands->selectedRow() == 1);
  require(!editor.showReference(SearchResult::troopPage(1, 1, {}, 3)));
  require(!editor.showReference(SearchResult::troopPage(1, 2)));
  require(page->pages().set("/1/name", "Unsaved"));
  require(editor.showReference(SearchResult::troopMember(1, 0)) && memberIndex->value() == 1);
  Json scratch;
  const auto* staged = editor.stagedRecords(rpgm::files::TROOPS, scratch);
  require(staged != nullptr && staged->at(1).at("name") == "Unsaved" && editor.stagedRecords(rpgm::files::COMMON_EVENTS, scratch) == nullptr);

  auto overlay = [&](std::string_view name, Json& value) {
    editor.overlayBattleData(name, value);
  };

  const auto loaded = documents.find(data / "Troops.json");
  require(loaded && test.prepare(documents, requested, overlay));
  require(documents.find(rpgm::files::dataFile(documents.directory(), rpgm::files::TROOPS)) == loaded);
  const auto session = test.directory();
  size_t count = 0;
  for (fs::directory_iterator entry(session / "data", ec), end; !ec && entry != end; entry.increment(ec)) {
    ++count;
  }

  require(!ec && count == 14);
  for (const auto* name : {"Actors", "Classes", "Skills", "Items", "Weapons", "Armors", "Enemies", "Troops", "States", "Animations", "Tilesets", "CommonEvents", "System", "MapInfos"}) {
    require(fs::is_regular_file(session / "data" / std::format("Test_{}.json", name), ec) && !ec);
  }

  const auto settings = read(session / "data/Test_System.json");
  require(settings["testTroopId"] == 1 && settings["advanced"]["windowOpacity"] == 192 && settings["advanced"]["screenScale"] == 2 && settings["custom"] == "preserved");
  require(read(session / "package.json")["main"] == "index.html?btest");
  require(read(session / "data/Test_Troops.json")[1]["name"] == "Unsaved" && page->pages().isModified());
  require(read(data / "System.json")["testTroopId"] == 7 && read(data / "Troops.json")[1]["name"] == "Bats" && read(data / "Test_System.json") == Json::object());
  require(!test.prepare(documents, 1, [](auto file, auto& value) {
    if (file == "System.json") {
      value["testBattlers"] = Json::array();
    }
  }));
  require(!fs::exists(session, ec) && test.directory().empty() && fs::exists(root / "js", ec));
  const auto draft = root / "draft" / "data";
  require(fs::create_directories(draft, ec) && !ec);
  fs::copy(data, draft, fs::copy_options::recursive, ec);
  require(!ec);
  std::ofstream(draft / rpgm::files::SYSTEM)
      << R"({"partyMembers":[1],"testTroopId":7,"equipTypes":["","Weapon","Shield"],"testBattlers":[{"actorId":1,"level":8,"equips":[]}],"advanced":{"screenScale":2},"custom":"preserved"})";
  std::ofstream(draft / rpgm::files::ACTORS) << R"([null,{"id":1,"name":"Hero","classId":1,"initialLevel":1,"equips":[1,1]}])";
  std::ofstream(draft / rpgm::files::CLASSES) << R"([null,{"id":1,"name":"Knight","traits":[]}])";
  std::ofstream(draft / rpgm::files::WEAPONS) << R"([null,{"id":1,"name":"Sword","wtypeId":1}])";
  std::ofstream(draft / rpgm::files::ARMORS) << R"([null,{"id":1,"name":"Shield","atypeId":1,"etypeId":2}])";

  editor.showActors(false);
  editor.bindDatabase(draft / rpgm::files::TILESETS, nullptr);
  checkActorCatalogues(editor, *page, renderer);
  checkCombinedSave(editor, *page, draft);
  constexpr int systemPage = 12;
  editor.showCategory(systemPage);
  editor.bindDatabase(db, nullptr);
  const auto checkParty = [&](std::string_view name) {
    const auto* party = dynamic_cast<glacier::TableView*>(page->findChild("partyMembers"));
    require(editor.currentCategory() == systemPage && party != nullptr && party->rowCount() == 1);
    require(party->cellText(0, 0) == name);
  };

  // The original fixture deliberately has no usable Actors document.
  require(!editor.categoryAvailable(0));
  checkParty("Missing ID 1");
  editor.bindDatabase(draft / rpgm::files::TILESETS, nullptr);
  require(editor.categoryAvailable(0));
  checkParty("Alina");

  // Imported records can omit their IDs and retain empty property slots.
  const auto imported = root / "imported" / "data";
  require(fs::create_directories(imported, ec));
  fs::copy(draft, imported, fs::copy_options::recursive, ec);
  require(!ec);

  const Json resist{{"code", magic_enum::enum_integer(TraitCode::State_Resist)}, {"dataId", 7}, {"value", 1}};
  const Json cure{{"code", magic_enum::enum_integer(EffectCode::Remove_State)}, {"dataId", 7}, {"value1", "plugin"}};
  Json classes = Json::array({nullptr, nullptr, nullptr, nullptr});
  classes.push_back({{"name", "Imported knight"}, {"traits", Json::array({resist})}});
  Json items = Json::array({nullptr, nullptr, nullptr});
  items.push_back({{"name", "Imported cure"}, {"effects", Json::array({nullptr, cure})}});
  std::ofstream(imported / rpgm::files::CLASSES) << classes;
  std::ofstream(imported / rpgm::files::ITEMS) << items;
  editor.bindDatabase(imported / rpgm::files::TILESETS, nullptr);
  require(editor.showReference(SearchResult{SpecialDataParent::Items, 3, 1}) && editor.name().contains("Imported cure"));
  require(!editor.showReference(SearchResult{SpecialDataParent::Equip, 3, 1}) && editor.name().contains("Imported cure"));
  require(!editor.showReference(SearchResult{1, 1, 0}) && editor.name().contains("Imported cure"));
  require(editor.showReference(SearchResult{SpecialDataParent::Classes, 4, 0}) && editor.name().contains("Imported knight"));

  fs::remove_all(root, ec);
  require(!ec);
}
