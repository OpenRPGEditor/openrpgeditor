#include "Editor/Project/Import/LcfImportDialog.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Project/Import/LcfImport.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "LcfFixture.hpp"

#include <print>

#include <lcf/saveopt.h>
#include <string>
#include <string_view>

#define CHECK(condition)                                                                                                                                                                               \
  if (const bool passed = static_cast<bool>(condition); !passed) {                                                                                                                                     \
    std::println(stderr, "{} failed at line {} ({})", __FILE__, __LINE__, #condition);                                                                                                                 \
    return false;                                                                                                                                                                                      \
  }

namespace {
using editor::LcfImport;
using editor::LcfImportDialog;
using Json = LcfImport::Json;
namespace render = glacier::render;

Json map() {
  const auto end = Json{{"code", 0}, {"indent", 0}, {"parameters", Json::array()}};
  const auto page = Json{{"list", Json::array({end})}};
  const auto event = Json{{"id", 2}, {"name", "Door"}, {"x", 1}, {"y", 1}, {"pages", Json::array({page})}};
  return {{"width", 17}, {"height", 13}, {"events", Json::array({nullptr, nullptr, event})}};
}

bool exercise() {
  using enum render::InputEventType;
  const lcfTest::Fixture fixture;
  CHECK(!fixture.directory.empty() && lcfTest::createProject(fixture.directory, lcf::EngineVersion::e2k3));
  const auto path = fixture.directory.generic_u8string();
  auto catalog = Json::array({nullptr, {{"id", 1}, {"name", "Old"}, {"plugin", true}, {"list", Json::array()}}});
  render::Renderer renderer({.backend = render::BackendType::Null, .initialWidth = 1200, .initialHeight = 800});
  LcfImportDialog dialog;
  dialog.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  const glacier::Rect area{.width = 1200, .height = 800};
  int attempts = 0;
  LcfImport::Request selection{};
  LcfImport::Change applied;
  LcfImportDialog::Destination destination{
      .mz = true,
      .mapId = 3,
      .eventId = 2,
      .map = map(),
      .mappings = {{"switch_mapping", Json::array({{6, 12}})}, {"common_mapping", Json::array({{5, 1}})}},
      .commonEvents =
          [&] {
            return &catalog;
          },
      .commit = [&](const LcfImport::Request& request, const LcfImport::Change& change) -> std::string {
        if (++attempts == 1) {
          return "Stale destination";
        }

        selection = request;
        applied = change;
        return {};
      },
  };

  CHECK(!dialog.open({}));
  CHECK(dialog.open(destination) && !dialog.open(destination));
  const auto find = [&]<typename T = glacier::Widget>(std::string_view name) {
    auto* widget = dynamic_cast<T*>(dialog.findChild(name));
    return widget;
  };
  auto* folder = find.operator()<glacier::LineEdit>("folder");
  auto* encoding = find.operator()<glacier::LineEdit>("encoding");
  const auto* source = find.operator()<glacier::TableView>("sources");
  const auto* events = find.operator()<glacier::TableView>("events");
  const auto* commands = find.operator()<glacier::TableView>("commands");
  auto* target = find.operator()<glacier::ComboBox>("target");
  const auto* review = find.operator()<glacier::PushButton>("review");
  const auto* status = find.operator()<glacier::TextEdit>("status");
  const auto* tabs = find.operator()<glacier::TabWidget>("tabs");
  CHECK(folder && encoding && source && events && commands && target && review && status && tabs);
  for (const auto* name : {"load", "page", "targetPage", "commandsOnly", "eventPanel", "modes", "all", "cancel"}) {
    CHECK(find(name));
  }

  const auto original = editor::CommandView::defaultCommandFont();
  glacier::TableView reference;
  CHECK(reference.setFont(original));
  CHECK(commands->rowHeight() == reference.rowHeight());
  const auto listHeight = source->rowHeight();

  const auto clickAt = [&](const glacier::Rect& bounds, int clicks = 1) {
    const auto middle = glacier::util::rectCenter(bounds);
    CHECK(area.contains(middle));
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      dialog.handle(renderer, {.type = type, .x = middle.x, .y = middle.y, .button = 1, .clicks = clicks, .leftButtonHeld = type == MouseDown}, area);
    }

    dialog.layout(area);
    return true;
  };
  const auto click = [&](std::string_view name, int clicks = 1) {
    dialog.layout(area);
    const auto* item = find(name);
    return item && clickAt(item->geometry(), clicks);
  };

  dialog.layout({.width = 820, .height = 600});
  CHECK(source->geometry().right() < events->geometry().x && events->geometry().right() < commands->geometry().x);
  CHECK(source->geometry().height > 50 && status->geometry().bottom() < review->geometry().y);
  dialog.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  dialog.layout(area);
  CHECK(commands->geometry().right() < events->geometry().x && events->geometry().right() < source->geometry().x);
  dialog.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  CHECK(!review->isEnabled() && !find("load")->isEnabled());
  folder->setText(std::string(path.begin(), path.end()));
  encoding->setText("windows-1252");
  CHECK(click("load"));
  CHECK(source->selectedRow() == 0 && source->rowCount() == 1 && events->rowCount() == 1 && commands->rowCount() == 3);
  CHECK(review->isEnabled() && !target->isVisible());
  CHECK(click("review"));
  CHECK(review->text() == "Import" && attempts == 0);
  CHECK(click("review", 2));
  CHECK(dialog.isOpen() && attempts == 0);
  CHECK(click("page"));
  CHECK(review->text() == "Review" && target->isVisible() && target->currentIndex() == 1 && !find("targetPage")->isVisible());
  CHECK(click("commandsOnly"));
  CHECK(find("targetPage")->isVisible());
  CHECK(click("review"));
  CHECK(click("review"));
  CHECK(attempts == 1 && dialog.isOpen() && status->text() == "Stale destination" && review->text() == "Review");
  CHECK(click("review"));
  CHECK(click("review"));
  CHECK(!dialog.isOpen() && attempts == 2);
  CHECK(selection.mode == LcfImport::Mode::Commands && selection.mz && selection.sourceMap == 7 && selection.sourceId == 4 && selection.sourcePage == 0);
  CHECK(selection.targetMap == 3 && selection.targetId == 2 && selection.targetPage == 0 && applied.before == destination.map.at("events"));
  const auto& list = applied.after.at(2).at("pages").front().at("list");
  CHECK(list.size() == 4 && list.at(0).at("code") == 230 && list.at(1).at("parameters").size() == 5 && list.back().at("code") == 0);

  auto larger = original;
  larger.pointSize = 24;
  editor::CommandView::setDefaultCommandFont(larger);
  CHECK(dialog.open(destination) && !review->isEnabled());
  CHECK(reference.setFont(larger));
  CHECK(commands->rowHeight() == reference.rowHeight());
  CHECK(source->rowHeight() == listHeight && events->rowHeight() == listHeight);
  editor::CommandView::setDefaultCommandFont(original);
  CHECK(reference.setFont(original) && commands->rowHeight() == reference.rowHeight());
  CHECK(source->rowHeight() == listHeight && events->rowHeight() == listHeight);

  CHECK(click("load"));
  CHECK(click("folder"));
  CHECK(folder->isFocused());
  CHECK(clickAt(tabs->tabRect(1)));
  CHECK(!folder->isFocused() && tabs->currentIndex() == 1 && !find("eventPanel")->isVisible() && !find("modes")->isVisible());
  CHECK(source->selectedRow() == 0 && commands->rowCount() == 3 && target->currentIndex() == 1 && review->isEnabled());
  catalog.at(1).at("name") = "Renamed";
  CHECK(click("review") && status->text().contains("Renamed"));
  CHECK(dialog.isOpen() && attempts == 2);
  catalog.at(1).at("name") = "Changed";
  CHECK(click("review"));
  CHECK(dialog.isOpen() && attempts == 2 && review->text() == "Review");
  CHECK(target->currentText().contains("Changed"));
  CHECK(click("review") && status->text().contains("Changed"));
  CHECK(click("review"));
  CHECK(!dialog.isOpen() && attempts == 3 && selection.mode == LcfImport::Mode::Common && selection.sourceId == 5 && selection.targetId == 1);
  CHECK(applied.before == catalog.at(1) && applied.after.at("name") == "Sun" && applied.after.at("plugin") == true && applied.after.at("switchId") == 12);

  destination.mappings.clear();
  CHECK(dialog.open(destination));
  CHECK(click("load"));
  CHECK(clickAt(tabs->tabRect(1)));
  CHECK(!review->isEnabled() && target->currentIndex() == 0);
  target->setCurrentIndex(1);
  CHECK(click("review"));
  CHECK(review->text() == "Import");
  encoding->setText("");
  CHECK(!review->isEnabled() && commands->rowCount() == 0 && review->text() == "Review");
  CHECK(click("load"));
  CHECK(click("all"));
  CHECK(click("review"));
  CHECK(review->text() == "Import");
  CHECK(click("cancel"));
  CHECK(!dialog.isOpen() && attempts == 3);

  const lcfTest::Fixture older;
  CHECK(!older.directory.empty() && lcfTest::createProject(older.directory, lcf::EngineVersion::e2k));
  CHECK(dialog.open(destination) && click("browse"));
  dialog.handle(renderer, {.type = KeyEscape}, area);
  CHECK(dialog.isOpen() && !review->isEnabled());
  CHECK(click("maker2000") && click("browse"));
  dialog.handle(renderer, {.type = KeySelectAll}, area);
  dialog.handle(renderer, {.type = TextInput, .text = older.directory.generic_string()}, area);
  dialog.handle(renderer, {.type = KeyEnter}, area);
  CHECK(review->isEnabled() && source->rowCount() == 1 && commands->rowCount() == 3);
  CHECK(click("all") && click("review"));
  CHECK(click("event") && review->text() == "Review" && !target->isVisible());
  CHECK(click("review") && review->text() == "Import");
  CHECK(click("maker2003") && !review->isEnabled() && commands->rowCount() == 0);
  CHECK(click("folder"));
  dialog.handle(renderer, {.type = KeySelectAll}, area);
  dialog.handle(renderer, {.type = TextInput, .text = std::string(path.begin(), path.end())}, area);
  dialog.handle(renderer, {.type = KeyEnter}, area);
  CHECK(review->isEnabled() && click("review"));
  dialog.handle(renderer, {.type = KeyTab, .control = true}, area);
  CHECK(tabs->currentIndex() == 1 && review->text() == "Review");
  dialog.handle(renderer, {.type = KeyTab, .shift = true, .control = true}, area);
  CHECK(tabs->currentIndex() == 0 && review->isEnabled());
  CHECK(click("cancel") && !dialog.isOpen() && attempts == 3);

  destination.commonEvents = {};
  CHECK(dialog.open(destination) && click("load") && clickAt(tabs->tabRect(1)));
  CHECK(!review->isEnabled() && target->currentIndex() == 0 && attempts == 3);
  dialog.handle(renderer, {.type = KeyEscape}, area);
  CHECK(!dialog.isOpen() && attempts == 3);
  return true;
}
} // namespace

int main() {
  return exercise() ? 0 : 1;
}
