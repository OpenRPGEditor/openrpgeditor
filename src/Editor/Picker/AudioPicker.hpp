#pragma once
#include "Editor/Picker/MediaDirectory.hpp"
#include "Editor/Project/AudioCategory.hpp"
#include "Editor/Project/Sound.hpp"
#include "glacier/Glacier.hpp"
#include <nlohmann/json.hpp>

namespace editor {
class AudioPicker final : public glacier::Dialog {
public:
  AudioPicker();
  void open(AudioCategory category, const nlohmann::ordered_json& audio);

  [[nodiscard]] const nlohmann::ordered_json& audio() const {
    return m_audio;
  }

  [[nodiscard]] const nlohmann::ordered_json& initialAudio() const {
    return m_baseline;
  }

  [[nodiscard]] bool isPlaying() const {
    return m_sound.isPlaying();
  }

  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  bool loadForm();
  void translate();
  void play();
  void releaseDial();
  void adjust();
  void select(int row);
  nlohmann::ordered_json m_audio;
  nlohmann::ordered_json m_baseline;
  void populate(bool initial);
  bool navigate(bool up);
  MediaDirectory m_directory;
  std::filesystem::path m_selectedFile;
  AudioCategory m_category{};
  Sound m_sound;
  glacier::JsonLayout* m_form{};
  glacier::Widget* m_controls{};
  glacier::Widget* m_footerRow{};
  glacier::ListWidget* m_list{};
  glacier::PushButton* m_play{};
  glacier::PushButton* m_stop{};
  glacier::Label* m_status{};
  std::array<glacier::Widget*, 3> m_groups{};
  std::array<glacier::Dial*, 3> m_dials{};
  std::array<glacier::SpinBox*, 3> m_numbers{};
  std::array<int, 3> m_defaults{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::Vec2 m_pointer{};
  glacier::Dial* m_drag{};
  bool m_ready{};
  bool m_loading{};
  bool m_failed{};
  glacier::ScopedConnection m_translationChange;
};
} // namespace editor
