#include "Editor/Database/CommonEventPreview.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace util = glacier::util;
using Json = nlohmann::ordered_json;

void require(bool passed, std::source_location line = std::source_location::current()) {
  if (!passed) {
    std::cerr << "Common event preview test failed at " << line.line() << "\n";
    std::quick_exit(EXIT_FAILURE);
  }
}

Json command(int code, Json args = Json::array(), int indent = 0) {
  return {{"code", code}, {"parameters", std::move(args)}, {"indent", indent}};
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  editor::CommonEventPreview preview;
  preview.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  const glacier::Rect area{.x = 0, .y = 0, .width = 1024, .height = 700};
  const auto list = Json::array({
      command(231, {1, "Day"}),
      command(111, {0, 4, 0}),
      command(111, {1, 7, 0, 1, 0}, 1),
      command(231, {2, "Night"}, 2),
      command(412, {}, 1),
      command(412),
      command(355, {"$gameScreen.showPicture(3, 'Missing', 0);"}),
      command(0),
  });
  std::vector<std::string> loads;
  const auto load = [&](std::string_view name) {
    loads.emplace_back(name);
    if (name == "Missing") {
      return glacier::Image{};
    }

    constexpr std::array<std::uint8_t, 4> pixel{10, 40, 80, 255};
    return glacier::Image::fromRGBA8(1, 1, pixel);
  };
  const editor::CommonEventPreview::Names switches{{4, "Door"}};
  const editor::CommonEventPreview::Names variables{{7, "Hour"}};
  const auto original = list.dump();
  require(!preview.isOpen() && !preview.open(list, switches, variables, {}));
  require(preview.open(list, switches, variables, load) && preview.isOpen());
  require(!preview.open(list, {}, {}, load));
  preview.layout(area);
  const auto find = [&]<typename T = glacier::Widget>(std::string_view name) {
    auto* widget = dynamic_cast<T*>(preview.findChild(name));
    require(widget != nullptr);
    return widget;
  };
  const auto press = [&](glacier::Rect bounds) {
    const auto middle = util::rectCenter(bounds);
    require(area.contains(middle));
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      preview.handle({.type = type, .x = middle.x, .y = middle.y, .button = 1});
    }

    preview.layout(area);
  };

  const auto click = [&](std::string_view name) {
    press(find(name)->geometry());
  };

  const auto* frame = find.operator()<glacier::Slider>("frame");
  const auto* play = find.operator()<glacier::PushButton>("play");
  const auto* status = find.operator()<glacier::Label>("status");
  const auto* table = find.operator()<glacier::TableView>("inputList");
  const auto* number = find.operator()<glacier::SpinBox>("number");
  const auto* enabled = find.operator()<glacier::CheckBox>("enabled");
  const auto* picture = find("picture");
  const auto full = picture->geometry();
  require(full.height > 200 && full.width > 350 && !find("inputs")->isVisible());
  require(loads == std::vector<std::string>{"Day"} && !find("previous")->isEnabled() && find("next")->isEnabled());
  require(frame->value() == 1 && frame->maximum() == 3 && frame->integralValues() && play->text() == "Pause");
  click("play");
  require(play->text() == "Play");
  click("fast");
  require(find.operator()<glacier::CheckBox>("fast")->isChecked());
  click("next");
  require(loads.back() == "Night" && frame->value() == 2 && play->text() == "Play");
  click("next");
  require(loads.back() == "Missing" && !find("next")->isEnabled() && status->text().contains("Missing"));
  click("previous");
  require(frame->value() == 2 && loads.back() == "Night");
  click("frame");
  require(frame->isFocused());
  preview.handle({.type = KeyHome});
  require(frame->value() == 1 && loads.back() == "Day");

  const auto count = loads.size();
  click("test");
  require(find("inputs")->isVisible() && picture->geometry().right() < table->geometry().x);
  require(table->rowCount() == 2 && table->selectedRow() == 0 && table->cellText(0, 0).contains("Door"));
  require(table->cellText(1, 0).contains("Hour") && table->cellText(1, 1) == "0");
  require(enabled->isVisible() && !enabled->isChecked() && !number->isVisible());
  click("enabled");
  require(enabled->isChecked() && table->cellText(0, 1) == "On");
  press(table->rowRect(1));
  require(number->isVisible() && !enabled->isVisible());
  const auto typeNumber = [&](std::string text) {
    click("number");
    preview.handle({.type = KeySelectAll, .control = true});
    preview.handle({.type = TextInput, .text = std::move(text)});
    require(number->hasPendingChange());
  };

  typeNumber("-9");
  press(table->rowRect(0));
  require(enabled->isChecked() && table->cellText(1, 1) == "-9");
  preview.handle({.type = KeyDown});
  preview.layout(area);
  require(table->selectedRow() == 1 && number->isVisible() && number->value() == -9);

  typeNumber("27");
  preview.handle({.type = KeyEscape});
  require(preview.isOpen() && !number->hasPendingChange() && number->value() == -9);
  typeNumber("12");
  preview.handle({.type = KeyEnter});
  require(preview.isOpen() && table->cellText(1, 1) == "12");
  preview.handle({.type = MouseWheel, .y = -1});
  require(number->value() == 11 && table->cellText(1, 1) == "11");

  preview.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  preview.layout(area);
  require(table->geometry().right() < picture->geometry().x && !frame->isRightToLeft());
  require(find("previous")->geometry().right() < frame->geometry().x && frame->geometry().right() < find("next")->geometry().x);
  click("test");
  require(picture->geometry().width == full.width && loads.size() == count);
  click("restart");
  require(play->text() == "Pause" && loads.back() == "Day");
  preview.handle({.type = KeyEscape});
  require(!preview.isOpen() && list.dump() == original);

  require(preview.open(list, switches, variables, load));
  preview.layout(area);
  require(!find("inputs")->isVisible() && !enabled->isChecked() && table->cellText(1, 1) == "0");
  click("closePreview");
  require(!preview.isOpen());
  const auto pair = Json::array({command(231, {1, "Day"}), command(111, {1, 7, 0, 1, 0}), command(412), command(111, {1, 8, 0, 2, 0}), command(412), command(0)});
  require(preview.open(pair, {}, {{7, "Hour"}, {8, "Minute"}}, load));
  preview.layout(area);
  click("test");
  require(table->rowCount() == 2 && number->isVisible());
  typeNumber("23");
  press(table->rowRect(1));
  require(table->cellText(0, 1) == "23" && number->value() == 0);
  typeNumber("45");
  preview.handle({.type = KeyTab});
  require(table->cellText(1, 1) == "45");
  press(table->rowRect(0));
  require(number->value() == 23);
  preview.handle({.type = KeyEscape});
  require(!preview.isOpen());

  const auto empty = loads.size();
  require(preview.open(Json::array({command(355, {"runScript()"}), command(0)}), {}, {}, load));
  require(!play->isEnabled() && !frame->isEnabled() && !find("test")->isEnabled() && !status->text().empty());
  preview.handle({.type = KeyEscape});
  require(preview.open(Json::array({command(411)}), {}, {}, load));
  require(!play->isEnabled() && loads.size() == empty && list.dump() == original);
}
