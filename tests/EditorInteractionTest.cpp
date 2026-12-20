#include "Database/Database.hpp"
#include "Editor/App/DebugTable.hpp"
#include "Editor/App/FirstBoot/FirstBootWizard.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/App/PackageDialog.hpp"
#include "Editor/App/Settings/SettingsDialog.hpp"
#include "Editor/Database/ActorEditor.hpp"
#include "Editor/Database/ItemEditor.hpp"
#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/ClipboardManager.hpp"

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
  TableView messages;
  messages.setGeometry({0, 0, 640, 360});
  messages.setHeaders({"Severity", "Message"});
  DiagnosticBag diagnostics([](const Diagnostic&) {});
  const auto refresh = [&] { editor::updateDiagnostics(messages, diagnostics.entries()); };
  refresh();
  frame(messages);
  messages.setSelectedRow(0);
  messages.handleMouseMove({400, messages.rowRect(0).y + 4});
  for (int i = 0; i < 360; ++i)
    refresh();
  CHECK(messages.hoveredRow() == 0 && messages.selectedRow() == 0 && messages.rowCount() == 1);
  diagnostics.info("Loaded");
  refresh();
  CHECK(messages.cellText(0, 1) == "Loaded");
  diagnostics.clear();
  diagnostics.error("Replaced");
  refresh();
  CHECK(messages.cellText(0, 1) == "Replaced");
  diagnostics.info("Second");
  refresh();
  CHECK(messages.rowCount() == 2 && messages.hoveredRow() == 0);
  diagnostics.clear();
  refresh();
  CHECK(messages.rowCount() == 1 && messages.cellText(0, 1) == glacier::tr("No plugin diagnostics"));

  SettingsManager manager("interface.json");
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
  click(configure, pages->tabRect(3));
  CHECK(pages->currentIndex() == 3 && pages->page(3));
  auto* fallback = child<CheckBox>(*pages->page(3), "project_font_fallback");
  CHECK(fallback && !fallback->isChecked());
  click(configure, fallback->geometry());
  CHECK(apply->isEnabled() && !prefs.checked[editor::Preferences::ProjectFontFallback]);
  click(configure, apply->geometry());
  CHECK(prefs.checked[editor::Preferences::ProjectFontFallback]);
  prefs.write(manager.settings());
  CHECK(editor::Preferences::read(manager.settings()) == prefs);
  CHECK(manager.getJson().at("vsync").is_boolean());
  CHECK(manager.getJson().at("ui_scale").is_number_integer());
  CHECK(settings.isClosable() && !child<PushButton>(settings, "close"));
  click(configure, fallback->geometry());
  CHECK(apply->isEnabled());
  int rejected = 0;
  settings.rejected.connect([&] { ++rejected; });
  const auto bounds = settings.geometry();
  constexpr float side = Window::kTitleBarHeight;
  const Rect closeButton{bounds.right() - side, bounds.y, side, side};
  click(configure, closeButton, true);
  CHECK(settings.isOpen() && rejected == 0);
  click(configure, closeButton);
  CHECK(!settings.isOpen() && rejected == 1 && prefs.checked[editor::Preferences::ProjectFontFallback]);
  settings.open(prefs);
  settings.layout(area);
  CHECK(fallback->isChecked() && !apply->isEnabled());
  configure({.type = KeyEscape});
  CHECK(!settings.isOpen());
  std::ofstream(dir / "Items.json") << R"([null,{"id":1,"name":"Herb","price":2,"effects":[],"extra":99}])";
  Database database(dir.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(dir);
  {
    const EditStamp::Loading loading;
    auto& item = database.items.emplace().items().emplace_back();
    item.setValid(true);
    item.setId(1);
    item.setName("Herb");
    auto& actor = database.actors.emplace().actorList().emplace_back();
    actor.setValid(true);
    actor.setId(1);
    actor.setName("Hero");
  }
  editor::ItemEditor items;
  items.setGeometry(area);
  CHECK(items.load(dir / "Items.json"));
  frame(items);
  auto* itemName = child<LineEdit>(items, "name");
  CHECK(itemName);
  itemName->setText("Potion");
  CHECK(database.itemName(1) == "Potion" && database.documents->value(dir / "Items.json")[1]["name"] == "Herb");
  items.undo();
  CHECK(database.itemName(1) == "Herb");
  items.undo(true);
  CHECK(items.save() && database.itemName(1) == "Potion" && database.documents->value(dir / "Items.json")[1]["name"] == "Potion");
  items.undo();
  CHECK(database.itemName(1) == "Herb");
  items.discard();
  CHECK(database.itemName(1) == "Potion" && !database.items->isModified());
  rpgm::syncRecordName(dir / "other" / "Items.json", 1, "Wrong project");
  CHECK(database.itemName(1) == "Potion");
  auto* add = child<Widget>(items, "itemEffects");
  CHECK(add);
  auto edit = [&](const render::InputEvent& e) { items.handle(renderer, e, {e.x, e.y}); };
  const auto areaEffects = add->geometry();
  click(edit, {areaEffects.x, areaEffects.bottom() - 24, areaEffects.width / 3, 24});
  CHECK(items.isEditingEffect());
  edit({.type = KeyEnter});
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
  auto* actorList = child<TableView>(actors);
  auto* classId = child<ComboBox>(actors, "classId");
  CHECK(actorList && classId);
  auto shortcut = [&](render::InputEventType type) { return actors.handle(renderer, {.type = type}, {}); };
  CHECK(!shortcut(KeyCopy));
  actorList->setFocused(true);
  auto& clipboard = glacier::ClipboardManager::instance();
  CHECK(shortcut(KeyCopy));
  const auto copied = clipboard.getJson({"application/rpgmv-actors"});
  CHECK(copied && copied->size() == 1 && (*copied)[0]["name"] == "Hero" && clipboard.getJson({"application/rpgmz-actors"}) == copied);
  auto incoming = *copied;
  incoming[0]["id"] = 28;
  incoming[0]["name"] = "Guest";
  incoming[0]["classId"] = 77;
  incoming[0]["custom"] = 42;
  CHECK(clipboard.setJson({"application/rpgmz-actors"}, incoming));
  CHECK(shortcut(KeyPaste) && actors.name() == "Guest" && classId->items()[classId->currentIndex()] == "0077");
  level->setValue(2);
  CHECK(actors.document().records()[0].classId == 77);
  CHECK(database.actorName(1) == "Guest");
  CHECK(shortcut(KeyCut) && actors.name().empty() && database.actorName(1).empty());
  const auto cut = clipboard.getJson({"application/rpgmv-actors"});
  CHECK(cut && (*cut)[0]["id"] == 1 && (*cut)[0]["custom"] == 42 && (*cut)[0]["initialLevel"] == 2);
  actors.undo(false);
  CHECK(actors.name() == "Guest");
  actors.undo(false);
  actors.undo(false);
  CHECK(actors.name() == "Hero" && !actors.document().isModified());
  CHECK(clipboard.set({"application/rpgmv-actors"}, "[{}]"));
  CHECK(shortcut(KeyPaste) && !actors.document().isModified() && actors.document().canRedo());
  actorList->setFocused(false);
  CHECK(!shortcut(KeyCut));
  CHECK(database.actorName(1) == "Hero");
  actors.undo(true);
  CHECK(actorList->cellText(0, 0) == "0001: Guest*");
  CHECK(actors.save() && database.actorName(1) == "Guest" && database.documents->value(dir / "Actors.json")[1]["name"] == "Guest");
  CHECK(actorList->cellText(0, 0) == "0001: Guest");
  actors.undo(false);
  CHECK(database.actorName(1) == "Hero" && actorList->cellText(0, 0) == "0001: Hero*");
  actors.discard();
  CHECK(actorList->cellText(0, 0) == "0001: Guest");
  CHECK(database.actorName(1) == "Guest" && !database.actors->isModified());
  std::ofstream(dir / "Actors.json") << R"([null,{"id":1,"name":"Changed actor","classId":1,"initialLevel":1}])";
  std::ofstream(dir / "Items.json") << R"([null,{"id":1,"name":"Changed item","effects":[]}])";
  CHECK(actors.load(dir / "Actors.json", true) && database.actorName(1) == "Changed actor");
  CHECK(items.load(dir / "Items.json", nullptr, true) && database.itemName(1) == "Changed item");
  // A filtered row number differs from the document row and the RPG Maker ID.
  std::ofstream(dir / "Actors.json") << R"([null,{"id":1,"name":"Hero","classId":1,"initialLevel":1},null,{"id":3,"name":"Mage","classId":1,"initialLevel":1}])";
  CHECK(actors.load(dir / "Actors.json", true));
  actors.filter("Mage", true);
  level->setValue(2);
  CHECK(actorList->rowCount() == 1 && actorList->cellText(0, 0) == "0003: Mage*");
  actors.filter("", false);
  CHECK(actorList->cellText(0, 0) == "0001: Hero" && actorList->cellText(1, 0) == "0003: Mage*");
  std::ofstream(dir / "Actors.json") << "[null]";
  CHECK(!actors.save() && actorList->cellText(1, 0) == "0003: Mage*");
  actors.undo(false);
  CHECK(actorList->cellText(1, 0) == "0003: Mage");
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
  editor::ObjectPicker objects;
  editor::ObjectPicker::Objects names;
  for (int i = 1; i <= 200; ++i)
    names.emplace(i, std::format("Entry {}", i));
  objects.open("Items", std::move(names), 1, false);
  frame(objects);
  auto* results = child<TableView>(objects, "objects");
  CHECK(results && results->firstVisibleRow() == 0);
  const auto scrollToEnd = [](TableView* results, auto sendEvent) {
    const auto x = results->geometry().right() - 5;
    const auto top = results->rowRect(0).y + 5;
    const auto end = results->geometry().bottom() - 1;
    sendEvent({.type = MouseMove, .x = x, .y = top});
    sendEvent({.type = MouseDown, .x = x, .y = top, .button = 1, .leftButtonHeld = true});
    sendEvent({.type = MouseMove, .x = x, .y = end, .leftButtonHeld = true});
    sendEvent({.type = MouseUp, .x = x, .y = end, .button = 1, .leftButtonHeld = false});
    const auto lastPage = results->firstVisibleRow();
    if (lastPage <= 0)
      return false;
    sendEvent({.type = MouseMove, .x = x, .y = end, .leftButtonHeld = false});
    sendEvent({.type = MouseWheel, .y = 1});
    if (results->firstVisibleRow() >= lastPage)
      return false;
    sendEvent({.type = MouseWheel, .y = -1});
    return results->firstVisibleRow() == lastPage;
  };
  CHECK(scrollToEnd(results, [&](const render::InputEvent& e) { objects.handle(e); }) && objects.selectedId() == 1);
  click([&](const render::InputEvent& event) { objects.handle(event); }, results->rowRect(199));
  CHECK(objects.selectedId() == 200);
  ResourceManager::instance()->setBasepath(dir.string());
  const auto audio = dir / "audio/se", pictures = dir / "img/pictures";
  CHECK(fs::create_directories(audio, ec) && fs::create_directories(pictures, ec));
  // Test file selection independently of image or sound decoding.
  for (int i = 0; i < 80; ++i) {
    const auto name = std::format("test{:02}", i);
    std::ofstream(audio / (name + ".ogg"));
    std::ofstream(pictures / (name + ".png"));
  }
  picker.open(editor::AudioCategory::Se, {{"name", ""}});
  frame(picker);
  auto* sounds = child<ListWidget>(picker);
  CHECK(sounds && sounds->count() == 81);
  auto listen = [&](const render::InputEvent& e) { picker.handle(e, area); };
  CHECK(scrollToEnd(sounds, listen) && sounds->currentRow() == 0);
  click(listen, sounds->rowRect(80));
  CHECK(picker.audio()["name"] == "test79");
  editor::ImagePicker images;
  images.open("pictures", {}, [](std::string_view) { return Image{}; });
  frame(images);
  auto* files = child<ListWidget>(images);
  CHECK(files && files->count() == 81);
  auto browse = [&](const render::InputEvent& e) { images.handle(e); };
  CHECK(scrollToEnd(files, browse) && images.selectedImage().empty());
  click(browse, files->rowRect(80));
  CHECK(images.selectedImage() == "test79");
  images.openPair("pictures", "pictures", "test01", "Missing");
  frame(images);
  auto* overlay = dynamic_cast<ListWidget*>(images.findChild("overlayFiles"));
  CHECK(overlay && overlay->isVisible() && overlay->count() == 82 && images.selectedImage2() == "Missing");
  overlay->scrollToRow(1);
  click(browse, overlay->rowRect(1));
  CHECK(images.selectedImage() == "test01" && images.selectedImage2() == "test00");
  click(browse, files->rowRect(0));
  CHECK(images.isOpen() && images.selectedImage().empty() && images.selectedImage2() == "test00");
  images.open("pictures", "test02");
  frame(images);
  CHECK(!overlay->isVisible() && images.selectedImage2().empty() && images.selectedImage() == "test02");
  return 0;
}
