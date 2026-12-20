#pragma once

#include "Database/PackageManifest.hpp"
#include "glacier/Glacier.hpp"

namespace editor {
class PackageDialog final : public glacier::Dialog {
public:
  PackageDialog();
  bool open(const std::filesystem::path& project, int page = 0);

  bool ready() const {
    return m_ready;
  }

  const std::string& error() const {
    return m_model.error();
  }

  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void populate();
  bool collect();
  bool modified() const;
  void switchPage(int page);
  void save(bool close);
  ProjectFiles::PackageManifest m_model;
  nlohmann::ordered_json m_draft;
  std::string m_savedJson;
  bool m_extraChanges{};
  glacier::TabWidget* m_tabs;
  std::array<glacier::JsonLayout, 3> m_forms;
  glacier::ScriptEditor m_json;
  glacier::Label* m_status;
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons;
  bool m_ready{};
  glacier::ScopedConnection m_translationChange;
};
} // namespace editor
