#include "Editor/Debug/GameDebug.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonTransaction.hpp"
#include "Editor/Debug/DebugValue.hpp"
#include <memory>

#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

namespace {
struct Project {
  std::filesystem::path root;

  ~Project() {
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
  }
};
} // namespace

int main(int argc, char** argv) {
  const auto values = editor::debug::Json::array({nullptr, nullptr, {{"__type", "undefined"}}, "2", true, 42});
  if (editor::debug::variable(values, 1) != 0 || editor::debug::variable(values, 2) != 0 || editor::debug::variable(values, 3).is_number() || editor::debug::variable(values, 4).is_number() ||
      editor::debug::variable(values, 5) != 42 || editor::debug::variable(values, 6) != 0) {
    return 16;
  }

  if (!editor::debug::number("true").is_null() || !editor::debug::number("1e9999").is_null() || !editor::debug::number("3.0").is_number_integer() || editor::debug::number("2.5") != 2.5) {
    return 17;
  }

  using std::chrono_literals::operator""ms;
  using enum glacier::render::InputEventType;
  std::error_code ec;
  auto path = std::filesystem::temp_directory_path(ec) / ("ore-debug-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (ec || !std::filesystem::create_directory(path, ec)) {
    return 1;
  }

  Project project{path};
  const auto data = path / "data";
  if (!std::filesystem::create_directory(data, ec)) {
    return 2;
  }

  std::ofstream(path / "package.json") << R"({"chromium-args":"--remote-debugging-port=9438 --other"})";
  std::ofstream(rpgm::files::dataFile(data, rpgm::files::SYSTEM)) << R"({"gameTitle":"Debug Test","switches":["","Gate","Lamp",""],"variables":["","Score"]})";
  std::ofstream(rpgm::files::dataFile(data, rpgm::files::MAP_INFOS)) << R"([null,{"id":1,"name":"Forest","parentId":0}])";
  editor::GameDebugPanel panel;
  panel.setGeometry({0, 0, 900, 600});
  panel.setProject(data);
  auto* tabs = dynamic_cast<glacier::TabWidget*>(panel.findChild("debugTabs"));
  auto* grid = dynamic_cast<glacier::TableView*>(panel.findChild("data"));
  auto* properties = dynamic_cast<glacier::TreeView*>(panel.findChild("properties"));
  auto* port = dynamic_cast<glacier::LineEdit*>(panel.findChild("debugPort"));
  auto* apply = dynamic_cast<glacier::PushButton*>(panel.findChild("apply"));
  auto* value = dynamic_cast<glacier::LineEdit*>(panel.findChild("value"));
  auto* filter = dynamic_cast<glacier::LineEdit*>(panel.findChild("filter"));
  if (!tabs || !grid || !properties || !port || !apply || !value || !filter || port->text() != "9438" || grid->cellText(0, 1) != "Debug Test") {
    return 3;
  }

  auto click = [&](glacier::Rect area) {
    const auto p = glacier::util::rectCenter(area);
    for (auto kind : {MouseDown, MouseUp}) {
      panel.handleEvent({.type = kind, .x = p.x, .y = p.y, .button = 1});
    }
  };

  click(tabs->tabRect(1));
  if (properties->rowCount() != 3 || !properties->cellText(2, 1).empty() || properties->cellText(1, 1) != "Lamp" || apply->isEnabled()) {
    return 4;
  }

  click(filter->geometry());
  panel.handleEvent({.type = TextInput, .text = "lAmP"});
  if (properties->rowCount() != 1 || properties->cellText(0, 0) != "0002") {
    return 5;
  }

  click(tabs->tabRect(3));
  if (grid->cellText(0, 1) != "Forest" || !filter->text().empty()) {
    return 6;
  }

  port->setText("65536");
  panel.attach();
  if (panel.isLive()) {
    return 7;
  }

  const auto other = path / "second" / "data";
  if (!std::filesystem::create_directories(other, ec)) {
    return 101;
  }

  const auto systemFile = rpgm::files::dataFile(other, rpgm::files::SYSTEM);
  const auto mapsFile = rpgm::files::dataFile(other, rpgm::files::MAP_INFOS);
  std::ofstream(systemFile) << R"({"gameTitle":"Second Game","switches":["","Bridge"],"variables":["","Coins"]})";
  std::ofstream(mapsFile) << R"([null,{"id":1,"name":"Harbor","parentId":0}])";
  panel.setProject(other);
  tabs->setCurrentIndex(0);
  if (grid->cellText(0, 1) != "Second Game") {
    return 102;
  }

  tabs->setCurrentIndex(1);
  if (properties->rowCount() != 1 || properties->cellText(0, 1) != "Bridge") {
    return 103;
  }

  tabs->setCurrentIndex(2);
  if (properties->rowCount() != 1 || properties->cellText(0, 1) != "Coins") {
    return 104;
  }

  {
    Database database(other.string(), "", "", false, Database::Purpose::CommandFormatting);
    database.documents = std::make_shared<rpgm::DatabaseDocuments>(other);
    const std::weak_ptr<const rpgm::JsonTransaction> snapshot = database.documents->open(systemFile);
    if (snapshot.expired()) {
      return 109;
    }

    std::ofstream(systemFile) << R"({"gameTitle":"Revised","switches":["","Lift"]})";
    panel.setProject(other);
    database.documents->publish(systemFile, rpgm::DatabaseDocuments::read(systemFile));
    tabs->setCurrentIndex(1);
    if (snapshot.expired() || properties->cellText(0, 1) != "Bridge") {
      return 110;
    }

    panel.setProject(other);
    tabs->setCurrentIndex(1);
    if (!snapshot.expired() || properties->cellText(0, 1) != "Lift") {
      return 111;
    }
  }

  if (!std::filesystem::remove(mapsFile, ec)) {
    return 105;
  }

  tabs->setCurrentIndex(3);
  if (grid->rowCount() != 1 || grid->cellText(0, 1) != "Harbor") {
    return 106;
  }

  panel.setProject(other);
  tabs->setCurrentIndex(3);
  if (grid->rowCount() != 0) {
    return 107;
  }

  panel.setProject(data);
  tabs->setCurrentIndex(3);
  if (grid->cellText(0, 1) != "Forest") {
    return 108;
  }

  std::ofstream(rpgm::files::dataFile(data, rpgm::files::SYSTEM)) << "invalid";
  panel.setProject(data);
  tabs->setCurrentIndex(1);
  if (properties->rowCount() != 0 || apply->isEnabled()) {
    return 8;
  }

  // Explicit opt-in for a disposable test play with switch 1 off and variable 1 equal to 7.
  if (argc == 3 && (std::string_view(argv[1]) == "--live" || std::string_view(argv[1]) == "--nested")) {
    std::uint16_t number{};
    std::string_view arg = argv[2];
    auto result = std::from_chars(arg.data(), arg.data() + arg.size(), number);
    if (result.ec != std::errc{} || !number || result.ptr != arg.data() + arg.size()) {
      return 9;
    }

    panel.attach(number);
    auto until = [&](auto check) {
      for (int i = 0; i < 500; ++i) {
        panel.poll();
        if (check()) {
          return true;
        }

        std::this_thread::sleep_for(10ms);
      }

      auto* status = dynamic_cast<glacier::Label*>(panel.findChild("status"));
      if (status) {
        std::cerr << status->text() << "\n";
      }

      return false;
    };

    if (!until([&] {
          return panel.isLive() && apply->isEnabled() && properties->cellText(0, 2) == "OFF";
        })) {
      return 10;
    }

    click(apply->geometry());
    if (!until([&] {
          return properties->cellText(0, 2) == "ON";
        })) {
      return 11;
    }

    click(tabs->tabRect(2));
    if (!until([&] {
          return properties->cellText(0, 2) == "7";
        })) {
      return 12;
    }

    click(value->geometry());
    panel.handleEvent({.type = KeyDelete});
    panel.handleEvent({.type = TextInput, .text = "42"});
    panel.handleEvent({.type = KeyEnter});
    if (!until([&] {
          return properties->cellText(0, 2) == "42";
        })) {
      return 13;
    }

    if (std::string_view(argv[1]) == "--nested") {
      if (properties->rowCount() != 5 || properties->cellText(2, 2) != "0" || !properties->cellText(4, 1).empty()) {
        return 18;
      }

      click(properties->rowRect(1));
      if (apply->isEnabled()) {
        return 19;
      }

      properties->setExpanded(1, true);
      if (properties->cellText(2, 1) != "a b") {
        return 20;
      }

      properties->setExpanded(2, true);
      click(properties->rowRect(3));
      if (!apply->isEnabled() || !value->isEnabled() || value->text() != "Ember") {
        return 21;
      }

      value->setText("Frost");
      click(apply->geometry());
      if (!until([&] {
            return properties->cellText(3, 2) == "\"Frost\"";
          })) {
        return 22;
      }

      click(properties->rowRect(4));
      if (!apply->isEnabled() || value->isEnabled()) {
        return 23;
      }

      click(apply->geometry());
      if (!until([&] {
            return properties->cellText(4, 2) == "false";
          })) {
        return 24;
      }

      click(properties->rowRect(5));
      if (!value->isEnabled()) {
        return 25;
      }

      value->setText("2.5");
      click(apply->geometry());
      if (!until([&] {
            return properties->cellText(5, 2) == "2.5";
          })) {
        return 26;
      }

      click(properties->rowRect(7));
      if (apply->isEnabled()) {
        return 27;
      }
    }

    click(tabs->tabRect(5));
    if (grid->rowCount() < 2) {
      return 14;
    }

    panel.detach();
    if (panel.isLive() || apply->isEnabled()) {
      return 15;
    }
  }

  return 0;
}
