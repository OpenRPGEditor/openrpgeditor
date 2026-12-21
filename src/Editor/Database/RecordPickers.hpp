#pragma once
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"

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
  void openIcons(int current);
  void select(int index);
  void drawIcons(glacier::render::Renderer& renderer, glacier::Rect bounds);
  bool m_grouped{};
  DatabasePages& m_pages;
  RecordEditor& m_editor;
  ObjectPicker m_objects;
  ImagePicker m_images;
  glacier::Dialog m_icons{""};
  CheckerboardButton* m_sheet{};
  glacier::Image m_atlas;
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::Rect m_viewport{}, m_grid{};
  int m_columns{}, m_rows{}, m_first{}, m_visible{12}, m_selected{};
};
} // namespace editor
