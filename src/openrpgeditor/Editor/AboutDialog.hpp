#pragma once

#include "Editor/CommonUI/IDialogController.hpp"
class AboutDialog final : public ITypedDialogController<AboutDialog> {
public:
  AboutDialog();
  std::tuple<bool, bool> draw() override;

private:
  bool m_showImGuiCredits{false};
};
