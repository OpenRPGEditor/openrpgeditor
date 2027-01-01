#include "Editor/Database/ClassEditor.hpp"
#include "Database/SearchResult.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/EffectList.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "glacier/widgets/windows/Window.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <source_location>
#include <string>
#include <string_view>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location line = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Class editor test failed at %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}

void checkLearningHistory(const fs::path& data, Json records) {
  auto& list = records.at(1).at("learnings");
  list.push_back(Json{{"skillId", 2}, {"level", 10}, {"note", "later"}});
  records.push_back(Json{{"id", 2}, {"name", "Knight"}, {"learnings", Json::array()}});
  std::ofstream(data / "Classes.json") << records;
  editor::DatabasePageEditor host;
  host.pages().setDirectory(data);
  host.setGeometry({.width = 950, .height = 625});
  host.open(editor::categoryId(editor::DatabaseCategory::Class));
  const auto control = [&](std::string_view key) -> glacier::Widget* {
    for (const auto& panel : host.children()) {
      if (const auto* classes = dynamic_cast<editor::ClassEditor*>(panel.get()); classes != nullptr) {
        for (const auto& child : classes->children()) {
          const auto* layout = dynamic_cast<glacier::JsonLayout*>(child.get());
          if (layout != nullptr && layout->isVisible()) {
            return layout->widget(key);
          }
        }
      }
    }

    return nullptr;
  };

  auto* table = dynamic_cast<glacier::TableView*>(control("learnings"));
  require(table != nullptr && table->rowCount() == 2);
  auto* rows = dynamic_cast<glacier::TableView*>(host.findChild("records"));
  require(rows != nullptr);
  rows->setFocused(true);
  const auto source = SearchResult::learning(1, 0, 1);
  require(host.selectReference(1, 0, &source) && table->isFocused() && !rows->isFocused());
  require(host.handle({.type = glacier::render::InputEventType::KeyDown}, {}));
  require(host.selectedSlot() == 1 && table->selectedRow() == 1);
  require(host.handle({.type = glacier::render::InputEventType::KeyUp}, {}));
  require(host.selectedSlot() == 1 && table->selectedRow() == 0 && !host.pages().isModified());

  const auto stale = SearchResult::learning(1, 0, 2);
  require(!host.selectReference(1, 0, &stale));

  const auto click = [&](const char* id) {
    const auto* button = dynamic_cast<glacier::PushButton*>(control(id));
    require(button != nullptr && button->isEnabled());
    button->clicked.emit();
  };

  click("editSkill");
  auto* level = dynamic_cast<glacier::SpinBox*>(control("skillLevel"));
  require(level != nullptr);
  level->setValue(25);
  click("accept");
  require(table->selectedRow() == 1 && table->cellText(1, 1) == "Heal");
  host.undo(false);
  require(table->selectedRow() == 0 && table->cellText(0, 1) == "Heal" && host.pages().document() == records);
  host.undo(true);
  require(table->selectedRow() == 1 && table->cellText(1, 1) == "Heal");
  click("removeSkill");
  require(table->rowCount() == 1 && table->cellText(0, 1) == "Spark");
  host.undo(false);
  require(table->selectedRow() == 1 && table->cellText(1, 1) == "Heal");
  host.undo(true);
  require(table->selectedRow() == 0 && table->rowCount() == 1);
  host.undo(false);
  click("addSkill");
  level->setValue(1);
  click("accept");
  require(table->selectedRow() == 0 && table->rowCount() == 3);
  host.undo(false);
  require(table->selectedRow() == 1 && table->rowCount() == 2);
  host.undo(true);
  require(table->selectedRow() == 0 && table->rowCount() == 3);
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-classes-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  require(!ec && fs::create_directories(root / "data", ec));
  const auto data = root / "data";
  std::ofstream(data / "Skills.json") << R"([null,{"id":1,"name":"Heal"},{"id":2,"name":"Spark"}])";
  Json row = Json::array({41});
  for (int i = 1; i <= 99; ++i) {
    row.push_back(i + 50);
  }

  auto doc =
      Json::parse(R"([null,{"id":1,"name":"Mage","expParams":[71,20,30,30,900],"params":[],"learnings":[{"level":3,"skillId":1,"note":"earlier","future":42}],"traits":[],"note":"","extra":123}])",
                  nullptr, false);
  for (int n = 0; n < 8; ++n) {
    doc[1]["params"].push_back(row);
  }

  doc[1]["params"][1].erase(99);
  doc[1]["params"][2].push_back(222);
  checkLearningHistory(data, doc);
  const auto file = data / "Classes.json";
  std::ofstream(file) << doc;
  editor::DatabasePages pages;
  pages.setDirectory(data);
  require(pages.select(1));
  editor::ClassEditor view(pages);
  const glacier::Rect bounds{0, 0, 710, 625};
  view.setGeometry(bounds);
  view.setRecord("/1");
  const auto find = [&]<class T>(std::string_view id) {
    const auto* dialog = view.activeDialog();
    for (const auto& item : dialog != nullptr ? dialog->children() : view.children()) {
      auto* layout = dynamic_cast<glacier::JsonLayout*>(item.get());
      if (layout && layout->isVisible()) {
        if (auto* w = dynamic_cast<T*>(layout->widget(id))) {
          return w;
        }
      }
    }

    require(false);
    return static_cast<T*>(nullptr);
  };

  const auto click = [&](std::string_view id) {
    auto p = glacier::util::rectCenter(find.operator()<glacier::Widget>(id)->geometry());
    require(bounds.contains(p));
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      view.handle({.type = type, .x = p.x, .y = p.y, .button = 1}, bounds);
    }
  };

  const auto spin = [&](std::string_view id) {
    return find.operator()<glacier::SpinBox>(id);
  };

  for (const float width : {550.F, 710.F, 1080.F}) {
    view.setGeometry({.width = width, .height = bounds.height});
    const auto first = find.operator()<glacier::PushButton>("params/0")->geometry();
    for (int index = 1; index < 8; ++index) {
      const auto rect = find.operator()<glacier::PushButton>(std::format("params/{}", index))->geometry();
      require(rect.width == first.width && rect.height == first.height && rect.right() <= width);
    }
  }

  view.setGeometry(bounds);
  const auto typeNumber = [&](std::string_view field, int number) {
    click(field);
    require(view.handle({.type = KeySelectAll, .control = true}, bounds));
    require(view.handle({.type = TextInput, .text = std::to_string(number)}, bounds));
  };

  const auto enterNumber = [&](std::string_view field, int number) {
    typeNumber(field, number);
    require(view.handle({.type = KeyEnter}, bounds));
    require(spin(field)->value() == number);
  };

  click("params/0");
  const auto* dialog = view.activeDialog();
  require(dialog != nullptr && dialog->isMovable() && dialog->isResizable());
  enterNumber("value", 310);
  const auto frame = dialog->geometry();
  const float offset = glacier::Window::TITLE_BAR_HEIGHT / 2;
  for (const auto type : {MouseMove, MouseDown, MouseUp}) {
    view.handle({.type = type, .x = frame.right() - offset, .y = frame.y + offset, .button = 1}, bounds);
  }

  require(view.activeDialog() == nullptr && pages.document() == doc);
  click("expParams");
  require(view.activeDialog() != nullptr);
  enterNumber("extra", 26);
  typeNumber("basis", 45);
  require(view.handle({.type = KeyEscape}, bounds));
  require(view.activeDialog() != nullptr);
  require(spin("extra")->value() == 26 && spin("basis")->value() == 71);
  const auto* next = find.operator()<glacier::CheckBox>("next");
  const bool initial = next->isChecked();
  click("next");
  require(next->isChecked() != initial && pages.document() == doc);
  click("next");
  require(next->isChecked() == initial);
  require(view.handle({.type = KeyEscape}, bounds));
  require(pages.document() == doc);

  click("editSkill");
  typeNumber("skillLevel", 15);
  require(view.handle({.type = KeyEscape}, bounds));
  require(spin("skillLevel")->value() == 3);
  click("cancel");

  for (int index = 0; index < 8; ++index) {
    click(std::format("params/{}", index));
    enterNumber("level", 50);
    typeNumber("value", 777);
    require(view.handle({.type = KeyEscape}, bounds));
    require(spin("level")->value() == 50 && spin("value")->value() == 100);
    enterNumber("value", 321);
    click("accept");
    auto expected = doc;
    expected.at(1).at("params").at(index).at(50) = 321;
    require(pages.document() == expected);
    require(pages.undo() && pages.document() == doc);
    view.refresh();
  }

  click("params/0");
  for (int rank = 0; rank < 5; ++rank) {
    click(std::format("rank{}", rank));
    const int low = 600 - (rank * 100);
    const int high = 8000 - (rank * 1000);
    const int start = spin("start")->value();
    const int end = spin("end")->value();
    require(start >= low && start <= low + 100 && end >= high - 1 && end <= high + 1000);
  }

  click("cancel");
  require(pages.document() == doc);

  click("params/0");
  const auto graph = find.operator()<glacier::Widget>("graph")->geometry();
  for (const auto interruption : {MouseMove, MouseLeave, FocusLost}) {
    require(view.handle({.type = MouseDown, .x = graph.x + 1, .y = graph.bottom() - 3, .button = 1}, bounds));
    require(view.handle({.type = interruption, .x = graph.right() - 1, .y = graph.y + 1, .leftButtonHeld = false}, bounds));
    view.handle({.type = MouseMove, .x = graph.right() - 1, .y = graph.y + 1}, bounds);
    require(spin("level")->value() == 1 && spin("end")->value() == 149);
  }

  click("accept");
  const auto& curve = pages.document().at(1).at("params").front();
  for (size_t level = 2; level < curve.size(); ++level) {
    require(curve.at(level) == doc.at(1).at("params").front().at(level));
  }

  require(pages.undo() && pages.document() == doc);
  view.refresh();

  click("params/0");
  require(view.handle({.type = MouseDown, .x = graph.x + 1, .y = graph.bottom() - 3, .button = 1}, bounds));
  require(view.handle({.type = MouseMove, .x = graph.right() - 1, .y = graph.y + 1, .leftButtonHeld = true}, bounds));
  require(spin("level")->value() == 99 && spin("end")->value() > 9900);
  require(view.handle({.type = MouseUp, .button = 1}, bounds));
  click("cancel");
  require(pages.document() == doc);

  require(view.effects() && !pages.isModified());
  auto* const table = find.operator()<glacier::TableView>("learnings");
  const auto enabled = [&](std::string_view id) {
    return find.operator()<glacier::PushButton>(id)->isEnabled();
  };

  require(pages.set("/1/learnings/0/skillId", 2));
  click("removeSkill");
  require(table->cellText(0, 1) == "Spark");
  require(pages.document().at(1).at("learnings").size() == 1);
  require(pages.undo() && pages.document() == doc);
  click("editSkill");
  require(find.operator()<glacier::TableView>("learnings")->cellText(0, 1) == "Heal");

  table->setSelectedRow(-1);
  require(!enabled("editSkill") && !enabled("removeSkill") && enabled("addSkill"));
  table->setFocused(true);
  require(view.handle({.type = KeyEnter}, bounds));
  require(find.operator()<glacier::TableView>("learnings") == table);
  require(view.handle({.type = KeyDelete}, bounds));
  require(table->selectedRow() == -1 && pages.document() == doc);
  table->setSelectedRow(0);
  require(enabled("editSkill") && enabled("removeSkill"));
  require(pages.reload());
  require(view.handle({.type = KeyDelete}, bounds));
  require(pages.document() == doc && !pages.isModified());
  require(pages.set("/1/note", "New note"));
  table->setFocused(true);
  require(view.handle({.type = KeyDelete}, bounds));
  require(pages.document().at(1).at("learnings").empty());
  require(pages.document().at(1).at("note") == "New note");
  require(!enabled("editSkill") && !enabled("removeSkill"));
  require(pages.undo() && pages.undo() && pages.document() == doc);
  view.refresh();

  const auto rejectReloadedDraft = [&] {
    require(pages.reload());
    click("accept");
    require(!find.operator()<glacier::PushButton>("accept")->isEnabled());
    require(pages.document() == doc && !pages.isModified());
    click("cancel");
  };

  click("editSkill");
  spin("skillLevel")->setValue(9);
  rejectReloadedDraft();
  click("params/0");
  spin("value")->setValue(150);
  rejectReloadedDraft();
  click("expParams");
  spin("extra")->setValue(26);
  rejectReloadedDraft();

  require(pages.select(2));
  require(pages.set("/1/name", "Cure"));
  require(pages.select(1));
  view.setRecord("/1");
  require(find.operator()<glacier::TableView>("learnings")->cellText(0, 1) == "Cure");
  click("editSkill");
  require(find.operator()<glacier::TableView>("skills")->cellText(0, 1) == "Cure");
  click("cancel");
  require(pages.select(2) && pages.undo());
  require(pages.select(1));
  view.setRecord("/1");
  require(find.operator()<glacier::TableView>("learnings")->cellText(0, 1) == "Heal");

  require(pages.set("/1/learnings/0/level", 130));
  require(pages.set("/1/learnings/0/skillId", 701));
  view.refresh();
  click("editSkill");
  require(spin("skillLevel")->value() == 130);
  const auto* const catalog = find.operator()<glacier::TableView>("skills");
  require(catalog->cellText(catalog->selectedRow(), 0) == "0701");
  auto* const filter = find.operator()<glacier::LineEdit>("search");
  filter->setText("Heal");
  filter->setText("");
  require(catalog->cellText(catalog->selectedRow(), 0) == "0701");
  find.operator()<glacier::LineEdit>("skillNote")->setText("Imported");
  click("accept");
  const auto& imported = pages.document().at(1).at("learnings").front();
  require(imported.at("skillId") == 701 && imported.at("level") == 130);
  require(imported.at("note") == "Imported" && imported.at("future") == 42);
  require(pages.undo() && pages.undo() && pages.undo());
  view.refresh();

  click("editSkill");
  spin("skillLevel")->setValue(7);
  require(pages.set("/1/learnings/0/note", "Newer"));
  click("accept");
  require(!find.operator()<glacier::PushButton>("accept")->isEnabled());
  filter->setText("Heal");
  require(!find.operator()<glacier::PushButton>("accept")->isEnabled());
  click("cancel");
  require(pages.document().at(1).at("learnings").front().at("level") == 3);
  require(pages.undo());
  view.refresh();

  click("params/0");
  spin("value")->setValue(150);
  require(pages.set("/1/params/0/2", 180));
  click("accept");
  require(pages.document().at(1).at("params").front().at(1) == 150);
  require(pages.document().at(1).at("params").front().at(2) == 180);
  require(pages.undo() && pages.undo());
  view.refresh();

  click("params/0");
  spin("value")->setValue(151);
  require(pages.set("/1/params/0/1", 181));
  click("accept");
  require(!find.operator()<glacier::PushButton>("accept")->isEnabled());
  click("cancel");
  require(pages.document().at(1).at("params").front().at(1) == 181);
  require(pages.undo());
  view.refresh();

  click("expParams");
  spin("extra")->setValue(26);
  require(pages.set("/1/expParams/0", 80));
  click("accept");
  require(pages.document().at(1).at("expParams") == Json::array({80, 26, 30, 30, 900}));
  require(pages.undo() && pages.undo());
  view.refresh();

  click("params/0");
  require(spin("start")->value() == 51 && spin("end")->value() == 149);
  auto rect = find.operator()<glacier::Widget>("graph")->geometry();
  view.handle({.type = MouseDown, .x = rect.x + 1, .y = rect.bottom() - 3, .button = 1}, bounds);
  view.handle({.type = MouseMove, .x = rect.right() - 1, .y = rect.y + 1, .button = 1}, bounds);
  view.handle({.type = MouseUp, .x = rect.right() - 1, .y = rect.y + 1, .button = 1}, bounds);
  require(!pages.isModified());
  click("accept");
  const auto& values = pages.document()[1]["params"][0];
  require(values.size() == 100 && values[0] == 41 && values[99] > 9900 && values[50] > 4000);
  require(pages.undo() && pages.document() == doc);
  view.refresh();
  click("params/1");
  click("accept");
  require(pages.document() == doc);
  click("params/2");
  spin("start")->setValue(20);
  spin("end")->setValue(412);
  require(find.operator()<glacier::Label>("equation")->text().contains("412 − 20"));
  click("generate");
  click("accept");
  require(pages.document()[1]["params"][2][1] == 20 && pages.document()[1]["params"][2][99] == 412 && pages.document()[1]["params"][2][100] == 222);
  click("expParams");
  require(spin("basis")->value() == 71);
  click("accept");
  require(pages.document().at(1).at("expParams") == doc.at(1).at("expParams"));
  click("expParams");
  for (const auto* key : {"basis", "extra", "accelA", "accelB"}) {
    const auto* slider = find.operator()<glacier::Slider>(std::format("{}Slider", key));
    auto* field = spin(key);
    const int initial = field->value();
    require(slider->value() == static_cast<float>(initial));
    const auto track = slider->trackRect();
    require(track.width > 0 && track.right() <= field->geometry().x);
    const auto center = glacier::util::rectCenter(track);
    view.handle({.type = MouseDown, .x = center.x, .y = center.y, .button = 1}, bounds);
    view.handle({.type = MouseMove, .x = track.x, .y = center.y, .leftButtonHeld = true}, bounds);
    view.handle({.type = MouseUp, .x = track.x, .y = center.y, .button = 1}, bounds);
    require(field->value() == field->minimum());
    field->setValue(initial);
    require(slider->value() == static_cast<float>(initial));
  }

  spin("extra")->setValue(22);
  require(find.operator()<glacier::Label>("equation")->text().contains("22 × n"));
  click("next");
  require(find.operator()<glacier::Label>("symbols")->text().contains("EXP(L + 1)"));
  click("next");
  click("accept");
  require(pages.document().at(1).at("expParams") == Json::array({71, 22, 30, 30, 900}));
  require(pages.undo() && pages.document().at(1).at("expParams") == doc.at(1).at("expParams"));
  view.refresh();
  click("expParams");
  spin("basis")->setValue(44);
  click("cancel");
  click("expParams");
  require(spin("basis")->value() == 71);
  spin("basis")->setValue(43);
  click("accept");
  require(pages.document()[1]["expParams"][0] == 43);
  click("editSkill");
  spin("skillLevel")->setValue(8);
  find.operator()<glacier::TableView>("skills")->setSelectedRow(1);
  click("accept");
  const auto& entry = pages.document()[1]["learnings"][0];
  require(entry["future"] == 42 && entry["skillId"] == 2 && entry["level"] == 8);
  click("editSkill");
  auto* search = find.operator()<glacier::LineEdit>("search");
  const auto* skills = find.operator()<glacier::TableView>("skills");
  require(skills->selectedRow() == 1);
  search->setText("a");
  require(skills->selectedRow() == 1);
  search->setText("absent");
  require(!find.operator()<glacier::PushButton>("accept")->isEnabled());
  search->setText("");
  require(skills->selectedRow() == 1);
  click("accept");
  require(pages.document().at(1).at("learnings").at(0).at("skillId") == 2);
  click("addSkill");
  click("accept");
  require(pages.document()[1]["learnings"][0]["level"] == 1);
  const auto* const learnings = find.operator()<glacier::TableView>("learnings");
  click("editSkill");
  spin("skillLevel")->setValue(25);
  click("accept");
  require(learnings->selectedRow() == 1);
  click("editSkill");
  click("cancel");
  require(learnings->selectedRow() == 1);
  click("removeSkill");
  require(pages.document().at(1).at("learnings").front().at("future") == 42);
  require(pages.document()[1]["learnings"].size() == 1);
  view.effects()->changed.emit(Json::array({{{"code", 21}, {"dataId", 1}, {"value", 1.5}}}));
  require(pages.document()[1]["traits"][0]["code"] == 21);
  const auto replacement = Json::array({{{"code", 22}, {"dataId", 0}, {"value", 0.2}}});
  require(pages.set("/1/traits", replacement));
  view.effects()->changed.emit(Json::array());
  require(pages.document().at(1).at("traits") == replacement);
  view.effects()->changed.emit(Json::array());
  require(pages.document().at(1).at("traits").empty());
  require(pages.undo() && pages.document().at(1).at("traits") == replacement);
  require(pages.save() && pages.reload() && pages.document()[1]["extra"] == 123 && pages.document()[1]["params"][0] == row);
  fs::remove_all(root, ec);
}
