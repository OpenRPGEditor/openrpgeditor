#include "Editor/Database/ProjectTexts.hpp"
#include "Database/Database.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>

int main(int argc, char** argv) {
  using enum glacier::render::InputEventType;
  namespace fs = std::filesystem;

  struct Fixture {
    fs::path directory;

    ~Fixture() {
      if (!directory.empty()) {
        std::error_code ec;
        fs::remove_all(directory, ec);
      }
    }
  } fixture;

  fs::path root;
  if (argc > 1) {
    root = argv[1];
  } else {
    std::error_code ec;
    root = fs::temp_directory_path(ec) / std::format("ore-texts-{}", std::chrono::steady_clock::now().time_since_epoch().count());
    if (ec || !fs::create_directory(root, ec)) {
      return 20;
    }

    fixture.directory = root;
    for (auto child : {"data", "oreconfig", "locales/en", "locales/ja"}) {
      if (!fs::create_directories(root / child, ec)) {
        return 21;
      }
    }

    auto infos = editor::DatabasePages::Json::array({nullptr, {{"name", "Inn"}}, {{"name", "Dock"}}});
    while (infos.size() < 10000) {
      infos.push_back(nullptr);
    }

    infos.push_back({{"name", "Summit"}});
    std::ofstream(root / "data/MapInfos.json") << infos;
    for (const auto* name : {"Map10001.json", "Map00001.json", "Map2147483648.json", "Map10002x.json", "Map123.json", "Map0000.json"}) {
      std::ofstream(root / "locales/ja" / name) << R"({"first":"山"})";
    }

    std::ofstream(root / "oreconfig/Documentation.json") << R"({"docs":[{"names":["Notes"],"texts":["~Inn"],"plugin":true},{"names":["Extra"],"texts":["Keep"],"owner":"plugin"}]})";
    std::ofstream(root / "locales/en/Map0001.json") << R"({"first":"First","second":"Second","third":"Third"})";
    std::ofstream(root / "locales/ja/Map0001.json") << R"({"third":"三","first":"一","last":"四"})";
  }

  glacier::Application app("Project texts test");
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null, .initialWidth = 1280, .initialHeight = 840});
  auto theme = glacier::Theme::glacier();
  editor::DatabasePages pages;
  pages.setDirectory(root / "data");
  editor::ProjectTexts panel(pages);
  const glacier::Rect area{0, 0, 680, 480};
  panel.setGeometry(area);
  auto draw = [&] {
    renderer.beginFrame(theme);
    panel.render(renderer, theme);
    renderer.endFrame(false);
  };

  auto item = [&](std::string_view id) {
    return dynamic_cast<glacier::Widget*>(panel.findChild(id));
  };

  auto click = [&](std::string_view id) {
    auto* widget = item(id);
    if (!widget || !widget->isVisible() || !widget->isEnabled()) {
      return false;
    }

    const auto b = widget->geometry();
    if (b.width < 1 || b.height < 1 || b.bottom() > area.bottom() + 1 || b.right() > area.right() + 1) {
      return false;
    }

    auto center = glacier::util::rectCenter(b);
    for (auto type : {MouseDown, MouseUp}) {
      panel.handle({.type = type, .x = center.x, .y = center.y, .button = 1}, area);
    }

    return true;
  };

  if (!pages.select(18)) {
    return 2;
  }

  panel.refresh();
  draw();
  const auto doc = pages.document();
  if (!click("addTopic")) {
    return 3;
  }

  draw();
  if (!click("source") || !panel.handle({.type = TextInput, .text = "## Heading\nText\n/##"}, area)) {
    return 4;
  }

  auto* headings = dynamic_cast<glacier::ListWidget*>(item("headings"));
  if (!headings || headings->count() != 1 || !click("applyTopic")) {
    return 5;
  }

  draw();
  if (!click("topicUp") || !click("topicDown") || !click("removeTopic") || pages.document() != doc) {
    return 6;
  }

  if (argc == 1) {
    auto* source = dynamic_cast<glacier::ScriptEditor*>(item("source"));
    auto* name = dynamic_cast<glacier::LineEdit*>(item("topicName"));
    if (source == nullptr || name == nullptr || !click("editTopic") || !pages.set("/docs/0/texts/0", "Revised")) {
      return 31;
    }

    source->setText("Obsolete");
    if (pages.document().at("docs").front().at("texts").front() != "Revised" || source->text() != "Revised" || !pages.undo() || pages.document() != doc) {
      return 32;
    }

    panel.refresh();
    if (!click("editTopic") || !pages.reload()) {
      return 33;
    }

    name->setText("Expired");
    if (pages.document() != doc || name->text() != "Notes" || pages.canUndo()) {
      return 34;
    }

    panel.refresh();
    if (!click("addTopic")) {
      return 35;
    }

    name->setText("Second");
    source->setText("Body");
    if (!click("applyTopic")) {
      return 36;
    }

    auto reordered = pages.document().at("docs");
    auto& section = reordered.front();
    section.at("names").front().swap(section.at("names").back());
    section.at("texts").front().swap(section.at("texts").back());
    if (!pages.set("/docs", reordered) || !click("removeTopic") || pages.document().at("docs") != reordered || !pages.undo()) {
      return 37;
    }

    panel.filter("Second", true);
    if (name->text() != "Second" || source->text() != "Body" || !click("topicUp") || !click("removeTopic") || pages.document() != doc) {
      return 38;
    }

    panel.filter("", false);
    if (!pages.undo() || pages.document().at("docs") != reordered || !pages.save() || !pages.reload() || pages.document().at("docs") != reordered || pages.currentModified()) {
      return 39;
    }

    panel.refresh();
    if (name->text() != "Second" || source->text() != "Body" || !click("removeTopic") || pages.document() != doc || !pages.save() || !pages.reload() || pages.document() != doc) {
      return 40;
    }
  }

  if (!pages.select(19)) {
    return 7;
  }

  panel.refresh();
  draw();
  auto* table = dynamic_cast<glacier::TableView*>(item("strings"));
  auto* maps = dynamic_cast<glacier::ComboBox*>(item("maps"));
  auto* left = dynamic_cast<glacier::TextEdit*>(item("left"));
  const auto* right = dynamic_cast<glacier::TextEdit*>(item("right"));
  if (!table || !left || !right || !maps || maps->items().size() < 2 || !table->rowCount()) {
    return 8;
  }

  if (argc == 1 && (table->rowCount() != 4 || left->text() != "First" || right->text() != "一")) {
    return 22;
  }

  if (argc == 1) {
    {
      Database database(root.string(), "", "");
      panel.refresh();
      if (maps->items().size() != 2 || maps->currentText().contains("Inn")) {
        return 62;
      }

      auto& entries = database.mapInfos.emplace().mapInfos();
      entries.resize(4);
      auto& inn = entries.at(1).emplace();
      inn.setId(1);
      inn.setName("Renamed Inn");
      auto& port = entries.at(3).emplace();
      port.setId(3);
      port.setName("New Port");
      panel.refresh();
      if (maps->items().size() != 3 || !maps->currentText().contains("Renamed Inn") || !maps->items().at(1).contains("New Port")) {
        return 59;
      }

      maps->setCurrentIndex(1);
      auto& dock = entries.at(2).emplace();
      dock.setId(2);
      dock.setName("Restored Dock");
      port.setName("Updated Port");
      panel.refresh();
      if (maps->currentIndex() != 2 || !maps->currentText().contains("Updated Port") || pages.file().filename() != "Map0003.json") {
        return 60;
      }

      maps->setCurrentIndex(0);
    }

    panel.refresh();
    if (!maps->currentText().contains("Inn") || maps->currentText().contains("Renamed") || maps->items().size() != 4) {
      return 61;
    }

    if (!click("previous") || table->selectedRow() != 3 || right->text() != "四" || !click("next") || table->selectedRow() != 1 || left->text() != "Second") {
      return 53;
    }

    if (!click("right") || !panel.handle({.type = TextInput, .text = "二"}, area) || !click("next") || table->selectedRow() != 3 || !click("previous") || table->selectedRow() != 3) {
      return 54;
    }

    if (!click("right") || !pages.undo()) {
      return 55;
    }

    panel.refresh();
    if (!click("missing") || table->rowCount() != 2 || !click("previous") || left->text() != "Second" || !click("missing") || table->rowCount() != 4) {
      return 58;
    }

    panel.filter("SECOND", false);
    auto* search = dynamic_cast<glacier::LineEdit*>(item("search"));
    if (search == nullptr || table->rowCount() != 1 || left->text() != "Second" || !right->text().empty()) {
      return 56;
    }

    search->setText("THIRD");
    if (table->rowCount() != 0 || left->isEnabled() || !click("next") || table->selectedRow() != -1) {
      return 57;
    }

    search->setText({});
    panel.filter("first", true);
    panel.filter("", true);
    if (!click("left") || !panel.handle({.type = KeyTab}, area) || !right->isFocused() || left->text() != "First" || pages.file().parent_path().filename() != "ja") {
      return 41;
    }

    if (!click("insert") || !right->text().contains("\\S[1]") || pages.document().at("first") != right->text() || !pages.undo()) {
      return 42;
    }

    panel.refresh();
    if (!click("right") || !panel.handle({.type = KeyTab, .shift = true}, area) || !left->isFocused() || pages.file().parent_path().filename() != "en") {
      return 43;
    }

    if (!panel.handle({.type = KeySelectAll}, area) || !panel.handle({.type = TextInput, .text = "Second"}, area) || pages.document().at("first") != "Second") {
      return 44;
    }

    panel.filter("second", true);
    if (!click("left") || !panel.handle({.type = KeyUndo}, area) || pages.document().at("second") != "Second" || !pages.undo() || pages.document().at("first") != "First") {
      return 45;
    }

    panel.filter("first", true);
    panel.filter("", true);
    panel.refresh();
    auto* const primary = dynamic_cast<glacier::ComboBox*>(item("primary"));
    if (primary == nullptr || !click("left") || !panel.handle({.type = KeySelectAll}, area) || !panel.handle({.type = TextInput, .text = "一"}, area) || !left->canUndo()) {
      return 46;
    }

    panel.refresh();
    if (!left->canUndo()) {
      return 47;
    }

    primary->setCurrentIndex(1);
    if (pages.file().parent_path().filename() != "ja" || left->text() != "一" || left->canUndo()) {
      return 48;
    }

    primary->setCurrentIndex(0);
    if (!pages.undo() || pages.document().at("first") != "First") {
      return 49;
    }

    panel.refresh();
    if (!click("right") || !panel.handle({.type = KeySelectAll}, area) || !panel.handle({.type = TextInput, .text = "山"}, area) || !right->canUndo()) {
      return 50;
    }

    maps->setCurrentIndex(3);
    if (right->text() != "山" || right->canUndo()) {
      return 51;
    }

    maps->setCurrentIndex(0);
    if (!pages.undo() || pages.document().at("first") != "一") {
      return 52;
    }

    panel.refresh();
    if (maps->items().size() != 4 || !maps->items().at(2).contains("Summit")) {
      return 23;
    }

    maps->setCurrentIndex(3);
    if (pages.file().filename() != "Map10001.json" || right->text() != "山") {
      return 24;
    }

    if (!click("right") || !panel.handle({.type = TextInput, .text = "川"}, area) || !pages.undo() || pages.document().at("first") != "山") {
      return 25;
    }

    maps->setCurrentIndex(0);
    if (!click("left") || !pages.set("/first", "Elsewhere")) {
      return 26;
    }

    left->setText("Stale");
    if (pages.document().at("first") != "Elsewhere" || left->text() != "Elsewhere" || !pages.undo()) {
      return 27;
    }

    panel.refresh();
    if (!pages.reload()) {
      return 28;
    }

    left->setText("Expired");
    if (pages.document().at("first") != "First" || left->text() != "First") {
      return 29;
    }

    panel.filter("first", true);
    if (!click("newKey") || !panel.handle({.type = TextInput, .text = "hidden"}, area) || !click("addKey") || !pages.document().contains("hidden") || left->isEnabled() || right->isEnabled() ||
        item("removeKey")->isEnabled() || !pages.undo()) {
      return 30;
    }

    panel.filter("", true);
    panel.refresh();
  }

  const auto english = pages.document();
  const auto* jp = pages.localeDocument("ja", 1);
  if (!jp || pages.document() != english) {
    return 9;
  }

  const auto japanese = *jp;
  if (!click("right") || !panel.handle({.type = TextInput, .text = "日本語"}, area) || pages.document() == japanese || pages.file().parent_path().filename() != "ja") {
    return 10;
  }

  const auto translated = pages.document();
  maps->setCurrentIndex(1);
  maps->setCurrentIndex(0);
  draw();
  if (pages.document() != translated || !pages.undo() || pages.document() != japanese) {
    return 11;
  }

  panel.refresh();
  if (!click("left") || !click("insert") || pages.document() == english || !pages.undo() || pages.document() != english) {
    return 12;
  }

  if (!click("newKey") || !panel.handle({.type = TextInput, .text = "scene/a~b"}, area) || !click("addKey")) {
    return 13;
  }

  draw();
  if (!pages.document().contains("scene/a~b") || !click("left") || !panel.handle({.type = TextInput, .text = "New"}, area) || pages.document()["scene/a~b"] != "New") {
    return 14;
  }

  if (!click("missing") || !click("next") || !click("previous")) {
    return 15;
  }

  panel.filter("scene/a~b", true);
  if (table->rowCount() != 1 || !click("removeKey") || pages.document() != english) {
    return 16;
  }

  return pages.isModified() ? 17 : 0;
}
