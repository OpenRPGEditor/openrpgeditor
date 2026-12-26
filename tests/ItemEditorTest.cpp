#include "Editor/Database/ItemEditor.hpp"
#include "Editor/Database/EffectList.hpp"
#include "glacier/Glacier.hpp"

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
} // namespace

int main(int argc, char** argv) {
  std::error_code ec;
  const auto temp = fs::temp_directory_path(ec);
  if (ec) {
    return 1;
  }

  const auto file = temp / std::format("item-editor-{}.json", std::chrono::steady_clock::now().time_since_epoch().count());
  auto data = Json::parse(R"([null,{"id":1,"name":"Herb","price":2,"damage":{"formula":"a.atk","critical":false},"effects":[],"extra":99},null,{"id":3,"name":"Book"}])", nullptr, false);
  if (argc > 1) {
    data = read(argv[1]);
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

  auto* name = dynamic_cast<glacier::LineEdit*>(panel.findChild("name"));
  auto* price = dynamic_cast<glacier::SpinBox*>(panel.findChild("price"));
  auto* effects = dynamic_cast<editor::EffectList*>(panel.findChild("itemEffects"));
  if (!name || !price || !effects) {
    return 5;
  }

  if (!panel.selectItem(3) || panel.selectedId() != 3 || panel.selectItem(0)) {
    return 6;
  }

  panel.filter("0001:", false);
  if (panel.selectedId() != 1) {
    return 7;
  }

  panel.filter("", false);
  name->setText("Smoke test");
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

  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null});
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

  if (argc == 1) {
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

  return 0;
}
