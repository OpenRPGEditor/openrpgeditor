#include "Editor/Database/ItemEditor.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseSave.hpp"
#include "Editor/Database/EffectList.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <system_error>
#include <utility>

#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

struct Temporary {
  fs::path file;

  ~Temporary() {
    std::error_code ec;
    fs::remove(file, ec);
  }
};

Json read(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  return Json::parse(input, nullptr, false);
}

struct ItemFixture {
  explicit ItemFixture(fs::path path)
  : directory(std::move(path)) {}

  ItemFixture(const ItemFixture&) = delete;
  ItemFixture(ItemFixture&&) = delete;
  ItemFixture& operator=(const ItemFixture&) = delete;
  ItemFixture& operator=(ItemFixture&&) = delete;

  fs::path directory;

  ~ItemFixture() {
    std::error_code error;
    fs::remove_all(directory, error);
  }
};

int checkScopes(const fs::path& temp) {
  const auto folder = temp / std::format("item-scopes-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  std::error_code error;
  if (!fs::create_directory(folder, error)) {
    return 100;
  }

  const ItemFixture cleanup(folder);
  const auto mv = folder / "mv";
  const auto mz = folder / "mz";
  if (!fs::create_directory(mv, error) || !fs::create_directory(mz, error)) {
    return 101;
  }

  std::ofstream(rpgm::files::dataFile(mv, rpgm::files::SYSTEM)) << "{}";
  std::ofstream(rpgm::files::dataFile(mz, rpgm::files::SYSTEM)) << R"({"advanced":{}})";
  const auto mvFile = rpgm::files::dataFile(mv, rpgm::files::ITEMS);
  const auto mzFile = rpgm::files::dataFile(mz, rpgm::files::ITEMS);
  std::ofstream(mvFile) << R"([null,{"id":1,"name":"Leaf","scope":11},{"id":2,"name":"Scroll","scope":14},{"id":3,"name":"Book","scope":80001}])";
  std::ofstream(mzFile) << R"([null,{"id":1,"name":"Leaf","scope":14}])";

  editor::ItemEditor panel;
  panel.setGeometry({.width = 1040, .height = 680});
  auto* scope = dynamic_cast<glacier::ComboBox*>(panel.findChild("scope"));
  if (scope == nullptr || !panel.load(mvFile) || scope->items().size() != 12 || scope->currentText() != "The User") {
    return 102;
  }

  const auto* icon = dynamic_cast<const glacier::PushButton*>(panel.findChild("iconPreview"));
  for (const float height : {520.F, 900.F, 680.F}) {
    panel.setGeometry({.width = 1040, .height = height});
    if (icon == nullptr || icon->geometry().width != 40 || icon->geometry().height != icon->geometry().width) {
      return 116;
    }
  }

  if (!panel.selectItem(2) || scope->items().size() != 13 || scope->currentText() != "#14" || panel.isModified()) {
    return 103;
  }

  if (!panel.selectItem(3) || scope->items().size() != 13 || scope->currentText() != "#80001" || panel.canUndo()) {
    return 104;
  }

  scope->setCurrentIndex(1);
  if (panel.items().at(3).at("scope") != 1) {
    return 105;
  }

  panel.undo();
  if (scope->currentText() != "#80001" || panel.items() != read(mvFile) || panel.isModified()) {
    return 106;
  }

  if (!panel.load(mzFile) || scope->items().size() != 15 || scope->currentText() != "Everyone") {
    return 107;
  }

  scope->setCurrentIndex(12);
  if (scope->currentText() != "1 Ally (Any)" || panel.items().at(1).at("scope") != 12) {
    return 108;
  }

  panel.undo();
  if (!panel.load(mvFile) || scope->items().size() != 12 || panel.canUndo() || panel.isModified()) {
    return 109;
  }

  return 0;
}

int checkSharedItems(const fs::path& temp) {
  const auto folder = temp / std::format("item-snapshot-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  std::error_code error;
  if (!fs::create_directory(folder, error)) {
    return 32;
  }

  const ItemFixture fixture(folder);
  const auto file = rpgm::files::dataFile(folder, rpgm::files::ITEMS);
  std::ofstream(file) << R"([null,{"id":1,"name":"Herb","price":2,"effects":[],"plugin":{"tag":"rare","weights":[2,4]}}])";
  Database database(folder.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(folder);
  const auto input = database.documents->open(file);
  editor::ItemEditor panel;
  panel.setGeometry({.x = 0, .y = 0, .width = 1040, .height = 680});
  if (!input || !panel.load(file) || &panel.items() != &input->value() || panel.isModified()) {
    return 33;
  }

  auto* name = dynamic_cast<glacier::LineEdit*>(panel.findChild("name"));
  if (name == nullptr) {
    return 34;
  }

  const auto original = input->value();
  name->setText("Draft");
  if (panel.name() != "Draft" || !panel.isModified() || input->value() != original) {
    return 35;
  }

  std::ofstream(file) << "{}";
  if (panel.load(file, nullptr, true) || panel.error().empty() || panel.name() != "Draft" || !panel.canUndo() || !panel.isModified() || database.documents->find(file) != input) {
    return 36;
  }

  panel.discard();
  if (&panel.items() != &input->value() || panel.items() != original || panel.isModified() || panel.canUndo() || panel.name() != "Herb") {
    return 37;
  }

  std::ofstream(file, std::ios::binary) << input->source();
  name->setText("Staged");
  auto expected = original;
  expected.at(1).at("name") = "Staged";
  rpgm::DatabaseSave batch;
  if (!panel.stage(batch) || read(file) != original || database.documents->find(file) != input) {
    return 38;
  }

  name->setText("Later");
  if (!batch.commit() || panel.name() != "Later" || !panel.isModified() || !panel.canUndo()) {
    return 39;
  }

  const auto committed = database.documents->find(file);
  if (!committed || read(file) != expected || committed->value() != expected || Json::parse(committed->source(), nullptr, false) != expected || input->value() != original) {
    return 40;
  }

  panel.undo();
  if (panel.name() != "Staged" || panel.items() != expected || panel.isModified() || !panel.canRedo()) {
    return 41;
  }

  panel.undo(true);
  if (panel.name() != "Later" || !panel.isModified() || committed->value() != expected) {
    return 42;
  }

  panel.discard();
  if (&panel.items() != &committed->value() || panel.items() != expected || panel.isModified() || panel.canUndo()) {
    return 43;
  }

  name->setText("Pending");
  rpgm::DatabaseSave pending;
  if (!panel.stage(pending) || !panel.load(file, nullptr, true)) {
    return 54;
  }

  name->setText("Replacement");
  if (!pending.commit() || !panel.isModified() || panel.name() != "Replacement" || panel.save()) {
    return 55;
  }

  rpgm::DatabaseSave detached;
  {
    editor::ItemEditor temporary;
    if (!temporary.load(file) || temporary.name() != "Pending") {
      return 56;
    }

    auto* field = dynamic_cast<glacier::LineEdit*>(temporary.findChild("name"));
    if (field == nullptr) {
      return 57;
    }

    field->setText("Final");
    if (!temporary.stage(detached)) {
      return 58;
    }
  }

  if (!detached.commit() || !panel.load(file) || panel.name() != "Final" || panel.isModified()) {
    return 59;
  }

  return 0;
}

bool checkItemInput(editor::ItemEditor& panel, glacier::render::Renderer& renderer) {
  using enum glacier::render::InputEventType;
  const auto* list = dynamic_cast<glacier::TableView*>(panel.findChild("items"));
  const auto* price = dynamic_cast<glacier::SpinBox*>(panel.findChild("price"));
  const auto* consumable = dynamic_cast<glacier::CheckBox*>(panel.findChild("consumable"));
  const auto* critical = dynamic_cast<glacier::CheckBox*>(panel.findChild("critical"));
  auto* type = dynamic_cast<glacier::ComboBox*>(panel.findChild("type"));
  if (list == nullptr || price == nullptr || consumable == nullptr || critical == nullptr || type == nullptr) {
    return false;
  }

  const auto original = panel.items();
  glacier::FocusChain focus(panel);
  const auto send = [&](const glacier::render::InputEvent& event) {
    if (!panel.handle(renderer, event, {.x = event.x, .y = event.y})) {
      focus.handleEvent(renderer, event);
    }
  };

  const auto click = [&](glacier::Rect rect) {
    const auto point = glacier::util::rectCenter(rect);
    for (const auto action : {MouseMove, MouseDown, MouseUp}) {
      send({.type = action, .x = point.x, .y = point.y, .button = 1, .clicks = 1, .leftButtonHeld = action == MouseDown});
    }
  };

  click(price->geometry());
  send({.type = KeySelectAll, .control = true});
  send({.type = TextInput, .text = "412"});
  click(list->rowRect(1));
  auto expected = original;
  expected.at(1).at("price") = 412;
  if (!list->isFocused() || price->isFocused() || panel.selectedId() != 3 || panel.items() != expected) {
    return false;
  }

  send({.type = KeyUp});
  if (panel.selectedId() != 1 || price->value() != 412) {
    return false;
  }

  click(price->plusButtonRect());
  if (price->value() != 413) {
    return false;
  }

  click(price->minusButtonRect());
  if (price->value() != 412) {
    return false;
  }

  panel.undo();
  panel.undo();
  panel.undo();
  if (panel.items() != original || panel.isModified()) {
    return false;
  }

  type->setCurrentIndex(1);
  if (!critical->isEnabled()) {
    return false;
  }

  for (const auto* box : {consumable, critical}) {
    const auto before = panel.items();
    const auto center = glacier::util::rectCenter(box->geometry());
    const float outside = box->geometry().bottom() + 5;
    send({.type = MouseDown, .x = center.x, .y = center.y, .button = 1, .leftButtonHeld = true});
    if (!box->isPressed() || panel.items() != before) {
      return false;
    }

    send({.type = MouseMove, .x = center.x, .y = outside, .leftButtonHeld = true});
    send({.type = MouseUp, .x = center.x, .y = outside, .button = 1, .leftButtonHeld = false});
    if (box->isPressed() || panel.items() != before) {
      return false;
    }

    const bool checked = box->isChecked();
    click(box->geometry());
    auto changed = before;
    if (box == critical) {
      changed.at(1).at("damage").at("critical") = !checked;
    } else {
      changed.at(1).emplace("consumable", !checked);
    }

    if (!box->isFocused() || panel.items() != changed) {
      return false;
    }

    panel.undo();
    if (panel.items() != before) {
      return false;
    }

    send({.type = KeySpace});
    if (panel.items() != changed) {
      return false;
    }

    panel.undo();
  }

  panel.undo();
  return panel.items() == original && !panel.isModified();
}

} // namespace

int main(int argc, char** argv) {
  std::error_code ec;
  const auto temp = fs::temp_directory_path(ec);
  if (ec) {
    return 1;
  }

  if (const int result = checkScopes(temp); result != 0) {
    return result;
  }

  if (const int result = checkSharedItems(temp); result != 0) {
    return result;
  }

  const auto file = temp / std::format("item-editor-{}.json", std::chrono::steady_clock::now().time_since_epoch().count());
  auto data = Json::parse(
      R"([null,{"id":1,"name":"Herb","price":1500000,"speed":-2500,"repeats":15,"damage":{"formula":"a.atk","critical":false,"elementId":80001,"variance":150,"plugin":{"tag":79}},"effects":[],"extra":99},null,{"id":3,"name":"Book","effects":[{"code":11,"dataId":0,"value1":1,"value2":0}]}])",
      nullptr, false);
  if (argc > 1) {
    editor::ItemEditor imported;
    imported.setGeometry({.width = 1040, .height = 680});
    const auto original = read(argv[1]);
    if (!imported.load(argv[1])) {
      return 85;
    }

    for (int id = 1; id <= imported.maximum(); ++id) {
      const auto& row = original.at(static_cast<std::size_t>(id));
      if (row.is_object() && !imported.selectItem(id)) {
        return 86;
      }
    }

    if (imported.items() != original || imported.isModified() || imported.canUndo()) {
      return 87;
    }
  }

  if (!data.is_array() || data.size() < 4 || !data[1].is_object()) {
    return 2;
  }

  {
    std::ofstream output(file, std::ios::binary | std::ios::noreplace);
    if (!output) {
      return 3;
    }

    output << data.dump();
  }

  Temporary cleanup{file};
  editor::ItemEditor panel;
  panel.setGeometry({0, 0, 1040, 680});
  if (!panel.load(file) || panel.selectedId() != 1 || panel.isModified()) {
    return 4;
  }

  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null});
  if (!checkItemInput(panel, renderer)) {
    return 101;
  }

  auto* name = dynamic_cast<glacier::LineEdit*>(panel.findChild("name"));
  auto* price = dynamic_cast<glacier::SpinBox*>(panel.findChild("price"));
  auto* effects = dynamic_cast<editor::EffectList*>(panel.findChild("itemEffects"));
  if (!name || !price || !effects) {
    return 5;
  }

  const auto* speed = dynamic_cast<glacier::SpinBox*>(panel.findChild("speed"));
  const auto* repeats = dynamic_cast<glacier::SpinBox*>(panel.findChild("repeats"));
  const auto* variance = dynamic_cast<glacier::SpinBox*>(panel.findChild("variance"));
  auto* damageType = dynamic_cast<glacier::ComboBox*>(panel.findChild("type"));
  if (speed == nullptr || repeats == nullptr || variance == nullptr || damageType == nullptr || price->value() != 1500000 || speed->value() != -2500 || repeats->value() != 15 ||
      variance->value() != 150) {
    return 79;
  }

  auto* element = dynamic_cast<glacier::ComboBox*>(panel.findChild("elementId"));
  const auto choices = panel.effectChoices();
  if (element == nullptr || !choices || element->currentText() != "#80001") {
    return 88;
  }

  int notifications = 0;
  const auto observer = choices->changed.connectScoped([&notifications] {
    ++notifications;
  });

  const Json types{{"elements", {"", "Ice", "", "Ice"}}, {"weaponTypes", {"", "Bow"}}, {"skillTypes", {"", "Fire"}}};
  choices->setSystemTypes(types);
  choices->setSystemTypes(types);
  if (notifications != 1 || element->currentText() != "#80001" || element->currentIndex() != 5 || panel.isModified()) {
    return 89;
  }

  element->setCurrentIndex(4);
  if (panel.items().at(1).at("damage").at("elementId") != 3) {
    return 90;
  }

  choices->setSystemTypes(Json{{"elements", {"", "Ice", "", "Fire"}}});
  if (element->currentText() != "Fire") {
    return 91;
  }

  element->setCurrentIndex(3);
  if (element->currentText() != "#2") {
    return 92;
  }

  element->setCurrentIndex(0);
  if (panel.items().at(1).at("damage").at("elementId") != -1 || element->currentText() != "Normal Attack") {
    return 93;
  }

  element->setCurrentIndex(1);
  if (panel.items().at(1).at("damage").at("elementId") != 0 || element->currentText() != "None") {
    return 94;
  }

  for (int step = 0; step < 4; ++step) {
    panel.undo();
  }

  if (element->currentText() != "#80001" || panel.isModified() || panel.items() != data) {
    return 95;
  }

  damageType->setCurrentIndex(1);
  damageType->setCurrentIndex(0);
  if (element->isEnabled() || variance->isEnabled() || !damageType->isEnabled() || panel.items().at(1).at("damage").at("plugin").at("tag") != 79) {
    return 80;
  }

  panel.undo();
  if (!variance->isEnabled() || damageType->currentIndex() != 1) {
    return 81;
  }

  panel.undo();
  if (!variance->isEnabled() || panel.isModified() || panel.items() != data) {
    return 82;
  }

  if (!panel.selectItem(3, 0) || panel.selectItem(1, 0) || panel.selectedId() != 3 || panel.selectItem(3, 1) || panel.isModified()) {
    return 101;
  }

  if (!panel.selectItem(3) || panel.selectedId() != 3 || panel.selectItem(0)) {
    return 6;
  }

  if (price->maximum() != 999999 || speed->minimum() != -2000 || repeats->maximum() != 9 || repeats->value() != 1 || variance->maximum() != 100 || panel.isModified()) {
    return 83;
  }

  panel.filter("boOK", true);
  if (panel.selectedId() != 3 || !panel.selectItem(3, 0)) {
    return 110;
  }

  panel.filter("no matching item", true);
  if (panel.selectedId() != -1 || !panel.name().empty() || panel.selectItem(3, 0) || !panel.hasEffectReference(3, 0)) {
    return 111;
  }

  panel.filter("", true);
  if (panel.selectedId() != 3 || panel.name() != "Book" || panel.isModified()) {
    return 112;
  }

  panel.filter("0001:", false);
  if (panel.selectItem(3, 0) || panel.isModified()) {
    return 102;
  }

  if (panel.selectedId() != 1) {
    return 7;
  }

  panel.filter("", false);
  name->setFocused(true);
  name->selectAll();
  glacier::FocusChain focus(panel);
  if (!focus.handleEvent({.type = glacier::render::InputEventType::TextInput, .text = "Smoke test"}) || panel.name() != "Smoke test") {
    return 84;
  }

  name->setFocused(false);
  price->setValue(414);
  if (!panel.canUndo() || !panel.isModified() || panel.name() != "Smoke test") {
    return 8;
  }

  panel.undo();
  if (!panel.canRedo() || price->value() == 414) {
    return 9;
  }

  panel.undo(true);
  if (price->value() != 414) {
    return 10;
  }

  auto* formula = dynamic_cast<glacier::LineEdit*>(panel.findChild("formula"));
  if (!formula || formula->geometry().width <= 0 || effects->geometry().y <= formula->geometry().bottom()) {
    return 11;
  }

  formula->setText("a.atk * 2");
  if (formula->text() != "a.atk * 2") {
    return 12;
  }

  const auto area = effects->geometry();
  const glacier::Vec2 add{area.x + area.width / 6, area.bottom() - 12};
  using enum glacier::render::InputEventType;
  panel.handle(renderer, {.type = MouseDown, .x = add.x, .y = add.y, .button = 1}, add);
  panel.handle(renderer, {.type = MouseUp, .x = add.x, .y = add.y, .button = 1}, add);
  if (!panel.isEditingEffect()) {
    return 13;
  }

  const glacier::Vec2 rate{680, 281};
  panel.handle(renderer, {.type = MouseDown, .x = rate.x, .y = rate.y, .button = 1}, rate);
  panel.handle(renderer, {.type = MouseUp, .x = rate.x, .y = rate.y, .button = 1}, rate);
  panel.handle(renderer, {.type = KeyBackspace}, rate);
  panel.handle(renderer, {.type = TextInput, .text = "25"}, rate);
  panel.handle(renderer, {.type = KeyEnter}, add);
  if (panel.isEditingEffect()) {
    return 18;
  }

  panel.undo();
  panel.undo(true);
  if (!panel.canUndo() || !panel.save()) {
    return 19;
  }

  const auto updated = read(file);
  if (updated[1]["effects"].size() != data[1]["effects"].size() + 1 || updated[1]["effects"].back()["value1"] != 0.25) {
    return 20;
  }

  panel.undo();
  if (!panel.save() || panel.isModified()) {
    return 14;
  }

  data[1]["name"] = "Smoke test";
  data[1]["price"] = 414;
  data[1]["damage"]["formula"] = "a.atk * 2";
  if (read(file) != data) {
    return 15;
  }

  panel.undo();
  panel.discard();
  if (panel.isModified() || panel.canUndo()) {
    return 16;
  }

  {
    constexpr int largeCount = 10001;
    if (panel.maximum() != 3 || panel.setMaximum(0) || !panel.setMaximum(largeCount) || !panel.isModified() || !panel.selectItem(largeCount)) {
      return 21;
    }

    const auto& blank = panel.items().back();
    if (blank.at("id") != largeCount || blank.at("itypeId") != 1 || blank.at("damage").at("formula") != "0" || !blank.at("effects").empty()) {
      return 22;
    }

    name->setText("Last");
    if (!panel.setMaximum(1) || panel.maximum() != 1 || panel.selectedId() != 1) {
      return 23;
    }

    panel.undo();
    if (panel.selectedId() != largeCount || panel.name() != "Last" || !panel.items().at(2).is_null()) {
      return 24;
    }

    panel.undo();
    panel.undo();
    if (panel.items() != data || panel.isModified()) {
      return 25;
    }

    panel.undo(true);
    panel.undo(true);
    panel.undo(true);
    if (panel.maximum() != 1 || !panel.save() || read(file).size() != 2 || panel.isModified()) {
      return 26;
    }

    panel.undo();
    panel.discard();
    if (panel.maximum() != 1 || panel.isModified() || panel.canUndo()) {
      return 27;
    }
  }

  name->setText("Conflicting");
  std::ofstream(file) << "[null]";
  if (panel.save() || panel.error().empty() || read(file).size() != 1) {
    return 17;
  }

  std::ofstream(file) << "{}";
  if (panel.load(file, nullptr, true) || !panel.isModified() || !panel.canUndo() || panel.name() != "Conflicting") {
    return 28;
  }

  const auto missing = file.parent_path() / file.stem() / "Items.json";
  if (panel.load(missing) || panel.error().empty() || panel.isModified() || panel.canUndo() || panel.canRedo() || panel.selectedId() != -1 || !panel.items().empty()) {
    return 29;
  }

  if (panel.save() || read(file) != Json::object()) {
    return 30;
  }

  std::ofstream(file) << data;
  if (!panel.load(file) || panel.selectedId() != 1 || panel.isModified()) {
    return 31;
  }

  std::ofstream(file) << "[null]";
  if (!panel.load(file, nullptr, true) || panel.maximum() != 0 || panel.setMaximum(0) || !panel.setMaximum(3)) {
    return 44;
  }

  panel.undo();
  if (panel.isModified() || panel.selectedId() != -1 || panel.maximum() != 0 || !panel.canRedo()) {
    return 45;
  }

  panel.undo(true);
  if (panel.maximum() != 3 || !panel.isModified() || !panel.selectItem(3)) {
    return 46;
  }

  return 0;
}
