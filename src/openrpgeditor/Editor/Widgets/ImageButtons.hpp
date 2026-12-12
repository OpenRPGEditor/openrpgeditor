#pragma once

#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Graphics/FaceSheet.hpp"
#include "Editor/Graphics/SideViewBattlerSheet.hpp"
#include "Editor/Widgets/CharacterPicker.hpp"
#include "Editor/Widgets/FacePicker.hpp"
#include "Editor/Widgets/ImagePicker.hpp"

#include <imgui.h>

#include <optional>
#include <string>

/**
 * Buttons showing an image from the project, as the MV editor's image boxes do: double clicking one opens the picker
 * for it. drawPicker() is drawn before the dialog's contents, and returns true when a pick changed the image.
 *
 * The pickers are made the first time they're opened, as they list the project's folders: a button can be made before
 * the project is loaded, as the database editor's are.
 */

// A character from a character sheet, as for an actor or a vehicle
class CharacterImageButton {
public:
  void set(const std::string& sheet, int index);
  [[nodiscard]] const std::string& sheet() const { return m_sheetName; }
  [[nodiscard]] int index() const { return m_index; }

  bool drawPicker();
  void draw(const char* id, const ImVec2& size, float scale = 1.f);

private:
  std::string m_sheetName;
  int m_index{0};
  std::optional<CharacterSheet> m_sheet;
  CheckeredCompositeTexture m_texture;
  std::optional<CharacterPicker> m_picker;
};

// A face from a face sheet
class FaceImageButton {
public:
  void set(const std::string& sheet, int index);
  [[nodiscard]] const std::string& sheet() const { return m_sheetName; }
  [[nodiscard]] int index() const { return m_index; }

  bool drawPicker();
  void draw(const char* id, const ImVec2& size, float scale = 1.f);

private:
  std::string m_sheetName;
  int m_index{0};
  std::optional<FaceSheet> m_sheet;
  CheckeredCompositeTexture m_texture;
  std::optional<FacePicker> m_picker;
};

// A side view battler, shown stepping forward
class BattlerImageButton {
public:
  void set(const std::string& image);
  [[nodiscard]] const std::string& image() const { return m_image; }

  bool drawPicker();
  void draw(const char* id, const ImVec2& size, float scale = 1.f);

private:
  std::string m_image;
  std::optional<SideViewBattlerSheet> m_sheet;
  CheckeredCompositeTexture m_texture;
  std::optional<ImagePicker> m_picker;
};
