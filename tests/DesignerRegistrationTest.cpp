#include "Editor/Map/MapTree.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/containers/LayoutProperties.hpp"

int main() {
  glacier::Application app("Designer registration");
  glacier::LayoutEditor editor;
  editor.setToolBarVisible(false);
  editor.setDesignMode(true);
  editor.setGeometry({0, 0, 650, 680});
  glacier::LayoutPalette palette(editor);
  palette.setGeometry({650, 0, 345, 680});
  glacier::LayoutProperties properties(editor);
  properties.setGeometry({995, 0, 320, 680});
  auto& factory = editor.preview().factory();
  if (factory.registerNative<editor::MapTree, editor::EllipsisButton, editor::CheckerboardButton>() != 3) {
    return 1;
  }

  auto* map = factory.descriptor("MapTree");
  auto* image = factory.descriptor("CheckerboardButton");
  auto* button = factory.descriptor("EllipsisButton");
  if (!map || map->customRendering || map->baseClass != "TreeView" || !map->capabilities.columns || !map->capabilities.selection || !button || !button->customRendering ||
      !button->capabilities.clickable || !image || !image->customRendering || !image->capabilities.icon) {
    return 2;
  }

  const auto source = R"([
 {"type":"EllipsisButton","baseClass":"PushButton","id":"actor","text":"0001 Harold","x":18,"y":16,"width":282,"height":35,"horizontalTextAlignment":"left"},
 {"type":"CheckerboardButton","baseClass":"PushButton","id":"picture","x":18,"y":66,"width":146,"height":146},
 {"type":"MapTree","baseClass":"TreeView","id":"maps","x":18,"y":235,"width":315,"height":366}
 ])";
  if (!editor.setSource(source)) {
    return 3;
  }

  auto* actor = dynamic_cast<editor::EllipsisButton*>(editor.preview().widget("actor"));
  auto* tree = dynamic_cast<editor::MapTree*>(editor.preview().widget("maps"));
  if (!actor || actor->text() != "0001 Harold" || actor->horizontalTextAlignment() != glacier::Alignment::Leading || !tree ||
      !dynamic_cast<editor::CheckerboardButton*>(editor.preview().widget("picture"))) {
    return 4;
  }

  auto& root = tree->addRootItem("Project");
  root.children.emplace_back("Forest");
  root.children.emplace_back("Fortress");
  const auto center = glacier::util::rectCenter(actor->geometry());
  for (auto type : {glacier::render::InputEventType::MouseDown, glacier::render::InputEventType::MouseUp}) {
    editor.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1});
  }

  if (properties.propertyRect("Custom rendering").width <= 0 || properties.propertyRect("horizontalTextAlignment").width <= 0) {
    return 5;
  }

  glacier::JsonLayout isolated;
  glacier::DiagnosticBag diagnostics;
  if (isolated.factory().find("MapTree") || !isolated.load(source, diagnostics) || dynamic_cast<editor::MapTree*>(isolated.widget("maps")) ||
      !dynamic_cast<glacier::TreeView*>(isolated.widget("maps"))) {
    return 6;
  }

  return 0;
}
