#pragma once

#include "Database/CommandSequence.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommandDraft.hpp"
#include "Editor/Map/Commands/CommandPicker.hpp"
#include "Editor/Map/Commands/EventFieldController.hpp"
#include "Editor/Map/Commands/MoveRouteDialog.hpp"
#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <utility>
#include <vector>

namespace editor {
class PluginCommandDialog;
class EventPageExtras;
class ShowTextForm;
class VariableOperandForm;
class ConditionalForm;
class MessageInputForm;
class ScriptPreviewDialog;

class EventCommandDialog final : public glacier::Dialog {
public:
  enum class CommitResult : std::uint8_t {
    Applied,
    Retry,
    Stale,
  };

  using CommitHandler = std::function<CommitResult(const rpgm::CommandSequence::Json&, rpgm::CommandSequence::Edit)>;

  void setChangeCommandVisible(bool visible) {
    if (m_change != nullptr) {
      m_change->setVisible(visible);
    }
  }

  void setCommitHandler(CommitHandler handler) {
    m_commit = std::move(handler);
  }

  EventCommandDialog();

  ~EventCommandDialog() override;

  [[nodiscard]] const ScriptPreviewDialog* scriptPreview() const {
    return m_scriptPreview.get();
  }

  void setPluginEditors(ore::script::CommandEditors editors) {
    m_pluginEditors = std::move(editors);
  }

  void setRouteContext(const MapState* map, const nlohmann::ordered_json& event, const nlohmann::ordered_json& page);
  void setTroopMembers(std::vector<std::string> names);

  void setSwitchSource(EventPageExtras* source) {
    m_switchSource = source;
  }

  void setMZ(bool mz) {
    m_mz = mz;
  }

  CommandPicker& commandPicker() {
    return m_window;
  }

  void open(const nlohmann::ordered_json& command, bool hasElse = false, std::string dialogue = {}, int movementStep = -1);

  [[nodiscard]] bool isMessage() const {
    return m_draft.type() == EventCode::Show_Text && m_mode == Mode::Message;
  }

  [[nodiscard]] bool isScrolling() const {
    return m_draft.type() == EventCode::Show_Scrolling_Text && m_mode == Mode::Scrolling;
  }

  [[nodiscard]] std::string_view dialogue() const;

  [[nodiscard]] bool batchEntry() const {
    return isMessage() && m_batch->isChecked();
  }

  [[nodiscard]] bool wantsElseBranch() const {
    return m_draft.type() == EventCode::Conditional_Branch && m_elseBranch->isChecked();
  }

  [[nodiscard]] const nlohmann::ordered_json& command() const {
    return m_draft.record();
  }

  AudioPicker& audioPicker() {
    return m_picker;
  }

  void layout(glacier::Rect viewport);
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  enum class PickerTarget : std::uint8_t {
    Destination,
    Variable,
    GameData,
  };

  enum class Mode {
    Text,
    Message,
    Scrolling,
    Switches,
    Variables,
    Conditional,
    MessageInput,
    SelfSwitch,
    Timer,
    Wait,
    Fields
  };

  struct FieldRow {
    glacier::JsonLayout* form{};
    glacier::Label* label{};
    glacier::SpinBox* spin{};
    glacier::PushButton* record{};
    glacier::Slider* slider{};
    glacier::ComboBox* combo{};
    glacier::CheckBox* check{};
    glacier::ScriptEditor* text{};
    glacier::Widget* active{};

    [[nodiscard]] std::array<glacier::Widget*, 5> controls() const {
      return {spin, record, combo, check, text};
    }
  };

  bool loadForm();
  bool addFieldRow();
  [[nodiscard]] bool usesVariableNames(const EventFieldController::Field& field) const;
  void updateSwitches();
  void useForm(bool enabled);
  void changeOption(int row, int option);
  void selectField(int row);
  void updateFields();
  void validateFields();
  void choose(int code);
  void cancelPress();
  void submit();
  void populate();
  void translate();
  void validate();
  void edit(std::string_view text);

  bool openPlugin(const nlohmann::ordered_json& item, bool fromPicker);
  void refreshPlugins();
  void refreshCommands();
  void choosePluginCommand();

  CommitHandler m_commit;
  ore::script::CommandEditors m_pluginEditors;
  std::unique_ptr<PluginCommandDialog> m_plugin;
  std::vector<ore::script::CommandRegistration> m_registrations;
  std::vector<size_t> m_commands;
  glacier::Widget* m_pluginRow{};
  glacier::Widget* m_pluginGroup{};
  glacier::ComboBox* m_plugins{};
  glacier::ComboBox* m_registered{};
  glacier::PushButton* m_openPlugin{};
  bool m_fromPicker{};
  rpgm::EventCommandDraft m_draft;
  bool m_hadElse{};
  EventFieldController m_controller{m_draft.record()};
  CommandPicker m_window;
  bool m_mz{};
  Mode m_mode = Mode::Fields;
  bool m_loading{};
  bool m_valid{};
  bool m_ready{};
  glacier::JsonLayout* m_form{};
  glacier::Widget* m_buttonRow{};
  glacier::Widget* m_assetRow{};
  glacier::Widget* m_bodyRow{};
  ShowTextForm* m_message{};
  glacier::CheckBox* m_batch{};
  [[nodiscard]] bool isScript() const;

  void previewScript();
  std::unique_ptr<ScriptPreviewDialog> m_scriptPreview;
  glacier::PushButton* m_run{};
  void previewScroll(bool enabled);
  void renderScroll(glacier::render::Renderer&, const glacier::Theme&);
  glacier::Widget *m_scrollGroup{}, *m_speedGroup{}, *m_stage{};
  glacier::ScriptEditor* m_scrollText{};
  glacier::SpinBox* m_speed{};
  glacier::CheckBox* m_noFast{};
  glacier::PushButton* m_preview{};
  std::string m_originalScroll;
  std::vector<size_t> m_lineStarts;
  std::chrono::steady_clock::time_point m_previousFrame;
  float m_distance{};
  bool m_fast{};

  glacier::Widget* m_fieldRows{};
  glacier::Widget* m_directFields{};
  glacier::Widget* m_windowPreview{};
  glacier::Slider* m_dragSlider{};
  glacier::Image m_windowSheet;
  glacier::Image m_windowImage;
  std::array<int, 3> m_windowTone{};
  glacier::Widget* m_waitRow{};
  glacier::PushButton* m_change{};
  glacier::Label* m_heading{};
  glacier::Label* m_bodyLabel{};
  glacier::Label* m_status{};
  glacier::ScriptEditor* m_body{};
  glacier::Label* m_framesLabel{};
  glacier::SpinBox* m_frames{};
  EventPageExtras* m_switchSource{};
  ObjectPicker m_objectPicker;
  std::optional<size_t> m_recordRow;
  glacier::HeaderedGroupBox* m_switchTargets{};
  VariableOperandForm* m_variables{};
  ConditionalForm* m_branch{};
  MessageInputForm* m_input{};
  PickerTarget m_pickerTarget{PickerTarget::Destination};
  glacier::Widget* m_operation{};
  glacier::Widget* m_selfTarget{};
  glacier::ComboBox* m_letter{};
  glacier::Widget* m_timerOperation{};
  glacier::Widget* m_timerTime{};
  glacier::RadioButton* m_start{};
  glacier::RadioButton* m_stop{};
  glacier::SpinBox* m_minutes{};
  glacier::SpinBox* m_seconds{};
  glacier::RadioButton* m_single{};
  glacier::RadioButton* m_range{};
  glacier::RadioButton* m_on{};
  glacier::RadioButton* m_off{};
  glacier::PushButton* m_pickSwitch{};
  glacier::SpinBox* m_singleId{};
  glacier::SpinBox* m_first{};
  glacier::SpinBox* m_last{};
  glacier::CheckBox* m_elseBranch{};
  glacier::TableView* m_table{};
  glacier::ListWidget* m_options{};
  std::vector<FieldRow> m_rows;
  bool m_direct{};
  bool m_fieldTemplateAvailable{true};
  glacier::ComboBox* m_pending{};
  std::string m_error;
  MoveRouteDialog m_route;
  ImagePicker m_images;
  glacier::PushButton* m_chooseImage{};
  AudioPicker m_picker;
  glacier::PushButton* m_chooseAudio{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::AbstractButton* m_pressed{};
  glacier::Vec2 m_pointer{};
  glacier::ScopedConnection m_translationChange;
};
} // namespace editor
