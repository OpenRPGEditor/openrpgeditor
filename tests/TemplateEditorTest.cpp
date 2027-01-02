#include "Database/EventCode.hpp"
#include "Database/Template.hpp"
#include "Database/TemplateCommands.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Map/Commands/CommandPicker.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <source_location>
#include <string_view>
#include <system_error>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location loc = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Template editor test failed at %u\n", loc.line());
    std::exit(EXIT_FAILURE);
  }
}

void checkTemplateCommands() {
  using Type = Template::TemplateType;
  const Json empty = Json::array();
  const Json end = {{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"indent", 0}, {"parameters", empty}};
  const auto rows = Json::array({end});
  Json source = {{"pages", Json::array({Json{{"list", empty}}, Json{{"list", rows}, {"extra", true}}})}, {"extension", "keep"}};
  rpgm::TemplateCommands payload(Type::Event, source.dump());
  require(payload.pageCount() == 2 && payload.list(0) == rows && payload.list(-1).is_null() && payload.list(2).is_null());
  auto invalid = rows;
  invalid.front().at("code") = static_cast<unsigned long long>(std::numeric_limits<int>::max()) + 1;
  require(!payload.replace(1, invalid) && !payload.replace(2, rows));
  source.at("pages").back().at("list") = empty;
  require(payload.replace(1, empty) == source.dump());
  source.at("pages").front().at("list") = rows;
  require(payload.replace(0, rows) == source.dump());
  rpgm::TemplateCommands malformed(Type::Command, invalid.dump());
  require(malformed.list(0).is_null() && !malformed.replace(0, rows));
}
} // namespace

int main() {
  checkTemplateCommands();

  using enum glacier::render::InputEventType;
  const glacier::Application app("Project templates");
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null, .initialWidth = 960, .initialHeight = 665});
  const auto theme = glacier::Theme::glacier();
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-templates-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto data = root / "data";
  require(!ec && fs::create_directories(data, ec));
  editor::DatabasePageEditor host;
  auto& pages = host.pages();
  pages.setDirectory(data);
  require(!pages.select(editor::DatabasePages::TEMPLATES_CATEGORY) && fs::create_directory(root / "oreconfig", ec));
  host.setGeometry({0, 0, 960, 665});
  host.open(editor::DatabasePages::TEMPLATES_CATEGORY);
  require(!pages.isModified() && !fs::exists(data / "Templates.json") && pages.document()["templates"].empty());
  auto find = [&]<class T>(std::string_view id) {
    auto* control = dynamic_cast<T*>(host.findChild(id));
    require(control != nullptr);
    return control;
  };

  auto* templates = find.operator()<glacier::ComboBox>("templates");
  auto* add = dynamic_cast<glacier::PushButton*>(templates->parent()->findChild("add"));
  auto* remove = dynamic_cast<glacier::PushButton*>(templates->parent()->findChild("remove"));
  require(add && remove && !remove->isEnabled());
  const auto draw = [&] {
    renderer.beginFrame(theme);
    host.render(renderer, theme);
    renderer.endFrame(false);
  };

  const auto pointer = [&](glacier::render::InputEventType type, glacier::Vec2 point) {
    host.handle({.type = type, .x = point.x, .y = point.y, .button = 1, .clicks = 1, .leftButtonHeld = type == MouseDown}, point);
  };

  const auto click = [&](glacier::Rect bounds) {
    const auto point = glacier::util::rectCenter(bounds);
    require(host.geometry().contains(point));
    pointer(MouseMove, point);
    pointer(MouseDown, point);
    pointer(MouseUp, point);
    draw();
  };

  const auto cancel = [&](const glacier::PushButton& button) {
    const auto point = glacier::util::rectCenter(button.geometry());
    pointer(MouseMove, point);
    pointer(MouseDown, point);
    require(button.isPressed());
    pointer(MouseUp, {});
    require(!button.isPressed());
  };

  draw();
  cancel(*add);
  require(!pages.isModified() && pages.document().at("templates").empty());
  click(add->geometry());
  auto& records = pages.document()["templates"];
  require(records.size() == 1 && records[0]["id"] == 1);
  cancel(*remove);
  require(records.size() == 1);

  const auto beforeFold = records.front();
  const auto* commands = find.operator()<editor::CommandView>("commands");
  constexpr auto branch = R"([{"code":111,"indent":0,"parameters":[0,1,0]},
    {"code":230,"indent":1,"parameters":[15]},{"code":0,"indent":1,"parameters":[]},
    {"code":411,"indent":0,"parameters":[]},{"code":230,"indent":1,"parameters":[90]},
    {"code":0,"indent":1,"parameters":[]},{"code":412,"indent":0,"parameters":[]},{"code":0,"indent":0,"parameters":[]}])";
  require(pages.set("/templates/0/commands", branch));
  host.refresh();
  draw();
  require(commands->rowCount() == 8);
  const auto fold = commands->buttonRect(0);
  pointer(MouseDown, glacier::util::rectCenter(fold));
  pointer(MouseUp, {});
  require(commands->rowCount() == 8);
  click(fold);
  require(commands->rowCount() == 6 && commands->cellText(1, 0) == "4");
  click(fold);
  require(commands->rowCount() == 8 && records.front().at("commands") == branch);
  require(pages.undo() && records.front() == beforeFold);
  host.refresh();

  find.operator()<glacier::LineEdit>("name")->setText("Tint");
  find.operator()<glacier::TextEdit>("note")->setText("Note");
  auto* type = find.operator()<glacier::ComboBox>("type");
  type->setCurrentIndex(1);
  find.operator()<glacier::SpinBox>("green")->setValue(-53);
  require(records[0]["name"] == "Tint" && records[0]["note"] == "Note" && records[0]["parameters"][1] == -53);
  require(pages.set("/templates/0/parameters", Json::array({127, -53, -42, 250, 733})));
  auto* red = find.operator()<glacier::SpinBox>("red");
  red->setValue(25);
  require(red->value() == 127 && records.front().at("parameters").front() == 127);
  type->setCurrentIndex(2);
  require(records.at(0).at("type") == 3);
  const auto* green = find.operator()<glacier::SpinBox>("green");
  require(green->value() == 0 && records.at(0).at("parameters") == Json::array({127, 0, 0, 250, 733}));
  require(pages.undo() && records.at(0).at("type") == 1 && records.at(0).at("parameters").at(1) == -53);
  host.refresh();
  require(green->value() == -53);
  require(pages.undo(true));
  host.refresh();
  require(green->value() == 0 && records.at(0).at("parameters").at(1) == 0);

  host.filter("Tint", true);
  click(add->geometry());
  require(records.size() == 2 && templates->currentIndex() == 1);
  auto* name = find.operator()<glacier::LineEdit>("name");
  name->setText("New entry");
  require(records.front().at("name") == "Tint" && records.back().at("name") == "New entry");
  host.filter("", true);
  require(templates->currentIndex() == 1);
  auto* list = find.operator()<glacier::TableView>("commands");
  require(list->rowCount() == 1);
  list->setSelectedRow(0);
  list->setFocused(true);
  host.handle({.type = glacier::render::InputEventType::KeyEnter}, {});
  require(host.editingEffects());
  host.open(editor::DatabasePages::TEMPLATES_CATEGORY);
  require(!host.editingEffects());
  templates->setCurrentIndex(0);
  click(remove->geometry());
  require(records.size() == 1 && records[0]["id"] == 1 && records[0]["type"] == 0);
  require(pages.undo() && records.size() == 2);
  require(fs::remove(root / "oreconfig", ec) && !pages.save() && !fs::exists(data / "Templates.json"));
  require(fs::create_directory(root / "oreconfig", ec) && pages.save() && pages.reload());
  const Json saved = pages.document();
  require(saved.at("templates").front().at("parameters").at(1) == 0);
  click(remove->geometry());
  click(add->geometry());
  require(pages.document() == saved && !pages.currentModified());
  auto event = Json::parse(
      R"({"id":9,"unknown":true,"pages":[{"list":[{"code":0,"indent":0,"parameters":[]}]},{"list":[{"code":108,"indent":0,"parameters":["test"]},{"code":0,"indent":0,"parameters":[]}]}]})", nullptr,
      false);
  require(pages.set("/templates/1/type", 2) && pages.set("/templates/1/commands", event.dump()));
  host.refresh();
  templates->setCurrentIndex(1);
  require(!type->isEnabled());
  find.operator()<glacier::ComboBox>("page")->setCurrentIndex(1);
  require(list->rowCount() == 2);

  // A separate edit to the same encoded event must survive a stale Delete.
  auto newer = event;
  newer.at("pages").front().emplace("extension", "preserve");
  constexpr std::string_view commandsPath = "/templates/1/commands";
  require(pages.set(commandsPath, newer.dump()));
  list->setSelectedRow(0);
  list->setFocused(true);
  host.handle({.type = glacier::render::InputEventType::KeyDelete}, {});
  require(pages.document().at("templates").at(1).at("commands") == newer.dump());
  require(pages.undo());
  host.refresh();
  require(list->rowCount() == 2);
  list->setSelectedRow(0);
  list->setFocused(true);
  require(host.handle({.type = glacier::render::InputEventType::KeyCut}, {}));
  require(list->rowCount() == 1 && list->isFocused());
  require(host.handle({.type = glacier::render::InputEventType::KeyPaste}, {}));
  require(list->rowCount() == 2 && pages.document().at("templates").at(1).at("commands") == event.dump());

  // Paste a second comment at the insertion point on the second event page.
  require(host.handle({.type = glacier::render::InputEventType::KeyEnd}, {}) && list->selectedRow() == 1);
  require(host.handle({.type = glacier::render::InputEventType::KeyPaste}, {}) && list->rowCount() == 3);
  require(list->selectedRow() == 1);
  host.undo(false);
  require(list->rowCount() == 2 && list->selectedRow() == 1 && list->isFocused());
  require(pages.document().at("templates").at(1).at("commands") == event.dump());
  host.undo(true);
  require(list->rowCount() == 3 && list->selectedRow() == 1 && list->isFocused());
  host.undo(false);
  require(host.handle({.type = glacier::render::InputEventType::KeyHome}, {}) && list->selectedRow() == 0);
  host.handle({.type = glacier::render::InputEventType::KeyDelete}, {});
  const auto& stored = pages.document()["templates"][1]["commands"];
  auto next = Json::parse(stored.get_ref<const std::string&>(), nullptr, false);
  event["pages"][1]["list"].erase(0);
  require(next == event);

  // Identical command lists on different pages are distinct edit targets.
  const auto message =
      Json::parse(R"({"list":[{"code":101,"indent":0,"parameters":["",0,0,2]},{"code":401,"indent":0,"parameters":["First"]},{"code":0,"indent":0,"parameters":[]}]})", nullptr, false);
  auto& entries = event.at("pages");
  entries = Json::array({message, message});
  require(pages.set(commandsPath, event.dump()));
  host.refresh();
  auto* page = find.operator()<glacier::ComboBox>("page");
  page->setCurrentIndex(0);
  list->setSelectedRow(0);
  list->setFocused(true);
  require(host.handle({.type = glacier::render::InputEventType::KeyInput, .key = glacier::Key::Insert}, {}));
  auto* insert = host.commandEditor();
  require(insert != nullptr && insert->commandPicker().isOpen());
  insert->reject();
  require(stored == event.dump());
  const auto editMessage = [&] {
    list->setSelectedRow(0);
    list->setFocused(true);
    host.handle({.type = glacier::render::InputEventType::KeyEnter}, {});
    const auto* dialog = host.commandEditor();
    require(dialog != nullptr && dialog->isOpen());
    auto* text = dynamic_cast<glacier::ScriptEditor*>(dialog->findChild("dialogue"));
    auto* ok = dynamic_cast<glacier::PushButton*>(dialog->findChild("ok"));
    require(text != nullptr && ok != nullptr && text->text() == "First");
    text->setText("Second");
    return ok;
  };

  auto* pending = editMessage();
  page->setCurrentIndex(1);
  pending->click();
  require(stored == event.dump());
  editMessage()->click();
  entries.at(1).at("list").at(1).at("parameters").front() = "Second";
  require(stored == event.dump() && pages.undo());
  entries.at(1).at("list").at(1).at("parameters").front() = "First";
  require(stored == event.dump());

  // Displaying an empty first page must not persist a synthetic end command.
  entries.front().at("list").clear();
  require(pages.set(commandsPath, event.dump()));
  host.refresh();
  page->setCurrentIndex(0);
  require(list->rowCount() == 1);
  page->setCurrentIndex(1);
  editMessage()->click();
  entries.at(1).at("list").at(1).at("parameters").front() = "Second";
  require(stored == event.dump());

  // Refreshing the panel must not transfer an open dialog to a replacement
  // with the same ID, page and command list.
  require(pages.undo());
  host.refresh();
  page->setCurrentIndex(1);
  auto* stale = editMessage();
  auto replacement = pages.document().at("templates").at(1);
  replacement.at("name") = "Imported gate";
  require(pages.set("/templates/1", replacement));
  host.refresh();
  page->setCurrentIndex(1);
  if (host.commandEditor() != nullptr && host.commandEditor()->isOpen()) {
    stale->click();
  }

  require(pages.document().at("templates").at(1) == replacement);
  auto* active = editMessage();
  require(pages.set("/templates/0/name", "Other template"));
  active->click();
  require(pages.document().at("templates").at(1).at("commands") == event.dump());

  // The old selection must not publish its commands to the clipboard.
  const auto& clipboard = ClipboardManager::instance();
  constexpr auto kind = ClipboardManager::Kind::EventCommand;
  const auto copied = clipboard.get(kind);
  require(copied.has_value());
  require(pages.set("/templates/1", replacement));
  list->setFocused(true);
  list->setSelectedRow(0);
  for (const auto action : {KeyDelete, KeyCut, KeyCopy, KeyPaste, KeyEnter}) {
    require(host.handle({.type = action}, {}));
    require(pages.document().at("templates").at(1) == replacement);
    require(clipboard.get(kind) == copied);
    require(!host.commandEditor()->isOpen());
  }

  host.refresh();
  page->setCurrentIndex(1);
  list->setFocused(true);
  list->setSelectedRow(0);
  require(host.handle({.type = KeyCopy}, {}));
  const auto fresh = clipboard.get(kind);
  require(fresh.has_value() && fresh != copied);

  require(pages.set("/templates/1/commands", "{bad"));
  host.refresh();
  require(!list->isVisible() && pages.document()["templates"][1]["commands"] == "{bad");
  fs::remove_all(root, ec);
}
