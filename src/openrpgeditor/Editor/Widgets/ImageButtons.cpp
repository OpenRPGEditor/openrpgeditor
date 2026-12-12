#include "Editor/Widgets/ImageButtons.hpp"

#include <imgui_internal.h>

namespace {
// Double clicking opens the picker, as in the MV editor
bool imageButton(const char* id, CheckeredCompositeTexture& texture, const ImVec2& size, const float scale) {
  texture.setSize(size.x, size.y);
  return ImGui::ImageButtonEx(ImGui::GetID(id), texture.get(), size * scale, {0.f, 0.f}, {1.f, 1.f}, {0.f, 0.f, 0.f, 0.f}, {1.f, 1.f, 1.f, 1.f}, ImGuiButtonFlags_PressedOnDoubleClick);
}
} // namespace

void CharacterImageButton::set(const std::string& sheet, const int index) {
  m_sheetName = sheet;
  m_index = index;
  m_sheet.reset();
  m_texture.clear();
}

bool CharacterImageButton::drawPicker() {
  if (!m_picker) {
    return false;
  }
  if (const auto [closed, confirmed] = m_picker->draw(); closed && confirmed) {
    m_picker->accept();
    set(m_picker->selectedSheet(), m_picker->character());
    return true;
  }
  return false;
}

void CharacterImageButton::draw(const char* id, const ImVec2& size, const float scale) {
  if (!m_sheet && !m_sheetName.empty() && !m_texture.hasCompositeTextures()) {
    m_sheet.emplace(m_sheetName);
    // The character standing still, facing down
    const auto [min, max] = m_sheet->getRectForCharacter(m_index, 1);
    m_texture.setTexturesToComposite({{
        m_sheet->texture(),
        {m_sheet->characterWidth(), m_sheet->characterHeight()},
        {static_cast<int>(min.x() * m_sheet->texture().width()), static_cast<int>(min.y() * m_sheet->texture().height())},
    }});
  }
  if (imageButton(id, m_texture, size, scale)) {
    if (!m_picker) {
      m_picker.emplace(CharacterPicker::PickerMode::Character);
    }
    m_picker->setCharacterInfo(m_sheetName, m_index);
    m_picker->setOpen(true);
  }
}

void FaceImageButton::set(const std::string& sheet, const int index) {
  m_sheetName = sheet;
  m_index = index;
  m_sheet.reset();
  m_texture.clear();
}

bool FaceImageButton::drawPicker() {
  if (!m_picker) {
    return false;
  }
  if (const auto [closed, confirmed] = m_picker->draw(); closed && confirmed) {
    m_picker->accept();
    set(m_picker->selectedSheet(), m_picker->faceIndex());
    return true;
  }
  return false;
}

void FaceImageButton::draw(const char* id, const ImVec2& size, const float scale) {
  if (!m_sheet && !m_sheetName.empty() && !m_texture.hasCompositeTextures()) {
    m_sheet.emplace(m_sheetName);
    auto offset = m_sheet->getFaceRect(m_index).min;
    offset.xr() *= m_sheet->texture().width();
    offset.yr() *= m_sheet->texture().height();
    m_texture.setTexturesToComposite({{
        m_sheet->texture(),
        Point{m_sheet->faceWidth(), m_sheet->faceHeight()},
        offset.toPoint(),
        true,
    }});
  }
  if (imageButton(id, m_texture, size, scale)) {
    if (!m_picker) {
      m_picker.emplace(m_sheetName, m_index);
    }
    m_picker->setFaceInfo(m_sheetName, m_index);
    m_picker->setOpen(true);
  }
}

void BattlerImageButton::set(const std::string& image) {
  m_image = image;
  m_sheet.reset();
  m_texture.clear();
}

bool BattlerImageButton::drawPicker() {
  if (!m_picker) {
    return false;
  }
  if (const auto [closed, confirmed] = m_picker->draw(); closed && confirmed) {
    m_picker->accept();
    set(m_picker->selectedImage());
    return true;
  }
  return false;
}

void BattlerImageButton::draw(const char* id, const ImVec2& size, const float scale) {
  if (!m_sheet && !m_image.empty() && !m_texture.hasCompositeTextures()) {
    m_sheet.emplace(m_image);
    const auto [_, frames] = m_sheet->getAction(SideViewActionType::StepForward);
    m_texture.setTexturesToComposite({{
        m_sheet->texture(),
        {m_sheet->characterWidth(), m_sheet->characterHeight()},
        {static_cast<int>(frames[1].min.x() * m_sheet->texture().width()), static_cast<int>(frames[1].min.y() * m_sheet->texture().height())},
    }});
  }
  if (imageButton(id, m_texture, size, scale)) {
    if (!m_picker) {
      m_picker.emplace(ImagePicker::PickerMode::SVBattler, m_image);
    }
    m_picker->setImageInfo(m_image);
    m_picker->setOpen(true);
  }
}
