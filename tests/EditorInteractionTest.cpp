#include "Database/Database.hpp"
#include "Editor/App/DebugTable.hpp"
#include "Editor/App/FirstBoot/FirstBootWizard.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/App/PackageDialog.hpp"
#include "Editor/App/Settings/SettingsController.hpp"
#include "Editor/App/Settings/SettingsDialog.hpp"
#include "Editor/Database/ActorEditor.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/ItemEditor.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/ClipboardManager.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include <nlohmann/json.hpp>
#include <string>

#include <chrono>
#include <cstddef>
#include <format>
#include <fstream>
#include <iostream>
#include <png.h>

#define CHECK(expr)                                                                                                                                                                                    \
  if (const auto passed = static_cast<bool>(expr); !passed) {                                                                                                                                          \
    std::cerr << "Check failed at line " << __LINE__ << " (" << #expr << ")\n";                                                                                                                        \
    return 1;                                                                                                                                                                                          \
  }

namespace {
using enum glacier::render::InputEventType;
namespace fs = std::filesystem;

struct Scratch {
  fs::path path;

  ~Scratch() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

template <class Send>
void click(Send send, glacier::Rect box, bool dragOff = false) {
  const auto x = box.x + box.width / 2, y = box.y + box.height / 2;
  send({.type = MouseMove, .x = x, .y = y, .leftButtonHeld = false});
  send({.type = MouseDown, .x = x, .y = y, .button = 1, .leftButtonHeld = true});
  if (dragOff) {
    send({.type = MouseMove, .x = 1, .y = 1, .leftButtonHeld = true});
  }

  send({.type = MouseUp, .x = dragOff ? 1 : x, .y = dragOff ? 1 : y, .button = 1, .leftButtonHeld = false});
}

template <class Send>
bool cancelsPress(glacier::PushButton& button, Send send) {
  int clicks = 0;
  const auto connection = button.clicked.connectScoped([&clicks] {
    ++clicks;
  });

  click(send, button.geometry(), true);
  const auto point = glacier::util::rectCenter(button.geometry());
  const auto interrupted = [&](glacier::render::InputEventType cancel) {
    send({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true});
    if (!button.isPressed() || clicks != 0) {
      return false;
    }

    send({.type = cancel, .x = point.x, .y = point.y, .leftButtonHeld = false});
    send({.type = MouseUp, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = false});
    return !button.isPressed() && clicks == 0;
  };

  return interrupted(MouseMove) && interrupted(MouseLeave) && interrupted(FocusLost);
}

template <class T>
T* child(glacier::Object& parent, std::string_view id = {}) {
  for (const auto& item : parent.children()) {
    if (auto* result = dynamic_cast<T*>(item.get()); result && (id.empty() || result->objectName() == id)) {
      return result;
    }

    if (auto* result = child<T>(*item, id)) {
      return result;
    }
  }

  return nullptr;
}
} // namespace

int main() {
  std::error_code ec;
  const auto dir = fs::temp_directory_path(ec) / std::format("ore-interactions-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(!ec && fs::create_directory(dir, ec));
  Scratch cleanup{dir};
  glacier::Application app("Editor interaction tests");
  glacier::render::Renderer renderer({.vsync = false, .initialWidth = 1280, .initialHeight = 800});
  const auto theme = glacier::Theme::glacier();
  constexpr glacier::Rect area{0, 0, 1280, 800};
  auto frame = [&](glacier::Widget& panel) {
    renderer.beginFrame(theme);
    panel.render(renderer, theme);
    renderer.endFrame(false);
  };

  glacier::TableView messages;
  messages.setGeometry({0, 0, 640, 360});
  messages.setHeaders({"Severity", "Message"});
  glacier::DiagnosticBag diagnostics([](const glacier::Diagnostic&) {});
  const auto refresh = [&] {
    editor::updateDiagnostics(messages, diagnostics.entries());
  };

  refresh();
  frame(messages);
  messages.setSelectedRow(0);
  messages.handleMouseMove({400, messages.rowRect(0).y + 4});
  for (int i = 0; i < 360; ++i) {
    refresh();
  }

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

  glacier::SettingsManager manager("interface.json");
  manager.setConfigDirectory(dir);
  editor::FirstBootWizard wizard(manager);
  CHECK(wizard.open());
  auto navigate = [&](const glacier::render::InputEvent& event) {
    wizard.handle(renderer, event, area);
  };

  wizard.layout(area);
  frame(wizard);
  click(navigate, wizard.nextButton().geometry());
  CHECK(wizard.currentIndex() == 1);
  click(navigate, wizard.backButton().geometry());
  CHECK(wizard.currentIndex() == 0);
  click(navigate, wizard.nextButton().geometry());
  click(navigate, wizard.nextButton().geometry());
  CHECK(wizard.currentIndex() == 2);
  auto* slider = child<glacier::Slider>(*wizard.page(2), "scale");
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
  CHECK(package.ready() && package.open(dir, 1));
  frame(package);
  auto send = [&](const glacier::render::InputEvent& event) {
    package.handle(event, area);
  };

  const auto* tabs = child<glacier::TabWidget>(package, "tabs");
  const auto* packageStatus = child<glacier::Label>(package, "status");
  const auto* packageFooter = child<glacier::Widget>(package, "footer");
  const auto* packageApply = child<glacier::PushButton>(package, "apply");
  const auto* packageCancel = child<glacier::PushButton>(package, "cancel");
  const auto* save = child<glacier::PushButton>(package, "save");
  CHECK(tabs && tabs->count() == 4 && packageStatus && packageFooter && packageApply && packageCancel && save);
  CHECK(packageStatus->text() == "package.json" && save->text() == "Save");
  for (const auto direction : {glacier::LayoutDirection::RightToLeft, glacier::LayoutDirection::LeftToRight}) {
    package.setLayoutDirection(direction);
    frame(package);
    CHECK(tabs->page(1)->layoutDirection() == direction);
    CHECK(tabs->geometry().bottom() <= packageStatus->geometry().y && packageStatus->geometry().bottom() <= packageFooter->geometry().y);
    CHECK((tabs->tabRect(0).x > tabs->tabRect(1).x) == (direction == glacier::LayoutDirection::RightToLeft));
    for (const auto* button : {save, packageApply, packageCancel}) {
      CHECK(packageFooter->geometry().contains(glacier::util::rectCenter(button->geometry())));
    }
  }

  const auto cycle = [&](bool back = false) {
    send({.type = KeyTab, .shift = back, .control = true});
    frame(package);
    return tabs->currentIndex();
  };

  CHECK(cycle() == 2 && cycle() == 3 && cycle() == 0 && cycle(true) == 3 && cycle(true) == 2 && cycle(true) == 1);
  for (const auto* key : {"resizable", "frame", "fullscreen", "always_on_top", "toolbar"}) {
    const auto* flag = child<glacier::CheckBox>(*tabs->page(1), key);
    CHECK(flag != nullptr);
    const bool original = flag->isChecked();
    click(send, flag->geometry());
    CHECK(flag->isChecked() != original);
  }

  auto* width = child<glacier::LineEdit>(*tabs->page(1), "width");
  CHECK(width);
  click(send, width->geometry());
  send({.type = TextInput, .text = "x"});
  CHECK(width->text() == "816x" && cycle() == 1 && width->text() == "816x");
  click(send, tabs->tabRect(3));
  CHECK(tabs->currentIndex() == 1);
  send({.type = KeyBackspace});
  send({.type = KeyBackspace});
  send({.type = TextInput, .text = "8"});
  click(send, tabs->tabRect(3));
  frame(package);
  CHECK(tabs->currentIndex() == 3);
  auto* raw = dynamic_cast<glacier::ScriptEditor*>(tabs->page(3));
  CHECK(raw);
  const std::string draft(raw->text());
  raw->setText("{");
  CHECK(cycle() == 3 && raw->text() == "{");
  click(send, tabs->tabRect(0));
  CHECK(tabs->currentIndex() == 3 && raw->text() == "{" && packageStatus->text() != "package.json");
  raw->setText(draft);
  click(send, tabs->tabRect(2));
  frame(package);
  const auto* nodejs = child<glacier::CheckBox>(*tabs->page(2), "nodejs");
  CHECK(tabs->currentIndex() == 2 && nodejs && nodejs->isChecked());
  click(send, nodejs->geometry());
  CHECK(!nodejs->isChecked());
  click(send, packageApply->geometry());
  CHECK(package.isOpen() && packageStatus->text() == "Saved package.json");
  click(send, tabs->tabRect(0));
  frame(package);
  const auto* packageName = child<glacier::LineEdit>(*tabs->page(0), "name");
  CHECK(tabs->currentIndex() == 0 && packageName && packageName->text() == "demo");
  click(send, packageName->geometry());
  send({.type = TextInput, .text = "x"});
  CHECK(packageName->text() == "demox");
  click(send, packageCancel->geometry());
  CHECK(!package.isOpen() && package.open(dir, 3));
  frame(package);
  CHECK(packageName->text() == "demo" && !nodejs->isChecked());

  click(send, save->geometry(), true);
  CHECK(package.isOpen());
  click(send, save->geometry());
  CHECK(!package.isOpen());
  const auto result = nlohmann::ordered_json::parse(std::ifstream(dir / "package.json"), nullptr, false);
  CHECK(result.is_object() && result.at("window").at("width") == 818 && result.at("extra") == 42 && result.at("name") == "demo" && result.at("nodejs") == false);

  const auto& window = result.at("window");
  CHECK(window.at("resizable") == false && window.at("frame") == false);
  CHECK(window.at("fullscreen") == true && window.at("always_on_top") == true && window.at("toolbar") == true);

  // Broken window metadata must never be indexed or erased by the structured pages.
  const auto malformed = nlohmann::ordered_json{{"name", "demo"}, {"main", "index.html"}, {"window", "invalid"}, {"extra", 42}};
  const auto file = dir / "package.json";
  std::ofstream(file) << malformed;
  CHECK(package.open(dir, 1));
  frame(package);
  CHECK(tabs->currentIndex() == 3 && cycle() == 3);
  click(send, packageApply->geometry());
  CHECK(package.isOpen() && nlohmann::ordered_json::parse(std::ifstream(file), nullptr, false) == malformed);
  raw->setText(result.dump());
  CHECK(cycle() == 0);
  click(send, save->geometry());
  CHECK(!package.isOpen() && nlohmann::ordered_json::parse(std::ifstream(file), nullptr, false) == result);

  editor::SettingsDialog settings;
  editor::Preferences prefs;
  settings.applied.connect([&](editor::Preferences p) {
    prefs = p;
  });

  settings.open(prefs);
  settings.layout(area);
  frame(settings);
  auto configure = [&](const glacier::render::InputEvent& event) {
    settings.handle(renderer, event, area);
    settings.layout(area);
  };

  auto* apply = child<glacier::PushButton>(settings, "apply");
  auto* pages = child<glacier::TabWidget>(settings, "tabs");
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
  auto* system = child<glacier::RadioButton>(*pages->page(1), "system");
  auto* sync = child<glacier::CheckBox>(*pages->page(1), "vsync");
  CHECK(system && sync && system->isChecked());
  auto* form = dynamic_cast<glacier::JsonLayout*>(system->parentWidget()->parentWidget());
  CHECK(form && form->geometry().x <= system->geometry().x - 2 && form->geometry().x <= sync->geometry().x - 2);
  auto firstButton = [&] {
    return glacier::util::min(apply->geometry().x, glacier::util::min(child<glacier::PushButton>(settings, "ok")->geometry().x, child<glacier::PushButton>(settings, "cancel")->geometry().x));
  };

  glacier::DialogButtonBox::setUserAlignment(glacier::DialogAlignment::Right);
  float previous = -1;
  for (auto id : {"left", "center", "right"}) {
    auto* radio = child<glacier::RadioButton>(*pages->page(1), id);
    CHECK(radio);
    click(configure, radio->geometry());
    frame(settings);
    CHECK(radio->isChecked() && firstButton() > previous && prefs.alignment == 0);
    CHECK(glacier::DialogButtonBox::userAlignment() == glacier::DialogAlignment::Right);
    previous = firstButton();
  }

  click(configure, system->geometry());
  glacier::DialogButtonBox::setUserAlignment({});
  CHECK(!apply->isEnabled());
  click(configure, sync->geometry());
  CHECK(sync->isChecked() && apply->isEnabled());
  click(configure, apply->geometry());
  CHECK(prefs.checked.at(editor::Preferences::VSync));
  settings.setAppliedVSync(false);
  settings.layout(area);
  CHECK(!sync->isChecked() && !apply->isEnabled());
  auto* scale = child<glacier::SpinBox>(*pages->page(1), "ui_scale");
  CHECK(scale);
  const auto position = glacier::util::rectCenter(scale->geometry());
  configure({.type = MouseMove, .x = position.x, .y = position.y});
  configure({.type = MouseWheel, .y = 1});
  CHECK(scale->value() == prefs.scale + scale->singleStep());
  configure({.type = MouseWheel, .y = -1});
  CHECK(scale->value() == prefs.scale);
  click(configure, pages->tabRect(3));
  CHECK(pages->currentIndex() == 3 && pages->page(3));
  auto* fallback = child<glacier::CheckBox>(*pages->page(3), "project_font_fallback");
  CHECK(fallback && fallback->isChecked());
  click(configure, fallback->geometry());
  CHECK(apply->isEnabled() && prefs.checked.at(editor::Preferences::ProjectFontFallback));
  click(configure, apply->geometry());
  CHECK(!prefs.checked.at(editor::Preferences::ProjectFontFallback));
  prefs.write(manager.settings());
  CHECK(editor::Preferences::read(manager.settings()) == prefs);
  CHECK(manager.getJson().at("vsync").is_boolean());
  CHECK(manager.getJson().at("ui_scale").is_number_integer());
  CHECK(settings.isClosable() && !child<glacier::PushButton>(settings, "close"));
  click(configure, fallback->geometry());
  CHECK(apply->isEnabled());
  int rejected = 0;
  settings.rejected.connect([&] {
    ++rejected;
  });

  const auto bounds = settings.geometry();
  constexpr float side = glacier::Window::TITLE_BAR_HEIGHT;
  const glacier::Rect closeButton{bounds.right() - side, bounds.y, side, side};
  click(configure, closeButton, true);
  CHECK(settings.isOpen() && rejected == 0);
  click(configure, closeButton);
  CHECK(!settings.isOpen() && rejected == 1 && !prefs.checked.at(editor::Preferences::ProjectFontFallback));
  settings.open(prefs);
  settings.layout(area);
  CHECK(!fallback->isChecked() && !apply->isEnabled());
  configure({.type = KeyEscape});
  CHECK(!settings.isOpen());

  const auto* cancelSettings = child<glacier::PushButton>(settings, "cancel");
  const auto* saveSettings = child<glacier::PushButton>(settings, "ok");
  CHECK(cancelSettings && saveSettings);
  const auto savedPrefs = prefs;
  settings.open(prefs);
  settings.layout(area);
  for (const int index : {1, 2, 3, 0}) {
    configure({.type = KeyTab, .control = true});
    CHECK(pages->currentIndex() == index);
  }

  configure({.type = KeyTab, .shift = true, .control = true});
  CHECK(pages->currentIndex() == 3);
  for (const std::string id : {"ui_font", "command_font"}) {
    const auto* family = child<glacier::PushButton>(*pages->page(3), id);
    const auto* reset = child<glacier::PushButton>(*pages->page(3), id + "_reset");
    const auto* size = child<glacier::SpinBox>(*pages->page(3), id + "_size");
    CHECK(family && reset && size);
    const std::string original(family->text());
    const auto points = size->value();
    click(configure, family->geometry());
    frame(settings);
    configure({.type = KeyEscape});
    CHECK(settings.isOpen() && family->text() == original);
    click(configure, family->geometry());
    frame(settings);
    configure({.type = KeyHome});
    configure({.type = KeyEnter});
    if (family->text() == original) {
      click(configure, family->geometry());
      frame(settings);
      configure({.type = KeyEnd});
      configure({.type = KeyEnter});
    }

    CHECK(settings.isOpen() && !family->text().empty() && family->text() != original);
    const auto center = glacier::util::rectCenter(size->geometry());
    configure({.type = MouseMove, .x = center.x, .y = center.y});
    configure({.type = MouseWheel, .y = 1});
    CHECK(size->value() == points + size->singleStep());
    click(configure, reset->geometry());
    CHECK(family->text() == original && size->value() == points && !apply->isEnabled());
  }

  std::size_t toggles = 0;
  for (const int index : {0, 1, 2, 3}) {
    click(configure, pages->tabRect(index));
    CHECK(pages->currentIndex() == index);
    for (const auto& field : editor::Preferences::FIELDS) {
      const auto* toggle = child<glacier::CheckBox>(*pages->page(index), field.key);
      if (toggle == nullptr) {
        continue;
      }

      ++toggles;
      const bool before = toggle->isChecked();
      click(configure, toggle->geometry());
      CHECK(toggle->isChecked() != before && apply->isEnabled());
      if (field.option == editor::Preferences::Guides) {
        CHECK(!child<glacier::CheckBox>(*pages->page(index), "dotted")->isEnabled());
        CHECK(!child<glacier::CheckBox>(*pages->page(index), "rounded")->isEnabled());
      } else if (field.option == editor::Preferences::SystemColors) {
        CHECK(!child<glacier::CheckBox>(*pages->page(index), "light")->isEnabled());
      }

      click(configure, toggle->geometry());
      CHECK(toggle->isChecked() == before && !apply->isEnabled());
    }
  }

  CHECK(toggles == editor::Preferences::FIELDS.size());
  click(configure, fallback->geometry());
  click(configure, cancelSettings->geometry());
  CHECK(!settings.isOpen() && prefs == savedPrefs);
  settings.open(prefs, 3);
  settings.layout(area);
  CHECK(!fallback->isChecked());
  click(configure, fallback->geometry());
  click(configure, saveSettings->geometry());
  CHECK(!settings.isOpen() && prefs.checked.at(editor::Preferences::ProjectFontFallback));

  {
    const auto first = dir / "first";
    const auto second = dir / "second";
    CHECK(fs::create_directory(first, ec) && fs::create_directory(second, ec));
    const auto writeRecords = [](const fs::path& folder) {
      std::ofstream(folder / "Actors.json") << R"([null,{"id":1,"name":"Hero","classId":1,"initialLevel":1,"traits":[]}])";
      std::ofstream(folder / "Items.json") << R"([null,{"id":1,"name":"Herb","effects":[]}])";
    };

    writeRecords(first);
    writeRecords(second);
    editor::ActorEditor actor;
    editor::ItemEditor item;
    actor.setGeometry(area);
    item.setGeometry(area);
    const auto load = [&](const fs::path& folder, bool reload) {
      const bool loadedActor = actor.load(folder / "Actors.json", reload);
      const bool loadedItem = item.load(folder / "Items.json", nullptr, reload);
      return loadedActor && loadedItem;
    };

    const auto openList = [&](auto& panel, std::string_view id) {
      frame(panel);
      const auto* list = child<editor::EffectList>(panel, id);
      if (list == nullptr) {
        return false;
      }

      const auto box = list->geometry();
      click(
          [&](const glacier::render::InputEvent& event) {
            panel.handle(renderer, event, {event.x, event.y});
          },
          {.x = box.x, .y = box.bottom() - 24, .width = box.width / 3, .height = 24});
      return list->isEditing();
    };

    const auto typeText = [&](auto& panel, std::string_view id) {
      const auto* input = child<glacier::TextEdit>(panel, id);
      if (input == nullptr || !input->wordWrap()) {
        return false;
      }

      glacier::FocusChain focus(panel);
      const auto sendText = [&](const glacier::render::InputEvent& event) {
        focus.handleEvent(renderer, event);
      };

      click(sendText, input->geometry());
      sendText({.type = TextInput, .text = "First"});
      sendText({.type = KeyEnter});
      sendText({.type = TextInput, .text = "Second"});
      sendText({.type = KeySelectAll});
      sendText({.type = KeyDelete});
      sendText({.type = KeyUndo});
      return input->text() == "First\nSecond" && input->canRedo();
    };

    CHECK(load(first, false));
    frame(actor);
    frame(item);
    CHECK(typeText(actor, "profile"));
    CHECK(typeText(actor, "note"));
    CHECK(typeText(item, "description"));
    CHECK(typeText(item, "note"));
    CHECK(actor.document().records().front().profile == "First\nSecond" && actor.document().records().front().note == "First\nSecond");
    CHECK(item.items().at(1).at("description") == "First\nSecond" && item.items().at(1).at("note") == "First\nSecond");
    CHECK(actor.save() && item.save());
    CHECK(load(first, true));
    CHECK(!child<glacier::TextEdit>(actor, "profile")->canRedo() && !child<glacier::TextEdit>(item, "description")->canRedo());
    writeRecords(first);
    CHECK(load(first, true));
    CHECK(openList(actor, "traits") && openList(item, "itemEffects"));
    std::ofstream(first / "Actors.json") << "invalid";
    std::ofstream(first / "Items.json") << "invalid";
    CHECK(!actor.load(first / "Actors.json", true));
    CHECK(!item.load(first / "Items.json", nullptr, true));
    CHECK(actor.editingOverlay() && item.isEditingEffect());
    writeRecords(first);
    CHECK(load(first, true));
    CHECK(!actor.editingOverlay() && !item.isEditingEffect());
    CHECK(openList(actor, "traits") && openList(item, "itemEffects"));
    CHECK(load(second, false));
    CHECK(!actor.editingOverlay() && !item.isEditingEffect());
    CHECK(openList(actor, "traits") && openList(item, "itemEffects"));
    actor.discard();
    item.discard();
    CHECK(!actor.editingOverlay() && !item.isEditingEffect());
    CHECK(!actor.document().isModified() && !item.isModified());

    CHECK(openList(actor, "traits"));
    const auto replacement = nlohmann::ordered_json::parse(R"([{"code":21,"dataId":1,"value":1.5,"plugin":"keep"}])", nullptr, false);
    CHECK(actor.document().setTraits(0, replacement));
    actor.handle(renderer, {.type = KeyEnter}, {});
    CHECK(!actor.editingOverlay() && actor.document().records().front().traits() == replacement);

    for (std::size_t count = 2; count <= 3; ++count) {
      CHECK(openList(actor, "traits"));
      actor.handle(renderer, {.type = KeyEnter}, {});
      const auto& traits = actor.document().records().front().traits();
      CHECK(traits.size() == count && traits.front() == replacement.front());
    }

    actor.undo(false);
    actor.undo(false);
    CHECK(actor.document().records().front().traits() == replacement);
    actor.undo(false);
    CHECK(!actor.document().isModified());

    CHECK(load(second, true));
    frame(actor);
    auto updated = actor.document().records().front();
    updated.name = "Mage";
    updated.nickname = "Sage";
    updated.initialLevel = 7;
    updated.maxLevel = 35;
    updated.note = "Newer note";
    CHECK(actor.document().update(0, updated));
    CHECK(typeText(actor, "profile"));
    updated.profile = "First\nSecond";
    CHECK(actor.document().records().front() == updated);
    CHECK(child<glacier::LineEdit>(actor, "name")->text() == updated.name);
    CHECK(child<glacier::TextEdit>(actor, "note")->text() == updated.note);
    CHECK(child<glacier::SpinBox>(actor, "initialLevel")->value() == updated.initialLevel);
    CHECK(child<glacier::SpinBox>(actor, "maxLevel")->value() == updated.maxLevel);
    CHECK(actor.save() && load(second, true));
    CHECK(actor.document().copy(0).front().at("nickname") == updated.nickname);
  }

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
  auto* itemName = child<glacier::LineEdit>(items, "name");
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
  auto* add = child<glacier::Widget>(items, "itemEffects");
  CHECK(add);
  auto edit = [&](const glacier::render::InputEvent& e) {
    items.handle(renderer, e, {e.x, e.y});
  };

  const auto areaEffects = add->geometry();
  click(edit, {areaEffects.x, areaEffects.bottom() - 24, areaEffects.width / 3, 24});
  CHECK(items.isEditingEffect());
  edit({.type = KeyEnter});
  CHECK(items.isModified() && items.canUndo());
  items.undo();
  CHECK(!items.isModified());
  auto wheel = [&](auto& panel, glacier::SpinBox& spin, float delta) {
    auto p = glacier::util::rectCenter(spin.geometry());
    panel.handle(renderer, {.type = MouseMove, .x = p.x, .y = p.y}, p);
    return panel.handle(renderer, {.type = MouseWheel, .y = delta}, p);
  };

  auto* price = child<glacier::SpinBox>(items, "price");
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
  auto* level = child<glacier::SpinBox>(actors, "initialLevel");
  CHECK(level);
  CHECK(wheel(actors, *level, 2) && level->value() == 3);
  CHECK(actors.document().records().front().initialLevel == 3);
  actors.undo(false);
  CHECK(level->value() == 2);
  actors.undo(false);
  CHECK(level->value() == 1 && !actors.document().isModified());
  auto* actorList = child<glacier::TableView>(actors);
  auto* classId = child<glacier::ComboBox>(actors, "classId");
  CHECK(actorList && classId);
  auto shortcut = [&](glacier::render::InputEventType type) {
    return actors.handle(renderer, {.type = type}, {});
  };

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
  std::ofstream(dir / "Actors.json")
      << R"([null,{"id":1,"name":"Hero","classId":1,"initialLevel":1},null,{"id":3,"name":"Mage","classId":1,"initialLevel":1,"traits":[{"code":11,"dataId":1,"value":1}]}])";
  CHECK(actors.load(dir / "Actors.json", true));
  if (!actors.selectTrait(3, 0) || actors.name() != "Mage") {
    return 101;
  }

  if (actors.selectTrait(1, 0) || actors.name() != "Mage" || actors.selectTrait(3, -1) || actors.document().isModified()) {
    return 102;
  }

  actors.filter("Hero", true);
  if (actors.selectTrait(3, 0) || actors.name() != "Hero") {
    return 103;
  }

  actors.filter("mage", true);
  if (!actors.selectTrait(3, 0)) {
    return 104;
  }

  level->setValue(2);
  CHECK(actorList->rowCount() == 1 && actorList->cellText(0, 0) == "0003: Mage*");
  actors.filter("", false);
  CHECK(actorList->cellText(0, 0) == "0001: Hero" && actorList->cellText(1, 0) == "0003: Mage*");
  std::ofstream(dir / "Actors.json") << "[null]";
  CHECK(!actors.save() && actorList->cellText(1, 0) == "0003: Mage*");
  actors.undo(false);
  CHECK(actorList->cellText(1, 0) == "0003: Mage");

  // Reopening a broken file keeps the draft. Switching projects clears stale selections.
  const auto missingActors = dir / "absent" / "Actors.json";
  if (actors.load(missingActors, true) || actors.name() != "Mage") {
    return 105;
  }

  if (actors.load(missingActors) || !actors.name().empty() || actorList->rowCount() != 0) {
    return 106;
  }

  actors.refreshMarkers();
  frame(actors);
  if (actors.hasTraitReference(3, 0) || actors.selectTrait(3, 0)) {
    return 107;
  }

  editor::AudioPicker picker;
  picker.open(editor::AudioCategory::Se, {{"name", "bell"}, {"pan", 0}});
  frame(picker);
  auto* pan = child<glacier::SpinBox>(picker, "pan");
  auto* dial = child<glacier::Dial>(picker, "panDial");
  for (const auto* name : {"volume", "pitch", "pan"}) {
    auto* knob = child<glacier::Dial>(picker, std::string(name) + "Dial");
    auto* input = child<glacier::SpinBox>(picker, name);
    CHECK(knob && input && knob->dialStyle() == glacier::Dial::Style::Volume);
    CHECK(input->minimum() == knob->minimum() && input->maximum() == knob->maximum());
    CHECK(knob->geometry().width > 50 && knob->geometry().height > 50 && input->geometry().y >= knob->geometry().bottom());
    const int original = input->value();
    knob->setValue(float(original) + 1.75f);
    CHECK(input->value() == original + 2 && picker.audio()[name] == original + 2);
    input->setValue(original);
    CHECK(knob->value() == original && picker.audio()[name] == original);
  }

  CHECK(pan && dial);
  const auto point = glacier::util::rectCenter(pan->geometry());
  picker.handle({.type = MouseMove, .x = point.x, .y = point.y}, area);
  picker.handle({.type = MouseWheel, .y = -2}, area);
  CHECK(pan->value() == -2 && dial->value() == -2 && picker.audio()["pan"] == -2);
  picker.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, area);
  picker.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, area);
  picker.handle({.type = KeySelectAll, .control = true}, area);
  picker.handle({.type = TextInput, .text = "31"}, area);
  picker.handle({.type = KeyEscape}, area);
  CHECK(picker.isOpen() && pan->value() == -2 && dial->value() == -2 && picker.audio()["pan"] == -2);
  picker.handle({.type = KeySelectAll, .control = true}, area);
  picker.handle({.type = TextInput, .text = "31"}, area);
  picker.handle({.type = KeyEnter}, area);
  CHECK(picker.isOpen() && pan->value() == 31 && dial->value() == 31 && picker.audio()["pan"] == 31);
  picker.handle({.type = KeyEscape}, area);
  CHECK(!picker.isOpen());
  picker.open(editor::AudioCategory::Bgm, {});
  CHECK(picker.audio()["volume"] == 90 && picker.audio()["pitch"] == 100 && picker.audio()["pan"] == 0);
  picker.reject();
  editor::ObjectPicker objects;
  editor::ObjectPicker::Objects names;
  for (int i = 1; i <= 200; ++i) {
    names.emplace(i, std::format("Entry {}", i));
  }

  objects.open("Items", std::move(names), 1, false);
  frame(objects);
  auto* results = child<glacier::TableView>(objects, "objects");
  CHECK(results && results->firstVisibleRow() == 0);
  CHECK(results->sortColumn() == 0 && results->sortOrder() == glacier::TableView::SortOrder::Ascending);
  const auto* query = child<glacier::LineEdit>(objects, "search");
  CHECK(query != nullptr && query->isFocused());
  objects.handle({.type = TextInput, .text = "Entry 1"});
  frame(objects);
  const int page = results->visibleRowCount();
  CHECK(results->rowCount() > page);
  objects.handle({.type = KeyInput, .control = true, .key = glacier::Key::PageDown});
  CHECK(objects.selectedId() == 1);
  objects.handle({.type = KeyInput, .key = glacier::Key::PageDown});
  CHECK(query->isFocused() && query->text() == "Entry 1");
  CHECK(results->selectedRow() == page && results->firstVisibleRow() == 1);
  CHECK(results->cellText(page, 1) == std::format("Entry {}", objects.selectedId()));
  objects.handle({.type = KeyInput, .key = glacier::Key::PageUp});
  CHECK(objects.selectedId() == 1 && results->firstVisibleRow() == 0);
  objects.handle({.type = TextInput, .text = "missing"});
  objects.handle({.type = KeyInput, .key = glacier::Key::PageDown});
  CHECK(results->rowCount() == 0 && results->selectedRow() == -1);
  objects.handle({.type = KeyDelete});
  frame(objects);
  CHECK(results->rowCount() == 200 && objects.selectedId() == 1);

  const auto scrollToEnd = [](glacier::TableView* results, auto sendEvent) {
    const auto x = results->geometry().right() - 5;
    const auto top = results->rowRect(0).y + 5;
    const auto end = results->geometry().bottom() - 1;
    sendEvent({.type = MouseMove, .x = x, .y = top});
    sendEvent({.type = MouseDown, .x = x, .y = top, .button = 1, .leftButtonHeld = true});
    sendEvent({.type = MouseMove, .x = x, .y = end, .leftButtonHeld = true});
    sendEvent({.type = MouseUp, .x = x, .y = end, .button = 1, .leftButtonHeld = false});
    const auto lastPage = results->firstVisibleRow();
    if (lastPage <= 0) {
      return false;
    }

    sendEvent({.type = MouseMove, .x = x, .y = end, .leftButtonHeld = false});
    sendEvent({.type = MouseWheel, .y = 1});
    if (results->firstVisibleRow() >= lastPage) {
      return false;
    }

    sendEvent({.type = MouseWheel, .y = -1});
    return results->firstVisibleRow() == lastPage;
  };

  CHECK(scrollToEnd(results,
                    [&](const glacier::render::InputEvent& e) {
                      objects.handle(e);
                    }) &&
        objects.selectedId() == 1);
  click(
      [&](const glacier::render::InputEvent& event) {
        objects.handle(event);
      },
      results->rowRect(199));
  CHECK(objects.selectedId() == 200);
  const auto browseObjects = [&](const glacier::render::InputEvent& event) {
    objects.handle(event);
  };

  const auto sortBy = [&](int column) {
    const auto bounds = results->geometry();
    const float left = column == 0 ? bounds.x : bounds.x + results->columnWidth(0);
    click(browseObjects, {.x = left, .y = bounds.y, .width = results->columnWidth(column), .height = results->rowRect(results->firstVisibleRow()).y - bounds.y});
  };

  objects.open("Items", {{0, "None"}, {7, "Amber"}, {9999, "Staff"}, {10000, "Amber"}}, 10000, false);
  frame(objects);
  sortBy(0);
  CHECK(results->cellText(0, 0) == "10000" && results->cellText(3, 0) == "0000" && objects.selectedId() == 10000);
  sortBy(1);
  CHECK(results->cellText(0, 0) == "0007" && results->selectedRow() == 1 && objects.selectedId() == 10000);
  sortBy(1);
  CHECK(results->cellText(0, 1) == "Staff" && results->selectedRow() == 3);
  browseObjects({.type = TextInput, .text = "Amber"});
  frame(objects);
  CHECK(results->rowCount() == 2 && results->selectedRow() == 1 && objects.selectedId() == 10000);
  browseObjects({.type = KeyUp});
  browseObjects({.type = KeyEnter});
  CHECK(!objects.isOpen() && objects.selectedId() == 7 && objects.result() == glacier::DialogCode::Accepted);

  auto* ranges = child<glacier::TableView>(objects, "ranges");
  auto* clearQuery = child<glacier::PushButton>(objects, "clearSearch");
  auto* rename = child<glacier::LineEdit>(objects, "objectName");
  auto* resize = child<glacier::PushButton>(objects, "changeMaximum");
  auto* applyNames = child<glacier::PushButton>(objects, "apply");
  auto* groupObjects = child<glacier::PushButton>(objects, "groupObjects");
  CHECK(ranges && clearQuery && rename && resize && applyNames && groupObjects);
  editor::ObjectPicker::Objects labels;
  for (int id = 1; id <= 41; ++id) {
    labels.emplace(id, std::format("Gate {}", id));
  }

  int edits = 0;
  auto commitNames = [&](const auto& before, const auto& after) {
    if (before != labels) {
      return false;
    }

    labels = after;
    ++edits;
    return true;
  };

  objects.open("Switches", labels, 20, true, commitNames, 42);
  frame(objects);
  CHECK(ranges->rowCount() == 3 && results->rowCount() == 20 && rename->text() == "Gate 20");
  CHECK(groupObjects->isChecked() && cancelsPress(*groupObjects, browseObjects) && ranges->isVisible());
  click(browseObjects, groupObjects->geometry());
  frame(objects);
  CHECK(!groupObjects->isChecked() && !ranges->isVisible() && results->rowCount() == 41 && objects.selectedId() == 20);
  browseObjects({.type = KeyDown});
  CHECK(objects.selectedId() == 21);
  browseObjects({.type = KeySpace});
  frame(objects);
  CHECK(groupObjects->isChecked() && ranges->selectedRow() == 1 && results->rowCount() == 20 && objects.selectedId() == 21);
  browseObjects({.type = KeyUp});
  click(browseObjects, query->geometry());
  CHECK(objects.selectedId() == 20 && ranges->selectedRow() == 0 && edits == 0);
  browseObjects({.type = KeyInput, .key = glacier::Key::PageDown});
  CHECK(objects.selectedId() == 20 && ranges->selectedRow() == 0 && edits == 0);
  browseObjects({.type = KeyInput, .key = glacier::Key::PageUp});
  CHECK(results->selectedRow() < 19 && rename->text() == std::format("Gate {}", objects.selectedId()));
  browseObjects({.type = KeyEnd});
  browseObjects({.type = KeyDown});
  CHECK(objects.selectedId() == 21 && rename->text() == "Gate 21");
  browseObjects({.type = TextInput, .text = "gAtE 41"});
  frame(objects);
  CHECK(!ranges->isVisible() && results->rowCount() == 1 && objects.selectedId() == 41);
  CHECK(!groupObjects->isEnabled());
  CHECK(cancelsPress(*clearQuery, browseObjects));
  CHECK(!ranges->isVisible());
  click(browseObjects, clearQuery->geometry());
  frame(objects);
  CHECK(ranges->isVisible() && ranges->selectedRow() == 2 && results->rowCount() == 1);
  click(browseObjects, ranges->rowRect(0));
  browseObjects({.type = KeyRight});
  browseObjects({.type = KeyEnd});
  CHECK(results->isFocused() && objects.selectedId() == 20);
  click(browseObjects, rename->geometry());
  browseObjects({.type = TextInput, .text = "New name"});
  CHECK(results->cellText(19, 1) == "New name" && labels[20] == "Gate 20");
  sortBy(1);
  CHECK(objects.selectedId() == 20 && results->rowCount() == 20 && rename->text() == "New name");
  sortBy(1);
  CHECK(results->selectedRow() == 0 && objects.selectedId() == 20 && results->cellText(0, 1) == "New name");
  sortBy(0);
  CHECK(results->selectedRow() == 19 && objects.selectedId() == 20);
  CHECK(cancelsPress(*resize, browseObjects));
  click(browseObjects, resize->geometry());
  frame(objects);
  browseObjects({.type = TextInput, .text = "43"});
  browseObjects({.type = KeyEnter});
  frame(objects);
  const auto* maximum = child<glacier::LineEdit>(objects, "maximum");
  CHECK(maximum && maximum->isVisible() && maximum->isFocused() && edits == 0);
  browseObjects({.type = TextInput, .text = "42"});
  browseObjects({.type = KeyEnter});
  frame(objects);
  CHECK(objects.isOpen() && applyNames->isEnabled());
  CHECK(cancelsPress(*applyNames, browseObjects) && edits == 0);
  click(browseObjects, applyNames->geometry());
  CHECK(edits == 1 && labels.size() == 42 && labels[20] == "New name" && objects.isOpen());
  click(browseObjects, rename->geometry());
  browseObjects({.type = TextInput, .text = "Do not save"});
  browseObjects({.type = KeyEscape});
  CHECK(!objects.isOpen() && edits == 1 && labels[20] == "New name");
  objects.open("Switches", labels, 42, true, commitNames);
  frame(objects);
  click(browseObjects, rename->geometry());
  browseObjects({.type = TextInput, .text = "Stale"});
  labels[42] = "Updated";
  browseObjects({.type = KeyEnter});
  CHECK(objects.isOpen() && labels[42] == "Updated" && edits == 1);
  browseObjects({.type = KeyEscape});
  objects.open("Items", {{0, "None"}, {88, "Staff"}}, 0, false);
  frame(objects);
  CHECK(!applyNames->isVisible() && !ranges->isVisible() && !groupObjects->isChecked());
  click(browseObjects, groupObjects->geometry());
  frame(objects);
  CHECK(ranges->rowCount() == 2 && results->rowCount() == 1 && objects.selectedId() == 0);
  click(browseObjects, groupObjects->geometry());
  frame(objects);
  CHECK(!ranges->isVisible() && results->rowCount() == 2 && objects.selectedId() == 0);
  for (const auto* id : {"ok", "cancel"}) {
    auto* button = child<glacier::PushButton>(objects, id);
    CHECK(button != nullptr && cancelsPress(*button, browseObjects) && objects.isOpen());
  }

  click(browseObjects, child<glacier::PushButton>(objects, "cancel")->geometry());
  CHECK(!objects.isOpen() && objects.result() == glacier::DialogCode::Rejected);
  objects.open("Items", {{0, "None"}, {88, "Staff"}}, 0, false);
  frame(objects);
  click(browseObjects, results->rowRect(1));
  click(browseObjects, child<glacier::PushButton>(objects, "ok")->geometry());
  CHECK(!objects.isOpen() && objects.selectedId() == 88 && objects.result() == glacier::DialogCode::Accepted);
  objects.open("Items", {{0, "None"}, {88, "Staff"}}, 0, false);
  frame(objects);
  const auto staff = glacier::util::rectCenter(results->rowRect(1));
  browseObjects({.type = MouseDown, .x = staff.x, .y = staff.y, .button = 1, .clicks = 2});
  CHECK(!objects.isOpen() && objects.selectedId() == 88 && objects.result() == glacier::DialogCode::Accepted);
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
  auto* sounds = child<glacier::ListWidget>(picker);
  CHECK(sounds && sounds->count() == 81);
  auto listen = [&](const glacier::render::InputEvent& e) {
    picker.handle(e, area);
  };

  CHECK(scrollToEnd(sounds, listen) && sounds->currentRow() == 0);
  click(listen, sounds->rowRect(80));
  CHECK(picker.audio()["name"] == "test79");
  for (const auto* id : {"play", "stop", "ok", "cancel"}) {
    auto* button = child<glacier::PushButton>(picker, id);
    CHECK(button != nullptr && cancelsPress(*button, listen) && picker.isOpen());
  }

  click(listen, child<glacier::PushButton>(picker, "cancel")->geometry());
  CHECK(!picker.isOpen() && picker.result() == glacier::DialogCode::Rejected);
  picker.open(editor::AudioCategory::Se, {{"name", "test79"}});
  frame(picker);
  click(listen, child<glacier::PushButton>(picker, "ok")->geometry());
  CHECK(!picker.isOpen() && picker.result() == glacier::DialogCode::Accepted && picker.audio().at("name") == "test79");

  editor::ImagePicker images;
  images.open("pictures", {}, [](std::string_view) {
    return glacier::Image{};
  });

  frame(images);
  auto* files = child<glacier::ListWidget>(images);
  CHECK(files && files->count() == 81);
  auto browse = [&](const glacier::render::InputEvent& e) {
    images.handle(e);
  };

  CHECK(scrollToEnd(files, browse) && images.selectedImage().empty());
  click(browse, files->rowRect(80));
  CHECK(images.selectedImage() == "test79");
  images.openPair("pictures", "pictures", "test01", "Missing");
  frame(images);
  auto* overlay = dynamic_cast<glacier::ListWidget*>(images.findChild("overlayFiles"));
  CHECK(overlay && overlay->isVisible() && overlay->count() == 82 && images.selectedImage2() == "Missing");
  overlay->scrollToRow(1);
  click(browse, overlay->rowRect(1));
  CHECK(images.selectedImage() == "test01" && images.selectedImage2() == "test00");
  click(browse, files->rowRect(0));
  CHECK(images.isOpen() && images.selectedImage().empty() && images.selectedImage2() == "test00");
  images.open("pictures", "test02");
  frame(images);
  CHECK(!overlay->isVisible() && images.selectedImage2().empty() && images.selectedImage() == "test02");
  auto* search = child<glacier::LineEdit>(images, "imageSearch");
  auto* clear = child<glacier::PushButton>(images, "clearSearch");
  auto* sheet = child<editor::CheckerboardButton>(images, "imageSheet");
  auto* preview = child<editor::CheckerboardButton>(images, "imagePreview");
  CHECK(search && clear && sheet && preview);
  click(browse, search->geometry());
  browse({.type = TextInput, .text = "TEST79"});
  CHECK(files->count() == 2 && files->currentRow() == -1 && images.selectedImage() == "test02");
  click(browse, files->rowRect(1));
  CHECK(cancelsPress(*clear, browse) && search->text() == "TEST79");
  click(browse, clear->geometry());
  CHECK(search->text().empty() && files->count() == 81 && images.selectedImage() == "test79" && files->currentRow() == 80);
  images.openPair("pictures", "pictures", "test07", "test13");
  frame(images);
  browse({.type = TextInput, .text = "22"});
  CHECK(overlay->count() == 2 && files->count() == 2);
  click(browse, overlay->rowRect(1));
  CHECK(images.selectedImage() == "test07" && images.selectedImage2() == "test22");

  for (const auto* id : {"ok", "cancel"}) {
    auto* button = child<glacier::PushButton>(images, id);
    CHECK(button != nullptr && cancelsPress(*button, browse) && images.isOpen());
  }

  click(browse, child<glacier::PushButton>(images, "ok")->geometry());
  CHECK(!images.isOpen() && images.result() == glacier::DialogCode::Accepted && images.selectedImage2() == "test22");
  images.open("pictures", "test02");
  frame(images);
  click(browse, child<glacier::PushButton>(images, "cancel")->geometry());
  CHECK(!images.isOpen() && images.result() == glacier::DialogCode::Rejected);

  const auto writeSheet = [&](const fs::path& path, unsigned width, unsigned height) {
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = width;
    image.height = height;
    image.format = PNG_FORMAT_RGBA;
    const std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(image), 255);
    const auto ok = png_image_write_to_file(&image, path.string().c_str(), 0, pixels.data(), 0, nullptr);
    png_image_free(&image);
    return ok;
  };

  const auto faces = dir / "img/faces", characters = dir / "img/characters";
  CHECK(fs::create_directories(faces, ec) && fs::create_directories(characters, ec));
  CHECK(writeSheet(faces / "Actor.png", 256, 128) && writeSheet(characters / "Party.png", 384, 256) && writeSheet(characters / "!$Solo.png", 96, 128));
  images.openFace("Actor", 6);
  frame(images);
  CHECK(images.faceIndex() == 6 && preview->source().x == .5f && preview->source().y == .5f && preview->source().width == .25f);
  const auto center = glacier::util::rectCenter(sheet->geometry());
  for (int index = 0; index < 8; ++index) {
    click(browse, {center.x - 128 + (index % 4) * 64, center.y - 64 + (index / 4) * 64, 64, 64});
    CHECK(images.faceIndex() == index);
  }

  browse({.type = KeyUp});
  CHECK(images.faceIndex() == 3);
  click(browse, files->rowRect(0));
  CHECK(images.selectedImage().empty() && images.faceIndex() == 0);
  images.openCharacter({{"characterName", "Party"}, {"characterIndex", 0}, {"direction", 2}, {"pattern", 1}});
  frame(images);
  click(browse, {center.x + 160, center.y + 96, 32, 32});
  CHECK(images.image()["characterIndex"] == 7 && images.image()["direction"] == 8 && images.image()["pattern"] == 2);
  images.openCharacter({{"characterName", "!$Solo"}, {"characterIndex", 0}});
  frame(images);
  click(browse, {center.x + 16, center.y, 32, 32});
  CHECK(images.image()["characterIndex"] == 0 && images.image()["direction"] == 6 && images.image()["pattern"] == 2);
  editor::MapTiles tiles;
  tiles.images[6] = glacier::Image::fromRGBA8(256, 256, std::vector<std::uint8_t>(256 * 256 * 4, 255));
  images.openCharacter({{"tileId", 256}}, &tiles);
  frame(images);
  click(browse, {center.x + 16, center.y - 96, 16, 16});
  CHECK(images.image()["tileId"] == 401 && images.image()["characterName"] == "");
  browse({.type = KeyLeft});
  CHECK(images.image()["tileId"] == 400);

  std::ofstream(dir / "Actors.json") << R"([null,{"id":1,"name":"Hero","classId":1,"initialLevel":1,"faceName":"Actor","faceIndex":4}])";
  CHECK(actors.load(dir / "Actors.json", true));
  frame(actors);
  auto* face = child<editor::CheckerboardButton>(actors, "face");
  CHECK(face);
  auto editActor = [&](const glacier::render::InputEvent& event) {
    actors.handle(renderer, event, {event.x, event.y});
  };

  click(editActor, face->geometry());
  CHECK(actors.editingOverlay());
  renderer.beginFrame(theme);
  actors.renderOverlay(renderer, theme);
  renderer.endFrame(false);
  click(editActor, {center.x + 64, center.y, 64, 64});
  editActor({.type = KeyEnter});
  constexpr auto graphic = ProjectFiles::ActorDocument::Graphic::Face;
  CHECK(!actors.editingOverlay() && actors.document().records()[0].imageIndex(graphic) == 7);
  actors.undo(false);
  CHECK(actors.document().records()[0].imageIndex(graphic) == 4);

  click(editActor, face->geometry());
  CHECK(actors.editingOverlay());
  renderer.beginFrame(theme);
  actors.renderOverlay(renderer, theme);
  renderer.endFrame(false);
  click(editActor, {.x = center.x + 64, .y = center.y, .width = 64, .height = 64});
  CHECK(actors.load(dir / "Actors.json", true));
  editActor({.type = KeyEnter});
  CHECK(!actors.editingOverlay() && !actors.document().isModified() && actors.document().records().front().imageIndex(graphic) == 4);

  // A different editor can update a shared actor while the picker is still open.
  click(editActor, face->geometry());
  CHECK(actors.editingOverlay());
  renderer.beginFrame(theme);
  actors.renderOverlay(renderer, theme);
  renderer.endFrame(false);
  click(editActor, {.x = center.x + 64, .y = center.y, .width = 64, .height = 64});
  CHECK(actors.document().setImage(0, graphic, "Actor", 2));
  editActor({.type = KeyEnter});
  CHECK(!actors.editingOverlay() && actors.document().records().front().imageIndex(graphic) == 2);
  frame(actors);
  const auto* faceNumber = child<glacier::SpinBox>(actors, "faceIndex");
  CHECK(faceNumber != nullptr && faceNumber->value() == 3);
  actors.undo(false);
  CHECK(!actors.document().isModified() && actors.document().records().front().imageIndex(graphic) == 4);

  auto* equipment = child<glacier::TableView>(actors, "equips");
  const auto* traits = child<editor::EffectList>(actors, "traits");
  CHECK(equipment != nullptr && traits != nullptr);
  using Catalogue = nlohmann::ordered_json;
  auto jobs = Catalogue::parse(R"([null,{"name":"Knight","traits":[{"code":51,"dataId":1}]}])");
  const auto weapons = Catalogue::parse(R"([null,{"name":"Sword","wtypeId":1},{"name":"Bow","wtypeId":2}])");
  actors.setCatalogueProvider([&](std::string_view key) -> const Catalogue* {
    if (key == "classes") {
      return &jobs;
    }

    return key == "weapons" ? &weapons : nullptr;
  });

  traits->choices()->setSystemTypes({{"equipTypes", Catalogue::array({"", "Weapon", "Shield"})}});
  actors.refreshCatalogues();
  frame(actors);
  CHECK(equipment->rowCount() == 2);
  const auto openWeapon = [&] {
    const auto point = glacier::util::rectCenter(equipment->rowRect(0));
    editActor({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .clicks = 2});
    editActor({.type = MouseUp, .x = point.x, .y = point.y, .button = 1});
    renderer.beginFrame(theme);
    actors.render(renderer, theme);
    actors.renderOverlay(renderer, theme);
    renderer.endFrame(false);
    editActor({.type = KeyDown});
    return actors.editingOverlay();
  };

  CHECK(openWeapon());
  jobs.at(1).at("traits").push_back({{"code", 54}, {"dataId", 1}});
  editActor({.type = KeyEnter});
  CHECK(!actors.editingOverlay() && !actors.document().isModified());
  jobs.at(1).at("traits").erase(1);
  CHECK(openWeapon());
  editActor({.type = KeyEnter});
  CHECK(!actors.editingOverlay() && actors.document().records().front().equipment(0) == 1 && equipment->cellText(0, 1) == "Sword");
  actors.undo(false);
  CHECK(!actors.document().isModified() && actors.document().records().front().equipment(0) == 0);
  actors.setCatalogueProvider({});
  return 0;
}
