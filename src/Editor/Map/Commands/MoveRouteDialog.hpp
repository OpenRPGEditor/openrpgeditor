#pragma once

#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include <deque>
#include <nlohmann/json.hpp>
#include <optional>

namespace editor {
struct MapState;
class MovementRoutePreview;

class MoveRouteDialog final : public glacier::Dialog {
public:
  MoveRouteDialog();

  void setMZ(bool mz) {
    m_mz = mz;
  }

  void setContext(const MapState* map, const nlohmann::ordered_json& event, const nlohmann::ordered_json& page);
  void open(const nlohmann::ordered_json& route, std::optional<int> target = {});

  [[nodiscard]] int target() const {
    return m_targetId;
  }

  [[nodiscard]] const nlohmann::ordered_json& route() const {
    return m_route;
  }

  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  bool loadForm();
  glacier::JsonLayout* m_form{};
  glacier::ScopedConnection m_commandFont;
  glacier::Widget* m_choiceArea{};
  glacier::Widget* m_parameterArea{};
  glacier::Widget* m_buttonRow{};
  std::array<glacier::Widget*, 2> m_fields{};
  bool m_ready{};
  void translate();
  void populateTargets();
  void previewTarget();
  void syncPreview();
  const MapState* m_map{};
  MovementRoutePreview* m_preview{};
  glacier::ComboBox* m_target{};
  glacier::GroupBox* m_options{};
  glacier::PushButton* m_togglePreview{};
  std::vector<int> m_targetIds;
  bool m_autonomous{};
  bool m_mz{};
  int m_targetId{};
  int m_initialTarget{};
  int m_eventId{};
  int m_x{-1};
  int m_y{-1};
  nlohmann::ordered_json m_page;
  bool m_showTargets{};
  void refresh(int row);
  void select(int row);
  void updateRow();
  void updateCharacter();
  nlohmann::ordered_json characterImage() const;
  void move(int offset);
  void selectStep(int row, bool extend);
  void insertSteps(const nlohmann::ordered_json& steps, int before = -1);
  void insertCommand(int code, int before, const std::vector<int>& path);

  struct PaletteDrag {
    int code{};
    glacier::Vec2 origin{};
    bool active{};
  };

  PaletteDrag m_drag;
  [[nodiscard]] int dropRow(glacier::Vec2 point) const;
  bool handlePaletteDrag(const glacier::render::InputEvent& event);
  void paintPaletteDrag(glacier::render::Renderer& renderer, const glacier::Theme& theme) const;

  bool handlePlacement(const glacier::render::InputEvent& event);
  glacier::ListWidget* m_placement{};
  int m_playbackRow{-1};
  int m_before{};
  std::vector<int> m_approach;
  void removeSteps();
  void record();
  void restore(bool redo);
  int firstStep() const;
  int pastStep() const;

  struct Revision {
    nlohmann::ordered_json route;
    int row{};
    int anchor{};
    int target{};
  };

  std::deque<Revision> m_history;
  size_t m_revision{};
  int m_anchor{};
  glacier::PushButton* m_undo{};
  glacier::PushButton* m_redo{};
  void updateButtons();

  nlohmann::ordered_json m_route;
  nlohmann::ordered_json m_baseline;
  glacier::ListWidget* m_commands{};
  glacier::ListWidget* m_choices{};
  glacier::ScriptEditor* m_parameters{};
  std::array<glacier::SpinBox*, 2> m_numbers{};
  std::array<glacier::Label*, 2> m_labels{};
  glacier::PushButton* m_audio{};
  AudioPicker m_picker;
  CheckerboardButton* m_character{};
  ImagePicker m_imagePicker;
  int m_code{};
  glacier::Label* m_choiceLabel{};
  glacier::Label* m_parameterLabel{};
  glacier::PushButton* m_up{};
  glacier::PushButton* m_down{};
  glacier::PushButton* m_delete{};
  glacier::PushButton* m_insert{};
  std::array<glacier::CheckBox*, 3> m_flags{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::Vec2 m_pointer{};
  bool m_loading{};
  glacier::ScopedConnection m_translationChange;
};
} // namespace editor
