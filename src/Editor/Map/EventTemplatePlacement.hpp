#pragma once

#include "Editor/Map/EventExtensions.hpp"
#include "Editor/Map/EventTemplateDialog.hpp"
#include "Editor/Map/EventTemplateSave.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace editor {
struct MapState;

class EventTemplatePlacement {
public:
  [[nodiscard]] bool isOpen() const;
  void open(MapState& map, int cell, EventExtensions::TemplateTarget target, bool grouped = false);
  void save(MapState& map, int row, EventExtensions::TemplateTarget target, bool grouped);
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme);

  glacier::Signal<> saved;
  glacier::Signal<int, const std::vector<std::string>&> inserted;
  glacier::Signal<const std::string&> failed;

private:
  [[nodiscard]] bool available() const;
  void choose(int slot);
  std::unique_ptr<EventTemplateSave> m_save;
  ObjectPicker m_picker;
  EventTemplateDialog m_properties;
  EventExtensions::TemplateTarget m_target;
  MapState* m_map{};
  std::filesystem::path m_path;
  int m_column{};
  int m_row{};
};
} // namespace editor
