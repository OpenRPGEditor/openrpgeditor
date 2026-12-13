#include "Editor/Database/WindowColorDialog.hpp"

#include "Database/System.hpp"

#include <imgui.h>

#include "orei18n.hpp"

WindowColorDialog::WindowColorDialog()
: ITypedDialogController(60, 10) {
  dialogLayout().setHasApplyButton(true);
}

void WindowColorDialog::open(System* system) {
  m_system = system;
  if (m_system) {
    const auto& tone = m_system->windowTone();
    m_picker.setValues(tone[0], tone[1], tone[2]);
  }
  setOpen(true);
  m_confirmed = false;
}

void WindowColorDialog::apply() const {
  if (m_system) {
    m_system->setWindowTone(tone());
  }
}

std::tuple<bool, bool> WindowColorDialog::draw() {
  if (!m_open || !m_system) {
    return {!m_open, m_confirmed};
  }

  if (beginDialog(trNOOP("Window Color"))) {
    // The same picker as the Change Window Color command's, taking the dialog's contents
    const float height = dialogLayout().layout().addWidget(1.f);
    m_picker.draw({ImGui::GetContentRegionAvail().x - ImGui::GetStyle().FramePadding.x, height > 0.f ? height : ImGui::GetFrameHeightWithSpacing() * 6});

    if (const auto button = endDialog(); button == DialogLayout::Button::Ok || button == DialogLayout::Button::Apply) {
      apply();
      m_confirmed = button == DialogLayout::Button::Ok;
    }
  }

  return {!m_open, m_confirmed};
}
