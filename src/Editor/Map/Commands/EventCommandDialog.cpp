#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Database/CommandSequence.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommandDraft.hpp"
#include "Database/EventCommands/ControlSelfSwitch.hpp"
#include "Database/EventCommands/ControlSwitches.hpp"
#include "Database/EventCommands/ControlTimer.hpp"
#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/EventCommands/ScrollingText.hpp"
#include "Database/EventCommands/Wait.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Checkerboard.hpp"
#include "Editor/Map/Commands/CommandReference.hpp"
#include "Editor/Map/Commands/ConditionalForm.hpp"
#include "Editor/Map/Commands/EventCommandDialog.ui.hpp"
#include "Editor/Map/Commands/EventCommandField.ui.hpp"
#include "Editor/Map/Commands/EventFieldController.hpp"
#include "Editor/Map/Commands/MessageInputForm.hpp"
#include "Editor/Map/Commands/PluginCommandDialog.hpp"
#include "Editor/Map/Commands/ShowTextForm.hpp"
#include "Editor/Map/Commands/VariableOperandForm.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Project/AudioCategory.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Scripting/GameScriptTypes.hpp"
#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "Editor/Scripting/Preview/ScriptPreviewDialog.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "Editor/Widgets/WindowSkinPriv.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include <array>
#include <cstddef>
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include <algorithm>
#include <format>
#include <memory>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
constexpr float SELECTOR_HEADER = 36.F;
constexpr float MV_SELECTOR_WIDTH = 280.F;
constexpr float MZ_SELECTOR_WIDTH = 440.F;

bool hideMember(const EventFieldController& controller, const EventFieldController::Field& field, const EventPageExtras* source) {
  return field.troopMember && !controller.fieldEnabled(field) && (source == nullptr || source->hideDisabledValues());
}

std::string optionText(const EventFieldController::Field& field, int id, const std::string& label) {
  if (field.literalOptions || (field.troopMember && id >= 0)) {
    return label;
  }

  return glacier::tr(label);
}

std::optional<AudioCategory> category(EventCode code) {
  switch (code) {
  case EventCode::Change_Battle_BGM:
  case EventCode::Change_Vehicle_BGM:
  case EventCode::Play_BGM:
    return AudioCategory::Bgm;
  case EventCode::Play_BGS:
    return AudioCategory::Bgs;
  case EventCode::Change_Victory_ME:
  case EventCode::Change_Defeat_ME:
  case EventCode::Play_ME:
    return AudioCategory::Me;
  case EventCode::Play_SE:
    return AudioCategory::Se;
  default:
    return {};
  }
}

size_t audioIndex(EventCode code) {
  return code == EventCode::Change_Vehicle_BGM ? 1 : 0;
}

std::string lines(const Json& choices) {
  std::string result;
  for (size_t i = 0; i < choices.size(); ++i) {
    if (i) {
      result += '\n';
    }

    result += choices[i].get_ref<const std::string&>();
  }

  return result;
}
} // namespace

void EventCommandDialog::updateFields() {
  for (size_t i = 0; i < m_controller.fields().size(); ++i) {
    const auto& field = m_controller.fields().at(i);
    const auto& value = m_controller.fieldValue(field);
    std::string text;
    if (value.is_string()) {
      text = value.get<std::string>();
    } else if (value.is_array()) {
      text = lines(value);
    } else if (value.is_boolean()) {
      text = value == true ? glacier::tr("Yes") : glacier::tr("No");
    } else if (rpgm::wholeNumber(value)) {
      text = std::to_string(value.get<int64_t>());
      for (const auto& [id, name] : field.options) {
        if (value == id) {
          text = optionText(field, id, name);
        }
      }
    }

    std::ranges::replace(text, '\n', ' ');
    auto label = field.key ? field.label : glacier::tr(field.label);
    m_table->setCellText(int(i), 0, label);
    m_table->setCellText(static_cast<int>(i), 1, hideMember(m_controller, field, m_switchSource) ? std::string{} : text);
  }
}

void EventCommandDialog::selectField(int row) {
  const bool previous = m_loading;
  m_loading = true;
  m_options->setVisible(false);
  m_body->setVisible(false);
  m_bodyLabel->setVisible(false);
  if (row >= 0 && static_cast<size_t>(row) < m_controller.fields().size()) {
    const auto& field = m_controller.fields().at(row);
    const auto& value = m_controller.fieldValue(field);
    const bool editable = m_controller.fieldEnabled(field);
    m_options->setEnabled(editable);
    m_body->setEnabled(editable);
    m_bodyLabel->setEnabled(editable);
    m_bodyLabel->setVisible(true);
    auto label = field.key ? field.label : glacier::tr(field.label);
    if (rpgm::wholeNumber(value) && field.options.empty()) {
      label += std::format("  ({} – {})", field.low, field.high);
    }

    m_bodyLabel->setText(label);
    if (hideMember(m_controller, field, m_switchSource)) {
      m_loading = previous;
      return;
    }

    if (!field.options.empty() || value.is_boolean()) {
      m_options->clear();
      m_options->setVisible(true);
      if (value.is_boolean()) {
        m_options->addItem(glacier::tr("No"));
        m_options->addItem(glacier::tr("Yes"));
        m_options->setCurrentRow(value == true ? 1 : 0);
      } else {
        for (const auto& [id, label] : field.options) {
          m_options->addItem(optionText(field, id, label));
          if (value == id) {
            m_options->setCurrentRow(m_options->count() - 1);
          }
        }
      }
    } else {
      m_body->setVisible(true);
      if (value.is_array()) {
        m_body->setText(lines(value));
      } else if (value.is_string()) {
        m_body->setText(value.get<std::string>());
      } else {
        m_body->setText(std::to_string(value.get<int64_t>()));
      }
    }
  }

  m_loading = previous;
}

void EventCommandDialog::validateFields() {
  m_error = m_controller.error();
  m_valid = m_error.empty();
}

bool EventCommandDialog::loadForm() {
  m_form = emplaceChild<glacier::JsonLayout>();
  m_form->factory().registerType<EllipsisButton>("EllipsisButton", "Buttons", "PushButton");
  m_form->factory().registerType<MessageInputForm>("MessageInputForm", "Events", "Widget");
  m_form->factory().registerType<ConditionalForm>("ConditionalForm", "Events", "Widget");
  m_form->factory().registerType<VariableOperandForm>("VariableOperandForm", "Events", "Widget");
  m_form->factory().registerType<ShowTextForm>("ShowTextForm", "Events", "Widget");
  FormBindings form(*m_form, "EventCommandDialog");
  if (!form.load<glacier::generated::EVENT_COMMAND_DIALOG>()) {
    return false;
  }

  form.bind(m_pluginRow, "pluginSelector");
  form.bind(m_pluginGroup, "registeredPluginGroup");
  form.bind(m_plugins, "registeredPlugin");
  form.bind(m_registered, "registeredCommand");
  form.bind(m_openPlugin, "openRegistered");
  form.bind(m_assetRow, "assetRow");
  form.bind(m_heading, "assetLabel");
  form.bind(m_chooseImage, "chooseImage");
  form.bind(m_chooseAudio, "chooseAudio");
  form.bind(m_directFields, "directFields");
  form.bind(m_windowPreview, "windowPreview");
  form.bind(m_fieldRows, "fieldRows");
  form.bind(m_table, "fields");
  form.bind(m_options, "options");
  form.bind(m_bodyLabel, "bodyLabel");
  form.bind(m_input, "messageInput");
  form.bind(m_branch, "conditional");
  form.bind(m_variables, "variableForm");
  form.bind(m_message, "showText");
  form.bind(m_batch, "batch");
  form.bind(m_scrollGroup, "scrollGroup");
  form.bind(m_speedGroup, "speedGroup");
  form.bind(m_scrollText, "scrollText");
  form.bind(m_stage, "scrollStage");
  form.bind(m_speed, "scrollSpeed");
  form.bind(m_preview, "scrollPreview");
  form.bind(m_noFast, "noFast");
  form.bind(m_bodyRow, "bodyRow");
  form.bind(m_body, "parameters");
  form.bind(m_waitRow, "numberRow0");
  form.bind(m_framesLabel, "numberLabel0");
  form.bind(m_frames, "number0");
  form.bind(m_switchTargets, "switchTargets");
  form.bind(m_operation, "operation");
  form.bind(m_selfTarget, "selfTarget");
  form.bind(m_letter, "selfLetter");
  form.bind(m_timerOperation, "timerOperation");
  form.bind(m_timerTime, "timerTime");
  form.bind(m_start, "timerStart");
  form.bind(m_stop, "timerStop");
  form.bind(m_minutes, "timerMinutes");
  form.bind(m_seconds, "timerSeconds");
  form.bind(m_single, "single");
  form.bind(m_range, "range");
  form.bind(m_on, "switchOn");
  form.bind(m_off, "switchOff");
  form.bind(m_first, "firstSwitch");
  form.bind(m_last, "lastSwitch");
  form.bind(m_singleId, "singleId");
  form.bind(m_pickSwitch, "pickSwitch");
  form.bind(m_elseBranch, "createElseBranch");
  form.bind(m_status, "status");
  form.bind(m_buttonRow, "footer");
  form.bind(m_run, "runScript");
  form.bind(m_change, "changeCommand");
  form.bind(m_buttons[0], "ok");
  form.bind(m_buttons[1], "cancel");
  if (!form.valid() || !m_message->ready() || !m_variables->ready() || !m_branch->ready() || !m_input->ready()) {
    return false;
  }

  auto* rows = m_fieldRows->setLayout<glacier::VBoxLayout>();
  rows->setMargins({});
  rows->setSpacing(m_form->rootWidget()->layout()->spacing());
  for (auto* widget : std::array<glacier::Widget*, 4>{m_table, m_options, m_body, m_bodyRow}) {
    widget->setSizePolicy(glacier::SizePolicy::ignored());
  }

  return true;
}

EventCommandDialog::EventCommandDialog()
: glacier::Dialog(glacier::tr("Event Command"))
, m_window([](int code) {
  return rpgm::EventCommandDraft::caption(code) + (rpgm::EventCommandDraft::hasSettings(code) ? "…" : "");
}) {
  setOpen(false);
  m_ready = loadForm();
  if (!m_ready) {
    return;
  }

  m_pluginRow->setVisible(false);
  m_plugins->currentIndexChanged.connect([this](int) {
    refreshCommands();
  });
  m_openPlugin->clicked.connect([this] {
    choosePluginCommand();
  });

  m_change->clicked.connect([this] {
    m_window.open(m_mz, m_draft.code());
  });

  m_window.presetSelected.connect([this](const Json& commands) {
    if (m_draft.picking()) {
      m_draft.record() = commands;
      submit();
    }
  });

  m_window.accepted.connect([this] {
    choose(m_window.selection());
  });

  m_window.rejected.connect([this] {
    if (m_draft.picking()) {
      reject();
    }
  });

  m_chooseImage->clicked.connect([this] {
    if (!m_chooseImage->isVisible()) {
      return;
    }

    const int row = m_table->selectedRow();
    if (row >= 0 && m_controller.hasImage(row)) {
      m_controller.openImage(row, m_images);
    } else {
      m_controller.openCommandImage(m_images);
    }
  });

  m_message->faceRequested.connect([this] {
    const auto& args = m_message->parameters();
    m_images.openFace(args.at(0).get<std::string>(), args.at(1).get<int>());
  });

  m_message->changed.connect([this] {
    if (!m_loading && isMessage()) {
      m_draft.parameters() = m_message->parameters();
      validate();
    }
  });

  m_batch->toggled.connect([this](bool) {
    if (!m_loading && isMessage()) {
      validate();
    }
  });

  m_images.accepted.connect([this] {
    if (isMessage()) {
      m_message->setFace(m_images.selectedImage(), m_images.faceIndex());
      return;
    }

    m_controller.acceptImage(m_images);
    populate();
  });

  m_chooseAudio->clicked.connect([this] {
    if (auto type = category(m_draft.type()); type && m_chooseAudio->isEnabled()) {
      m_picker.open(*type, m_draft.parameters().at(audioIndex(m_draft.type())));
    }
  });

  m_picker.accepted.connect([this] {
    m_draft.parameters().at(audioIndex(m_draft.type())) = m_picker.audio();
    populate();
  });

  finished.connect([this](glacier::DialogCode) {
    cancelPress();

    if (m_scriptPreview && m_scriptPreview->isOpen()) {
      m_scriptPreview->reject();
    }

    m_message->hidePopups();
    m_input->hidePopups();
    m_branch->hidePopups();
    m_plugins->hidePopup();
    m_registered->hidePopup();
    if (m_plugin && m_plugin->isOpen()) {
      m_plugin->setOpen(false);
    }

    m_letter->hidePopup();
    m_variables->hidePopups();
    if (m_objectPicker.isOpen()) {
      m_objectPicker.reject();
    }

    m_pending = nullptr;
    for (auto& row : m_rows) {
      row.combo->hidePopup();
    }

    m_window.setOpen(false);
    if (m_images.isOpen()) {
      m_images.reject();
    }

    if (m_picker.isOpen()) {
      m_picker.reject();
    }

    if (m_route.isOpen()) {
      m_route.reject();
    }
  });

  m_route.accepted.connect([this] {
    auto& args = m_draft.parameters();
    if (args.front() != m_route.target()) {
      args.front() = m_route.target();
    }

    args.at(1) = m_route.route();
    submit();
  });

  m_route.rejected.connect([this] {
    if (isOpen()) {
      reject();
    }
  });

  m_table->setHeaders({"", ""});
  m_table->setHeaderVisible(false);
  m_table->rowSelected.connect([this](int row) {
    if (!m_loading && !m_direct) {
      selectField(row);
    }
  });

  m_options->rowSelected.connect([this](int option) {
    changeOption(m_table->selectedRow(), option);
  });

  m_run->clicked.connect([this] {
    previewScript();
  });

  m_body->textChanged.connect([this](std::string_view text) {
    if (!m_loading && m_body->isEnabled()) {
      edit(text);
    }
  });

  m_frames->setRange(1, 9999);

  for (auto* spin : {m_singleId, m_first, m_last}) {
    spin->setRange(1, ObjectLimits::UNLIMITED);
  }

  m_frames->valueChanged.connect([this](int value) {
    if (!m_loading && m_mode == Mode::Wait) {
      WaitCommand wait;
      wait.duration = value;
      m_draft.update(wait);
    }
  });

  m_scrollText->setSizePolicy(glacier::SizePolicy::ignored());
  m_speed->setRange(1, 8);
  const auto updateScroll = [this](auto) {
    if (!m_loading && isScrolling()) {
      ShowScrollTextCommand scroll;
      scroll.speed = m_speed->value();
      scroll.noFast = m_noFast->isChecked();
      m_draft.update(scroll);
    }
  };

  m_speed->valueChanged.connect(updateScroll);
  m_noFast->toggled.connect(updateScroll);

  m_preview->clicked.connect([this] {
    previewScroll(!m_stage->isVisible());
  });

  m_input->changed.connect([this] {
    if (!m_loading && m_mode == Mode::MessageInput) {
      m_draft.parameters() = m_input->parameters();
      validate();
    }
  });

  m_branch->changed.connect([this] {
    if (!m_loading && m_mode == Mode::Conditional) {
      m_draft.parameters() = m_branch->parameters();
    }
  });

  m_variables->changed.connect([this] {
    if (!m_loading && m_mode == Mode::Variables) {
      m_draft.setVariableOperand(m_variables->command());
      updateSwitches();
    }
  });

  m_variables->chooseData.connect([this] {
    m_pickerTarget = PickerTarget::GameData;
    m_variables->openDataPicker(m_objectPicker, m_switchSource && m_switchSource->groupedObjects());
  });

  m_variables->chooseVariable.connect([this] {
    m_pickerTarget = PickerTarget::Variable;
    CommandReference::openControl(m_objectPicker, m_switchSource, m_variables->variableId(), true);
  });

  m_pickSwitch->clicked.connect([this] {
    m_pickerTarget = PickerTarget::Destination;
    CommandReference::openControl(m_objectPicker, m_switchSource, m_singleId->value(), m_mode == Mode::Variables);
  });

  m_objectPicker.accepted.connect([this] {
    if (m_recordRow) {
      const auto index = *m_recordRow;
      const auto& field = m_controller.fields().at(index);
      const int id = m_objectPicker.selectedId();
      const bool draft = usesVariableNames(field);
      if (field.record && m_controller.fieldEnabled(field) && (draft ? m_switchSource->variableNames().contains(id) : CommandReference::contains(m_controller.recordSource(*field.record), id))) {
        m_rows.at(index).spin->setValue(id);
      }
    } else if (m_pickerTarget == PickerTarget::GameData) {
      m_variables->acceptData(m_objectPicker.selectedId());
    } else if (m_pickerTarget == PickerTarget::Variable) {
      m_variables->setVariableId(m_objectPicker.selectedId());
    } else {
      m_singleId->setValue(m_objectPicker.selectedId());
    }
  });

  m_objectPicker.finished.connect([this](glacier::DialogCode) {
    if (m_recordRow) {
      m_recordRow.reset();
      if (m_direct) {
        useForm(false);
        useForm(true);
      }
    } else {
      updateSwitches();
    }
  });

  m_single->toggled.connect([this](bool) {
    updateSwitches();
  });

  m_singleId->valueChanged.connect([this](int) {
    updateSwitches();
  });

  m_first->valueChanged.connect([this](int id) {
    if (!m_loading && m_last->value() < id) {
      m_last->setValue(id);
    }

    updateSwitches();
  });

  m_last->valueChanged.connect([this](int) {
    updateSwitches();
  });

  m_elseBranch->setVisible(false);
  m_elseBranch->toggled.connect([this](bool enabled) {
    if (enabled && isOpen() && m_mode == Mode::Conditional) {
      validate();
    }
  });

  m_on->toggled.connect([this](bool on) {
    if (!m_loading && (m_mode == Mode::Switches || m_mode == Mode::SelfSwitch)) {
      m_draft.setSwitch(on ? ValueControl::ON : ValueControl::OFF);
    }
  });

  m_letter->setItems({"A", "B", "C", "D"});
  m_letter->currentIndexChanged.connect([this](int index) {
    if (!m_loading && m_mode == Mode::SelfSwitch && index >= 0 && index < 4) {
      ControlSelfSwitchCommand command(std::nullopt, m_draft.parameters());
      command.selfSw = static_cast<char>('A' + index);
      m_draft.update(command);
    }
  });

  m_minutes->setRange(0, 99);
  m_seconds->setRange(0, 59);
  const auto updateTimer = [this](int) {
    if (m_loading || m_mode != Mode::Timer) {
      return;
    }

    const bool running = m_start->isChecked();
    m_minutes->setEnabled(running);
    m_seconds->setEnabled(running);
    m_draft.setTimer(running ? TimerControl::Start : TimerControl::Stop, m_minutes->value(), m_seconds->value());
  };

  m_minutes->valueChanged.connect(updateTimer);
  m_seconds->valueChanged.connect(updateTimer);
  m_start->toggled.connect(updateTimer);
  m_buttons[0]->clicked.connect([this] {
    if (m_valid) {
      submit();
    }
  });

  m_buttons[1]->clicked.connect([this] {
    reject();
  });

  m_translationChange = glacier::translations().changed.connectScoped([this] {
    translate();
  });
}

bool EventCommandDialog::usesVariableNames(const EventFieldController::Field& field) const {
  return field.record == CommandReference::Kind::Variable && m_switchSource != nullptr && !m_switchSource->variableNames().empty();
}

void EventCommandDialog::setRouteContext(const MapState* map, const Json& event, const Json& page) {
  m_route.setContext(map, event, page);
  m_controller.setMap(map, event);

  if (m_branch != nullptr) {
    m_branch->setMap(map, event);
  }

  if (m_variables != nullptr) {
    m_variables->setMap(map, event);
  }
}

void EventCommandDialog::setTroopMembers(std::vector<std::string> names) {
  m_controller.setTroopMembers(names);
  if (m_branch != nullptr) {
    m_branch->setTroopMembers(names);
  }

  if (m_variables != nullptr) {
    m_variables->setTroopMembers(std::move(names));
  }
}

void EventCommandDialog::updateSwitches() {
  const bool variables = m_mode == Mode::Variables;
  if (m_loading || (!variables && m_mode != Mode::Switches)) {
    return;
  }

  const bool single = m_single->isChecked();
  m_first->setEnabled(!single);
  m_last->setEnabled(!single);
  const auto target = CommandReference::controlCaption(m_switchSource, m_singleId->value(), variables);
  m_pickSwitch->setVisible(target.has_value());
  m_pickSwitch->setEnabled(single);
  m_singleId->setVisible(!target);
  m_singleId->setEnabled(single);
  m_pickSwitch->setText(target.value_or(std::string{}));

  const int first = single ? m_singleId->value() : m_first->value();
  const int last = single ? first : m_last->value();
  m_valid = m_draft.setControlRange(first, last);
  if (variables) {
    const auto operand = CommandReference::controlCaption(m_switchSource, m_variables->variableId(), true);
    m_variables->setVariableLabel(operand.value_or(std::string{}));

    if (!m_valid) {
      m_error = trNoop("Last variable must be at least the first.");
    } else if (!m_draft.validRandomRange()) {
      m_valid = false;
      m_error = trNoop("Maximum must be at least the minimum.");
    }
  }

  validate();
}

bool EventCommandDialog::addFieldRow() {
  FieldRow row;
  row.form = m_fieldRows->emplaceChild<glacier::JsonLayout>();
  row.form->factory().registerNative<EllipsisButton>();
  row.form->setVisible(false);
  FormBindings form(*row.form, "EventCommandField");
  if (!form.load<glacier::generated::EVENT_COMMAND_FIELD>()) {
    return false;
  }

  form.bind(row.label, "label");
  form.bind(row.slider, "toneSlider");
  form.bind(row.spin, "integer");
  form.bind(row.record, "record");
  form.bind(row.combo, "choice");
  form.bind(row.check, "flag");
  form.bind(row.text, "string");
  if (!form.valid()) {
    return false;
  }

  row.text->setLineNumbersVisible(false);
  row.text->setSizePolicy(glacier::SizePolicy::ignored());
  m_fieldRows->layout()->addWidget(row.form);
  const auto i = m_rows.size();
  row.record->clicked.connect([this, i] {
    if (m_direct && m_controller.hasImage(i)) {
      m_controller.openImage(i, m_images);
      return;
    }

    if (!m_direct || i >= m_controller.fields().size() || m_rows.at(i).active != m_rows.at(i).record) {
      return;
    }

    const auto& field = m_controller.fields().at(i);
    if (field.record && m_controller.fieldEnabled(field)) {
      m_recordRow = i;
      const int id = m_rows.at(i).spin->value();
      if (usesVariableNames(field)) {
        m_switchSource->openControlPicker(m_objectPicker, id, true);
      } else {
        CommandReference::open(m_objectPicker, m_controller.recordSource(*field.record), id, m_switchSource != nullptr && m_switchSource->groupedObjects());
      }
    }
  });

  row.slider->setRange(-255, 255);
  row.slider->setIntegralValues(true);
  row.slider->setFormat("%.0f");
  row.slider->valueChanged.connect([spin = row.spin](float value) {
    spin->setValue(static_cast<int>(value));
  });

  row.spin->valueChanged.connect([this, i](int value) {
    if (m_loading || !m_direct || i >= m_controller.fields().size()) {
      return;
    }

    if (!m_controller.fieldEnabled(m_controller.fields().at(i))) {
      return;
    }

    if (m_rows.at(i).slider->isVisible()) {
      m_rows.at(i).slider->setValue(static_cast<float>(value));
    }

    m_controller.setNumber(m_controller.fields().at(i), value);
    updateFields();
    validateFields();
    validate();
  });

  row.check->toggled.connect([this, i](bool checked) {
    if (!m_loading && m_direct && i < m_controller.fields().size()) {
      changeOption(int(i), checked ? 1 : 0);
    }
  });

  row.combo->currentIndexChanged.connect([this, i](int option) {
    if (!m_loading && m_direct && i < m_controller.fields().size()) {
      changeOption(int(i), option);
    }
  });

  row.text->textChanged.connect([this, i](std::string_view text) {
    if (m_loading || !m_direct || i >= m_controller.fields().size()) {
      return;
    }

    m_controller.parameter(m_controller.fields().at(i)) = std::string(text);
    updateFields();
    validateFields();
    validate();
  });

  m_rows.push_back(row);
  return true;
}

void EventCommandDialog::useForm(bool enabled) {
  if (enabled == m_direct) {
    return;
  }

  // Cache one form per active field. A missing template still leaves the
  // scrollable parameter list and its value editor available.
  if (enabled) {
    if (!m_fieldTemplateAvailable) {
      return;
    }

    while (m_rows.size() < m_controller.fields().size()) {
      if (!addFieldRow()) {
        m_fieldTemplateAvailable = false;
        return;
      }
    }
  }

  m_direct = enabled;
  m_pending = nullptr;
  if (!enabled) {
    m_fieldRows->setVisible(false);
    for (auto& row : m_rows) {
      row.form->setVisible(false);
      row.combo->hidePopup();
      row.label->setVisible(false);
      for (auto* widget : row.controls()) {
        widget->setFocused(false);
        widget->setObjectName({});
        widget->setVisible(false);
      }
    }

    if (m_mode == Mode::Fields) {
      m_table->setVisible(m_controller.fields().size() > 1);
      selectField(m_table->selectedRow());
    }

    return;
  }

  const bool focused = m_table->isFocused() || m_options->isFocused() || m_body->isFocused();
  for (glacier::Widget* item : std::array<glacier::Widget*, 4>{m_table, m_body, m_bodyLabel, m_options}) {
    item->setFocused(false);
    item->setVisible(false);
  }

  m_fieldRows->setVisible(true);
  m_loading = true;
  for (size_t i = 0; i < m_controller.fields().size(); ++i) {
    auto& row = m_rows[i];
    row.form->setVisible(true);
    const auto& field = m_controller.fields().at(i);
    const auto& value = m_controller.fieldValue(field);
    const auto label = field.key ? field.label : glacier::tr(field.label);
    row.label->setText(label);
    row.label->setVisible(!value.is_boolean());
    const bool slider = m_controller.hasSlider(field);
    row.slider->setVisible(slider);
    if (slider) {
      row.slider->setRange(static_cast<float>(field.low), static_cast<float>(field.high));
      row.slider->setValue(static_cast<float>(value.get<int>()));
    }

    if (value.is_boolean()) {
      row.check->setText(label);
      row.check->setChecked(value == true);
      row.active = row.check;
    } else if (!field.options.empty()) {
      std::vector<std::string> names;
      int current = 0;
      for (const auto& [id, name] : field.options) {
        if (value == id) {
          current = int(names.size());
        }

        names.push_back(optionText(field, id, name));
      }

      if (hideMember(m_controller, field, m_switchSource)) {
        names.clear();
      }

      row.combo->setItems(std::move(names));
      row.combo->setCurrentIndex(current);
      row.active = row.combo;
    } else if (value.is_string()) {
      row.text->setText(value.get<std::string>());
      row.active = row.text;
    } else {
      row.spin->setRange(field.low, field.high);
      row.spin->setValue(value.get<int>());
      row.active = row.spin;
      if (field.record) {
        const bool draft = usesVariableNames(field);
        const auto caption = draft ? std::optional{m_switchSource->controlLabel(row.spin->value(), true)} : CommandReference::caption(m_controller.recordSource(*field.record), row.spin->value());
        if (caption) {
          if (*field.record == CommandReference::Kind::PartyTarget) {
            row.label->setText(glacier::tr("Target"));
          } else if (*field.record == CommandReference::Kind::EquipmentItem) {
            row.label->setText(glacier::tr("Equipment"));
          }

          row.record->setText(*caption);
          row.active = row.record;
        }
      }
    }

    const bool editable = m_controller.fieldEnabled(field);
    row.active->setEnabled(editable);
    row.label->setEnabled(editable);
    row.label->setBuddy(row.active);
    row.active->setObjectName("field" + std::to_string(i));
    const bool image = m_controller.hasImage(i);
    if (image) {
      row.record->setText(glacier::tr("Choose Image"));
      row.record->setObjectName("image" + std::to_string(i));
      row.record->setEnabled(editable);
    }

    for (auto* widget : row.controls()) {
      widget->setVisible(widget == row.active || (image && widget == row.record));
      widget->setFocused(widget == row.active && editable && focused && static_cast<int>(i) == m_table->selectedRow());
    }
  }

  m_loading = false;
}

void EventCommandDialog::changeOption(int row, int option) {
  if (m_loading || row < 0 || option < 0 || static_cast<size_t>(row) >= m_controller.fields().size()) {
    return;
  }

  const bool direct = m_direct;
  if (direct) {
    useForm(false);
  }

  m_controller.select(row, option);

  m_loading = true;
  m_table->clearRows();
  for (size_t i = 0; i < m_controller.fields().size(); ++i) {
    m_table->addRow({"", ""});
  }

  m_table->setSelectedRow(row);
  m_loading = false;
  updateFields();
  validateFields();
  validate();
  if (direct) {
    m_table->setFocused(true);
    useForm(true);
  }
}

std::string_view EventCommandDialog::dialogue() const {
  return isScrolling() ? m_scrollText->text() : m_message->text();
}

bool EventCommandDialog::isScript() const {
  return m_mode == Mode::Text && (m_draft.type() == EventCode::Script || m_draft.type() == EventCode::Next_Script);
}

void EventCommandDialog::previewScript() {
  if (!isOpen() || m_loading || m_draft.picking() || !isScript() || m_window.isOpen() || (m_plugin && m_plugin->isOpen()) || !m_body->isVisible()) {
    return;
  }

  if (!m_scriptPreview) {
    m_scriptPreview = std::make_unique<ScriptPreviewDialog>();
    m_scriptPreview->locationRequested.connect([this](int line, int column) {
      m_body->goToLocation(static_cast<std::size_t>(line), static_cast<std::size_t>(column));
    });
  }

  if (m_scriptPreview->isOpen()) {
    return;
  }

  if (!m_scriptPreview->ready()) {
    m_status->setText(glacier::tr("Could not load the script preview layout."));
    return;
  }

  // The current draft is the entire input. Preview never commits an event edit.
  constexpr int width = 816;
  constexpr int height = 624;
  const auto version = m_mz ? ScriptPreview::Version::MZ : ScriptPreview::Version::MV;
  m_body->hideCompletion();
  auto result = ScriptPreview::debug(m_body->text(), version, width, height);
  if (m_scriptPreview->show(std::move(result), version, width, height)) {
    m_body->setFocused(false);
    m_run->setFocused(false);
  }
}

void EventCommandDialog::previewScroll(bool enabled) {
  m_scrollText->setVisible(!enabled);
  m_stage->setVisible(enabled);
  m_preview->setText(enabled ? glacier::tr("Edit") : glacier::tr("Preview…"));
  m_fast = false;
  m_lineStarts.clear();
  if (!enabled) {
    return;
  }

  const auto text = m_scrollText->text();
  m_lineStarts.push_back(0);
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\n') {
      m_lineStarts.push_back(i + 1);
    }
  }

  m_distance = 0;
  m_previousFrame = std::chrono::steady_clock::now();
}

void EventCommandDialog::renderScroll(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  const auto now = std::chrono::steady_clock::now();
  const float delta = std::chrono::duration<float>(now - m_previousFrame).count();
  m_previousFrame = now;
  // MV and MZ advance by half the speed per 60 Hz tick. Fast forward triples it.
  m_distance += delta * 30.f * m_speed->value() * (m_fast && !m_noFast->isChecked() ? 3.f : 1.f);
  const auto box = m_stage->geometry();
  const float line = renderer.measureText("Mg").height + 5;
  if (m_distance > box.height + line * m_lineStarts.size()) {
    previewScroll(false);
    return;
  }

  const auto text = m_scrollText->text();
  float y = box.bottom() - m_distance;
  renderer.pushClipRect(box);
  renderer.drawRectFilled(box, theme.palette.surface, 6);
  size_t first = size_t(glacier::util::max(0.f, (box.y - y) / line));
  y += first * line;
  for (size_t i = first; i < m_lineStarts.size() && y < box.bottom(); ++i, y += line) {
    const size_t end = i + 1 == m_lineStarts.size() ? text.size() : m_lineStarts[i + 1] - 1;
    renderer.drawText({box.x + 8, y}, text.substr(m_lineStarts[i], end - m_lineStarts[i]), theme.palette.textPrimary);
  }

  renderer.popClipRect();
}

EventCommandDialog::~EventCommandDialog() = default;

bool EventCommandDialog::openPlugin(const Json& item, bool fromPicker) {
  if (!m_pluginEditors.open) {
    return false;
  }

  if (!m_plugin) {
    m_plugin = std::make_unique<PluginCommandDialog>();
    m_plugin->finished.connect([this](glacier::DialogCode result) {
      if (result == glacier::DialogCode::Accepted) {
        m_draft.record() = m_plugin->command();
        submit();
      } else if (m_plugin->returningToStandard()) {
        m_draft.record() = m_plugin->command();
        populate();
      } else if (!m_fromPicker) {
        reject();
      }
    });
  }

  m_fromPicker = fromPicker;
  return m_plugin->open(item, m_pluginEditors.open);
}

void EventCommandDialog::refreshPlugins() {
  using ore::script::CommandEngine;
  m_pluginRow->setVisible(false);
  m_registrations.clear();
  m_commands.clear();
  m_plugins->setItems({});
  m_registered->setItems({});
  if ((m_draft.type() != EventCode::Plugin_Command_del_MV && m_draft.type() != EventCode::Plugin_Command_del_MZ) || !m_pluginEditors.open || !m_pluginEditors.list) {
    return;
  }

  const auto engine = m_draft.type() == EventCode::Plugin_Command_del_MV ? CommandEngine::MV : CommandEngine::MZ;
  m_registrations = m_pluginEditors.list(engine);
  std::erase_if(m_registrations, [engine](const auto& entry) {
    return !entry.supports(engine);
  });
  if (m_registrations.empty()) {
    return;
  }

  std::ranges::sort(m_registrations, [engine](const auto& left, const auto& right) {
    if (engine == CommandEngine::MZ && left.plugin != right.plugin) {
      return left.plugin < right.plugin;
    }

    return std::tie(left.name, left.command) < std::tie(right.name, right.command);
  });

  m_pluginRow->setVisible(true);
  m_pluginGroup->setVisible(engine == CommandEngine::MZ);
  if (engine == CommandEngine::MZ) {
    std::vector<std::string> names;
    int selected = 0;
    for (const auto& entry : m_registrations) {
      if (names.empty() || names.back() != entry.plugin) {
        names.push_back(entry.plugin);
      }

      if (entry.matches(m_draft.record())) {
        selected = static_cast<int>(names.size()) - 1;
      }
    }

    m_plugins->setItems(std::move(names));
    m_plugins->setCurrentIndex(selected);
  }

  refreshCommands();
}

void EventCommandDialog::refreshCommands() {
  m_commands.clear();
  std::vector<std::string> names;
  int selected = 0;
  for (size_t index = 0; index < m_registrations.size(); ++index) {
    const auto& entry = m_registrations.at(index);
    if (m_draft.type() == EventCode::Plugin_Command_del_MZ && entry.plugin != m_plugins->currentText()) {
      continue;
    }

    if (entry.matches(m_draft.record())) {
      selected = static_cast<int>(names.size());
    }

    m_commands.push_back(index);
    names.push_back(entry.name == entry.command ? entry.command : std::format("{} ({})", entry.name, entry.command));
  }

  m_registered->setItems(std::move(names));
  m_registered->setCurrentIndex(selected);
  m_openPlugin->setEnabled(!m_commands.empty());
}

void EventCommandDialog::choosePluginCommand() {
  using ore::script::CommandEngine;
  const int index = m_registered->currentIndex();
  if (index < 0 || static_cast<size_t>(index) >= m_commands.size()) {
    return;
  }

  const auto engine = m_draft.type() == EventCode::Plugin_Command_del_MV ? CommandEngine::MV : CommandEngine::MZ;
  const auto entry = m_registrations.at(m_commands.at(static_cast<size_t>(index)));
  const auto available = m_pluginEditors.list ? m_pluginEditors.list(engine) : std::vector<ore::script::CommandRegistration>{};
  const bool current = std::ranges::any_of(available, [&](const auto& candidate) {
    return candidate.command == entry.command && candidate.plugin == entry.plugin && candidate.name == entry.name && candidate.source.lock() == entry.source.lock();
  });

  if (!current || !openPlugin(entry.draft(m_draft.record(), engine), true)) {
    refreshPlugins();
    m_status->setText(glacier::tr("This editor is unavailable. You can still edit the command here."));
  }
}

void EventCommandDialog::open(const Json& command, bool hasElse, std::string dialogue, int movementStep) {
  m_windowImage = {};
  m_windowSheet = {};
  if (!m_ready) {
    return;
  }

  cancelPress();
  m_loading = true;
  m_originalScroll = command.is_object() && command.contains("code") && command.at("code") == magic_enum::enum_integer(EventCode::Show_Scrolling_Text) ? std::exchange(dialogue, {}) : std::string{};
  m_scrollText->setText(m_originalScroll);
  if (m_scriptPreview && m_scriptPreview->isOpen()) {
    m_scriptPreview->reject();
  }

  m_message->reset(std::move(dialogue));
  m_batch->setChecked(false);
  m_loading = false;
  m_elseBranch->setChecked(hasElse);
  useForm(false);
  if (m_objectPicker.isOpen()) {
    m_objectPicker.reject();
  }

  if (m_images.isOpen()) {
    m_images.reject();
  }

  if (m_picker.isOpen()) {
    m_picker.reject();
  }

  if (m_route.isOpen()) {
    m_route.reject();
  }

  m_draft.open(command);
  m_hadElse = hasElse;
  m_controller.reset();
  m_window.setOpen(false);
  if (m_plugin && m_plugin->isOpen()) {
    m_plugin->setOpen(false);
  }

  setOpen(true);
  if ((m_draft.type() == EventCode::Plugin_Command_del_MV || m_draft.type() == EventCode::Plugin_Command_del_MZ) && openPlugin(m_draft.record(), false)) {
    return;
  }

  if (m_draft.picking()) {
    m_window.open(m_mz);
    return;
  }

  populate();
  if (m_route.isOpen() && movementStep >= 0) {
    m_route.selectStep(movementStep);
  }
}

void EventCommandDialog::choose(int code) {
  if (code == m_draft.code()) {
    return;
  }

  const bool fresh = !m_draft.hasDraft(code);
  if (!m_draft.picking() && fresh) {
    if (isMessage() && code == magic_enum::enum_integer(EventCode::Show_Scrolling_Text)) {
      m_scrollText->setText(std::string(dialogue()));
    } else if (isScrolling() && code == magic_enum::enum_integer(EventCode::Show_Text)) {
      m_message->reset(std::string(dialogue()));
      m_batch->setChecked(m_message->multiplePages());
    }
  }

  // Closing the direct form reads the selected row from the previous command.
  useForm(false);
  if (!m_draft.select(code, m_mz)) {
    return;
  }

  if (fresh && (m_draft.type() == EventCode::Change_Actor_Images || m_draft.type() == EventCode::Change_Vehicle_Image)) {
    EventFieldController::useTargetImages(m_draft.type(), m_draft.parameters());
  }

  if (rpgm::EventCommandDraft::immediate(code)) {
    submit();
  } else {
    populate();
  }
}

void EventCommandDialog::submit() {
  if (m_commit) {
    rpgm::CommandSequence::Edit edit{.batch = batchEntry(), .withElse = wantsElseBranch()};
    if (isMessage() || isScrolling()) {
      edit.message = dialogue();
    }

    if (m_draft.type() == EventCode::Set_Movement_Route) {
      edit.movement = &m_route.draft();
    }

    const auto result = m_commit(m_draft.record(), edit);
    if (result == CommitResult::Stale) {
      reject();
      return;
    }

    if (result == CommitResult::Retry) {
      if (m_draft.picking()) {
        m_window.open(m_mz);
        return;
      }

      if (rpgm::EventCommandDraft::immediate(m_draft.code()) || m_draft.type() == EventCode::Set_Movement_Route || m_draft.type() == EventCode::Plugin_Command_del_MV ||
          m_draft.type() == EventCode::Plugin_Command_del_MZ) {
        populate();
      }

      m_status->setText(m_hadElse && m_draft.type() == EventCode::Conditional_Branch && !wantsElseBranch() ? glacier::tr("Keep the Else branch or remove its commands first.")
                                                                                                           : glacier::tr("Cannot apply this edit. Keep branches that contain commands."));
      return;
    }
  }

  accept();
}

void EventCommandDialog::populate() {
  useForm(false);
  refreshPlugins();
  m_loading = true;
  const Json args = std::as_const(m_draft).parameters();
  if (m_draft.type() == EventCode::Set_Movement_Route) {
    if (const auto target = rpgm::movementRouteTarget(args)) {
      m_route.setMZ(m_mz);
      m_route.open(args.at(1), target);
      if (m_route.isOpen()) {
        m_loading = false;
        return;
      }
    }
  }

  const bool branch = m_draft.type() == EventCode::Conditional_Branch && m_branch->load(args, m_switchSource, m_mz);
  m_branch->setVisible(branch);
  const bool input = m_input->load(m_draft.code(), args, m_switchSource);
  m_input->setVisible(input);
  const bool available = input || branch || m_draft.hasValidParameters(ObjectLimits::UNLIMITED);
  if (input) {
    m_mode = Mode::MessageInput;
  } else if (branch) {
    m_mode = Mode::Conditional;
  } else if (!available) {
    m_mode = Mode::Fields;
  } else {
    switch (m_draft.type()) {
    case EventCode::Show_Scrolling_Text:
      m_mode = Mode::Scrolling;
      break;
    case EventCode::Show_Text:
      m_mode = Mode::Message;
      break;
    case EventCode::Control_Variables:
      m_mode = Mode::Variables;
      break;
    case EventCode::Control_Switches:
      m_mode = Mode::Switches;
      break;
    case EventCode::Control_Self_Switch:
      m_mode = Mode::SelfSwitch;
      break;
    case EventCode::Control_Timer:
      m_mode = Mode::Timer;
      break;
    case EventCode::Wait:
      m_mode = Mode::Wait;
      break;
    default:
      m_mode = Mode::Text;
      break;
    }
  }

  m_controller.load(available ? -1 : m_draft.code(), m_mz);
  m_table->setEnabled(true);
  m_options->setVisible(false);
  m_table->clearRows();

  m_table->setVisible(m_controller.fields().size() > 1);
  for (size_t i = 0; i < m_controller.fields().size(); ++i) {
    m_table->addRow({"", ""});
  }

  m_chooseImage->setVisible(m_controller.hasCommandImage());
  const bool message = m_mode == Mode::Message;
  m_scrollGroup->setVisible(isScrolling());
  m_speedGroup->setVisible(isScrolling());
  m_noFast->setVisible(isScrolling());
  if (isScrolling()) {
    const ShowScrollTextCommand scroll(std::nullopt, args);
    m_speed->setValue(scroll.speed);
    m_noFast->setChecked(scroll.noFast);
    previewScroll(false);
  }

  m_message->setVisible(message);
  m_batch->setVisible(message);
  if (message) {
    m_message->load(args, m_mz);
  }

  m_body->setEnabled(true);
  m_bodyLabel->setEnabled(true);
  m_body->setVisible(m_mode == Mode::Text);
  m_bodyLabel->setVisible(false);
  m_body->setLineNumbersVisible(isScript());
  m_run->setVisible(isScript());
  if (isScript()) {
    ore::script::configureGameScript(*m_body, m_mz);
  } else {
    m_body->setLanguage({});
  }

  if (m_body->isVisible()) {
    m_body->setText(args.at(0).get<std::string>());
  }

  const bool switches = m_mode == Mode::Switches;
  const bool variables = m_mode == Mode::Variables;
  m_variables->setVisible(variables);
  if (variables) {
    const ControlVariables control(std::nullopt, args);
    m_variables->load(control, CommandReference::controlCaption(m_switchSource, control.start, true).has_value(), m_mz);
  }

  m_waitRow->setVisible(m_mode == Mode::Wait);
  if (m_mode == Mode::Wait) {
    m_frames->setValue(WaitCommand(std::nullopt, args).duration);
  }

  m_switchTargets->setVisible(switches || variables);
  const bool self = m_mode == Mode::SelfSwitch;
  const bool timer = m_mode == Mode::Timer;
  m_selfTarget->setVisible(self);
  m_operation->setVisible(switches || self);
  if (self) {
    const ControlSelfSwitchCommand command(std::nullopt, args);
    m_letter->setCurrentIndex(command.selfSw.front() - 'A');
    (command.turnOff == ValueControl::ON ? m_on : m_off)->setChecked(true);
  }

  m_timerOperation->setVisible(timer);
  m_timerTime->setVisible(timer);
  if (timer) {
    const ControlTimerCommand command(std::nullopt, args);
    const int seconds = command.seconds;
    const bool running = command.control == TimerControl::Start;
    (running ? m_start : m_stop)->setChecked(true);
    m_minutes->setEnabled(running);
    m_seconds->setEnabled(running);
    m_minutes->setValue(seconds / 60);
    m_seconds->setValue(seconds % 60);
  }

  if (switches || variables) {
    m_singleId->setValue(args.at(0).get<int>());
    m_first->setValue(args.at(0).get<int>());
    m_last->setValue(args.at(1).get<int>());
    (args.at(0) == args.at(1) ? m_single : m_range)->setChecked(true);
    if (switches) {
      const ControlSwitches command(std::nullopt, args);
      (command.turnOff == ValueControl::ON ? m_on : m_off)->setChecked(true);
    }
  }

  m_elseBranch->setVisible(m_draft.type() == EventCode::Conditional_Branch);
  m_valid = true;
  if (m_mode == Mode::Fields) {
    m_table->setSelectedRow(0);
    selectField(m_table->selectedRow());
    validateFields();
  }

  m_loading = false;
  updateSwitches();
  translate();
  for (auto* widget : glacier::FocusChain(*this).tabStops()) {
    widget->setFocused(false);
  }

  if (isScrolling()) {
    m_scrollText->setFocused(true);
  } else if (input) {
    m_input->focusCurrent();
  } else if (branch) {
    m_branch->focusCurrent();
  } else if (message) {
    m_message->focusText();
  } else if (m_table->isVisible()) {
    m_table->setFocused(true);
  } else if (m_options->isVisible()) {
    m_options->setFocused(true);
  } else if (m_body->isVisible()) {
    m_body->setFocused(true);
  } else if (m_mode == Mode::Wait) {
    m_frames->setFocused(true);
  } else if (self) {
    m_letter->setFocused(true);
  } else if (timer) {
    (m_start->isChecked() ? m_start : m_stop)->setFocused(true);
  } else if (switches || variables) {
    (m_single->isChecked() ? m_single : m_range)->setFocused(true);
  } else if (m_chooseAudio->isVisible()) {
    m_chooseAudio->setFocused(true);
  }
}

void EventCommandDialog::edit(std::string_view text) {
  if (m_mode == Mode::Fields) {
    const int row = m_table->selectedRow();
    if (row < 0 || static_cast<size_t>(row) >= m_controller.fields().size()) {
      return;
    }

    if (!m_controller.edit(row, text)) {
      m_valid = false;
      m_error = trNoop("Enter a whole number in the allowed range.");
      m_table->setEnabled(false);
      validate();
      return;
    }

    m_table->setEnabled(true);
    updateFields();
    validateFields();
  } else {
    m_draft.parameters().at(0) = std::string(text);
  }

  validate();
}

void EventCommandDialog::translate() {
  if (m_draft.picking() || m_route.isOpen()) {
    return;
  }

  useForm(false);
  const bool flashColor = m_draft.type() == EventCode::Flash_Screen && std::as_const(m_draft).parameters().size() == 1;
  setTitle(flashColor ? glacier::tr("Flash Color") : rpgm::EventCommandDraft::caption(m_draft.code()));
  m_change->setText(glacier::tr("Change Command…"));
  m_heading->setVisible(category(m_draft.type()).has_value() || m_chooseImage->isVisible());
  m_heading->setText(glacier::tr("Audio"));
  if (m_chooseImage->isVisible()) {
    m_heading->setText(m_draft.type() == EventCode::Change_Battle_Back ? glacier::tr("Battle Background") : glacier::tr("Image"));
  }

  m_chooseImage->setText(m_draft.type() == EventCode::Change_Battle_Back ? glacier::tr("Choose Images") : glacier::tr("Choose Image"));
  m_chooseAudio->setText(glacier::tr("Choose Audio"));
  if (m_mode == Mode::Fields) {
    updateFields();
    const auto row = m_table->selectedRow();
    if (row >= 0) {
      const auto& field = m_controller.fields().at(row);
      auto label = field.key ? field.label : glacier::tr(field.label);
      if (rpgm::wholeNumber(m_controller.fieldValue(field)) && field.options.empty()) {
        label += std::format("  ({} – {})", field.low, field.high);
      }

      m_bodyLabel->setText(label);
      if (m_options->isVisible()) {
        selectField(row);
      }
    }
  } else if (isMessage()) {
    m_message->translate();
  }

  m_elseBranch->setText(glacier::tr("Create Else Branch"));
  m_framesLabel->setText(glacier::tr("Frames"));
  if (isScrolling()) {
    m_preview->setText(m_stage->isVisible() ? glacier::tr("Edit") : glacier::tr("Preview…"));
  }

  if (m_mode == Mode::MessageInput) {
    m_input->translate();
  }

  if (m_mode == Mode::Conditional) {
    m_branch->translate();
  }

  m_switchTargets->setTitle(m_mode == Mode::Variables ? glacier::tr("Variable") : glacier::tr("Switch"));
  if (m_mode == Mode::Variables) {
    m_variables->translate(m_mz);
  }

  m_buttons[0]->setText(glacier::tr("OK"));
  m_buttons[1]->setText(glacier::tr("Cancel"));
  validate();
}

void EventCommandDialog::validate() {
  if (m_mode == Mode::MessageInput) {
    m_error = m_input->error();
    m_valid = m_error.empty();
  }

  if (isMessage()) {
    m_valid = batchEntry() || !m_message->edited() || !m_message->multiplePages();
    if (!m_valid) {
      m_error = trNoop("Enable Batch Entry to split dialogue every four lines.");
    }
  }

  m_buttons[0]->setEnabled(m_valid);
  m_change->setEnabled(m_mode == Mode::Fields ? m_table->isEnabled() : m_valid);

  const auto& args = std::as_const(m_draft).parameters();
  const auto index = audioIndex(m_draft.type());
  m_chooseAudio->setVisible(category(m_draft.type()).has_value());
  m_chooseAudio->setEnabled(m_chooseAudio->isVisible() && m_valid && args.is_array() && args.size() > index && args.at(index).is_object());
  std::string hint;
  if (!m_valid) {
    hint = m_mode == Mode::Switches ? trNoop("Last switch must be at least the first.") : m_error;
  } else if (m_mode == Mode::Wait) {
    hint = trNoop("60 frames = 1 second");
  } else if (isScript()) {
    hint = trNoop("Press F5 to preview the script.");
  } else if (m_mode == Mode::Text && m_draft.type() != EventCode::Label && m_draft.type() != EventCode::Jump_To_Label && m_draft.type() != EventCode::Plugin_Command_del_MV) {
    hint = trNoop("Enter starts a new line.");
  }

  if (m_mode == Mode::Fields && m_valid) {
    if (m_chooseAudio->isEnabled()) {
      const auto& audio = args.at(index);
      const auto name = audio.find("name");
      m_status->setText({});
      m_chooseAudio->setText(name != audio.end() && name->is_string() && !name->get_ref<const std::string&>().empty() ? name->get<std::string>() : glacier::tr("(None)"));
      return;
    }

    if (m_controller.fields().empty()) {
      hint = rpgm::EventCommandDraft::immediate(m_draft.code()) ? trNoop("No settings are required.") : trNoop("Unsupported settings are preserved.");
    }

    if (m_draft.type() == EventCode::Show_Choices) {
      hint = trNoop("Choices start at 0. Use −1 for none and −2 for a cancel branch.");
    }
  }

  m_status->setText(hint.empty() ? std::string{} : glacier::tr(hint));
}

void EventCommandDialog::cancelPress() {
  if (auto* slider = std::exchange(m_dragSlider, nullptr)) {
    slider->setPressed(false);
  }

  if (auto* button = std::exchange(m_pressed, nullptr)) {
    button->setPressed(false);
  }
}

void EventCommandDialog::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  if (!isOpen()) {
    return;
  }

  using enum glacier::render::InputEventType;
  const glacier::Vec2 point{.x = event.x, .y = event.y};
  if (m_dragSlider != nullptr) {
    if (event.type == MouseMove && event.leftButtonHeld != false) {
      m_dragSlider->setValueFromPoint(point);
      return;
    }

    if (event.type == MouseUp || event.type == FocusLost || event.type == MouseDown || event.type == KeyEscape || event.type == MouseMove) {
      cancelPress();
    }
  }

  if (m_pressed != nullptr) {
    const bool moving = event.type == MouseMove || event.type == MouseLeave;
    if (event.type == MouseDown || event.type == FocusLost || event.type == KeyEscape || event.type == KeyTab || event.type == KeySpace || event.type == KeyEnter ||
        (moving && event.leftButtonHeld == false)) {
      cancelPress();
    } else if (moving) {
      m_pressed->setPressed(event.type == MouseMove && m_pressed->geometry().contains(point));
    } else if (event.type == MouseUp && event.button == 1) {
      auto* button = m_pressed;
      cancelPress();
      if (button == glacier::FocusChain(*this).current() && button->geometry().contains(point)) {
        button->click();
      }

      return;
    }
  }

  if (m_plugin && m_plugin->isOpen()) {
    m_plugin->handle(event, viewport);
    return;
  }

  if (m_plugins->handlePopupEvent(event) || m_registered->handlePopupEvent(event)) {
    return;
  }

  if (m_scriptPreview && m_scriptPreview->isOpen()) {
    m_scriptPreview->handle(event, viewport);
    if (!m_scriptPreview->isOpen()) {
      m_body->setFocused(true);
    }

    return;
  }

  if (m_objectPicker.handle(event) || (m_mode == Mode::MessageInput && !m_window.isOpen() && m_input->handle(event)) || (m_mode == Mode::SelfSwitch && m_letter->handlePopupEvent(event)) ||
      (m_mode == Mode::Conditional && !m_window.isOpen() && m_branch->handle(event)) || (m_mode == Mode::Variables && m_variables->handlePopupEvent(event)) || m_images.handle(event) ||
      (isMessage() && m_message->handlePopup(event))) {
    return;
  }

  if (m_window.isOpen()) {
    m_window.handle(event, viewport);
    return;
  }

  if (m_route.isOpen()) {
    m_route.handle(event, viewport);
    return;
  }

  if (m_picker.isOpen()) {
    m_picker.handle(event, viewport);
    return;
  }

  for (auto& row : m_rows) {
    if (row.combo->handlePopupEvent(event)) {
      return;
    }
  }

  if (event.type == KeyFunction && event.matches(glacier::Key::F5) && isScript() && m_body->isFocused()) {
    previewScript();
    return;
  }

  if (isScrolling() && m_stage->isVisible()) {
    if (event.type == KeyEscape) {
      previewScroll(false);
      return;
    }

    if (event.type == MouseDown && event.button == 1 && m_stage->geometry().contains(point)) {
      m_fast = true;
      return;
    }

    if (event.type == MouseUp || event.type == FocusLost || event.type == MouseLeave) {
      m_fast = false;
    }
  }

  if (handleMove(event, viewport) || handleViewScrollBars(event, {m_table, m_options})) {
    return;
  }

  // The focused script field consumes wheel events regardless of pointer position.
  if (event.type == MouseWheel && glacier::FocusChain(*this).handleEvent(event)) {
    return;
  }

  if (event.type == MouseWheel && (m_table->handleWheel(event.y, m_pointer) || m_options->handleWheel(event.y, m_pointer))) {
    return;
  }

  glacier::FocusChain focus(*this);
  if (event.type == MouseMove) {
    m_pointer = point;
    m_table->handleMouseMove(point);
    m_options->handleMouseMove(point);
    for (auto& row : m_rows) {
      if (row.spin->isVisible()) {
        row.spin->handleMouseMove(point);
      }
    }

    for (auto* spin : {m_frames, m_singleId, m_first, m_last}) {
      spin->handleMouseMove(point);
    }

    for (auto* item : focus.tabStops()) {
      item->setHovered(item->geometry().contains(point));
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    focus.handleEvent(event);
    if (auto* button = dynamic_cast<glacier::AbstractButton*>(focus.current()); button != nullptr && button->geometry().contains(point)) {
      m_pressed = button;
      button->setPressed(true);
      return;
    }

    if (auto* slider = dynamic_cast<glacier::Slider*>(focus.current()); slider != nullptr && slider->geometry().contains(point)) {
      m_dragSlider = slider;
      slider->setPressed(true);
      slider->setValueFromPoint(point);
      return;
    }

    if (auto* spin = dynamic_cast<glacier::SpinBox*>(focus.current())) {
      spin->handleClick(point);
      return;
    }

    if (auto* table = dynamic_cast<glacier::TableView*>(focus.current())) {
      table->handleClick(point);
      return;
    }
  }

  if ((event.type == MouseDown && event.button == 1) || event.type == KeySpace || event.type == KeyEnter) {
    if (auto* combo = dynamic_cast<glacier::ComboBox*>(focus.current())) {
      m_pending = combo;
      return;
    }
  }

  if ((event.type == TextInput || event.type == KeyBackspace) && dynamic_cast<glacier::LineEdit*>(focus.current()) && m_form->handleEvent(event)) {
    return;
  }

  if (auto* input = dynamic_cast<glacier::ScriptEditor*>(focus.current()); input && (event.type != KeyTab || input->completionVisible())) {
    if (((isMessage() && m_message->singleLine(input)) ||
         (!m_direct && m_mode == Mode::Fields && m_table->selectedRow() >= 0 && rpgm::wholeNumber(m_controller.fieldValue(m_controller.fields().at(m_table->selectedRow()))))) &&
        event.type == KeyEnter) {
      focus.handleEvent({.type = KeyTab});
      return;
    }

    if (input->handleEvent(event)) {
      return;
    }
  }

  if (event.type != MouseDown && focus.handleEvent(event)) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
  } else if (event.type == KeyEnter && m_valid) {
    submit();
  }
}

void EventCommandDialog::layout(glacier::Rect viewport) {
  if (!m_ready) {
    return;
  }

  // The form owns placement. Only the preferred heights of text editors,
  // lists and repeated rows depend on the command and available viewport.
  const float line = glacier::util::max(22.f, glacier::measureDefaultText("Mg").height + 4);
  const float control = glacier::util::max(line + 6, 30.f);
  const float gap = m_form->rootWidget()->layout()->spacing();
  const float padding = 12;
  const auto metrics = m_footer.metrics();
  const float actionWidth = glacier::util::max(metrics.width, glacier::util::max(m_buttons[0]->sizeHint().width, m_buttons[1]->sizeHint().width));
  float width = glacier::util::max(m_change->sizeHint().width + 2 * actionWidth + metrics.spacing + 20, glacier::measureDefaultText(title()).width + 28);
  const float extra = m_elseBranch->isVisible() ? m_elseBranch->sizeHint().width + gap : 0;
  width += extra;
  float labelWidth = 0;
  const auto measure = [&](glacier::Label* label) {
    labelWidth = glacier::util::max(labelWidth, glacier::measureDefaultText(label->text()).width + 8.f);
  };

  if (m_pluginRow->isVisible()) {
    m_pluginRow->setFixedHeight(control + SELECTOR_HEADER);
    const float fields = m_draft.type() == EventCode::Plugin_Command_del_MV ? MV_SELECTOR_WIDTH : MZ_SELECTOR_WIDTH;
    width = glacier::util::max(width, fields + m_openPlugin->sizeHint().width + (2 * gap));
  }

  const float input = glacier::util::max(line + 12, 38.f);
  const float footerHeight = glacier::util::max(control, metrics.height);
  float bodyHeight = input;
  if (isScrolling()) {
    width = glacier::util::max(510.f, width + m_noFast->sizeHint().width + gap);
    m_scrollGroup->setFixedHeight(glacier::util::max(200.f, 7 * line + 50));
    m_speedGroup->setFixedHeight(control + 36);
  } else if (isMessage()) {
    width = glacier::util::max(620.f, width + m_batch->sizeHint().width + gap);
    m_message->setFixedHeight(glacier::util::max(268.f, 6 * line + 3 * control + 4 * gap));
  } else if (m_mode == Mode::Text) {
    const bool script = isScript();
    const bool single = m_draft.type() == EventCode::Label || m_draft.type() == EventCode::Jump_To_Label || m_draft.type() == EventCode::Plugin_Command_del_MV;
    int minLines = 4;
    float minWidth = 440.F;
    if (script) {
      minLines = 16;
      minWidth = 760.F;
    } else if (single) {
      minLines = 1;
      minWidth = 400.F;
    } else if (m_draft.type() == EventCode::Comment || m_draft.type() == EventCode::Next_Comment) {
      minLines = 6;
      minWidth = 400.F;
    }

    const int count = 1 + static_cast<int>(std::ranges::count(m_body->text(), '\n'));
    const int lines = glacier::util::clamp(count, minLines, script ? 24 : 16);
    width = glacier::util::max(width, minWidth);
    bodyHeight = input + (lines - 1) * line;
  } else if (m_mode == Mode::Fields) {
    if (m_heading->isVisible()) {
      measure(m_heading);
    }

    // Prefer the direct MV-style controls. Long forms retain the scrollable
    // field list when the viewport cannot fit the whole form at readable size.
    float formHeight = TITLE_BAR_HEIGHT + 2 * padding + footerHeight + gap;
    if (m_pluginRow->isVisible()) {
      formHeight += control + SELECTOR_HEADER + gap;
    }

    if (!m_status->text().empty()) {
      formHeight += line + gap;
    }

    const bool imageCommand = m_draft.type() == EventCode::Change_Actor_Images || m_draft.type() == EventCode::Change_Vehicle_Image;
    if (m_chooseAudio->isVisible() || (!imageCommand && m_chooseImage->isVisible())) {
      formHeight += control + gap;
    }

    bool direct = !m_controller.fields().empty() && m_controller.fields().size() <= 13 && m_table->isEnabled();
    for (const auto& field : m_controller.fields()) {
      const auto& value = m_controller.fieldValue(field);
      if (value.is_array() || (rpgm::wholeNumber(value) && (value < field.low || value > field.high) && field.options.empty())) {
        direct = false;
      }

      formHeight += gap + (value.is_string() ? input : control);
    }

    useForm(direct && formHeight <= viewport.height);
    if (imageCommand) {
      const int row = m_table->selectedRow();
      const bool choose = !m_direct && row >= 0 && m_controller.hasImage(row);
      m_heading->setVisible(choose);
      m_heading->setText(glacier::tr("Image"));
      m_chooseImage->setVisible(choose);
    }

    if (m_direct) {
      for (size_t i = 0; i < m_controller.fields().size(); ++i) {
        auto& row = m_rows[i];
        if (row.active == row.check) {
          width = glacier::util::max(width, row.check->sizeHint().width);

        } else {
          measure(row.label);
          row.record->setMaximumSize(row.form->maximumSize());
          if (row.slider->isVisible()) {
            width = glacier::util::max(width, labelWidth + row.slider->sizeHint().width + row.spin->sizeHint().width + (2 * gap));
          } else if (row.active == row.text && row.record->isVisible()) {
            const auto button = row.record->sizeHint();
            row.record->setMaximumSize({.width = button.width, .height = row.form->maximumSize().height});
            width = glacier::util::max(width, labelWidth + (2 * (button.width + gap)));
          } else if (row.active == row.record) {
            width = glacier::util::max(width, labelWidth + row.record->sizeHint().width + gap);
          } else if (row.active == row.combo) {
            width = glacier::util::max(width, labelWidth + row.combo->sizeHint().width + gap);
          }
        }
      }
    }

    if (m_table->isVisible()) {
      width = glacier::util::max(width, 458.f);
    }

    if (m_bodyLabel->isVisible()) {
      width = glacier::util::max(width, m_bodyLabel->sizeHint().width);
      if (m_body->isVisible() && m_table->selectedRow() >= 0) {
        const auto& field = m_controller.fields().at(m_table->selectedRow());
        const auto& value = m_controller.fieldValue(field);
        const int lines = m_draft.type() == EventCode::Change_Profile ? 3 : 1;
        const int minimum = value.is_array() || field.label == "Script" ? 6 : lines;
        bodyHeight = input + (glacier::util::clamp(1 + int(std::ranges::count(m_body->text(), '\n')), minimum, 10) - 1) * line;
      }
    }
  }

  if (m_mode == Mode::Wait) {
    measure(m_framesLabel);
  }

  if (m_mode == Mode::MessageInput) {
    if (m_draft.type() == EventCode::Show_Choices) {
      width = glacier::util::max(width, 660.f);
    }

    m_input->setFixedHeight(m_draft.type() == EventCode::Show_Choices ? 320.F : 138.F);
  }

  if (m_mode == Mode::Conditional) {
    width = glacier::util::max(width, 510.f);
    m_branch->setFixedHeight(glacier::util::max(350.f, 8 * control + 94));
  }

  if (m_mode == Mode::Switches || m_mode == Mode::Variables) {
    if (m_mode == Mode::Variables) {
      width = glacier::util::max(width, 460.f);
      if (m_variables->hasTargetSelector()) {
        width = glacier::util::max(width, m_variables->sizeHint().width);
      }

      m_variables->setFixedHeight(glacier::util::clamp(viewport.height - 2 * padding - TITLE_BAR_HEIGHT - footerHeight - 2 * control - 98, 285.f, 365.f));
    }

    m_switchTargets->setFixedHeight(2 * control + 42);
  }

  for (auto* group : {m_operation, m_timerOperation, m_timerTime, m_selfTarget}) {
    if (group->isVisible()) {
      group->setFixedHeight(control + 34);
    }
  }

  m_status->setVisible(!m_status->text().empty());
  if (m_status->isVisible()) {
    width = glacier::util::max(width, m_status->sizeHint().width);
  }

  m_bodyRow->setVisible(m_body->isVisible());
  m_assetRow->setVisible(m_heading->isVisible());
  const bool tone = m_direct && m_draft.type() == EventCode::Change_Window_Color && m_controller.fields().size() >= 3;
  m_directFields->setVisible(m_direct);
  const bool flash = m_direct && m_draft.type() == EventCode::Flash_Screen && m_controller.fields().size() >= 4 && m_controller.fields().at(3).component == 3;
  m_windowPreview->setVisible(tone || flash);
  if (tone || flash) {
    width = glacier::util::max(width, labelWidth + 430.F);
  }

  m_fieldRows->setVisible(m_direct);
  if (labelWidth > 0) {
    width = glacier::util::max(width, labelWidth + 164);
  }

  const float label = glacier::util::min(labelWidth, glacier::util::max(0.f, viewport.width - 2 * padding) * .62f);
  m_heading->setFixedWidth(label);
  m_framesLabel->setFixedWidth(label);
  if (m_direct) {
    float rowsHeight = 0;
    for (size_t i = 0; i < m_controller.fields().size(); ++i) {
      auto& row = m_rows[i];
      row.label->setFixedWidth(label);
      const float h = row.active == row.text ? input : control;
      row.form->setFixedHeight(h);
      rowsHeight += h + (i ? gap : 0);
    }

    m_fieldRows->setFixedHeight(rowsHeight);
    m_directFields->setFixedHeight(rowsHeight);
  }

  m_assetRow->setFixedHeight(control);
  m_waitRow->setFixedHeight(control);
  m_bodyLabel->setFixedHeight(line);
  m_status->setFixedHeight(line);
  m_buttonRow->setFixedHeight(footerHeight);
  // Scrollable rows yield space first on smaller displays.
  float extraHeight = 0;
  const auto flexible = [&](glacier::Widget* widget, float preferred, float minimum) {
    if (widget->isVisible()) {
      extraHeight += glacier::util::max(0.f, preferred - minimum);
    }

    widget->setMinimumSize({0, glacier::util::min(minimum, preferred)});
    widget->setMaximumSize({100000, preferred});
  };

  flexible(m_table, m_table->rowHeight() * glacier::util::min(9, m_table->rowCount()) + 4, input);
  flexible(m_options, m_options->rowHeight() * glacier::util::min(6, m_options->count()) + 4, input);
  flexible(m_bodyRow, bodyHeight, input);
  const float height = m_form->minimumSizeHint().height + extraHeight;
  layoutIn(viewport, {glacier::util::min(width, 760.f) + 2 * padding, TITLE_BAR_HEIGHT + height + 2 * padding});
  m_form->setGeometry(contentsRect().inset(glacier::Margins::uniform(padding)));
  m_footer.layout(m_buttonRow->geometry(), m_buttons, {m_elseBranch, m_batch, m_noFast, m_change, m_run});
}

void EventCommandDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  if (m_scriptPreview && m_scriptPreview->isOpen()) {
    m_scriptPreview->render(renderer, theme);
    return;
  }

  if (m_route.isOpen()) {
    m_route.render(renderer, theme);
    return;
  }

  if (m_plugin && m_plugin->isOpen()) {
    m_plugin->render(renderer, theme);
    return;
  }

  if (m_window.isOpen()) {
    m_window.render(renderer, theme);
    return;
  }

  const auto viewport = renderer.currentClipRect();
  layout(viewport);
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  setModifiedTitle(*this, m_draft.modified() || (isScrolling() && dialogue() != m_originalScroll) || (isMessage() && (m_message->edited() || (batchEntry() && m_message->multiplePages()))) ||
                              (m_draft.type() == EventCode::Conditional_Branch && wantsElseBranch() != m_hadElse));
  glacier::Dialog::render(renderer, theme);
  if (m_windowPreview->isVisible() && m_draft.type() == EventCode::Flash_Screen) {
    const auto bounds = m_windowPreview->geometry();
    paintCheckerboard(renderer, bounds, bounds);
    const auto channel = [this](std::size_t index) {
      return static_cast<float>(m_rows.at(index).spin->value()) / 255.F;
    };

    renderer.drawRectFilled(bounds, glacier::Color::rgba(channel(0), channel(1), channel(2), channel(3)));
  } else if (m_windowPreview->isVisible()) {
    const std::array tone{m_rows.at(0).spin->value(), m_rows.at(1).spin->value(), m_rows.at(2).spin->value()};
    if (m_windowImage.isNull() || tone != m_windowTone) {
      if (m_windowImage.isNull()) {
        m_windowSheet = ResourceManager::instance()->loadSystemImage("Window");
      }

      m_windowImage = windowPreview(m_windowSheet, tone, m_mz);
      m_windowTone = tone;
    }

    renderer.drawImage(m_windowPreview->geometry(), m_windowImage);
  }

  if (isScrolling() && m_stage->isVisible()) {
    renderScroll(renderer, theme);
  }

  if (auto* combo = std::exchange(m_pending, nullptr)) {
    combo->showPopup(renderer);
  }

  for (size_t i = 0; i < m_rows.size(); ++i) {
    auto* combo = m_rows[i].combo;
    if (combo->isVisible()) {
      combo->pollPopupEvents();
      combo->renderPopup(renderer, theme);
    }
  }

  if (m_pluginRow->isVisible()) {
    for (auto* combo : {m_plugins, m_registered}) {
      combo->pollPopupEvents();
      combo->renderPopup(renderer, theme);
    }
  }

  if (isMessage()) {
    m_message->renderPopups(renderer, theme);
  }

  if (m_mode == Mode::Variables) {
    m_variables->renderPopups(renderer, theme);
  }

  if (m_mode == Mode::Conditional) {
    m_branch->renderPopups(renderer, theme);
  }

  if (m_mode == Mode::SelfSwitch) {
    m_letter->pollPopupEvents();
    m_letter->renderPopup(renderer, theme);
  }

  if (m_mode == Mode::MessageInput) {
    m_input->renderPopups(renderer, theme);
  }

  m_objectPicker.render(renderer, theme);
  m_images.render(renderer, theme);
  m_picker.render(renderer, theme);
}
} // namespace editor
