#pragma once
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Debug/DebugMap.hpp"
#include "Editor/Debug/DebugState.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/MovementRoutePreview.hpp"
#include "Editor/Map/EventImageBox.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Map/MapTree.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "Editor/Widgets/ParameterGraphButton.hpp"
#include "glacier/Glacier.hpp"

namespace editor {
// Registration belongs to this editor window. Loading a plugin form never
// changes the designer palette or grants another plugin native constructors.
inline void registerDesignerWidgets(glacier::WidgetFactory& factory) {
  factory.registerNative<EllipsisButton, CheckerboardButton, ParameterGraphButton, MapTree, CommandView, MovementRoutePreview, EventPageExtras, EventImageBox, EffectList, RecordPanel, DebugMap,
                         DebugState>();
  // These form-local names intentionally use standard Glacier controls.
  factory.registerType<glacier::ScriptEditor>("DescriptionEditor", "Plugins", "ScriptEditor");
  factory.registerType<glacier::TableView>("PluginTable", "Plugins", "TableView");
  factory.registerType<glacier::TabWidget>("Sections", "Plugins", "TabWidget");
}
} // namespace editor
