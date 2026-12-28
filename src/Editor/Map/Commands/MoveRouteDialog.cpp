#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#include <magic_enum/magic_enum.hpp>
#endif

#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/MovementRoutePreview.hpp"
#include "Editor/Map/Commands/MoveRouteDialog.hpp"
#include "Editor/Map/EventGraphic.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Scripting/GameScriptTypes.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "Editor/Widgets/FormInputPriv.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include <array>
#include <cstddef>
#include <utility>

#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#if ORE_COMPILE_LAYOUTS
#include "Editor/Map/Commands/MoveRouteDialog.ui.hpp"
#endif

namespace editor {
namespace {
using Json = nlohmann::ordered_json;

constexpr int END_CODE = magic_enum::enum_integer(EventCode::Event_Dummy);
constexpr int FIRST_MOVE = magic_enum::enum_integer(EventCode::Move_Down);
constexpr int UNKNOWN_CODE = -1;

// MV and MZ store the command's array index as its code.
constexpr std::array NAMES{trNoop("End"),
                           trNoop("Move Down"),
                           trNoop("Move Left"),
                           trNoop("Move Right"),
                           trNoop("Move Up"),
                           trNoop("Move Lower Left"),
                           trNoop("Move Lower Right"),
                           trNoop("Move Upper Left"),
                           trNoop("Move Upper Right"),
                           trNoop("Move Randomly"),
                           trNoop("Move toward Player"),
                           trNoop("Move away from Player"),
                           trNoop("Move Forward"),
                           trNoop("Move Backward"),
                           trNoop("Jump"),
                           trNoop("Wait"),
                           trNoop("Turn Down"),
                           trNoop("Turn Left"),
                           trNoop("Turn Right"),
                           trNoop("Turn Up"),
                           trNoop("Turn 90° Right"),
                           trNoop("Turn 90° Left"),
                           trNoop("Turn 180°"),
                           trNoop("Turn 90° Randomly"),
                           trNoop("Turn Randomly"),
                           trNoop("Turn toward Player"),
                           trNoop("Turn away from Player"),
                           trNoop("Switch ON"),
                           trNoop("Switch OFF"),
                           trNoop("Change Speed"),
                           trNoop("Change Frequency"),
                           trNoop("Walking Animation ON"),
                           trNoop("Walking Animation OFF"),
                           trNoop("Stepping Animation ON"),
                           trNoop("Stepping Animation OFF"),
                           trNoop("Direction Fix ON"),
                           trNoop("Direction Fix OFF"),
                           trNoop("Through ON"),
                           trNoop("Through OFF"),
                           trNoop("Transparent ON"),
                           trNoop("Transparent OFF"),
                           trNoop("Change Image"),
                           trNoop("Change Opacity"),
                           trNoop("Change Blend Mode"),
                           trNoop("Play SE"),
                           trNoop("Script")};
constexpr std::array KEYS{"repeat", "skippable", "wait"};

static_assert(NAMES.size() == magic_enum::enum_integer(EventCode::Script_del_Movement) + 1);

int codeOf(const Json& command) {
  auto it = command.find("code");
  return it != command.end() && it->is_number_integer() && *it >= END_CODE && *it < NAMES.size() ? it->get<int>() : UNKNOWN_CODE;
}

Json defaults(int code) {
  switch (static_cast<EventCode>(code)) {
  case EventCode::Jump:
    return {0, 0};
  case EventCode::Wait_del_Movement:
    return {60};
  case EventCode::Switch_ON:
  case EventCode::Switch_OFF:
    return {1};
  case EventCode::Speed:
    return {magic_enum::enum_integer(MovementSpeed::Normal)};
  case EventCode::Frequency:
    return {magic_enum::enum_integer(MovementFrequency::Normal)};
  case EventCode::Change_Image:
    return {"", 0};
  case EventCode::Change_Opacity:
    return {255};
  case EventCode::Change_Blend_Mode:
    return {magic_enum::enum_integer(Blend::Normal)};
  case EventCode::Play_SE_del_Movement:
    return Json::array({{{"name", ""}, {"volume", 90}, {"pitch", 100}, {"pan", 0}}});
  case EventCode::Script_del_Movement:
    return {""};
  default:
    return Json::array();
  }
}

bool validParameters(int code, const Json& args) {
  if (!args.is_array()) {
    return false;
  }

  if (code == UNKNOWN_CODE) {
    return true;
  }

  if (args.size() < defaults(code).size()) {
    return false;
  }

  auto number = [&](int index, int low, int high) {
    return args[index].is_number_integer() && args[index] >= low && args[index] <= high;
  };

  switch (static_cast<EventCode>(code)) {
  case EventCode::Jump:
    return number(0, -1000, 1000) && number(1, -1000, 1000);
  case EventCode::Wait_del_Movement:
    return number(0, 1, 9999);
  case EventCode::Switch_ON:
  case EventCode::Switch_OFF:
    return number(0, 1, ObjectLimits::UNLIMITED);
  case EventCode::Speed:
    return number(0, magic_enum::enum_integer(MovementSpeed::x8_Slower), magic_enum::enum_integer(MovementSpeed::x4_Faster));
  case EventCode::Frequency:
    return number(0, magic_enum::enum_integer(MovementFrequency::Lowest), magic_enum::enum_integer(MovementFrequency::Highest));
  case EventCode::Change_Image:
    return args[0].is_string() && number(1, 0, 7);
  case EventCode::Change_Opacity:
    return number(0, 0, 255);
  case EventCode::Change_Blend_Mode:
    return number(0, magic_enum::enum_integer(Blend::Normal), magic_enum::enum_integer(Blend::Screen));
  case EventCode::Play_SE_del_Movement: {
    const auto& sound = args[0];
    return sound.contains("name") && sound["name"].is_string() && sound.contains("volume") && sound["volume"].is_number() && sound.contains("pitch") && sound["pitch"].is_number() &&
           sound.contains("pan") && sound["pan"].is_number();
  }
  case EventCode::Script_del_Movement:
    return args[0].is_string();
  default:
    return true;
  }
}

std::string display(const Json& command) {
  const int code = codeOf(command);
  if (code == UNKNOWN_CODE) {
    const auto id = command.find("code");
    return id != command.end() && id->is_number_integer() ? glacier::trFormat("Command {}", id->get<int64_t>()) : glacier::tr("Unknown command");
  }

  auto text = glacier::tr(NAMES.at(static_cast<size_t>(code)));
  const auto args = command.find("parameters");
  if (args == command.end() || !validParameters(code, *args)) {
    return text;
  }

  if (code == magic_enum::enum_integer(EventCode::Play_SE_del_Movement)) {
    const auto& name = (*args)[0]["name"].get_ref<const std::string&>();
    return text + "  " + (name.empty() ? glacier::tr("(None)") : name);
  }

  for (size_t i = 0; i < defaults(code).size(); ++i) {
    const auto& value = (*args)[i];
    text += i ? ", " : "  ";
    text += value.is_string() ? value.get<std::string>() : std::to_string(value.get<int>());
  }

  std::ranges::replace(text, '\n', ' ');
  return text;
}
} // namespace

bool MoveRouteDialog::loadForm() {
  m_form = emplaceChild<glacier::JsonLayout>();
  auto& factory = m_form->factory();
  factory.registerType<MovementRoutePreview>("MovementRoutePreview");
  factory.registerType<CheckerboardButton>("CheckerboardButton");
  factory.registerType<EllipsisButton>("EllipsisButton");
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  const bool loaded = m_form->load(glacier::generated::MOVE_ROUTE_DIALOG, diagnostics);
#else
  const auto bytes = glacier::Resource::read(":/assets/layouts/MoveRouteDialog.json");
  const bool loaded = bytes && m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
  if (!loaded) {
    diagnostics.error("{}", glacier::tr("Could not load the movement route form"));
    return false;
  }
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "MoveRouteDialog");
#endif
  bool valid = true;
  const auto bind = [&]<typename T>(T*& control, const std::string& id) {
    control = dynamic_cast<T*>(m_form->widget(id));
    if (!control) {
      diagnostics.error("{}", glacier::trFormat("Missing movement route control {}", id));
      valid = false;
    }
  };

  bind(m_undo, "undo");
  bind(m_redo, "redo");
  bind(m_target, "routeTarget");
  bind(m_togglePreview, "toggleRoutePreview");
  bind(m_preview, "routePreview");
  bind(m_options, "options");
  bind(m_choiceLabel, "choiceLabel");
  bind(m_parameterLabel, "parametersLabel");
  bind(m_commands, "routeSteps");
  bind(m_up, "moveUp");
  bind(m_down, "moveDown");
  bind(m_delete, "deleteStep");
  bind(m_choices, "movementCommands");
  bind(m_insert, "insertStep");
  bind(m_parameters, "parameters");
  bind(m_character, "chooseCharacter");
  bind(m_audio, "chooseAudio");
  bind(m_buttons[0], "ok");
  bind(m_buttons[1], "cancel");
  bind(m_choiceArea, "choiceArea");
  bind(m_parameterArea, "parameterArea");
  bind(m_buttonRow, "footer");
  for (size_t i = 0; i < KEYS.size(); ++i) {
    bind(m_flags[i], KEYS[i]);
  }

  for (size_t i = 0; i < m_fields.size(); ++i) {
    bind(m_fields[i], "field" + std::to_string(i));
    bind(m_labels[i], "parameterName" + std::to_string(i));
    bind(m_numbers[i], "parameterValue" + std::to_string(i));
  }

  for (auto id : {"stepColumn", "choiceColumn"}) {
    if (auto* column = m_form->widget(id)) {
      column->setSizePolicy(glacier::SizePolicy::Ignored, glacier::SizePolicy::Expanding);
    }
  }

  return valid;
}

MoveRouteDialog::MoveRouteDialog()
: glacier::Dialog(glacier::tr("Move Route")) {
  setOpen(false);
  m_ready = loadForm();
  if (!m_ready) {
    return;
  }

  m_commandFont = CommandView::bindCommandFont([this](const glacier::FontDescriptor& font) {
    m_commands->setFont(font);
  });

  m_undo->clicked.connect([this] {
    restore(false);
  });

  m_redo->clicked.connect([this] {
    restore(true);
  });

  m_target->currentIndexChanged.connect([this](int row) {
    if (m_loading || m_autonomous || row < 0 || size_t(row) >= m_targetIds.size()) {
      return;
    }

    record();
    m_targetId = m_targetIds[row];
    previewTarget();
    record();
  });

  m_preview->stepSelected.connect([this](int row, bool extend) {
    selectStep(row, extend);
    for (auto* item : glacier::FocusChain(*this).tabStops()) {
      item->setFocused(item == m_commands);
    }
  });

  m_preview->strokeFinished.connect([this](int before, std::vector<int> moves) {
    auto steps = Json::array();
    for (int code : moves) {
      steps.push_back({{"code", code}, {"parameters", Json::array()}});
    }

    insertSteps(steps, before);
    selectStep(before + int(moves.size()), false);
  });

  m_preview->movesRequested.connect([this](std::vector<int> moves) {
    auto commands = Json::array();
    for (int code : moves) {
      commands.push_back({{"code", code}, {"parameters", Json::array()}});
    }

    insertSteps(commands);
  });

  m_commands->rowSelected.connect([this](int row) {
    if (row >= 0) {
      m_anchor = row;
      m_commands->setSelectionRange(-1, -1);
      select(row);
    }
  });

  m_up->clicked.connect([this] {
    move(-1);
  });

  m_down->clicked.connect([this] {
    move(1);
  });

  m_delete->clicked.connect([this] {
    removeSteps();
  });

  m_insert->clicked.connect([this] {
    const int code = m_choices->currentRow() + FIRST_MOVE;
    insertCommand(code, firstStep(), {});
  });

  m_parameters->textChanged.connect([this](std::string_view text) {
    if (!m_loading && (m_code == magic_enum::enum_integer(EventCode::Change_Image) || m_code == magic_enum::enum_integer(EventCode::Script_del_Movement))) {
      m_route["list"][m_commands->currentRow()]["parameters"][0] = std::string(text);
      updateRow();
    }
  });

  for (size_t i = 0; i < m_numbers.size(); ++i) {
    m_numbers[i]->valueChanged.connect([this, i](int value) {
      if (m_loading || !m_numbers[i]->isVisible()) {
        return;
      }

      m_route["list"][m_commands->currentRow()]["parameters"][i] = value;
      updateRow();
    });
  }

  m_character->clicked.connect([this] {
    if (m_character->isVisible()) {
      m_imagePicker.openCharacter(characterImage());
    }
  });

  m_imagePicker.accepted.connect([this] {
    const auto& image = m_imagePicker.image();
    const int row = m_commands->currentRow();
    auto& args = m_route["list"][row]["parameters"];
    args[0] = image["characterName"];
    args[1] = image["characterIndex"];
    select(row);
    m_commands->setCellText(row, 0, display(m_route["list"][row]));
  });

  m_audio->clicked.connect([this] {
    if (m_code == magic_enum::enum_integer(EventCode::Play_SE_del_Movement)) {
      m_picker.open(AudioCategory::Se, m_route["list"][m_commands->currentRow()]["parameters"][0]);
    }
  });

  m_picker.accepted.connect([this] {
    m_route["list"][m_commands->currentRow()]["parameters"][0] = m_picker.audio();
    updateRow();
  });

  finished.connect([this](glacier::DialogCode) {
    m_target->hidePopup();
    m_showTargets = false;
    if (m_imagePicker.isOpen()) {
      m_imagePicker.reject();
    }

    if (m_picker.isOpen()) {
      m_picker.reject();
    }
  });

  for (size_t i = 0; i < KEYS.size(); ++i) {
    m_flags[i]->toggled.connect([this, i](bool checked) {
      if (!m_loading) {
        m_route[KEYS[i]] = checked;
      }
    });
  }

  // The right-click menu floats over the form and must paint above it.
  m_placement = emplaceChild<glacier::ListWidget>();
  m_placement->setObjectName("placeMovement");
  m_placement->setVisible(false);
  m_preview->placementRequested.connect([this](int before, std::vector<int> path, glacier::Vec2 point) {
    m_before = before;
    m_approach = std::move(path);
    const auto area = contentsRect();
    const float width = glacier::util::min(268.f, area.width);
    const float height = glacier::util::min(12 * m_placement->rowHeight() + 2, area.height);
    m_placement->setGeometry({glacier::util::clamp(point.x, area.x, area.right() - width), glacier::util::clamp(point.y, area.y, area.bottom() - height), width, height});
    m_placement->setVisible(true);
    m_placement->setCurrentRow(m_choices->currentRow());
    m_placement->scrollToRow(m_placement->currentRow());
    m_placement->clearHover();
  });

  m_buttons[0]->clicked.connect([this] {
    accept();
  });

  m_buttons[1]->clicked.connect([this] {
    reject();
  });

  translate();
  m_translationChange = glacier::translations().changed.connectScoped([this] {
    translate();
  });
}

void MoveRouteDialog::translate() {
  setTitle(glacier::tr("Move Route"));
  if (isOpen()) {
    populateTargets();
  }

  const int choice = m_choices->currentRow();
  for (auto* list : {m_choices, m_placement}) {
    list->clear();
    for (size_t i = FIRST_MOVE; i < NAMES.size(); ++i) {
      list->addItem(glacier::tr(NAMES.at(i)), ResourceManager::instance()->loadEditorTexture(commandIconPath(static_cast<int>(i))));
    }
  }

  m_choices->setCurrentRow(glacier::util::max(0, choice));
  if (isOpen()) {
    for (int i = 0; i < m_commands->count(); ++i) {
      m_commands->setCellText(i, 0, display(m_route["list"][i]));
    }

    updateButtons();
  }
}

void MoveRouteDialog::setContext(const MapState* map, const Json& event, const Json& page) {
  if (!m_ready) {
    return;
  }

  m_map = map;
  auto number = [&](const char* name, int fallback) {
    const auto it = event.find(name);
    return it != event.end() && it->is_number_integer() ? it->get<int>() : fallback;
  };

  m_eventId = number("id", -1);
  m_x = number("x", -1);
  m_y = number("y", -1);
  // Keep the draft graphic and movement settings, not the page's command list.
  m_page = Json::object();
  for (const auto* key : {"image", "directionFix", "through", "walkAnime", "stepAnime", "moveSpeed"}) {
    if (page.contains(key)) {
      m_page[key] = page.at(key);
    }
  }
}

void MoveRouteDialog::populateTargets() {
  const bool loading = std::exchange(m_loading, true);
  std::vector<std::string> labels;
  m_targetIds.clear();
  auto add = [&](int id, std::string label) {
    m_targetIds.push_back(id);
    labels.push_back(std::move(label));
  };

  if (!m_autonomous) {
    add(-1, glacier::tr("Player"));
  }

  add(0, glacier::tr("This Event"));
  if (!m_autonomous && m_map) {
    for (const auto& actor : m_map->actors) {
      if (actor.id > 0) {
        add(actor.id, std::format("{:03}: {}", actor.id, m_map->eventName(actor)));
      }
    }
  }

  if (!std::ranges::contains(m_targetIds, m_targetId)) {
    add(m_targetId, glacier::trFormat("Event {}", m_targetId));
  }

  m_target->setItems(std::move(labels));
  m_target->setCurrentIndex(int(std::ranges::find(m_targetIds, m_targetId) - m_targetIds.begin()));
  m_loading = loading;
}

void MoveRouteDialog::previewTarget() {
  const int actor = m_targetId < 0 ? 0 : m_targetId == 0 ? m_eventId : m_targetId;
  m_preview->setMap(m_map, actor);
  if (m_map && actor == m_eventId && m_x >= 0 && m_x < m_map->document.width && m_y >= 0 && m_y < m_map->document.height) {
    m_preview->setCharacter(m_x, m_y, m_page);
  }
}

void MoveRouteDialog::syncPreview() {
  if (m_preview->isVisible()) {
    m_preview->setRoute(m_route, firstStep(), glacier::util::max(m_anchor, m_commands->currentRow()), firstStep());
  }
}

void MoveRouteDialog::open(const Json& route, std::optional<int> target) {
  if (!m_ready || !route.is_object() || (route.contains("list") && !route["list"].is_array())) {
    return;
  }

  if (m_picker.isOpen()) {
    m_picker.reject();
  }

  if (m_imagePicker.isOpen()) {
    m_imagePicker.reject();
  }

  m_drag = {};
  m_autonomous = !target;
  m_initialTarget = m_targetId = target.value_or(0);
  m_target->setEnabled(!m_autonomous);
  m_flags[2]->setEnabled(!m_autonomous);
  m_togglePreview->setChecked(false);
  populateTargets();
  previewTarget();
  m_placement->setVisible(false);
  m_route = route;
  auto& list = m_route["list"];
  if (list.empty() || codeOf(list.back()) != END_CODE) {
    list.push_back({{"code", END_CODE}, {"parameters", Json::array()}});
  }

  m_loading = true;
  for (size_t i = 0; i < KEYS.size(); ++i) {
    const auto it = route.find(KEYS[i]);
    m_flags[i]->setChecked(it != route.end() && it->is_boolean() ? it->get<bool>() : i == 0);
    if (it == route.end() && !(m_autonomous && i == 2)) {
      m_route[KEYS[i]] = m_flags[i]->isChecked();
    }
  }

  m_loading = false;
  m_baseline = m_route;
  setOpen(true);
  m_history.clear();
  m_revision = 0;
  refresh(0);
  record();
  for (auto* widget : glacier::FocusChain(*this).tabStops()) {
    widget->setFocused(widget == m_commands);
  }
}

void MoveRouteDialog::refresh(int row) {
  m_commands->clear();
  for (const auto& command : m_route["list"]) {
    m_commands->addItem(display(command), ResourceManager::instance()->loadEditorTexture(commandIconPath(codeOf(command))));
  }

  m_commands->setCurrentRow(row);
}

void MoveRouteDialog::select(int row) {
  const auto& command = m_route["list"][row];
  const auto args = command.find("parameters");
  m_code = codeOf(command);
  m_loading = true;
  const bool editable = m_code > END_CODE && args != command.end() && validParameters(m_code, *args);
  if (m_code == magic_enum::enum_integer(EventCode::Script_del_Movement)) {
    ore::script::configureGameScript(*m_parameters, m_mz, ore::script::GameScriptContext::Movement);
  } else {
    m_parameters->setLanguage({});
  }

  m_parameters->setVisible(editable && (m_code == magic_enum::enum_integer(EventCode::Change_Image) || m_code == magic_enum::enum_integer(EventCode::Script_del_Movement)));
  m_parameters->setText(m_parameters->isVisible() ? (*args)[0].get<std::string>() : "");
  m_character->setVisible(editable && m_code == magic_enum::enum_integer(EventCode::Change_Image));
  updateCharacter();
  m_audio->setVisible(editable && m_code == magic_enum::enum_integer(EventCode::Play_SE_del_Movement));
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    m_fields[i]->setVisible(false);
    m_numbers[i]->setVisible(false);
    m_labels[i]->setVisible(false);
  }

  auto number = [&](int i, int low, int high) {
    m_fields[i]->setVisible(true);
    m_labels[i]->setVisible(true);
    m_numbers[i]->setVisible(true);
    m_numbers[i]->setRange(low, high);
    m_numbers[i]->setValue((*args)[i].get<int>());
  };

  if (editable) {
    switch (static_cast<EventCode>(m_code)) {
    case EventCode::Jump:
      number(0, -1000, 1000);
      number(1, -1000, 1000);
      break;
    case EventCode::Wait_del_Movement:
      number(0, 1, 9999);
      break;
    case EventCode::Switch_ON:
    case EventCode::Switch_OFF:
      number(0, 1, ObjectLimits::UNLIMITED);
      break;
    case EventCode::Speed:
      number(0, magic_enum::enum_integer(MovementSpeed::x8_Slower), magic_enum::enum_integer(MovementSpeed::x4_Faster));
      break;
    case EventCode::Frequency:
      number(0, magic_enum::enum_integer(MovementFrequency::Lowest), magic_enum::enum_integer(MovementFrequency::Highest));
      break;
    case EventCode::Change_Image:
      number(1, 0, 7);
      break;
    case EventCode::Change_Opacity:
      number(0, 0, 255);
      break;
    case EventCode::Change_Blend_Mode:
      number(0, magic_enum::enum_integer(Blend::Normal), magic_enum::enum_integer(Blend::Screen));
      break;
    default:
      break;
    }
  }

  m_loading = false;
  updateButtons();
}

void MoveRouteDialog::updateButtons() {
  const int row = m_commands->currentRow();
  const int last = m_commands->count() - 1;
  const bool hasSteps = firstStep() < pastStep();
  m_up->setEnabled(hasSteps && firstStep() > 0);
  m_down->setEnabled(hasSteps && pastStep() < last);
  m_delete->setEnabled(hasSteps);
  m_parameterLabel->setText(m_code == UNKNOWN_CODE ? glacier::tr("Unknown command. Its settings will be preserved.") : glacier::tr(NAMES.at(static_cast<size_t>(m_code))));
  if (m_audio->isVisible() && row >= 0) {
    const auto& name = m_route["list"][row]["parameters"][0]["name"].get_ref<const std::string&>();
    m_audio->setText(name.empty() ? glacier::tr("(None)") : name);
  }

  if (m_code == magic_enum::enum_integer(EventCode::Change_Image)) {
    m_parameterLabel->setText(glacier::tr("Character sheet"));
  }

  m_labels.at(1)->setText(m_code == magic_enum::enum_integer(EventCode::Jump) ? glacier::tr("Y offset") : glacier::tr("Index"));
  switch (static_cast<EventCode>(m_code)) {
  case EventCode::Jump:
    m_labels[0]->setText(glacier::tr("X offset"));
    break;
  case EventCode::Wait_del_Movement:
    m_labels[0]->setText(glacier::tr("Frames"));
    break;
  case EventCode::Switch_ON:
  case EventCode::Switch_OFF:
    m_labels[0]->setText(glacier::tr("Switch ID"));
    break;
  case EventCode::Speed:
    m_labels[0]->setText(glacier::tr("Speed"));
    break;
  case EventCode::Frequency:
    m_labels[0]->setText(glacier::tr("Frequency"));
    break;
  case EventCode::Change_Opacity:
    m_labels[0]->setText(glacier::tr("Opacity"));
    break;
  case EventCode::Change_Blend_Mode: {
    constexpr std::array blend{trNoop("Normal"), trNoop("Additive"), trNoop("Multiply"), trNoop("Screen")};
    if (m_numbers[0]->isVisible()) {
      m_labels[0]->setText(glacier::tr(blend[m_numbers[0]->value()]));
    }

    break;
  }
  default:
    break;
  }
}

Json MoveRouteDialog::characterImage() const {
  const auto& args = m_route["list"][m_commands->currentRow()]["parameters"];
  return {{"characterName", args[0]}, {"characterIndex", args[1]}};
}

void MoveRouteDialog::updateCharacter() {
  if (m_character->isVisible()) {
    const auto graphic = EventGraphic::loadImage(characterImage());
    m_character->setImage(graphic.sheet, graphic.source);
  }
}

void MoveRouteDialog::updateRow() {
  updateCharacter();
  const int row = m_commands->currentRow();
  m_commands->setCellText(row, 0, display(m_route["list"][row]));
  updateButtons();
}

int MoveRouteDialog::firstStep() const {
  return glacier::util::min(m_anchor, m_commands->currentRow());
}

int MoveRouteDialog::pastStep() const {
  // The end command belongs to the route and never travels on the clipboard.
  return glacier::util::min(m_commands->count() - 1, glacier::util::max(m_anchor, m_commands->currentRow()) + 1);
}

void MoveRouteDialog::selectStep(int row, bool extend) {
  if (row < 0 || row >= m_commands->count()) {
    return;
  }

  const int anchor = extend ? m_anchor : row;
  m_commands->setCurrentRow(row);
  m_anchor = anchor;
  m_commands->setSelectionRange(firstStep(), glacier::util::max(row, m_anchor));
  updateButtons();
}

void MoveRouteDialog::record() {
  const int row = m_commands->currentRow();
  if (!m_history.empty() && m_history[m_revision].route == m_route && m_history[m_revision].target == m_targetId) {
    m_history[m_revision].row = row;
    m_history[m_revision].anchor = m_anchor;
    return;
  }

  if (!m_history.empty()) {
    m_history.resize(m_revision + 1);
  }

  if (m_history.size() == 128) {
    m_history.pop_front();
  }

  m_history.push_back({m_route, row, m_anchor, m_targetId});
  m_revision = m_history.size() - 1;
  m_undo->setEnabled(m_revision > 0);
  m_redo->setEnabled(false);
}

void MoveRouteDialog::restore(bool redo) {
  record();
  if (redo ? m_revision + 1 >= m_history.size() : m_revision == 0) {
    return;
  }

  m_revision = redo ? m_revision + 1 : m_revision - 1;
  const auto& state = m_history[m_revision];
  m_route = state.route;
  if (state.target != m_targetId) {
    m_targetId = state.target;
    populateTargets();
    previewTarget();
  }

  m_loading = true;
  for (size_t i = 0; i < KEYS.size(); ++i) {
    m_flags[i]->setChecked(m_route.contains(KEYS[i]) && m_route[KEYS[i]] == true);
  }

  m_loading = false;
  refresh(state.anchor);
  selectStep(state.row, true);
  m_undo->setEnabled(m_revision > 0);
  m_redo->setEnabled(m_revision + 1 < m_history.size());
}

void MoveRouteDialog::insertCommand(int code, int before, const std::vector<int>& path) {
  if (code < FIRST_MOVE || std::cmp_greater_equal(code, NAMES.size()) || before < 0 || before >= m_commands->count()) {
    return;
  }

  auto steps = Json::array();
  for (int move : path) {
    steps.push_back({{"code", move}, {"parameters", Json::array()}});
  }

  steps.push_back({{"code", code}, {"parameters", defaults(code)}});
  insertSteps(steps, before);
}

int MoveRouteDialog::dropRow(glacier::Vec2 point) const {
  const int last = m_commands->count() - 1;
  if (last < 0 || !m_commands->isVisible() || !m_commands->isEnabled() || !m_commands->geometry().contains(point)) {
    return -1;
  }

  const int row = m_commands->rowAt(point);
  if (row < 0) {
    return point.y >= m_commands->rowRect(last).bottom() ? last : -1;
  }

  // A drop below the last action still belongs before the route terminator.
  return point.y > glacier::util::rectCenter(m_commands->rowRect(row)).y ? glacier::util::min(row + 1, last) : row;
}

bool MoveRouteDialog::handlePaletteDrag(const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (m_drag.code == END_CODE) {
    return false;
  }

  if (!m_choices->isVisible() || event.type == FocusLost || event.type == KeyEscape || event.type == MouseDown || (event.type == MouseMove && event.leftButtonHeld == false)) {
    m_drag = {};
    return event.type == KeyEscape;
  }

  if (event.type == MouseWheel) {
    m_commands->handleWheel(event.y, m_pointer);
    return true;
  }

  if (event.type != MouseMove && (event.type != MouseUp || event.button != 1)) {
    return false;
  }

  constexpr float dragDistance = 4.F;
  m_pointer = {.x = event.x, .y = event.y};
  const auto distance = m_pointer - m_drag.origin;
  m_drag.active = m_drag.active || (distance.x * distance.x) + (distance.y * distance.y) >= dragDistance * dragDistance;
  if (event.type == MouseMove) {
    m_choices->handleMouseMove(m_pointer);
    return m_drag.active;
  }

  const auto drag = std::exchange(m_drag, PaletteDrag{});
  if (const int row = dropRow(m_pointer); drag.active && row >= 0) {
    insertCommand(drag.code, row, {});
    for (auto* widget : glacier::FocusChain(*this).tabStops()) {
      widget->setFocused(widget == m_commands);
    }
  }

  return drag.active;
}

void MoveRouteDialog::paintPaletteDrag(glacier::render::Renderer& renderer, const glacier::Theme& theme) const {
  if (!m_drag.active) {
    return;
  }

  const int row = dropRow(m_pointer);
  const auto& palette = theme.palette;
  if (row >= 0) {
    const glacier::Rect bounds = m_commands->rowRect(row);
    renderer.pushClipRect(m_commands->geometry());
    renderer.drawLine({.x = bounds.x, .y = bounds.y}, {.x = bounds.right(), .y = bounds.y}, palette.accent, 2.F);
    renderer.popClipRect();
  }

  constexpr float offset = 10.F;
  constexpr float size = 28.F;
  const glacier::Rect badge{.x = m_pointer.x + offset, .y = m_pointer.y + offset, .width = size, .height = size};
  renderer.drawRect(badge, palette.surface, row >= 0 ? palette.accent : palette.border, 4.F);
  renderer.drawImage(badge.inset(glacier::Margins::uniform(4.F)), m_choices->cellIcon(m_drag.code - FIRST_MOVE, 0));
}

bool MoveRouteDialog::handlePlacement(const glacier::render::InputEvent& event) {
  if (!m_placement->isVisible()) {
    return false;
  }

  using enum glacier::render::InputEventType;
  const glacier::Vec2 point{event.x, event.y};
  if (event.type == FocusLost || event.type == KeyEscape || (event.type == MouseDown && (!m_placement->geometry().contains(point) || event.button != 1))) {
    m_placement->setVisible(false);
    return true;
  }

  if (m_placement->handleScrollBarEvent(event)) {
    return true;
  }

  if (event.type == MouseMove) {
    m_placement->handleMouseMove(point);
  }

  if (event.type == MouseWheel) {
    m_placement->handleWheel(event.y, m_pointer);
  }

  const int last = m_placement->count() - 1;
  if (event.type == KeyUp || event.type == KeyDown || event.type == KeyHome || event.type == KeyEnd) {
    const int row = event.type == KeyHome ? 0 : event.type == KeyEnd ? last : m_placement->currentRow() + (event.type == KeyUp ? -1 : 1);
    m_placement->setCurrentRow(glacier::util::clamp(row, 0, last));
  }

  if (event.type == KeyEnter || (event.type == MouseDown && event.button == 1 && m_placement->handleClick(point))) {
    m_placement->setVisible(false);
    const int row = m_placement->currentRow();
    m_choices->setCurrentRow(row);
    insertCommand(row + 1, m_before, m_approach);
  }

  return true;
}

void MoveRouteDialog::insertSteps(const Json& steps, int before) {
  if (!steps.is_array() || steps.empty()) {
    return;
  }

  for (const auto& step : steps) {
    const int code = codeOf(step);
    if (code <= END_CODE || (!step.contains("parameters") ? !defaults(code).empty() : !validParameters(code, step.at("parameters")))) {
      return;
    }
  }

  record();
  const int row = before < 0 ? firstStep() : before;
  auto& list = m_route["list"];
  list.insert(list.begin() + row, steps.begin(), steps.end());
  refresh(row);
  selectStep(row + int(steps.size()) - 1, before < 0);
  record();
}

void MoveRouteDialog::removeSteps() {
  if (firstStep() >= pastStep()) {
    return;
  }

  record();
  const int row = firstStep();
  auto& list = m_route["list"];
  list.erase(list.begin() + row, list.begin() + pastStep());
  refresh(row);
  record();
}

void MoveRouteDialog::move(int offset) {
  const int first = firstStep();
  const int end = pastStep();
  if (first >= end || first + offset < 0 || end + offset >= m_commands->count()) {
    return;
  }

  record();
  auto& list = m_route["list"].get_ref<Json::array_t&>();
  if (offset < 0) {
    std::rotate(list.begin() + first - 1, list.begin() + first, list.begin() + end);
  } else {
    std::rotate(list.begin() + first, list.begin() + end, list.begin() + end + 1);
  }

  refresh(first + offset);
  selectStep(end + offset - 1, true);
  record();
}

void MoveRouteDialog::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  if (!isOpen()) {
    return;
  }

  if (m_imagePicker.handle(event)) {
    return;
  }

  if (m_picker.isOpen()) {
    m_picker.handle(event, viewport);
    return;
  }

  using enum glacier::render::InputEventType;
  if (m_target->handlePopupEvent(event)) {
    return;
  }

  if (event.type == MouseMove) {
    m_pointer = {event.x, event.y};
  }

  if (handlePaletteDrag(event)) {
    return;
  }

  if (handlePlacement(event)) {
    return;
  }

  if (handleFormButton(*m_form, event,
                       {m_togglePreview, m_undo, m_redo, m_audio, m_character, m_up, m_down, m_delete, m_insert, m_flags.at(0), m_flags.at(1), m_flags.at(2), m_buttons.at(0), m_buttons.at(1)})) {
    return;
  }

  if (m_preview->isVisible()) {
    if (event.type == MouseDown) {
      syncPreview();
    }

    if (m_preview->handle(event)) {
      return;
    }
  }

  if (event.type != MouseMove && event.type != MouseLeave) {
    record();
  }

  if (event.type == KeyUndo || event.type == KeyRedo) {
    restore(event.type == KeyRedo);
    return;
  }

  if (m_commands->isFocused()) {
    if (event.type == KeyDelete) {
      removeSteps();
      return;
    }

    if (event.type == KeyCut || event.type == KeyCopy || event.type == KeyPaste) {
      auto& clipboard = ::ClipboardManager::instance();
      constexpr auto kind = ::ClipboardManager::Kind::MovementCommand;
      if (event.type == KeyPaste) {
        if (auto steps = clipboard.get(kind)) {
          insertSteps(*steps);
        }
      } else if (firstStep() < pastStep()) {
        const auto& list = m_route["list"];
        const auto copied = clipboard.set(kind, Json(list.begin() + firstStep(), list.begin() + pastStep()));
        if (copied && event.type == KeyCut) {
          removeSteps();
        }
      }

      return;
    }

    if (event.type == KeyUp || event.type == KeyDown || event.type == KeyHome || event.type == KeyEnd) {
      const int last = m_commands->count() - 1;
      const int row = event.type == KeyHome ? 0 : event.type == KeyEnd ? last : m_commands->currentRow() + (event.type == KeyUp ? -1 : 1);
      selectStep(glacier::util::clamp(row, 0, last), event.shift);
      return;
    }
  }

  if (event.type == KeyEscape) {
    if (m_parameters->completionVisible()) {
      m_parameters->hideCompletion();
      return;
    }

    reject();
    return;
  }

  if (handleMove(event, viewport) || handleViewScrollBars(event, {m_commands, m_choices})) {
    return;
  }

  // The focused script field consumes wheel events regardless of pointer position.
  if (event.type == MouseWheel && glacier::FocusChain(*this).handleEvent(event)) {
    return;
  }

  if (event.type == MouseWheel && (m_commands->handleWheel(event.y, m_pointer) || m_choices->handleWheel(event.y, m_pointer))) {
    return;
  }

  const glacier::Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_target->setHovered(m_target->isEnabled() && m_target->geometry().contains(point));
    for (auto* spin : m_numbers) {
      if (spin->isVisible()) {
        spin->handleMouseMove(point);
      }
    }

    m_parameters->setHovered(m_parameters->geometry().contains(point));
    m_commands->handleMouseMove(point);
    m_choices->handleMouseMove(point);
    for (auto* widget : glacier::FocusChain(*this).tabStops()) {
      if (auto* button = dynamic_cast<glacier::AbstractButton*>(widget)) {
        button->setHovered(button->geometry().contains(point));
      }
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    glacier::FocusChain(*this).handleEvent(event);
  }

  if ((event.type != KeyTab || m_parameters->completionVisible()) && m_parameters->handleEvent(event)) {
    return;
  }

  glacier::FocusChain focus(*this);
  if (event.type != MouseDown && focus.handleEvent(event)) {
    return;
  }

  if (event.type == MouseDown && event.button == 1) {
    if (focus.current() == m_target && m_target->isEnabled() && m_target->geometry().contains(point)) {
      m_showTargets = true;
    } else if (auto* spin = dynamic_cast<glacier::SpinBox*>(focus.current())) {
      spin->handleClick(point);
    } else if (const int row = m_commands->rowAt(point); row >= 0) {
      selectStep(row, event.shift);
    } else if (m_choices->handleClick(point)) {
      if (event.clicks == 2) {
        m_insert->click();
      } else {
        m_drag = {.code = m_choices->currentRow() + FIRST_MOVE, .origin = point};
      }
    }
  } else if (event.type == KeyEnter && focus.current() == m_target && m_target->isEnabled()) {
    m_showTargets = true;
  } else if (event.type == KeyEnter && focus.current() == m_choices) {
    m_insert->click();
  }
}

void MoveRouteDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto viewport = renderer.currentClipRect();
  const bool hasMap = m_map && m_map->document.width > 0 && m_map->document.height > 0;
  const bool wide = hasMap && viewport.width >= 890;
  layoutIn(viewport, {wide ? 1120.f : 740.f, 680});
  const auto area = contentsRect().inset(glacier::Margins::uniform(12));
  // Compact mode reuses the same preview, including its in-progress route
  // and camera, in the space normally occupied by the command palette.
  m_togglePreview->setVisible(hasMap && !wide);
  const bool compactPreview = m_togglePreview->isVisible() && m_togglePreview->isChecked();
  m_preview->setVisible(wide || compactPreview);
  m_choiceLabel->setVisible(!compactPreview);
  m_choices->setVisible(!compactPreview);
  m_insert->setVisible(!compactPreview);
  m_preview->setFixedWidth(wide ? glacier::util::max(300.f, area.width * .41f) : 0.f);
  const float optionsHeight = glacier::util::min(116.f, area.height * .26f);
  m_options->setFixedHeight(optionsHeight);
  m_parameterArea->setFixedHeight(optionsHeight);
  const float fieldHeight = glacier::util::clamp(optionsHeight - 26.f, 34.f, 78.f);
  m_character->setFixedSize({fieldHeight, fieldHeight});
  m_parameters->setFixedHeight(m_code == magic_enum::enum_integer(EventCode::Change_Image) ? fieldHeight - 34 : fieldHeight);
  m_form->setGeometry(area);
  if (compactPreview) {
    m_preview->setGeometry(m_choiceArea->geometry());
  }

  syncPreview();
  record();
  m_footer.layout(m_buttonRow->geometry(), m_buttons, {m_undo, m_redo});
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  setModifiedTitle(*this, m_route != m_baseline || m_targetId != m_initialTarget);
  glacier::Dialog::render(renderer, theme);
  const int active = m_preview->isVisible() ? m_preview->activeStep() : -1;
  if (active >= 0 && active < m_commands->count() && !m_placement->isVisible()) {
    const auto highlight = [&](glacier::ListWidget* list, int row) {
      if (!list->isVisible() || row < 0 || row >= list->count()) {
        return;
      }

      if (active != m_playbackRow && !m_drag.active) {
        list->scrollToRow(row);
      }

      const auto bounds = list->rowRect(row);
      renderer.pushClipRect(list->geometry());
      renderer.drawRect(bounds.inset(glacier::Margins::uniform(1)), glacier::Color::fromHex(0xffd246, .18f), glacier::Color::fromHex(0xffd246), 3, 1.5f);
      renderer.popClipRect();
    };

    highlight(m_commands, active);
    highlight(m_choices, codeOf(m_route.at("list").at(static_cast<size_t>(active))) - FIRST_MOVE);
  }

  m_playbackRow = active;
  paintPaletteDrag(renderer, theme);
  if (std::exchange(m_showTargets, false)) {
    m_target->showPopup(renderer);
  }

  m_target->pollPopupEvents();
  m_target->renderPopup(renderer, theme);
  m_picker.render(renderer, theme);
  m_imagePicker.render(renderer, theme);
}
} // namespace editor
