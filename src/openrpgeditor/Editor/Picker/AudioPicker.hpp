#pragma once
#include "Editor/Project/Sound.hpp"
#include "glacier/Glacier.hpp"
#include <map>
#include <nlohmann/json.hpp>

namespace editor {
enum class AudioCategory { Bgm, Bgs, Me, Se };

class AudioPicker final : public glacier::Dialog {
public:
  AudioPicker();
  void open(AudioCategory category, const nlohmann::ordered_json& audio);
  [[nodiscard]] const nlohmann::ordered_json& audio() const { return m_audio; }
  [[nodiscard]] bool isPlaying() const { return m_sound.isPlaying(); }
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void translate();
  void play();
  void releaseDial();
  void adjust();
  void select(int row);
  nlohmann::ordered_json m_audio;
  nlohmann::ordered_json m_baseline;
  std::map<std::string, std::filesystem::path, std::less<>> m_files;
  AudioCategory m_category{};
  Sound m_sound;
  glacier::ListWidget* m_list{};
  glacier::PushButton* m_play{};
  glacier::PushButton* m_stop{};
  glacier::Label* m_status{};
  std::array<glacier::Label*, 3> m_labels{};
  std::array<glacier::Dial*, 3> m_dials{};
  std::array<glacier::SpinBox*, 3> m_numbers{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::Vec2 m_pointer{};
  glacier::Dial* m_drag{};
  bool m_loading{};
  bool m_failed{};
  glacier::ScopedConnection m_translationChange;
};
} // namespace editor
