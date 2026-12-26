#pragma once
#include "Editor/Database/CommonEventPreview.hpp"
#include "Editor/Database/IconPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include <optional>

namespace editor {
class DatabasePages;
class RecordEditor;

class RecordPickers {
public:
  RecordPickers(DatabasePages& pages, RecordEditor& editor);

  void setGroupedObjects(bool grouped) {
    m_grouped = grouped;
  }

  bool isOpen() const;
  void close();
  bool handle(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme);

private:
  void openObject(const std::string& kind, int current);
  void updateDirection();

  bool m_grouped{};
  DatabasePages& m_pages;
  RecordEditor& m_editor;
  ObjectPicker m_objects;
  ImagePicker m_images;
  IconPicker m_icons;
  std::optional<CommonEventPreview> m_preview;
};
} // namespace editor
