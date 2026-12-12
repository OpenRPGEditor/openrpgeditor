#include "Editor/App/AboutDialog.hpp"

#include "Editor/App/Application.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

#include "orei18n.hpp"

AboutDialog::AboutDialog()
: ITypedDialogController(80, 14, UndockableRootFlags) {
  dialogLayout().setHasCancelButton(false);
}

std::tuple<bool, bool> AboutDialog::draw() {
  if (beginDialog(trNOOP("About Open RPG Editor"))) {
    {
      ImGui::HBoxLayout headerLayout("##about_dialog_header", {-1, 0}, 0);
      headerLayout.addStretch(0.5f);
      ImGui::TextUnformatted(trNOOP("About Open RPG Editor"));
      headerLayout.addStretch(0.5f);
    }
    ImGui::PushFont(App::APP->getMonoFont());
    const auto aboutText = trNOOP(
        R"(
Open RPG Editor is an open source, drop-in replacement for RPG Maker MV/MZ.
A variety of QoL features are provided to help developers more easily create
their games using a familiar engine.


  DEVELOPERS:
    Phillip "Antidote" Stephens - Project creator, lead developer
    Nexus                       - Project co-creator, lead developer
)");
    ImGui::TextUnformatted(aboutText);
    ImGui::PopFont();

    dialogLayout().beginButtonBox();
    if (ImGui::Button(trNOOP("About ImGui"))) {
      m_showImGuiCredits = true;
    }
    endDialog();
  }

  if (m_showImGuiCredits) {
    ImGui::ShowAboutWindow(&m_showImGuiCredits);
  }

  return {!m_open, m_confirmed};
}
