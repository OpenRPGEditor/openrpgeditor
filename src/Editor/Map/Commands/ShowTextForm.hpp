#pragma once
#include "Editor/Widgets/CheckerboardButton.hpp"
#include <nlohmann/json.hpp>

namespace editor {
// The picker owns only the face selection. Dialogue remains a separate draft
// until the host can replace the header and its continuation rows together.
class ShowTextForm final : public glacier::Widget {
public:
  explicit ShowTextForm(glacier::Widget* parent = nullptr);

  bool ready() const {
    return m_ready;
  }

  void reset(std::string text);
  void load(const nlohmann::ordered_json& parameters, bool mz);
  void setFace(std::string name, int index);

  [[nodiscard]] std::string_view text() const {
    return m_dialogue->text();
  }

  [[nodiscard]] bool edited() const {
    return text() != m_original;
  }

  [[nodiscard]] bool multiplePages() const;

  [[nodiscard]] const nlohmann::ordered_json& parameters() const {
    return m_parameters;
  }

  void focusText();

  bool singleLine(const glacier::Widget* field) const {
    return field == m_speaker;
  }

  bool handlePopup(const glacier::render::InputEvent& event);
  void hidePopups();
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;
  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  void translate();

  glacier::Signal<> faceRequested;
  glacier::Signal<> changed;

private:
  void updateFace();
  void previewPage(int page);
  bool m_loading{};
  bool m_ready{};
  nlohmann::ordered_json m_parameters;
  std::string m_original;
  glacier::Widget* m_speakerRow{};
  glacier::ScriptEditor* m_speaker{};
  glacier::ScriptEditor* m_dialogue{};
  glacier::ComboBox* m_background{};
  glacier::ComboBox* m_position{};
  CheckerboardButton* m_face{};
  glacier::SpinBox* m_index{};
  glacier::PushButton* m_preview{};
  glacier::Widget* m_stage{};
  int m_page{-1};
  int m_pages{};
};
} // namespace editor
