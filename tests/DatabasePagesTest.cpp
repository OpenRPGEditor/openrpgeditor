#include "Editor/Database/DatabasePages.hpp"
#include "Database/ActorDocument.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseRecord.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/Doc.hpp"
#include "Database/Docs.hpp"
#include "Database/EditStamp.hpp"
#include "Database/GameConstants.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/LcfMapping.hpp"
#include "Database/Locales.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Database/RecordNameChange.hpp"
#include "Database/SearchResult.hpp"
#include "Database/Serializable/FileQueue.hpp"
#include "Database/Template.hpp"
#include "Database/Templates.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabaseFieldController.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "Editor/Database/ItemController.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Database/TemplateController.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

struct Fixture {
  fs::path path;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

Json read(const fs::path& file) {
  return Json::parse(std::ifstream(file), nullptr, false);
}

bool checkDocumentation(const fs::path& root) {
  const auto target = (root / "Topic.json").string();
  const auto neighbor = target + ".other";
  const auto path = std::string_view(neighbor).substr(0, target.size());
  const Json original{{"names", {"Intro"}}, {"texts", {"Hello"}}};
  const Json other{{"names", {"Other"}}, {"texts", {"Keep"}}};
  std::ofstream(target) << original;
  std::ofstream(neighbor) << other;
  auto topic = Doc::load(path);
  if (topic.names() != std::vector<std::string>{"Intro"} || topic.texts() != std::vector<std::string>{"Hello"}) {
    return false;
  }

  topic.setTexts({"Updated"});
  if (!topic.serialize(path) || read(target) != Json(topic) || read(neighbor) != other) {
    return false;
  }

  const auto saved = read(target);
  topic.setNames({});
  if (topic.serialize(path) || read(target) != saved) {
    return false;
  }

  const auto collection = root / "Documentation.json";
  for (const auto& invalid : {Json{{"names", {"Intro"}}, {"texts", Json::array()}}, Json{{"names", {"Intro"}}, {"texts", {false}}}, Json{{"names", {"Intro"}}}}) {
    std::ofstream(collection) << Json{{"docs", Json::array({original, invalid})}};
    if (!Docs::load(collection).docs.empty()) {
      return false;
    }
  }

  Docs topics;
  topics.docs.push_back(Doc::load(path));
  if (!topics.serialize(collection) || Json(Docs::load(collection)) != Json(topics)) {
    return false;
  }

  const auto previous = read(collection);
  topics.docs.push_back(topic);
  return !topics.serialize(collection) && read(collection) == previous;
}

bool checkExtensionSaves(const fs::path& root) {
  const auto file = root / "templates-save.json";
  Templates templates;
  auto& item = templates.templates.emplace_back();
  item.setName("First");
  if (!templates.serialize(file) || templates.isModified() || read(file) != Json(templates)) {
    return false;
  }

  item.setName("Second");
  if (templates.serialize(root) || !templates.isModified()) {
    return false;
  }

  GameConstants constants;
  const auto data = root / "constants-save.json";
  const auto script = root / "constants-save.js";
  if (!constants.serialize(data) || read(data) != Json(constants) || !constants.generateConstantsJS(script) || constants.generateConstantsJS(root)) {
    return false;
  }

  constants.actors.emplace(10001, "REMOVED");
  std::ofstream(script) << R"("previous")";
  if (constants.generateConstantsJS(script)) {
    return false;
  }

  {
    Database database(root.string(), "", "", false, Database::Purpose::CommandFormatting);
    database.actors.emplace();
    if (constants.generateConstantsJS(script) || read(script) != "previous") {
      return false;
    }
  }

  constants.actors.clear();
  const auto original = read(file);
  const auto link = root / "extension-link";
  std::error_code error;
  fs::create_symlink(file, link, error);
  if (!error && (templates.serialize(link) || constants.serialize(link) || constants.generateConstantsJS(link) || read(file) != original || !templates.isModified())) {
    return false;
  }

  return templates.serialize(file) && !templates.isModified() && read(file) == Json(templates);
}

bool checkLocaleFile(const fs::path& root) {
  const auto path = root / "locale.json";
  Locales catalog;
  if (!catalog.serialize(path) || read(path) != Json::object()) {
    return false;
  }

  catalog.locales = {{"z/~", "地図"}, {"a", ""}};
  if (!catalog.serialize(path) || catalog.load(path) != catalog.locales) {
    return false;
  }

  catalog.loadMap(path);
  catalog.locales.clear();
  catalog.saveCurrentLocale();
  if (read(path) != Json::object()) {
    return false;
  }

  std::ofstream(path) << R"({"first":"text","second":false})";
  return !rpgm::validLocale(read(path)) && catalog.load(path).empty() && !rpgm::validLocale(nullptr);
}

bool checkConstantEdits() {
  using Result = GameConstants::EditResult;
  Json group = Json::array({Json::array({7, "HERO"}), Json::array({2, "MAGE"})});
  const auto original = group;
  if (GameConstants::editAlias(group, 7, "OLD", "NEW") != Result::Stale || GameConstants::editAlias(group, 7, "HERO", "MAGE") != Result::Duplicate ||
      GameConstants::editAlias(group, 2, std::nullopt, "NEW") != Result::Duplicate || GameConstants::editAlias(group, 7, "HERO", "BAD NAME") != Result::Invalid || group != original) {
    return false;
  }

  if (GameConstants::editAlias(group, 7, "HERO", "$HERO") != Result::Applied || GameConstants::editAlias(group, 10001, std::nullopt, "MAGE_2") != Result::Applied ||
      GameConstants::editAlias(group, 2, "MAGE", std::nullopt) != Result::Applied || group != Json::array({Json::array({7, "$HERO"}), Json::array({10001, "MAGE_2"})})) {
    return false;
  }

  Json document{{"actors", group}, {"items", group}, {"extension", true}};
  if (!GameConstants::validExports(document)) {
    return false;
  }

  document.at("actors").push_back(Json::array({8, "$HERO"}));
  if (GameConstants::validExports(document)) {
    return false;
  }

  document.at("actors").back() = Json::array({7, "OTHER"});
  if (GameConstants::validExports(document)) {
    return false;
  }

  group.push_back(nullptr);
  const auto malformed = group;
  return !GameConstants::validExports(Json{{"actors", group}}) && GameConstants::editAlias(group, 7, "$HERO", std::nullopt) == Result::Failed && group == malformed;
}

bool checkExtensionIntegers(const fs::path& root) {
  const auto constants = root / "Constants.json";
  const auto templates = root / "Templates.json";
  std::ofstream(constants) << R"({"actors":[[10001,"HERO"]],"extension":true})";
  std::ofstream(templates) << R"({"templates":[{"id":10001,"parameters":[-1,10001]}]})";
  const auto loaded = Templates::load(templates);
  if (!GameConstants::load(constants).actors.contains(10001) || loaded.templates.size() != 1 || loaded.templates.front().id() != 10001 ||
      loaded.templates.front().parameters() != std::vector<int>{-1, 10001}) {
    return false;
  }

  for (const auto& number : Json::array({-2147483649LL, 2147483648ULL, 4294967296ULL, std::numeric_limits<Json::number_unsigned_t>::max()})) {
    std::ofstream(constants) << Json{{"actors", Json::array({Json::array({number, "HERO"})})}};
    if (!GameConstants::load(constants).actors.empty()) {
      return false;
    }

    for (const auto& entry : {Json{{"id", number}}, Json{{"parameters", Json::array({number})}}, Json{{"type", number}}}) {
      std::ofstream(templates) << Json{{"templates", Json::array({entry})}};
      if (!Templates::load(templates).templates.empty()) {
        return false;
      }
    }
  }

  return true;
}

bool checkMaximum(const fs::path& data) {
  editor::DatabasePages pages;
  pages.setDirectory(data);
  if (pages.maximum() != -1 || pages.setMaximum(1, false)) {
    return false;
  }

  constexpr std::array files{
      std::pair{1, "Classes.json"}, std::pair{2, "Skills.json"}, std::pair{4, "Weapons.json"},    std::pair{5, "Armors.json"},        std::pair{6, "Enemies.json"},
      std::pair{7, "Troops.json"},  std::pair{8, "States.json"}, std::pair{9, "Animations.json"}, std::pair{11, "CommonEvents.json"},
  };
  for (const auto& [category, file] : files) {
    std::ofstream(data / file) << "[null]";
    if (!pages.select(category) || pages.maximum() != 0 || pages.setMaximum(0, false) || !pages.setMaximum(2, false)) {
      return false;
    }

    const auto& rows = pages.document();
    if (!rows.front().is_null() || rows.at(1).at("id") != 1 || rows.at(2).at("id") != 2 || !rows.at(2).at("name").get_ref<const std::string&>().empty()) {
      return false;
    }

    if ((category == 7 && rows.back().at("pages").front().at("list").front().at("code") != 0) || (category == 9 && rows.back().at("frames").size() != 1) ||
        (category == 11 && rows.back().at("list").front().at("code") != 0)) {
      return false;
    }

    if (category == editor::DatabasePages::COMMON_EVENTS_CATEGORY) {
      constexpr auto name = magic_enum::enum_integer(SearchResult::CommonField::Name);
      constexpr auto trigger = magic_enum::enum_integer(SearchResult::CommonField::Trigger);
      constexpr int unknown = std::numeric_limits<int>::min();
      if (!pages.hasReference(category, 1, name) || !pages.hasReference(category, 1, trigger) || pages.hasReference(category, 1, unknown) || !pages.hasReference(category, 1, 0) ||
          pages.hasReference(category, 1, 1)) {
        return false;
      }

      if (!pages.select(2) || !pages.setMaximum(1, false) || !pages.set("/1/effects", Json::array({Json::object()}))) {
        return false;
      }

      if (!pages.hasReference(11, 2, 0) || pages.hasReference(11, 3, 0) || pages.category() != 2 || !pages.hasReference(2, 1, 0)) {
        return false;
      }

      if (!pages.undo() || pages.hasReference(2, 1, 0) || !pages.undo() || !pages.select(11)) {
        return false;
      }
    }

    if (!pages.undo() || pages.isModified() || !pages.setMaximum(1, true) || pages.canRedo()) {
      return false;
    }

    if (category == 9 && (!rows.back().contains("effectName") || rows.back().contains("frames"))) {
      return false;
    }

    pages.discard();
  }

  if (!pages.select(5) || !pages.setMaximum(3, false) || !pages.set("/3/custom", "preserve") || !pages.save()) {
    return false;
  }

  const auto saved = pages.document();
  if (!pages.setMaximum(3, false) || pages.isModified() || !pages.set("/3/name", "Shield") || !pages.setMaximum(1, false) || !pages.undo() || pages.document().back().at("name") != "Shield" ||
      !pages.undo() || pages.isModified() || pages.document() != saved || !pages.undo(true) || !pages.undo(true)) {
    return false;
  }

  constexpr int largeCount = 10001;
  if (!pages.setMaximum(largeCount, false) || pages.maximum() != largeCount || pages.document().back().at("id") != largeCount || pages.document().at(3).contains("custom") ||
      !pages.set("/10001/name", "Last")) {
    return false;
  }

  pages.discard();
  if (pages.document() != saved || pages.isModified() || pages.canUndo()) {
    return false;
  }

  return pages.setMaximum(1, false) && pages.save() && pages.undo() && pages.document() == saved && pages.isModified() && pages.undo(true) && !pages.isModified();
}

bool checkSystemNames(const fs::path& root) {
  using Pages = editor::DatabasePages;
  const Json imported =
      Json::array({nullptr, {{"name", "First"}}, nullptr, {{"id", 7}, {"name", "Seven"}}, {{"id", 7}, {"name", "Duplicate"}}, {{"id", -1}}, {{"id", std::numeric_limits<std::uint64_t>::max()}}});
  if (rpgm::catalogueNames(imported) != Pages::Names{{1, "First"}, {7, "Seven"}}) {
    return false;
  }

  const Pages::Names slots{{1, "First"}, {3, "Seven"}, {4, "Duplicate"}, {5, ""}, {6, ""}};
  if (rpgm::slotNames(imported) != slots || !rpgm::slotNames(Json::object()).empty()) {
    return false;
  }

  const Pages::Names existing{{1, "old"}};
  for (const auto* key : {"switches", "variables"}) {
    const Json malformed{{key, Json::array({nullptr, "old"})}};
    auto labels = existing;
    if (rpgm::validSystem(malformed) || rpgm::readSystemNames(malformed, key, labels) || labels != existing || rpgm::replaceSystemNames(malformed, key, existing, {{1, "new"}})) {
      return false;
    }
  }

  const auto data = root / "data";
  const auto config = root / "oreconfig";
  std::error_code error;
  if (!fs::create_directories(data, error) || !fs::create_directory(config, error)) {
    return false;
  }

  const auto system = rpgm::files::dataFile(data, rpgm::files::SYSTEM);
  std::ofstream(system) << R"({"switches":["reserved","old"],"variables":["","count"],"extra":1})";
  Pages pages;
  pages.setDirectory(data);
  Pages::Names original;
  if (!pages.select(Pages::TEMPLATES_CATEGORY) || !pages.readNames(false, original) || !fs::remove(config, error)) {
    return false;
  }

  // Disabling extensions while a picker is open must only lock the extension page.
  const Pages::Names replacement{{1, "door"}, {2, "light"}};
  Pages::Names actual;
  if (pages.set("/entry", "blocked") || !pages.setNames(false, original, replacement) || pages.canUndo() || pages.currentModified() || pages.category() != Pages::TEMPLATES_CATEGORY ||
      !pages.readNames(false, actual) || actual != replacement || !pages.save()) {
    return false;
  }

  return read(system) == Json::parse(R"({"switches":["reserved","door","light"],"variables":["","count"],"extra":1})", nullptr, false);
}

bool checkTemplateIds(const fs::path& root) {
  using Controller = editor::TemplateController;
  using Fields = editor::DatabaseFieldController;
  const auto data = root / "data";
  const auto file = data / editor::extensionFiles::TEMPLATES;
  std::error_code error;
  if (!fs::create_directories(data, error) || !fs::create_directory(root / "oreconfig", error)) {
    return false;
  }

  const Json original{{"id", 2}, {"name", "Village greeting"}, {"plugin", "retained"}};
  std::ofstream(file) << Json{{"templates", Json::array({original})}};
  editor::DatabasePages pages;
  pages.setDirectory(data);
  if (!pages.select(Controller::CATEGORY)) {
    return false;
  }

  editor::record::Selection selected{.pages = pages, .category = Controller::CATEGORY, .path = "/templates/0"};
  Controller controller(selected);
  if (!controller.load()) {
    return false;
  }

  if (controller.add("Second") != 1 || controller.records().front() != original || controller.records().back().at("id") != 1) {
    return false;
  }

  const auto imported = controller.records();
  selected.path = "/templates/1";
  if (!controller.load()) {
    return false;
  }

  if (controller.remove(1) != 0 || controller.records().front().at("id") != 1 || controller.records().front().at("plugin") != "retained" || !pages.undo() || controller.records() != imported ||
      !pages.undo()) {
    return false;
  }

  Fields fields(pages);
  static_cast<void>(fields.select(nullptr));
  if (fields.create("Second") != Fields::Result::Applied || fields.selected() != Json::json_pointer("/templates/1/name") || controller.records() != imported) {
    return false;
  }

  return pages.saveTemplates() && read(file).at("templates") == imported;
}

bool checkTemplateWatch(const fs::path& root) {
  using Controller = editor::TemplateController;
  const auto data = root / "data";
  std::error_code error;
  if (!fs::create_directories(data, error) || !fs::create_directory(root / "oreconfig", error)) {
    return false;
  }

  const Json first = Template(1, "First", "", Controller::Type::Command, "[]", {});
  Json second = Template(2, "Second", "", Controller::Type::Tint, "[]", {12, 42, 700, -17, 733});
  second.emplace("plugin", "retained");
  std::ofstream(data / editor::extensionFiles::TEMPLATES) << Json{{"templates", Json::array({first, second})}};
  editor::DatabasePages pages;
  pages.setDirectory(data);
  if (!pages.select(Controller::CATEGORY)) {
    return false;
  }

  editor::record::Selection selected{.pages = pages, .category = Controller::CATEGORY, .path = "/templates/0"};
  Controller view(selected);
  Controller other(selected);
  if (!view.load()) {
    return false;
  }

  if (!other.load()) {
    return false;
  }

  if (!view.selectPage(0) || !pages.set("/templates/1/name", "Unrelated") || !view.setName("First edit") || !view.setNote("Saved")) {
    return false;
  }

  if (other.setName("Stale") || other.remove(0) || selected.value().at("name") != "First edit") {
    return false;
  }

  const auto path = selected.path + "/" + view.key();
  if (!view.matches(path) || !pages.undo() || !pages.undo(true) || view.matches(path) || view.setNote("Stale")) {
    return false;
  }

  if (!view.load()) {
    return false;
  }

  if (!view.setName("Reloaded") || selected.value().at("note") != "Saved") {
    return false;
  }

  selected.path = "/templates/1";
  if (!view.load()) {
    return false;
  }

  if (!view.setChannel(1, -32) || selected.value().at("parameters") != Json::array({12, -32, 700, -17, 733}) || !view.setType(Controller::Type::Flash)) {
    return false;
  }

  return selected.value().at("parameters") == Json::array({12, 0, 255, 0, 733}) && selected.value().at("plugin") == "retained";
}

bool checkEventTemplates(const fs::path& root) {
  using Pages = editor::DatabasePages;
  using Type = Template::TemplateType;
  const auto data = root / "data";
  const auto path = data / editor::extensionFiles::TEMPLATES;
  std::error_code error;
  if (!fs::create_directories(data, error)) {
    return false;
  }

  Pages pages;
  pages.setDirectory(data);
  if (pages.eventTemplates().watch.valid() || fs::exists(path, error) || !fs::create_directory(root / "oreconfig", error)) {
    return false;
  }

  const Json page{{"list", Json::array()}, {"plugin", "page data"}};
  const Json event{{"id", 7}, {"name", "Gate"}, {"pages", Json::array({page, page})}, {"extension", {{"key", 9}}}};
  const Json command = Template(1, "Command", "", Type::Command, "[]", {});
  Json middle = Template(17, "Gate", "Keep this", Type::Event, event.dump(), {42});
  middle.emplace("plugin", true);
  const Json last = Template(4, "Broken", "", Type::Event, "{", {});
  const Json saved{{"templates", Json::array({command, middle, last})}};
  std::ofstream(path) << saved;
  if (!pages.select(Pages::CONSTANTS_CATEGORY) || !pages.set("/generateJS", true)) {
    return false;
  }

  const auto file = pages.file();
  const auto choices = pages.eventTemplates();
  if (choices.names != Pages::Names{{2, "Gate"}, {3, "Broken"}} || pages.readEventTemplate(choices, 2) != event || !pages.readEventTemplate(choices, 3).is_null() ||
      pages.saveEventTemplate(choices, 1, "Invalid", event) || pages.saveEventTemplate(choices, 2, "Incomplete", Json::object()) || !choices.watch.valid()) {
    return false;
  }

  auto replacement = event;
  replacement.at("name") = "Door";
  if (!pages.saveEventTemplate(choices, 2, "Entrance", replacement) || choices.watch.valid() || pages.saveEventTemplate(choices, 2, "Stale", event) || pages.file() != file || !pages.canUndo() ||
      !pages.undo() || pages.currentModified() || read(path) != saved) {
    return false;
  }

  if (!pages.select(Pages::TEMPLATES_CATEGORY) || !pages.undo() || pages.document() != saved || !pages.undo(true)) {
    return false;
  }

  middle.at("name") = "Entrance";
  middle.at("commands") = replacement.dump();
  const auto& rows = pages.document().at("templates");
  if (rows != Json::array({command, middle, last}) || !pages.saveEventTemplate(pages.eventTemplates(), 0, "Extra", event) || rows.size() != 4 || rows.at(2) != last || rows.back().at("id") != 2) {
    return false;
  }

  if (!pages.select(Pages::CONSTANTS_CATEGORY) || !pages.set("/generateJS", true)) {
    return false;
  }

  const auto original = read(path);
  std::ofstream(path) << "null";
  if (pages.saveTemplates() || !read(path).is_null() || pages.readEventTemplate(pages.eventTemplates(), 4) != event) {
    return false;
  }

  std::ofstream(path) << original;
  if (!pages.saveTemplates() || pages.file() != file || !pages.currentModified() || fs::exists(file, error) || !pages.undo() || pages.isModified() || !pages.select(Pages::TEMPLATES_CATEGORY) ||
      !pages.reload()) {
    return false;
  }

  bool valid = false;
  int refreshes = 0;
  const auto target = [&] {
    return editor::TemplateController::eventTarget(
        pages,
        [&] {
          return valid;
        },
        [&] {
          ++refreshes;
        });
  };

  if (target().save) {
    return false;
  }

  valid = true;
  const auto append = target();
  if (!append.save || !append.load || !append.names.contains(0) || append.names.contains(1) || append.load(2) != replacement) {
    return false;
  }

  valid = false;
  if (append.save(0, "Pending", event).empty() || pages.isModified() || refreshes != 0) {
    return false;
  }

  valid = true;
  // Restore the original bytes after the conflict so the file guard can verify them.
  const auto backup = root / "saved-templates";
  const auto conflict = [&](const auto& picker, int slot) {
    fs::rename(path, backup, error);
    if (error) {
      return false;
    }

    std::ofstream(path) << "null";
    if (picker.save(slot, "Pending", event).empty() || picker.save(slot, "Retry", event).empty() || !read(path).is_null() || !fs::remove(path, error)) {
      return false;
    }

    fs::rename(backup, path, error);
    return !error;
  };

  if (!conflict(append, 0) || refreshes != 2) {
    return false;
  }

  if (!append.save(0, "Added", event).empty() || refreshes != 3 || read(path).at("templates").size() != 5 || target().names.at(5) != "Added") {
    return false;
  }

  const auto interrupted = target();
  if (!conflict(interrupted, 5)) {
    return false;
  }

  if (!target().save(5, "Newer", replacement).empty() || interrupted.save(5, "Stale", event).empty() || target().load(5) != replacement || read(path).at("templates").back().at("name") != "Newer") {
    return false;
  }

  const auto reopened = pages.eventTemplates();
  if (pages.readEventTemplate(reopened, 4) != event || pages.readEventTemplate(reopened, 2) != replacement || !fs::remove(root / "oreconfig", error)) {
    return false;
  }

  return !pages.saveEventTemplate(reopened, 2, "Disabled", event) && !pages.isModified() && pages.readEventTemplate(reopened, 2).is_null();
}

bool checkExtensionReload(const fs::path& root) {
  using Pages = editor::DatabasePages;
  const auto data = root / "data";
  std::error_code error;
  if (!fs::create_directories(data, error) || !fs::create_directory(root / "oreconfig", error)) {
    return false;
  }

  Database database(root.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(data);
  for (const int category : {Pages::CONSTANTS_CATEGORY, Pages::TEMPLATES_CATEGORY, Pages::MAPPINGS_CATEGORY, Pages::DOCUMENTATION_CATEGORY, Pages::LOCALES_CATEGORY}) {
    Pages editor;
    editor.setDirectory(data);
    if (!editor.select(category) || !editor.set("/entry", "saved") || !editor.save()) {
      return false;
    }

    const auto file = editor.file();
    const auto original = database.documents->find(file);
    if (!original || !editor.set("/entry", "draft")) {
      return false;
    }

    // A malformed replacement must leave both the draft and shared input intact.
    std::ofstream(file) << "null";
    if (editor.reload() || !editor.isModified() || editor.document().at("entry") != "draft" || database.documents->find(file) != original) {
      return false;
    }

    if (!fs::remove(file, error) || !editor.reload() || editor.isModified() || editor.document().contains("entry") || database.documents->find(file)) {
      return false;
    }

    Pages reopened;
    reopened.setDirectory(data);
    if (!reopened.select(category) || reopened.document() != editor.document() || original->value().at("entry") != "saved") {
      return false;
    }

    // A competing file creation still conflicts. Removing it allows retry without losing the edit.
    std::ofstream(file) << R"({"entry":"external"})";
    if (!editor.set("/entry", "new") || editor.save() || !editor.isModified() || read(file).at("entry") != "external") {
      return false;
    }

    if (!fs::remove(file, error) || !editor.save() || editor.isModified() || read(file) != editor.document() || !reopened.reload() || reopened.document() != editor.document()) {
      return false;
    }
  }

  return true;
}

bool checkLiveSystemNames(const fs::path& root) {
  using Pages = editor::DatabasePages;
  const auto data = root / "data";
  std::error_code error;
  if (!fs::create_directories(data, error)) {
    return false;
  }

  const auto file = data / rpgm::files::SYSTEM;
  std::ofstream(file) << R"({"switches":["reserved","Door"],"variables":["","Count"]})";
  Database database(root.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(data);
  database.system.emplace();
  database.system->setSwitches({"reserved", "Door"});
  database.system->setVariables({"", "Count"});
  const auto stamp = EditStamp::current();
  Pages pages;
  pages.setDirectory(data);
  if (!pages.select(editor::categoryId(editor::DatabaseCategory::System))) {
    return false;
  }

  const Pages::Names switches{{1, "Door"}};
  const Pages::Names variables{{1, "Count"}};
  if (!pages.setNames(false, switches, {{1, "Gate"}, {2, "Light"}}) || !pages.setNames(true, variables, {{1, "Score"}, {2, "Rank"}})) {
    return false;
  }

  if (database.switchName(1) != "Gate" || database.switchName(2) != "Light" || database.variableName(1) != "Score" || database.variableName(2) != "Rank") {
    return false;
  }

  if (!pages.undo() || database.variableName(1) != "Count" || database.variableName(2) != Database::INVALID_DATA_NAME || database.switchName(1) != "Gate") {
    return false;
  }

  if (!pages.undo(true) || database.variableName(2) != "Rank" || !pages.set("/switches/1", "Latch") || database.switchName(1) != "Latch") {
    return false;
  }

  auto animation = rpgm::blankRecord(rpgm::files::ANIMATIONS, false);
  animation.update(Json{{"id", 1}, {"name", "Spark"}});
  std::ofstream(data / rpgm::files::ANIMATIONS) << Json::array({nullptr, animation});
  if (!pages.select(editor::categoryId(editor::DatabaseCategory::Animation)) || !pages.set("/1/name", "Flash") || database.animationName(1) != "Flash") {
    return false;
  }

  struct Observer {
    const Database* database{};
    int updates{};
    bool consistent{true};

    void refresh(std::optional<rpgm::RecordNameChange> change) {
      ++updates;
      consistent &= !change && database->animationName(1) == "Spark" && database->switchName(1) == "Door" && database->variableName(1) == "Count";
    }
  };

  Observer observer{.database = &database};
  rpgm::recordNameChanged().connect<&Observer::refresh>(&observer);
  pages.discard();
  rpgm::recordNameChanged().disconnect<&Observer::refresh>(&observer);
  if (observer.updates != 1 || !observer.consistent || !pages.select(editor::categoryId(editor::DatabaseCategory::System))) {
    return false;
  }

  if (database.switchName(0) != "reserved" || database.switchName(1) != "Door" || database.variableName(1) != "Count" || EditStamp::current() != stamp) {
    return false;
  }

  if (!pages.set("/switches/1", "Draft") || pages.set("/variables/1", false) || database.variableName(1) != "Count") {
    return false;
  }

  std::ofstream(file) << R"({"switches":["reserved","Reloaded"],"variables":["","Total"]})";
  if (!pages.reload() || database.switchName(1) != "Reloaded" || database.variableName(1) != "Total") {
    return false;
  }

  if (!pages.set("/variables/1", "Final") || !pages.save() || !pages.set("/variables/1", "Temporary")) {
    return false;
  }

  pages.setDirectory(data);
  return database.variableName(1) == "Final" && database.switchName(0) == "reserved" && EditStamp::current() == stamp;
}

bool checkCommandNames(const fs::path& root) {
  using Category = editor::DatabaseCategory;

  struct Catalogue {
    Category category;
    std::string_view file;
    std::string (Database::*name)(int) const;
  };

  constexpr std::array catalogues{
      Catalogue{.category = Category::Class, .file = rpgm::files::CLASSES, .name = &Database::className},
      Catalogue{.category = Category::Skill, .file = rpgm::files::SKILLS, .name = &Database::skillName},
      Catalogue{.category = Category::Weapon, .file = rpgm::files::WEAPONS, .name = &Database::weaponName},
      Catalogue{.category = Category::Armor, .file = rpgm::files::ARMORS, .name = &Database::armorName},
      Catalogue{.category = Category::Enemy, .file = rpgm::files::ENEMIES, .name = &Database::enemyName},
      Catalogue{.category = Category::Troop, .file = rpgm::files::TROOPS, .name = &Database::troopName},
      Catalogue{.category = Category::State, .file = rpgm::files::STATES, .name = &Database::stateName},
      Catalogue{.category = Category::Animation, .file = rpgm::files::ANIMATIONS, .name = &Database::animationName},
      Catalogue{.category = Category::CommonEvent, .file = rpgm::files::COMMON_EVENTS, .name = &Database::commonEventName},
  };

  const auto data = root / "data";
  std::error_code error;
  if (!fs::create_directories(data, error)) {
    return false;
  }

  for (const auto file : rpgm::files::CORE) {
    std::ofstream(data / file) << (file == rpgm::files::SYSTEM ? "{}" : "[null]");
  }

  for (const auto& catalogue : catalogues) {
    auto row = rpgm::blankRecord(catalogue.file, false);
    row.update(Json{{"id", 2}, {"name", "Saved"}});
    std::ofstream(data / catalogue.file) << Json::array({nullptr, nullptr, row});
  }

  Database database(root.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(data);
  auto& queue = FileQueue::instance();
  queue.setBasepath(root.string());
  database.load();
  queue.wait();
  if (queue.snapshot().failed != 0) {
    return false;
  }

  editor::DatabasePages pages;
  pages.setDirectory(data);
  for (const auto& catalogue : catalogues) {
    const auto label = [&] {
      return (database.*catalogue.name)(2);
    };

    const auto file = data / catalogue.file;
    const auto shared = [&] {
      return &pages.document() == &database.documents->value(file);
    };

    const auto stamp = EditStamp::current();
    if (!pages.select(editor::categoryId(catalogue.category)) || !shared() || label() != "Saved" || !pages.set("/2/name", "Draft") || label() != "Draft" || EditStamp::current() != stamp) {
      return false;
    }

    if (shared() || database.documents->value(file).at(2).at("name") != "Saved" || !pages.undo() || !shared() || label() != "Saved" || !pages.undo(true) || label() != "Draft") {
      return false;
    }

    auto replacement = pages.document().at(2);
    replacement.at("name") = "Temporary";
    if (!pages.save() || !shared() || database.documents->value(file).at(2).at("name") != "Draft" || !pages.set("/2", std::move(replacement)) || label() != "Temporary") {
      return false;
    }

    pages.discard();
    if (label() != "Draft" || !pages.set("/2/name", "") || !label().empty() || !pages.reload() || label() != "Draft") {
      return false;
    }

    const auto added = [&] {
      return (database.*catalogue.name)(3);
    };

    const auto missing = Database::INVALID_DATA_NAME;
    if (!pages.setMaximum(3, false) || !added().empty() || !pages.set("/3/name", "Added") || added() != "Added") {
      return false;
    }

    if (!pages.setMaximum(1, false) || label() != missing || added() != missing || !pages.undo() || label() != "Draft" || added() != "Added") {
      return false;
    }

    if (!pages.undo() || !added().empty() || !pages.undo() || added() != missing || !pages.set("/2", nullptr) || label() != missing) {
      return false;
    }

    pages.discard();
    if (label() != "Draft" || !pages.setMaximum(3, true) || !pages.set("/3/name", "Reused") || added() != "Reused") {
      return false;
    }

    pages.discard();
    if (added() != missing || !pages.setMaximum(1, false) || !pages.reload() || label() != "Draft" || EditStamp::current() != stamp) {
      return false;
    }
  }

  if (!pages.set("/2/name", "Abandoned")) {
    return false;
  }

  pages.setDirectory(data);
  if (database.commonEventName(2) != "Draft" || !pages.select(editor::categoryId(Category::CommonEvent)) || !pages.set("/2/name", "Old session")) {
    return false;
  }

  auto latest = pages.document();
  latest.at(2).at("name") = "Reopened";
  std::ofstream(data / rpgm::files::COMMON_EVENTS) << latest;
  Database reopened(root.string(), "", "", false, Database::Purpose::CommandFormatting);
  reopened.documents = std::make_shared<rpgm::DatabaseDocuments>(data);
  queue.setBasepath(root.string());
  reopened.load();
  queue.wait();
  pages.discard();
  return queue.snapshot().failed == 0 && reopened.commonEventName(2) == "Reopened";
}

bool checkSpecialNames(const fs::path& root) {
  const auto data = root / "data";
  std::error_code error;
  if (!fs::create_directories(data, error)) {
    return false;
  }

  const auto actorsFile = data / rpgm::files::ACTORS;
  const auto itemsFile = data / rpgm::files::ITEMS;
  std::ofstream(actorsFile) << R"([null,null,{"id":2,"name":"Hero","classId":1,"initialLevel":1}])";
  std::ofstream(itemsFile) << R"([null,null,{"id":2,"name":"Herb","price":2}])";
  Database database(root.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(data);
  database.actors.emplace();
  database.items.emplace();
  rpgm::syncRecordName(actorsFile, 2, "Hero");
  rpgm::syncRecordName(itemsFile, 2, "Herb");
  ProjectFiles::ActorDocument actors;
  editor::ItemController items;
  std::string message;
  if (!actors.load(actorsFile) || !items.load(itemsFile, false, message)) {
    return false;
  }

  const auto missing = Database::INVALID_DATA_NAME;
  const auto stamp = EditStamp::current();
  if (!actors.setMaximum(1) || !items.resize(1, 2)) {
    return false;
  }

  if (database.actorName(2) != missing || database.itemName(2) != missing) {
    return false;
  }

  if (actors.undo() < 0 || !items.undo(false, 1) || database.actorName(2) != "Hero" || database.itemName(2) != "Herb") {
    return false;
  }

  if (!actors.setMaximum(3) || !items.resize(3, 2) || !database.actorName(3).empty() || !database.itemName(3).empty()) {
    return false;
  }

  auto actor = actors.records().back();
  actor.name = "New";
  if (!actors.update(1, actor) || !items.update(3, "name", "Potion") || database.actorName(3) != "New" || database.itemName(3) != "Potion") {
    return false;
  }

  actors.discard();
  items.discard();
  if (database.actorName(1) != missing || database.itemName(1) != missing || database.actorName(3) != missing || database.itemName(3) != missing || EditStamp::current() != stamp) {
    return false;
  }

  if (!actors.setMaximum(1) || !items.resize(1, 2)) {
    return false;
  }

  if (!actors.setMaximum(3) || !items.resize(3, 1) || !database.actorName(2).empty() || !database.itemName(2).empty()) {
    return false;
  }

  if (!actors.load(actorsFile, true) || !items.load(itemsFile, true, message) || database.actorName(2) != "Hero" || database.itemName(2) != "Herb" || database.actorName(3) != missing ||
      database.itemName(3) != missing) {
    return false;
  }

  if (!actors.setMaximum(1) || !items.resize(1, 2)) {
    return false;
  }

  Database reopened(root.string(), "", "", false, Database::Purpose::CommandFormatting);
  reopened.documents = std::make_shared<rpgm::DatabaseDocuments>(data);
  reopened.actors.emplace();
  reopened.items.emplace();
  rpgm::syncRecordName(actorsFile, 2, "Friend");
  rpgm::syncRecordName(itemsFile, 2, "Seed");
  actors.discard();
  items.discard();
  return reopened.actorName(2) == "Friend" && reopened.itemName(2) == "Seed";
}

bool checkStagedPages(const fs::path& folder) {
  constexpr int armors = 5;
  const auto file = rpgm::files::dataFile(folder, rpgm::files::ARMORS);
  std::ofstream(file) << R"([null,{"id":1,"name":"Old","plugin":{"weights":[1,2]}}])";
  Database database(folder.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(folder);
  editor::DatabasePages pages;
  pages.setDirectory(folder);
  rpgm::DatabaseSave batch;
  if (!pages.select(armors) || !pages.set("/1/name", "Staged") || !pages.stage(batch)) {
    return false;
  }

  const auto staged = pages.document();
  if (!pages.set("/1/name", "Later") || !batch.commit() || !pages.currentModified() || pages.document().at(1).at("name") != "Later" || read(file) != staged) {
    return false;
  }

  const auto saved = database.documents->find(file);
  if (!saved || saved->value() != staged || Json::parse(saved->source(), nullptr, false) != staged || !pages.undo() || pages.document() != staged || pages.isModified()) {
    return false;
  }

  if (!pages.undo(true) || !pages.isModified() || pages.document().at(1).at("name") != "Later") {
    return false;
  }

  pages.discard();
  if (pages.document() != staged || pages.isModified() || pages.canUndo()) {
    return false;
  }

  // An old batch cannot checkpoint a new draft loaded from the same path.
  rpgm::DatabaseSave previous;
  if (!pages.set("/1/name", "Previous") || !pages.stage(previous) || !pages.reload() || !pages.set("/1/name", "Replacement") || !previous.commit()) {
    return false;
  }

  if (!pages.currentModified() || pages.document().at(1).at("name") != "Replacement" || read(file).at(1).at("name") != "Previous" || pages.save()) {
    return false;
  }

  // Releasing the whole document set must also leave the callback safe.
  rpgm::DatabaseSave detached;
  if (!pages.reload() || !pages.set("/1/name", "Detached") || !pages.stage(detached)) {
    return false;
  }

  pages.setDirectory(folder);
  if (!detached.commit() || !pages.select(armors) || pages.currentModified() || pages.document().at(1).at("name") != "Detached" || pages.document() != read(file)) {
    return false;
  }

  // An external edit to a later file must leave the earlier one untouched.
  constexpr int weapons = 4;
  const auto weaponFile = rpgm::files::dataFile(folder, rpgm::files::WEAPONS);
  std::ofstream(weaponFile) << R"([null,{"id":1,"name":"Sword"}])";
  const auto armorBefore = read(file);
  rpgm::DatabaseSave conflict;
  if (!pages.set("/1/name", "Shield") || !pages.select(weapons) || !pages.set("/1/name", "Bow") || !pages.stage(conflict)) {
    return false;
  }

  std::ofstream(weaponFile) << R"([null,{"id":1,"name":"External"}])";
  return !conflict.commit() && read(file) == armorBefore && read(weaponFile).at(1).at("name") == "External" && pages.currentModified() && pages.select(armors) && pages.currentModified() &&
         pages.document().at(1).at("name") == "Shield";
}

bool checkMappingGroups() {
  using Mapping = rpgm::LcfMapping;
  using Result = Mapping::Result;
  const auto blank = Mapping::blank();
  if (!Mapping::valid(blank) || !blank.at("variable_mapping").is_array() || !blank.at("characterName_mapping").is_object()) {
    return false;
  }

  const Json original{{"variable_mapping", Json::array({{0, 0}, {9, 2}})}, {"image_mapping", {{"folder/~hero", "Hero"}, {"villain", "Enemy"}}}, {"plugin", true}};
  if (!Mapping::valid(original)) {
    return false;
  }

  for (const auto& invalid : {Json::array({{1, 3}, {1, 4}}), Json::array({{1, -1}}), Json::array({{1, std::numeric_limits<Json::number_unsigned_t>::max()}}), Json::array({{1, 2, 3}})}) {
    if (Mapping::valid(Json{{"actor_mapping", invalid}})) {
      return false;
    }
  }

  const Mapping::Entry hero{.sourceName = "folder/~hero", .targetName = "Hero"};
  const Mapping::Entry duplicate{.sourceName = "villain", .targetName = "Other"};
  Json updated;
  if (Mapping::edit(original, "plugin", nullptr, &hero, updated) != Result::Invalid || !updated.is_null()) {
    return false;
  }

  if (Mapping::edit(original, Mapping::IMAGES.key, &hero, &duplicate, updated) != Result::InvalidName || !updated.is_null()) {
    return false;
  }

  const Mapping::Entry stale{.sourceId = 9, .targetId = 4, .sourceName = {}, .targetName = {}};
  if (Mapping::edit(original, Mapping::VARIABLES.key, &stale, nullptr, updated) != Result::Stale || !updated.is_null()) {
    return false;
  }

  return Mapping::edit(original, Mapping::IMAGES.key, &hero, nullptr, updated) == Result::Applied && updated == Json{{"villain", "Enemy"}} && original.at("image_mapping").contains("folder/~hero");
}

bool checkImport(editor::DatabasePages& pages, const fs::path& path) {
  const auto original = read(path);
  if (!pages.selectMapping(17) || !pages.set("/switch_mapping", Json::array({{6, 12}})) || !pages.select(1)) {
    return false;
  }

  const auto file = pages.file();
  const auto* mappings = pages.lcfMappings();
  const auto* events = pages.commonEvents();
  if (mappings == nullptr || events == nullptr || mappings->at("switch_mapping") != Json::array({{6, 12}}) || pages.file() != file || pages.category() != 1 || pages.canUndo()) {
    return false;
  }

  const auto existing = events->at(1);
  auto imported = existing;
  imported.at("name") = "Imported";
  if (pages.replaceCommonEvent(0, existing, imported) || pages.replaceCommonEvent(1, imported, existing) || pages.replaceCommonEvent(1, existing, Json::object()) ||
      !pages.replaceCommonEvent(1, existing, imported) || pages.replaceCommonEvent(1, existing, imported) || pages.file() != file || pages.canUndo() || events->at(1) != imported) {
    return false;
  }

  return read(path) == original && pages.select(11) && pages.undo() && events->at(1) == existing && pages.undo(true) && events->at(1) == imported;
}

} // namespace

int main(int argc, char** argv) {
  editor::DatabasePages pages;
  if (argc > 1) {
    pages.setDirectory(argv[1]);
    for (int category : {1, 2, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14}) {
      if (!pages.select(category)) {
        return 100 + category;
      }

      if (pages.document().is_array() && pages.document().size() > 1 && pages.document()[1].contains("name")) {
        if (!pages.set("/1/name", "Test") || !pages.currentModified() || !pages.undo() || pages.isModified()) {
          return 120 + category;
        }
      }
    }

    return 0;
  }

  if (pages.select(1) || !pages.document().is_null() || pages.category() != -1 || pages.canUndo()) {
    return 1;
  }

  std::error_code ec;
  const auto tmp = fs::temp_directory_path(ec);
  if (ec) {
    return 2;
  }

  const auto root = tmp / ("ore-pages-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (!fs::create_directory(root, ec)) {
    return 3;
  }

  Fixture fixture{root};
  if (!checkDocumentation(root)) {
    return 214;
  }

  if (!checkExtensionSaves(root) || !checkLocaleFile(root) || !checkConstantEdits() || !checkExtensionIntegers(root)) {
    return 211;
  }

  const auto records = root / "records";
  if (!fs::create_directory(records, ec) || !checkMaximum(records)) {
    return 205;
  }

  if (!checkCommandNames(root / "command-names") || !checkSpecialNames(root / "special-names")) {
    return 215;
  }

  if (!checkTemplateIds(root / "template-ids")) {
    return 221;
  }

  if (!checkTemplateWatch(root / "template-watch")) {
    return 237;
  }

  if (!checkEventTemplates(root / "event-templates")) {
    return 220;
  }

  if (!checkStagedPages(records) || !checkExtensionReload(root / "reload") || !checkSystemNames(root / "names") || !checkLiveSystemNames(root / "live-names")) {
    return 206;
  }

  const auto data = root / "data";
  if (!fs::create_directory(data, ec)) {
    return 4;
  }

  pages.setDirectory(data);
  if (pages.lcfMappings() == nullptr || !pages.lcfMappings()->empty()) {
    return 31;
  }

  if (pages.extensionsEnabled() || pages.select(15) || pages.select(16) || pages.select(17) || pages.select(18) || pages.select(19) || !fs::create_directory(root / "oreconfig", ec)) {
    return 41;
  }

  if (!pages.extensionsEnabled() || pages.select(1) || pages.select(0) || pages.select(3) || pages.select(10) || pages.select(20)) {
    return 5;
  }

  const auto system = data / "System.json";
  const auto classes = data / "Classes.json";
  const auto events = data / "CommonEvents.json";
  std::ofstream(system) << R"({"gameTitle":"Test","terms":{"messages":{"new":"Old"}},"variables":["","a"],"switches":["","on"],"elements":["","Fire"],"private":{"x/y~z":1}})";
  std::ofstream(classes) << R"([null,{"id":1,"name":"Hero","mix":[true,3.5,null],"custom":17},null])";
  std::ofstream(events) << R"([null,{"id":1,"name":"Test","list":[{"code":0,"indent":0,"parameters":[]}]}])";
  editor::DatabasePages::Names switches, variables;
  if (!pages.select(1) || !pages.readNames(false, switches) || switches[1] != "on" || !pages.readNames(true, variables) || variables[1] != "a" || pages.file() != classes) {
    return 201;
  }

  const auto watch = pages.watchField(Json::json_pointer("/1/mix/2"));
  for (const auto* pointer : {"/", "/01/name", "/1/mix/", "/1/mix/01", "/1/mix/99999999999999999999999", "/1/mix/4", "/1/name/0", "/1/missing/key"}) {
    if (pages.watchField(Json::json_pointer(pointer)).valid() || pages.set(pointer, true) || pages.canUndo() || pages.isModified() || !watch.valid()) {
      return 215;
    }
  }

  if (pages.watchField(Json::json_pointer("/1/mix/-")).valid() || !pages.set("/1/mix/-", true) || watch.valid() || !pages.undo() || pages.isModified()) {
    return 208;
  }

  if (!pages.set("/1/x~1y~0z", Json{{"", 1}, {"99999999999999999999999", 2}}) || !pages.watchField(Json::json_pointer("/1/x~1y~0z/")).valid() ||
      !pages.watchField(Json::json_pointer("/1/x~1y~0z/99999999999999999999999")).valid() || !pages.undo() || pages.isModified()) {
    return 209;
  }

  std::ofstream(root / "oreconfig/config.json") << R"({"objectLimits":{"switches":2,"variables":1}})";
  const editor::DatabasePages::Names changed{{1, "Gate"}, {2, "Bridge"}};
  if (pages.setNames(true, variables, changed) || pages.setNames(false, switches, {{1, "Gate"}, {2, "Bridge"}, {3, "Door"}}) || pages.isModified()) {
    return 205;
  }

  if (!pages.setNames(false, switches, changed) || pages.file() != classes || pages.canUndo() || !pages.isModified() || read(system)["switches"].size() != 2) {
    return 202;
  }

  if (pages.setNames(false, switches, changed) || pages.setNames(false, changed, {{1, "first"}, {3, "gap"}}) || !pages.readNames(false, switches) || switches != changed) {
    return 203;
  }

  if (!pages.select(12) || pages.document()["switches"] != Json::array({"", "Gate", "Bridge"}) || !pages.undo() || pages.isModified() || !pages.undo(true) || !pages.undo()) {
    return 204;
  }

  const auto originalSystem = pages.document();
  if (pages.set("/gameTitle", false) || pages.set("/elements/1", 7) || pages.set("/terms", Json::array()) || pages.document() != originalSystem || pages.isModified() || pages.canUndo() ||
      !pages.canRedo()) {
    return 210;
  }

  if (!pages.select(12) || !pages.set("/private/x~1y~0z", 8) || !pages.select(13) || !pages.set("/elements/1", "Water") || !pages.select(14) || !pages.set("/terms/messages/new", "New")) {
    return 6;
  }

  const auto* catalogue = pages.editedCatalogue("elements");
  if (catalogue == nullptr || catalogue->at("elements").at(1) != "Water" || read(system).at("elements").at(1) != "Fire") {
    return 80;
  }

  if (!pages.select(17) || !pages.set("/variables/1", "Coins") || !pages.select(12) || pages.document()["elements"][1] != "Water" || !pages.undo() || pages.document()["variables"][1] != "a") {
    return 7;
  }

  if (!pages.selectMapping(11) || pages.file() != events || pages.currentModified() || !pages.isModified() || !pages.set("/1/name", "Event") || !pages.select(11) || !pages.undo() ||
      !pages.undo(true)) {
    return 8;
  }

  if (!pages.select(1) || pages.set("/1/id", 2) || pages.set("/1/name", 7) || pages.set("/1/mix/01", 0) || pages.set("/1/x~", 0) || pages.set("/1/mix/9999999999999999999999", 0) ||
      pages.set("foo", 0) || pages.set("/1/custom", std::numeric_limits<double>::infinity())) {
    return 9;
  }

  if (!pages.set("/1/name", "Hero") || pages.canUndo() || !pages.set("/1/mix/-", "new") || !pages.set("/1/add", false) || !pages.set("/2", Json{{"id", 2}, {"name", "Mage"}})) {
    return 10;
  }

  auto more = pages.document();
  more.push_back(nullptr);
  if (!pages.set("", more) || !pages.undo() || pages.document().size() != 3 || !pages.currentModified() || !pages.undo(true) || !pages.save() || pages.isModified()) {
    return 11;
  }

  if (read(classes) != more || read(system)["private"]["x/y~z"] != 8 || read(events)[1]["name"] != "Event") {
    return 12;
  }

  if (!pages.undo() || !pages.isModified() || !pages.undo(true) || pages.isModified()) {
    return 13;
  }

  if (!pages.set("/1/mix", Json::array({false})) || !pages.select(12) || !pages.set("/gameTitle", "Changed")) {
    return 14;
  }

  // The editor must reject the same truncated or contaminated input as the model.
  {
    std::ofstream damaged(system, std::ios::binary);
    damaged << pages.document().dump() << '\0' << "unexpected trailing data";
  }

  if (pages.reload() || !pages.currentModified() || pages.document().at("gameTitle") != "Changed") {
    return 207;
  }

  std::ofstream(system) << "conflict";
  if (pages.save() || pages.error().empty() || !pages.currentModified() || read(classes) != more || pages.reload() || pages.document()["gameTitle"] != "Changed") {
    return 15;
  }

  pages.discard();
  if (pages.isModified() || pages.canUndo() || pages.document()["gameTitle"] != "Test" || !pages.select(1) || pages.document() != more) {
    return 16;
  }

  // Optional ORE files are only materialized by an explicit save.
  for (int page : {15, 16, 18, 19}) {
    if (!pages.select(page) || pages.currentModified() || fs::exists(pages.file(), ec)) {
      return 17;
    }
  }

  if (!pages.save() || fs::exists(root / "locales", ec)) {
    return 18;
  }

  if (!pages.select(15) || pages.set("/actors/-", Json::array({1, 2})) || !pages.set("/actors/-", Json::array({1, "ACTOR_HERO"}))) {
    return 19;
  }

  const auto overflow = std::numeric_limits<Json::number_unsigned_t>::max();
  if (pages.set("/actors/0/0", overflow) || pages.document().at("actors").at(0).at(0) != 1) {
    return 212;
  }

  if (!pages.select(16) || !pages.set("/templates/-", Json{{"id", 1}, {"name", "Tint"}, {"type", 1}, {"commands", ""}, {"parameters", {1, 2}}}) || pages.set("/templates/0/type", 4)) {
    return 20;
  }

  const auto originalTemplates = pages.document();
  if (pages.set("/templates/0/id", overflow) || pages.set("/templates/0/parameters/0", 4294967296ULL) || pages.document() != originalTemplates) {
    return 213;
  }

  if (!pages.select(18) || pages.set("/docs/0/names/-", "Intro") || !pages.set("/docs/0", Json{{"names", {"Intro"}}, {"texts", {"Read this"}}})) {
    return 21;
  }

  if (pages.selectLocale("../scripts", 1) || pages.selectLocale("en", 0) || !pages.selectLocale("ja", 2) || !pages.set("/a~1b", "地図") || !pages.select(19) || !pages.set("/a~1b", "Map") ||
      !pages.save()) {
    return 22;
  }

  if (read(root / "locales" / "ja" / "Map0002.json")["a/b"] != "地図" || read(root / "locales" / "en" / "Map0001.json")["a/b"] != "Map" ||
      read(data / "Constants.json")["actors"][0][1] != "ACTOR_HERO" || read(root / "oreconfig" / "Documentation.json")["docs"][0]["texts"][0] != "Read this") {
    return 23;
  }

  pages.setDirectory(data);
  if (!pages.select(16) || pages.document()["templates"][0]["name"] != "Tint" || pages.canUndo()) {
    return 24;
  }

  for (int index = 0; index < 160; ++index) {
    if (!pages.set("/templates/0/id", index + 2)) {
      return 25;
    }
  }

  for (int index = 0; index < 128; ++index) {
    if (!pages.undo()) {
      return 26;
    }
  }

  if (pages.canUndo() || !pages.isModified()) {
    return 27;
  }

  pages.discard();
  if (pages.document()["templates"][0]["id"] != 1) {
    return 28;
  }

  if (!checkMappingGroups() || !checkImport(pages, events)) {
    return 32;
  }

  fs::create_directory_symlink(data, root / "locales" / "alias", ec);
  if (!ec && pages.selectLocale("alias", 1)) {
    return 29;
  }

  return 0;
}
