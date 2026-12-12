#include "Editor/Widgets/ImageButtons.hpp"

#include <imgui_internal.h>

#include <algorithm>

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

void EnemyImageButton::set(const std::string& image, const int hue, const bool sideView) {
  m_image = image;
  m_hue = hue;
  m_sideView = sideView;
  m_texture.reset();
}

bool EnemyImageButton::drawPicker() {
  if (!m_picker) {
    return false;
  }
  if (const auto [closed, confirmed] = m_picker->draw(); closed && confirmed) {
    m_picker->accept();
    set(m_picker->selectedImage(), m_picker->hue(), m_sideView);
    return true;
  }
  return false;
}

void EnemyImageButton::draw(const char* id, const ImVec2& size, const float scale) {
  if (!m_texture && !m_image.empty()) {
    m_texture.emplace(m_image, m_sideView ? Image::Mode::SVEnemy : Image::Mode::Enemy, false, m_hue);
  }

  const ImVec2 buttonSize = size * scale;
  if (ImGui::InvisibleButton(id, buttonSize, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_PressedOnDoubleClick)) {
    const auto mode = m_sideView ? ImagePicker::PickerMode::SVEnemy : ImagePicker::PickerMode::Enemy;
    // Made again if the battles' view changed, as the images are in another folder
    if (!m_picker || m_picker->mode() != mode) {
      m_picker.emplace(mode, m_image);
    }
    m_picker->setImageInfo(m_image);
    m_picker->setHue(m_hue);
    m_picker->setOpen(true);
  }

  const ImRect rect{ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
  ImDrawList* drawList = ImGui::GetWindowDrawList();
  const ImU32 frame = ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_ButtonActive : ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered : ImGuiCol_FrameBg);
  drawList->AddRectFilled(rect.Min, rect.Max, frame, ImGui::GetStyle().FrameRounding);
  if (m_texture && *m_texture) {
    // As large as fits, but no larger than it is at the window's scale
    const ImVec2 imageSize{static_cast<float>(m_texture->imageWidth()), static_cast<float>(m_texture->imageHeight())};
    const ImVec2 inner = rect.GetSize() - ImVec2{2.f, 2.f} * ImGui::GetStyle().FrameBorderSize;
    const float fit = std::min({inner.x / imageSize.x, inner.y / imageSize.y, scale * ImGui::GetStyleScale()});
    const ImVec2 shown = ImFloor(imageSize * fit);
    const ImVec2 min = ImFloor(rect.GetCenter() - shown * 0.5f);
    m_checkerboard.setSize(static_cast<int>(shown.x), static_cast<int>(shown.y));
    drawList->AddImage(static_cast<ImTextureID>(m_checkerboard), min, min + shown);
    drawList->AddImage(m_texture->texture(), min, min + shown);
  }
  if (ImGui::GetStyle().FrameBorderSize > 0.f) {
    drawList->AddRect(rect.Min, rect.Max, ImGui::GetColorU32(ImGuiCol_Border), ImGui::GetStyle().FrameRounding, 0, ImGui::GetStyle().FrameBorderSize);
  }
}
