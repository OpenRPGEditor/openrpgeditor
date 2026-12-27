#include "Editor/Database/AnimationEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"

#include "Database/DatabaseFiles.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/GroupBox.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/DoubleSpinBox.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>
#include <png.h>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
namespace render = glacier::render;
using Json = editor::DatabasePages::Json;
using glacier::PushButton;
using glacier::SpinBox;
using enum render::InputEventType;

struct Fixture {
  explicit Fixture(fs::path directory)
  : root(std::move(directory)) {}

  Fixture(const Fixture&) = delete;
  Fixture(Fixture&&) = delete;
  Fixture& operator=(const Fixture&) = delete;
  Fixture& operator=(Fixture&&) = delete;

  fs::path root;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

bool failed(bool passed, const std::source_location& location = std::source_location::current()) {
  if (!passed) {
    std::println("Animation form check failed at line {}", location.line());
  }

  return !passed;
}

#define CHECK(expr)                                                                                                                                                                                    \
  if (failed(static_cast<bool>(expr))) {                                                                                                                                                               \
    return false;                                                                                                                                                                                      \
  }

template <typename T>
T* control(glacier::Widget& panel, std::string_view id) {
  return dynamic_cast<T*>(panel.findChild(id));
}

bool writeSheet(const fs::path& path) {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  image.width = 192;
  image.height = 192;
  image.format = PNG_FORMAT_RGBA;
  const std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(image), 255);
  const bool saved = png_image_write_to_file(&image, path.string().c_str(), 0, pixels.data(), 0, nullptr) != 0;
  png_image_free(&image);
  return saved;
}

bool checkEditor(bool mz) {
  std::error_code ec;
  const auto root = fs::current_path(ec) / std::format("ore-animation-form-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(!ec && fs::create_directories(root / "data", ec));
  const Fixture fixture{root};
  ResourceManager::instance()->setBasepath(root.string());
  std::ofstream(root / (mz ? "Game.rmmzproject" : "Game.rpgproject")) << (mz ? "RPGMZ 1.0.0" : "RPGMV 1.6.0");
  CHECK(fs::create_directories(root / "img/animations/Magic", ec));
  CHECK(writeSheet(root / "img/animations/Magic/Aura.png"));
  CHECK(fs::create_directories(root / "effects/Magic", ec));
  std::ofstream(root / "effects/Magic/Ice.efkefc") << "asset";
  std::ofstream(root / "effects/Magic/Ice.ogg") << "ignored";
  std::ofstream(root / "effects/Magic/Ice.efk") << "ignored";
  const auto file = root / rpgm::files::projectRelative(rpgm::files::ANIMATIONS);
  const auto source = Json::parse(R"([null,
    {"id":1,"name":"Bolt","frames":[[[0,0,0,100,0,false,255,0]],[],[]],"timings":[{"frame":1,"flashDuration":3,"extension":7}],
     "position":2,"animation1Name":"Missing","animation1Hue":30,"animation2Hue":240,"custom":{"keep":true}},
    {"id":2,"name":"Frost","displayType":1,"effectName":"Old","rotation":{"x":2.5,"y":10,"extra":"keep"},"speed":95,"scale":125,
     "soundTimings":[{"frame":20}],"flashTimings":[],"offsetZ":95},
    {"id":3,"name":"Sparse"},
    {"id":4,"name":"Plugin","rotation":"custom","speed":null,"offsetX":999999,"effectName":12,"displayType":12},
    {"id":5,"name":"Malformed","frames":false,"animation1Hue":-5}
  ])",
                                  nullptr, false);
  CHECK(!source.is_discarded());
  std::ofstream(file) << source;

  editor::DatabasePages pages;
  pages.setDirectory(root / "data");
  CHECK(pages.select(9));
  editor::AnimationEditor panel(pages);
  CHECK(panel.ready());
  constexpr glacier::Rect area{.x = 10, .y = 20, .width = 720, .height = 380};
  panel.setGeometry(area);
  panel.setRecord("/1");
  int previews = 0;
  panel.previewChanged.connect([&] {
    ++previews;
  });
  const auto* images = control<glacier::GroupBox>(panel, "sheets");
  const auto* particles = control<glacier::GroupBox>(panel, "particles");
  const auto* name = control<glacier::Widget>(panel, "name");
  const auto* label = control<glacier::Label>(panel, "placementLabel");
  CHECK(name != nullptr && label != nullptr);
  auto* placement = control<glacier::ComboBox>(panel, "placement");
  auto* bottom = control<glacier::CheckBox>(panel, "alignBottom");
  auto* sheet = control<PushButton>(panel, "animation1Name");
  const auto* secondSheet = control<PushButton>(panel, "animation2Name");
  CHECK(secondSheet != nullptr);
  auto* hue = control<SpinBox>(panel, "animation2Hue");
  auto* frames = control<PushButton>(panel, "frameLimit");
  auto* effect = control<PushButton>(panel, "effectName");
  auto* scale = control<SpinBox>(panel, "scale");
  auto* speed = control<SpinBox>(panel, "speed");
  auto* angle = control<glacier::DoubleSpinBox>(panel, "rotationX");
  auto* offset = control<SpinBox>(panel, "offsetX");
  CHECK(images != nullptr && particles != nullptr && placement != nullptr && bottom != nullptr && sheet != nullptr && hue != nullptr && frames != nullptr && effect != nullptr);
  CHECK(scale != nullptr && speed != nullptr && angle != nullptr && offset != nullptr);
  const auto send = [&](render::InputEventType type, std::string text = {}) {
    return panel.handle({.type = type, .text = std::move(text)}, area);
  };

  const auto click = [&](glacier::Rect bounds) {
    const auto point = glacier::util::rectCenter(bounds);
    panel.handle({.type = MouseMove, .x = point.x, .y = point.y}, area);
    CHECK(panel.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, area));
    return panel.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, area);
  };

  const auto aligned = [&] {
    const auto field = placement->geometry();
    CHECK(label->geometry().width >= glacier::measureDefaultText(label->text()).width);
    CHECK(name->geometry().x == field.x && name->geometry().width == field.width);
    return panel.isRightToLeft() ? field.right() <= label->geometry().x : label->geometry().right() <= field.x;
  };

  CHECK(aligned());
  CHECK(images->isVisible() && !particles->isVisible() && !bottom->isVisible());
  CHECK(placement->items().size() == 4 && placement->currentIndex() == 2);
  CHECK(sheet->text() == "Missing" && hue->value() == 240 && frames->text() == "3");
  CHECK(images->geometry().right() < panel.previewRect().x && sheet->geometry().width > 0);
  const auto preview = panel.previewRect();
  panel.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  const auto pointer = glacier::util::rectCenter(panel.previewRect());
  CHECK(!panel.handle({.type = MouseDown, .x = pointer.x, .y = pointer.y, .button = 1}, area));
  CHECK(glacier::util::abs(panel.previewRect().x - area.x) < .01F && panel.previewRect().width == preview.width);
  CHECK(images->geometry().x > panel.previewRect().right() && sheet->geometry().x > hue->geometry().x);
  panel.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  panel.setGeometry(area);
  CHECK(!pages.isModified() && !pages.canUndo());
  CHECK(pages.reload());
  hue->setValue(44);
  CHECK(!pages.canUndo() && pages.document() == source && previews == 0);
  CHECK(hue->value() == 240);
  placement->setCurrentIndex(3);
  hue->setValue(120);
  CHECK(pages.document().at(1).at("position") == 3 && pages.document().at(1).at("animation2Hue") == 120 && previews == 2);
  CHECK(pages.undo() && pages.undo() && pages.document() == source);
  panel.setRecord("/1");
  CHECK(click(secondSheet->geometry()) && panel.editingOverlay());
  CHECK(send(KeyEnd) && send(KeyEnter) && panel.editingOverlay());
  CHECK(send(KeyEnd) && send(KeyEnter) && !panel.editingOverlay());
  auto withSheet = source;
  withSheet.at(1).emplace("animation2Name", "Magic/Aura");
  CHECK(pages.document() == withSheet && secondSheet->text() == "Magic/Aura");
  CHECK(click(secondSheet->geometry()) && send(KeyHome) && send(KeyEscape));
  CHECK(!panel.editingOverlay() && pages.document() == withSheet);

  // The first click after switching record type must work without an intervening paint.
  panel.setRecord("/2");
  CHECK(click(bottom->indicatorRect()) && bottom->isChecked());
  CHECK(pages.document().at(2).at("alignBottom") == true);
  CHECK(pages.undo() && pages.document() == withSheet);
  CHECK(pages.undo() && pages.document() == source);
  panel.setRecord("/1");
  CHECK(click(sheet->geometry()) && panel.editingOverlay());
  CHECK(send(KeyEnter));
  CHECK(!panel.editingOverlay() && !pages.isModified());
  sheet->click();
  CHECK(send(KeyHome));
  CHECK(send(KeyEnter));
  CHECK(!panel.editingOverlay() && pages.document().at(1).at("animation1Name").get_ref<const std::string&>().empty());
  CHECK(pages.undo() && !pages.isModified());

  panel.setRecord("/1");
  sheet->click();
  CHECK(send(KeyHome));
  CHECK(pages.set("/1/name", "Changed"));
  CHECK(send(KeyEnter));
  CHECK(!panel.editingOverlay() && pages.document().at(1).at("animation1Name") == "Missing");
  CHECK(pages.undo() && pages.document() == source);
  panel.setRecord("/1");
  sheet->click();
  CHECK(send(KeyHome));
  CHECK(pages.reload());
  CHECK(send(KeyEnter));
  CHECK(!panel.editingOverlay() && pages.document() == source && !pages.isModified());
  panel.setRecord("/1");
  CHECK(!pages.watchRecord("/0").valid() && !pages.watchRecord("/1/name").valid());
  const auto first = pages.watchRecord("/1");
  const auto second = pages.watchRecord("/1");
  const auto other = pages.watchRecord("/2");
  CHECK(first.valid() && second.valid() && other.valid());
  CHECK(pages.set("/1/name", "Bolt") && first.valid());
  sheet->click();
  CHECK(send(KeyHome));
  CHECK(pages.set("/2/name", "Blizzard") && !other.valid() && first.valid());
  CHECK(send(KeyEnter));
  CHECK(!first.valid() && !second.valid());
  CHECK(pages.document().at(1).at("animation1Name").get_ref<const std::string&>().empty() && pages.document().at(2).at("name") == "Blizzard");
  const auto undoWatch = pages.watchRecord("/1");
  CHECK(pages.undo() && !undoWatch.valid() && pages.undo() && pages.document() == source);
  panel.setRecord("/1");
  const auto resizeWatch = pages.watchRecord("/1");
  CHECK(pages.setMaximum(4, mz) && !resizeWatch.valid() && pages.undo());
  const auto discardWatch = pages.watchRecord("/2");
  pages.discard();
  CHECK(!discardWatch.valid() && pages.document() == source);
  panel.setRecord("/1");
  const auto resize = [&](std::string count) {
    CHECK(click(frames->geometry()));
    CHECK(panel.activeDialog());
    CHECK(send(TextInput, std::move(count)));
    return send(KeyEnter);
  };

  CHECK(resize("2"));
  CHECK(pages.set("/1/timings/0/frame", 2));
  CHECK(send(KeyEnter));
  CHECK(!panel.editingOverlay() && pages.document().at(1).at("frames").size() == 3);
  CHECK(pages.undo() && pages.document() == source);
  panel.setRecord("/1");

  CHECK(resize("1000001"));
  CHECK(panel.activeDialog() != nullptr && !pages.isModified());
  CHECK(send(KeyEscape));
  CHECK(resize("2"));
  CHECK(panel.activeDialog() != nullptr && !pages.isModified());
  CHECK(send(KeyEscape));
  CHECK(resize("1"));
  CHECK(send(KeyEnter));
  CHECK(panel.activeDialog() != nullptr && !pages.isModified());
  CHECK(send(KeyEscape));
  CHECK(resize("2"));
  CHECK(send(KeyEnter));
  CHECK(!panel.editingOverlay() && pages.document().at(1).at("frames").size() == 2);
  CHECK(pages.document().at(1).at("frames").at(0) == source.at(1).at("frames").at(0));
  CHECK(pages.document().at(1).at("timings") == source.at(1).at("timings"));
  CHECK(resize("5"));
  CHECK(panel.activeDialog() == nullptr && pages.document().at(1).at("frames").size() == 5 && pages.document().at(1).at("frames").at(4) == Json::array());
  CHECK(pages.undo() && pages.undo() && pages.document() == source);

  panel.setRecord("/2");
  CHECK(aligned());
  panel.setGeometry({.x = area.x, .y = area.y, .width = 500, .height = area.height});
  CHECK(aligned());
  panel.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  panel.setGeometry(area);
  CHECK(aligned());
  panel.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  panel.setGeometry(area);
  CHECK(!images->isVisible() && particles->isVisible() && bottom->isVisible());
  CHECK(placement->items().size() == 3 && placement->currentIndex() == 1 && !bottom->isChecked());
  CHECK(scale->value() == 125 && speed->value() == 95 && angle->value() == 2.5);
  CHECK(effect->text() == "Old" && !pages.isModified());
  CHECK(particles->geometry().right() < panel.previewRect().x && offset->geometry().right() < panel.previewRect().x);
  panel.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  panel.setGeometry(area);
  CHECK(particles->geometry().x > panel.previewRect().right() && offset->geometry().x > panel.previewRect().right());
  constexpr glacier::Rect narrow{.x = 10, .y = 20, .width = 390, .height = 240};
  panel.setGeometry(narrow);
  CHECK(panel.previewRect().x == 10 && panel.previewRect().height > 0 && panel.previewRect().y > 20);
  const auto* scroll = control<glacier::ScrollArea>(panel, "animationSettings");
  CHECK(scroll != nullptr && scroll->maxScrollY() > 0 && scroll->scrollbarTrackRect().x < narrow.x + 10);
  const auto over = glacier::util::rectCenter(scroll->geometry());
  panel.handle({.type = MouseMove, .x = over.x, .y = over.y}, narrow);
  CHECK(panel.handle({.type = MouseWheel, .y = -1}, narrow));
  const float moved = scroll->scrollOffsetY();
  panel.handle({.type = MouseLeave}, narrow);
  CHECK(!panel.handle({.type = MouseWheel, .y = -1}, narrow) && moved > 0 && scroll->scrollOffsetY() == moved);
  const auto thumb = glacier::util::rectCenter(scroll->scrollbarThumbRect());
  const float end = scroll->geometry().bottom() + 10;
  CHECK(panel.handle({.type = MouseDown, .x = thumb.x, .y = thumb.y, .button = 1}, narrow));
  CHECK(panel.handle({.type = MouseMove, .x = thumb.x, .y = end, .leftButtonHeld = true}, narrow));
  CHECK(panel.handle({.type = MouseUp, .x = thumb.x, .y = end, .button = 1}, narrow));
  CHECK(scroll->scrollOffsetY() == scroll->maxScrollY() && !pages.isModified());
  panel.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  panel.setGeometry(area);
  CHECK(click(effect->geometry()));
  CHECK(send(KeyEnter));
  CHECK(panel.activeDialog() == nullptr && !pages.isModified());
  effect->click();
  CHECK(send(TextInput, "Magic"));
  CHECK(send(KeyEnter));
  CHECK(panel.activeDialog() != nullptr && !pages.isModified());
  CHECK(send(TextInput, "Ice"));
  CHECK(send(KeyEnter));
  CHECK(panel.activeDialog() == nullptr && pages.document().at(2).at("effectName") == "Magic/Ice");
  CHECK(pages.undo() && pages.document() == source);
  panel.setRecord("/2");
  effect->click();
  CHECK(pages.set("/2/name", "Blizzard") && pages.undo());
  CHECK(send(KeyHome));
  CHECK(!panel.editingOverlay() && pages.document() == source);
  effect->click();
  panel.setRecord("/3");
  CHECK(!panel.editingOverlay() && speed->value() == 100 && scale->value() == 100 && angle->value() == 0);
  CHECK(!pages.isModified());
  angle->setValue(-7.25);
  CHECK(pages.document().at(3).at("rotation").at("x") == -7.25);
  CHECK(pages.undo() && pages.document() == source);

  panel.setRecord("/4");
  CHECK(!angle->isEnabled() && !speed->isEnabled() && !offset->isEnabled() && !effect->isEnabled() && !placement->isEnabled());
  panel.setRecord("/5");
  const auto* firstHue = control<SpinBox>(panel, "animation1Hue");
  CHECK(!frames->isEnabled() && firstHue != nullptr && !firstHue->isEnabled());
  CHECK(!pages.isModified());
  panel.setRecord("/2");
  bottom->click();
  scale->setValue(80);
  speed->setValue(120);
  angle->setValue(-10.5);
  offset->setValue(-23);
  auto expected = source;
  expected.at(2).emplace("alignBottom", true);
  expected.at(2).at("scale") = 80;
  expected.at(2).at("speed") = 120;
  expected.at(2).at("rotation").at("x") = -10.5;
  expected.at(2).emplace("offsetX", -23);
  CHECK(pages.document() == expected && pages.save() && !pages.isModified());
  CHECK(Json::parse(std::ifstream(file), nullptr, false) == expected);
  CHECK(pages.undo() && pages.isModified() && pages.undo(true) && !pages.isModified());
  return true;
}
} // namespace

int main() {
  return checkEditor(false) && checkEditor(true) ? EXIT_SUCCESS : EXIT_FAILURE;
}
