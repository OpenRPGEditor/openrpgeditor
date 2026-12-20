#include "Editor/App/FirstBoot/FirstBootWizard.hpp"
#include "Editor/App/PackageDialog.hpp"
#include "Editor/App/Settings/SettingsDialog.hpp"
#include "Editor/Database/ActorEditor.hpp"
#include "Editor/Database/ItemEditor.hpp"
#include "Editor/Picker/AudioPicker.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>

#define CHECK(expr)                                                                                                                                                                                    \
  do {                                                                                                                                                                                                 \
    if (!(expr)) {                                                                                                                                                                                     \
      std::fprintf(stderr, "line %d failed %s\n", __LINE__, #expr);                                                                                                                                    \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

namespace {
using namespace glacier;
using enum render::InputEventType;
namespace fs = std::filesystem;
struct Scratch {
  fs::path path;
  ~Scratch() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};
template <class Send>
void click(Send send, Rect box, bool dragOff = false) {
  const auto x = box.x + box.width / 2, y = box.y + box.height / 2;
  send({.type = MouseMove, .x = x, .y = y, .leftButtonHeld = false});
  send({.type = MouseDown, .x = x, .y = y, .button = 1, .leftButtonHeld = true});
  if (dragOff)
    send({.type = MouseMove, .x = 1, .y = 1, .leftButtonHeld = true});
  send({.type = MouseUp, .x = dragOff ? 1 : x, .y = dragOff ? 1 : y, .button = 1, .leftButtonHeld = false});
}
template <class T>
T* child(Object& parent, std::string_view id = {}) {
  for (const auto& item : parent.children()) {
    if (auto* result = dynamic_cast<T*>(item.get()); result && (id.empty() || result->objectName() == id))
      return result;
    if (auto* result = child<T>(*item, id))
      return result;
  }
  return nullptr;
}
} // namespace
int main() {
  std::error_code ec;
  const auto dir = fs::temp_directory_path(ec) / std::format("ore-interactions-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(!ec && fs::create_directory(dir, ec));
  Scratch cleanup{dir};
  Application app("Editor interaction tests");
  render::Renderer renderer({.vsync = false, .initialWidth = 1280, .initialHeight = 800});
  const auto theme = Theme::glacier();
  constexpr Rect area{0, 0, 1280, 800};
  auto frame = [&](Widget& panel) {
    renderer.beginFrame(theme);
    panel.render(renderer, theme);
    renderer.endFrame(false);
  };
  SettingsManager manager("interface.ini");
  manager.setConfigDirectory(dir);
  editor::FirstBootWizard wizard(manager);
  CHECK(wizard.open());
  auto navigate = [&](const render::InputEvent& event) { wizard.handle(renderer, event, area); };
  wizard.layout(area);
  frame(wizard);
  click(navigate, wizard.nextButton().geometry());
  CHECK(wizard.currentIndex() == 1);
  click(navigate, wizard.backButton().geometry());
  CHECK(wizard.currentIndex() == 0);
  click(navigate, wizard.nextButton().geometry());
  click(navigate, wizard.nextButton().geometry());
  CHECK(wizard.currentIndex() == 2);
  auto* slider = child<Slider>(*wizard.page(2), "scale");
  CHECK(slider);
  auto track = slider->geometry();
  track.x += track.width * .85f;
  track.width = 1;
  click(navigate, track);
  CHECK(slider->value() != 100);
  navigate({.type = KeyEscape});
  CHECK(!wizard.isOpen() && manager.settings().value("ui_scale").empty());

  std::ofstream(dir / "package.json") << R"({"name":"demo","main":"index.html","window":{"width":816,"height":624},"extra":42})";
  editor::PackageDialog package;
  CHECK(package.open(dir, 1));
  frame(package);
  auto send = [&](const render::InputEvent& event) { package.handle(event, area); };
  auto* tabs = child<TabWidget>(package);
  CHECK(tabs);
  auto* width = child<LineEdit>(*tabs->page(1), "width");
  CHECK(width);
  click(send, width->geometry());
  send({.type = TextInput, .text = "x"});
  CHECK(width->text() == "816x");
  click(send, tabs->tabRect(3));
  CHECK(tabs->currentIndex() == 1);
  send({.type = KeyBackspace});
  send({.type = KeyBackspace});
  send({.type = TextInput, .text = "8"});
  click(send, tabs->tabRect(3));
  frame(package);
  CHECK(tabs->currentIndex() == 3);
  auto* save = child<PushButton>(package);
  CHECK(save && save->text() == "Save");
  click(send, save->geometry(), true);
  CHECK(package.isOpen());
  click(send, save->geometry());
  CHECK(!package.isOpen());
  const auto result = nlohmann::ordered_json::parse(std::ifstream(dir / "package.json"), nullptr, false);
  CHECK(result.is_object() && result["window"]["width"] == 818 && result["extra"] == 42);
  editor::SettingsDialog settings;
  editor::Preferences prefs;
  settings.applied.connect([&](editor::Preferences p) { prefs = p; });
  settings.open(prefs);
  settings.layout(area);
  frame(settings);
  auto configure = [&](const render::InputEvent& event) {
    settings.handle(renderer, event, area);
    settings.layout(area);
  };
  auto* apply = child<PushButton>(settings, "apply");
  auto* pages = child<TabWidget>(settings, "tabs");
  CHECK(apply && pages && !apply->isEnabled());
  configure({.type = KeyTab});
  configure({.type = KeySpace});
  CHECK(apply->isEnabled());
  click(configure, apply->geometry(), true);
  CHECK(prefs == editor::Preferences{});
  click(configure, apply->geometry());
  CHECK(!apply->isEnabled() && prefs != editor::Preferences{});
  click(configure, pages->tabRect(1));
  CHECK(pages->currentIndex() == 1);
  CHECK(pages->page(1));
  auto* scale = child<SpinBox>(*pages->page(1), "ui_scale");
  CHECK(scale);
  const auto position = util::rectCenter(scale->geometry());
  configure({.type = MouseMove, .x = position.x, .y = position.y});
  configure({.type = MouseWheel, .y = 1});
  CHECK(scale->value() == prefs.scale + scale->singleStep());
  configure({.type = MouseWheel, .y = -1});
  CHECK(scale->value() == prefs.scale);
  configure({.type = KeyEscape});
  CHECK(!settings.isOpen());
  std::ofstream(dir / "Items.json") << R"([null,{"id":1,"name":"Herb","price":2,"effects":[],"extra":99}])";
  editor::ItemEditor items;
  items.setGeometry(area);
  CHECK(items.load(dir / "Items.json"));
  frame(items);
  auto* add = child<PushButton>(items, "addEffect");
  CHECK(add);
  auto edit = [&](const render::InputEvent& e) { items.handle(renderer, e, {e.x, e.y}); };
  click(edit, add->geometry());
  CHECK(items.isModified() && items.canUndo());
  items.undo();
  CHECK(!items.isModified());
  auto wheel = [&](auto& panel, SpinBox& spin, float delta) {
    auto p = util::rectCenter(spin.geometry());
    panel.handle(renderer, {.type = MouseMove, .x = p.x, .y = p.y}, p);
    return panel.handle(renderer, {.type = MouseWheel, .y = delta}, p);
  };
  auto* price = child<SpinBox>(items, "price");
  CHECK(price);
  CHECK(wheel(items, *price, .5f) && price->value() == 2);
  CHECK(wheel(items, *price, .5f) && price->value() == 3 && items.isModified());
  items.undo();
  CHECK(!items.isModified());
  std::ofstream(dir / "Actors.json") << R"([null,{"id":1,"name":"Hero","classId":1,"initialLevel":1,"maxLevel":5}])";
  editor::ActorEditor actors;
  actors.setGeometry(area);
  CHECK(actors.load(dir / "Actors.json"));
  frame(actors);
  auto* level = child<SpinBox>(actors, "initialLevel");
  CHECK(level);
  CHECK(wheel(actors, *level, 2) && level->value() == 3);
  CHECK(actors.document().records().front().initialLevel == 3);
  actors.undo(false);
  CHECK(level->value() == 2);
  actors.undo(false);
  CHECK(level->value() == 1 && !actors.document().isModified());
  editor::AudioPicker picker;
  picker.open(editor::AudioCategory::Se, {{"name", "bell"}, {"pan", 0}});
  frame(picker);
  auto* pan = child<SpinBox>(picker, "pan");
  auto* dial = child<Dial>(picker, "panDial");
  CHECK(pan && dial);
  const auto point = util::rectCenter(pan->geometry());
  picker.handle({.type = MouseMove, .x = point.x, .y = point.y}, area);
  picker.handle({.type = MouseWheel, .y = -2}, area);
  CHECK(pan->value() == -2 && dial->value() == -2 && picker.audio()["pan"] == -2);
  return 0;
}
