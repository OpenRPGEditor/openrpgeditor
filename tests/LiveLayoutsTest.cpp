#include "Editor/App/LiveLayouts.hpp"
#include "glacier/Glacier.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/App/PackageGeneral.ui.hpp"
#include "Editor/App/Settings/SettingsFrame.ui.hpp"
#endif
#include <cassert>
#include <nlohmann/json.hpp>

namespace Live = editor::LiveLayouts;
using Json = nlohmann::ordered_json;

void load(glacier::JsonLayout& layout, std::string_view name) {
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  assert(layout.load(name == "PackageGeneral" ? generated::PACKAGE_GENERAL : generated::SETTINGS_FRAME, diagnostics));
#else
  const auto bytes = Resource::read(std::format(":/assets/layouts/{}.json", name));
  assert(bytes);
  assert(layout.load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics));
#endif
  Live::track(layout, name);
  layout.setGeometry({0, 0, 620, 440});
}

int main() {
  glacier::JsonLayout layout;
  load(layout, "PackageGeneral");
  auto* name = dynamic_cast<glacier::LineEdit*>(layout.widget("name"));
  const auto initialX = layout.widget("name")->geometry().x;
  assert(name);
  name->setText("unsaved");
  int edits = 0;
  name->textChanged.connect([&](std::string_view) {
    ++edits;
  });

  layout.rootWidget()->layout()->setSpacing(11);
  {
    glacier::LayoutEditor designer;
    std::string rejection;
    assert(Live::edit(designer, "PackageGeneral.ui.json", [&](std::string message) {
             rejection = std::move(message);
           }).empty());
    auto source = Json::parse(designer.source());
    assert(source["spacing"] == 11);
    assert(designer.preview().value("name") == "unsaved");
    assert(!designer.source().contains("unsaved"));
    source["spacing"] = 19;
    source["children"][0]["children"][0]["width"] = 199;
    assert(designer.setSource(source.dump()));
    assert(layout.rootWidget()->layout()->spacing() == 19);
    assert(name->geometry().x == initialX + 53);
    designer.setDesignMode(false);
    designer.setDesignMode(true);
    assert(layout.widget("name") == name && edits == 0 && name->text() == "unsaved");
    assert(!designer.setSource("{"));
    assert(layout.rootWidget()->layout()->spacing() == 19);
    auto invalid = source;
    invalid["spacing"] = 30;
    invalid["children"].erase(1);
    assert(designer.setSource(invalid.dump()));
    assert(!rejection.empty());
    assert(layout.rootWidget()->layout()->spacing() == 19);
    name->setText("new draft");
    assert(edits == 1);
    source["spacing"] = 23;
    assert(designer.setSource(source.dump()));
    assert(layout.rootWidget()->layout()->spacing() == 23 && name->text() == "new draft" && edits == 1);
    assert(designer.preview().value("name") == "new draft");
  }

  assert(Live::sources().size() == 1);
  glacier::LayoutEditor designer;
  {
    glacier::JsonLayout frame;
    frame.factory().registerType<glacier::TabWidget>("TabWidget");
    load(frame, "SettingsFrame");
    auto* button = frame.widget("ok");
    assert(button);
    assert(Live::edit(designer, "SettingsFrame.ui.json").empty());
    auto source = Json::parse(designer.source());
    source["children"][1]["x"] = 302;
    assert(designer.setSource(source.dump()));
    frame.setGeometry({10, 0, 630, 480});
    assert(frame.widget("ok") == button && button->geometry().x == 312);
  }

  assert(Live::sources().size() == 1);
  assert(designer.setSource("[]"));
  assert(Live::edit(designer, "PackageGeneral.ui.json").empty());
  Live::detach();
  auto source = Json::parse(designer.source());
  source["spacing"] = 1;
  assert(designer.setSource(source.dump()));
  assert(layout.rootWidget()->layout()->spacing() == 23);
}
