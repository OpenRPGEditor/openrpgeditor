#include "Editor/App/LiveLayouts.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/App/PackageGeneral.ui.hpp"
#include "Editor/App/Settings/SettingsFrame.ui.hpp"
#else
#include "glacier/core/Resource.hpp"
#include <format>
#endif
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>

namespace {
namespace live = editor::LiveLayouts;
using Json = nlohmann::ordered_json;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::println("Live layout check failed at line {}", location.line());
    std::exit(EXIT_FAILURE); // NOLINT(concurrency-mt-unsafe) End this single-threaded test on failure.
  }
}

Json definition(const glacier::LayoutEditor& designer) {
  auto source = Json::parse(designer.source(), nullptr, false);
  require(source.is_object());
  return source;
}

void load(glacier::JsonLayout& layout, std::string_view name) {
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  require(layout.load(name == "PackageGeneral" ? glacier::generated::PACKAGE_GENERAL : glacier::generated::SETTINGS_FRAME, diagnostics));
#else
  const auto bytes = glacier::Resource::read(std::format(":/assets/layouts/{}.json", name));
  if (!bytes) {
    require(false);
    return;
  }

  const std::string text(bytes->begin(), bytes->end());
  require(layout.load(text, diagnostics));
#endif
  live::track(layout, name);
  layout.setGeometry({.x = 0, .y = 0, .width = 620, .height = 440});
}
} // namespace

int main() {
  glacier::JsonLayout layout;
  load(layout, "PackageGeneral");
  auto* name = dynamic_cast<glacier::LineEdit*>(layout.widget("name"));
  require(name != nullptr && layout.rootWidget() != nullptr && layout.rootWidget()->layout() != nullptr);
  const auto initialX = name->geometry().x;
  name->setText("unsaved");
  int edits = 0;
  name->textChanged.connect([&](std::string_view) {
    ++edits;
  });

  layout.rootWidget()->layout()->setSpacing(11);
  {
    glacier::LayoutEditor designer;
    std::string rejection;
    require(live::edit(designer, "PackageGeneral.ui.json", [&](std::string message) {
              rejection = std::move(message);
            }).empty());
    auto source = definition(designer);
    require(source.at("spacing") == 11);
    require(designer.preview().value("name") == "unsaved");
    require(!designer.source().contains("unsaved"));
    source.at("spacing") = 19;
    auto& label = source.at("children").at(0).at("children").at(0);
    constexpr int growth = 53;
    label.at("width") = label.at("width").get<int>() + growth;
    require(designer.setSource(source.dump()));
    require(layout.rootWidget()->layout()->spacing() == 19);
    require(name->geometry().x == initialX + growth);
    designer.setDesignMode(false);
    designer.setDesignMode(true);
    require(layout.widget("name") == name && edits == 0 && name->text() == "unsaved");
    require(!designer.setSource("{"));
    require(layout.rootWidget()->layout()->spacing() == 19);
    auto invalid = source;
    invalid.at("spacing") = 30;
    invalid.at("children").erase(1);
    require(designer.setSource(invalid.dump()));
    require(!rejection.empty());
    require(layout.rootWidget()->layout()->spacing() == 19);
    name->setText("new draft");
    require(edits == 1);
    source.at("spacing") = 23;
    require(designer.setSource(source.dump()));
    require(layout.rootWidget()->layout()->spacing() == 23 && name->text() == "new draft" && edits == 1);
    require(designer.preview().value("name") == "new draft");
  }

  require(live::sources().size() == 1);
  glacier::LayoutEditor designer;
  {
    glacier::JsonLayout frame;
    frame.factory().registerType<glacier::TabWidget>("TabWidget");
    load(frame, "SettingsFrame");
    const auto* button = frame.widget("ok");
    require(button != nullptr);
    require(live::edit(designer, "SettingsFrame.ui.json").empty());
    auto source = definition(designer);
    source.at("children").at(1).at("x") = 302;
    require(designer.setSource(source.dump()));
    frame.setGeometry({.x = 10, .y = 0, .width = 630, .height = 480});
    require(frame.widget("ok") == button && button->geometry().x == 312);
  }

  require(live::sources().size() == 1);
  require(designer.setSource("[]"));
  require(live::edit(designer, "PackageGeneral.ui.json").empty());
  live::detach();
  auto source = definition(designer);
  source.at("spacing") = 1;
  require(designer.setSource(source.dump()));
  require(layout.rootWidget()->layout()->spacing() == 23);
}
