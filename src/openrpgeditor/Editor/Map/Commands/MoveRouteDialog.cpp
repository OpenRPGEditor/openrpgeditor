#include "Editor/Map/Commands/MoveRouteDialog.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Map/Commands/MovementRoutePreview.hpp"
#include "Editor/Map/EventGraphic.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"

namespace editor {
using namespace glacier;
namespace {
using Json = nlohmann::ordered_json;

// MV and MZ store the command's array index as its code.
constexpr std::array names{trNoop("End"),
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
constexpr std::array keys{"repeat", "skippable", "wait"};

int codeOf(const Json& command) {
  auto it = command.find("code");
  return it != command.end() && it->is_number_integer() && *it >= 0 && *it < names.size() ? it->get<int>() : -1;
}

Json defaults(int code) {
  switch (code) {
  case 14:
    return {0, 0};
  case 15:
    return {60};
  case 27:
  case 28:
    return {1};
  case 29:
    return {4};
  case 30:
    return {3};
  case 41:
    return {"", 0};
  case 42:
    return {255};
  case 43:
    return {0};
  case 44:
    return Json::array({{{"name", ""}, {"volume", 90}, {"pitch", 100}, {"pan", 0}}});
  case 45:
    return {""};
  default:
    return Json::array();
  }
}

bool validParameters(int code, const Json& args) {
  if (!args.is_array())
    return false;
  if (code < 0)
    return true;
  if (args.size() < defaults(code).size())
    return false;
  auto number = [&](int index, int low, int high) { return args[index].is_number_integer() && args[index] >= low && args[index] <= high; };
  switch (code) {
  case 14:
    return number(0, -1000, 1000) && number(1, -1000, 1000);
  case 15:
    return number(0, 1, 9999);
  case 27:
  case 28:
    return number(0, 1, 9999);
  case 29:
    return number(0, 1, 6);
  case 30:
    return number(0, 1, 5);
  case 41:
    return args[0].is_string() && number(1, 0, 7);
  case 42:
    return number(0, 0, 255);
  case 43:
    return number(0, 0, 3);
  case 44: {
    const auto& sound = args[0];
    return sound.contains("name") && sound["name"].is_string() && sound.contains("volume") && sound["volume"].is_number() && sound.contains("pitch") && sound["pitch"].is_number() &&
           sound.contains("pan") && sound["pan"].is_number();
  }
  case 45:
    return args[0].is_string();
  default:
    return true;
  }
}

std::string display(const Json& command) {
  const int code = codeOf(command);
  if (code < 0) {
    const auto id = command.find("code");
    return id != command.end() && id->is_number_integer() ? trFormat("Command {}", id->get<int64_t>()) : tr("Unknown command");
  }
  auto text = tr(names[code]);
  const auto args = command.find("parameters");
  if (args == command.end() || !validParameters(code, *args))
    return text;
  if (code == 44) {
    const auto& name = (*args)[0]["name"].get_ref<const std::string&>();
    return text + "  " + (name.empty() ? tr("(None)") : name);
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

MoveRouteDialog::MoveRouteDialog()
: Dialog(tr("Move Route")) {
  setOpen(false);
  m_undo = emplaceChild<PushButton>();
  m_redo = emplaceChild<PushButton>();
  m_undo->clicked.connect([this] { restore(false); });
  m_redo->clicked.connect([this] { restore(true); });
  m_target = emplaceChild<ComboBox>();
  m_target->setObjectName("routeTarget");
  m_target->currentIndexChanged.connect([this](int row) {
    if (m_loading || m_autonomous || row < 0 || size_t(row) >= m_targetIds.size())
      return;
    record();
    m_targetId = m_targetIds[row];
    previewTarget();
    record();
  });
  m_togglePreview = emplaceChild<PushButton>();
  m_togglePreview->setObjectName("toggleRoutePreview");
  m_togglePreview->setCheckable(true);
  m_preview = emplaceChild<MovementRoutePreview>();
  m_preview->setObjectName("routePreview");
  m_preview->stepSelected.connect([this](int row, bool extend) {
    selectStep(row, extend);
    for (auto* item : FocusChain(*this).tabStops())
      item->setFocused(item == m_commands);
  });
  m_preview->strokeFinished.connect([this](int before, std::vector<int> moves) {
    auto steps = Json::array();
    for (int code : moves)
      steps.push_back({{"code", code}, {"parameters", Json::array()}});
    insertSteps(steps, before);
    selectStep(before + int(moves.size()), false);
  });
  m_preview->movesRequested.connect([this](std::vector<int> moves) {
    auto commands = Json::array();
    for (int code : moves)
      commands.push_back({{"code", code}, {"parameters", Json::array()}});
    insertSteps(commands);
  });
  m_routeLabel = emplaceChild<Label>();
  m_choiceLabel = emplaceChild<Label>();
  m_parameterLabel = emplaceChild<Label>();
  m_commands = emplaceChild<ListWidget>();
  m_commands->setObjectName("routeSteps");
  m_commands->rowSelected.connect([this](int row) {
    if (row >= 0) {
      m_anchor = row;
      m_commands->setSelectionRange(-1, -1);
      select(row);
    }
  });
  m_up = emplaceChild<PushButton>();
  m_down = emplaceChild<PushButton>();
  m_down->setObjectName("moveDown");
  m_delete = emplaceChild<PushButton>();
  m_up->clicked.connect([this] { move(-1); });
  m_down->clicked.connect([this] { move(1); });
  m_delete->clicked.connect([this] { removeSteps(); });
  m_choices = emplaceChild<ListWidget>();
  m_choices->setObjectName("movementCommands");
  m_insert = emplaceChild<PushButton>();
  m_insert->clicked.connect([this] {
    const int code = m_choices->currentRow() + 1;
    insertCommand(code, firstStep(), {});
  });
  m_parameters = emplaceChild<ScriptEditor>();
  m_parameters->textChanged.connect([this](std::string_view text) {
    if (!m_loading && (m_code == 41 || m_code == 45)) {
      m_route["list"][m_commands->currentRow()]["parameters"][0] = std::string(text);
      updateRow();
    }
  });
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    m_labels[i] = emplaceChild<Label>();
    m_numbers[i] = emplaceChild<SpinBox>();
    m_numbers[i]->valueChanged.connect([this, i](int value) {
      if (m_loading || !m_numbers[i]->isVisible())
        return;
      m_route["list"][m_commands->currentRow()]["parameters"][i] = value;
      updateRow();
    });
  }
  m_character = emplaceChild<CheckerboardButton>();
  m_character->setObjectName("chooseCharacter");
  m_character->clicked.connect([this] {
    if (m_character->isVisible())
      m_imagePicker.openCharacter(characterImage());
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
  m_audio = emplaceChild<EllipsisButton>();
  m_audio->setObjectName("chooseAudio");
  m_audio->clicked.connect([this] {
    if (m_code == 44)
      m_picker.open(AudioCategory::Se, m_route["list"][m_commands->currentRow()]["parameters"][0]);
  });
  m_picker.accepted.connect([this] {
    m_route["list"][m_commands->currentRow()]["parameters"][0] = m_picker.audio();
    updateRow();
  });
  finished.connect([this](DialogCode) {
    m_target->hidePopup();
    m_showTargets = false;
    if (m_imagePicker.isOpen())
      m_imagePicker.reject();
    if (m_picker.isOpen())
      m_picker.reject();
  });
  m_options = emplaceChild<GroupBox>();
  for (size_t i = 0; i < keys.size(); ++i) {
    m_flags[i] = m_options->emplaceChild<CheckBox>();
    m_flags[i]->setObjectName(keys[i]);
    m_flags[i]->toggled.connect([this, i](bool checked) {
      if (!m_loading)
        m_route[keys[i]] = checked;
    });
  }
  m_placement = emplaceChild<ListWidget>();
  m_placement->setObjectName("placeMovement");
  m_placement->setVisible(false);
  m_preview->placementRequested.connect([this](int before, std::vector<int> path, Vec2 point) {
    m_before = before;
    m_approach = std::move(path);
    const auto area = contentsRect();
    const float width = util::min(268.f, area.width);
    const float height = util::min(12 * m_placement->rowHeight() + 2, area.height);
    m_placement->setGeometry({util::clamp(point.x, area.x, area.right() - width), util::clamp(point.y, area.y, area.bottom() - height), width, height});
    m_placement->setVisible(true);
    m_placement->setCurrentRow(m_choices->currentRow());
    m_placement->scrollToRow(m_placement->currentRow());
    m_placement->clearHover();
  });
  m_buttons[0] = emplaceChild<PushButton>();
  m_buttons[1] = emplaceChild<PushButton>();
  m_buttons[0]->clicked.connect([this] { accept(); });
  m_buttons[1]->clicked.connect([this] { reject(); });
  translate();
  m_translationChange = translations().changed.connectScoped([this] { translate(); });
}

void MoveRouteDialog::translate() {
  setTitle(tr("Move Route"));
  m_routeLabel->setText(tr("Target"));
  m_options->setTitle(tr("Options"));
  m_togglePreview->setText(tr("Preview"));
  if (isOpen())
    populateTargets();
  m_choiceLabel->setText(tr("Movement Commands"));
  m_undo->setText(tr("Undo"));
  m_redo->setText(tr("Redo"));
  m_up->setText(tr("Up"));
  m_down->setText(tr("Down"));
  m_delete->setText(tr("Delete"));
  m_insert->setText(tr("Insert Before"));
  m_flags[0]->setText(tr("Repeat Movements"));
  m_flags[1]->setText(tr("Skip If Cannot Move"));
  m_flags[2]->setText(tr("Wait for Completion"));
  m_buttons[0]->setText(tr("OK"));
  m_buttons[1]->setText(tr("Cancel"));
  const int choice = m_choices->currentRow();
  for (auto* list : {m_choices, m_placement}) {
    list->clear();
    for (size_t i = 1; i < names.size(); ++i)
      list->addItem(tr(names[i]), ResourceManager::instance()->loadEditorTexture(commandIconPath(int(i))));
  }
  m_choices->setCurrentRow(util::max(0, choice));
  if (isOpen()) {
    for (int i = 0; i < m_commands->count(); ++i)
      m_commands->setCellText(i, 0, display(m_route["list"][i]));
    updateButtons();
  }
}

void MoveRouteDialog::setContext(const MapState* map, const Json& event, const Json& page) {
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
  for (const auto* key : {"image", "directionFix", "through", "walkAnime", "stepAnime", "moveSpeed"})
    if (page.contains(key))
      m_page[key] = page.at(key);
}

void MoveRouteDialog::populateTargets() {
  const bool loading = std::exchange(m_loading, true);
  std::vector<std::string> labels;
  m_targetIds.clear();
  auto add = [&](int id, std::string label) {
    m_targetIds.push_back(id);
    labels.push_back(std::move(label));
  };
  if (!m_autonomous)
    add(-1, tr("Player"));
  add(0, tr("This Event"));
  if (!m_autonomous && m_map) {
    for (const auto& actor : m_map->actors)
      if (actor.id > 0)
        add(actor.id, std::format("{:03}: {}", actor.id, m_map->eventName(actor)));
  }
  if (!std::ranges::contains(m_targetIds, m_targetId))
    add(m_targetId, trFormat("Event {}", m_targetId));
  m_target->setItems(std::move(labels));
  m_target->setCurrentIndex(int(std::ranges::find(m_targetIds, m_targetId) - m_targetIds.begin()));
  m_loading = loading;
}

void MoveRouteDialog::previewTarget() {
  const int actor = m_targetId < 0 ? 0 : m_targetId == 0 ? m_eventId : m_targetId;
  m_preview->setMap(m_map, actor);
  if (m_map && actor == m_eventId && m_x >= 0 && m_x < m_map->document.width && m_y >= 0 && m_y < m_map->document.height)
    m_preview->setCharacter(m_x, m_y, m_page);
}

void MoveRouteDialog::syncPreview() {
  if (m_preview->isVisible())
    m_preview->setRoute(m_route, firstStep(), util::max(m_anchor, m_commands->currentRow()), firstStep());
}

void MoveRouteDialog::open(const Json& route, std::optional<int> target) {
  if (!route.is_object() || (route.contains("list") && !route["list"].is_array()))
    return;
  if (m_picker.isOpen())
    m_picker.reject();
  if (m_imagePicker.isOpen())
    m_imagePicker.reject();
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
  if (list.empty() || codeOf(list.back()) != 0)
    list.push_back({{"code", 0}, {"parameters", Json::array()}});
  m_loading = true;
  for (size_t i = 0; i < keys.size(); ++i) {
    const auto it = route.find(keys[i]);
    m_flags[i]->setChecked(it != route.end() && it->is_boolean() ? it->get<bool>() : i == 0);
    if (it == route.end() && !(m_autonomous && i == 2))
      m_route[keys[i]] = m_flags[i]->isChecked();
  }
  m_loading = false;
  m_baseline = m_route;
  setOpen(true);
  m_history.clear();
  m_revision = 0;
  refresh(0);
  record();
  for (auto* widget : FocusChain(*this).tabStops())
    widget->setFocused(widget == m_commands);
}

void MoveRouteDialog::refresh(int row) {
  m_commands->clear();
  for (const auto& command : m_route["list"])
    m_commands->addItem(display(command), ResourceManager::instance()->loadEditorTexture(commandIconPath(codeOf(command))));
  m_commands->setCurrentRow(row);
}

void MoveRouteDialog::select(int row) {
  const auto& command = m_route["list"][row];
  const auto args = command.find("parameters");
  m_code = codeOf(command);
  m_loading = true;
  const bool editable = m_code > 0 && args != command.end() && validParameters(m_code, *args);
  m_parameters->setVisible(editable && (m_code == 41 || m_code == 45));
  m_parameters->setText(m_parameters->isVisible() ? (*args)[0].get<std::string>() : "");
  m_character->setVisible(editable && m_code == 41);
  updateCharacter();
  m_audio->setVisible(editable && m_code == 44);
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    m_numbers[i]->setVisible(false);
    m_labels[i]->setVisible(false);
  }
  auto number = [&](int i, int low, int high) {
    m_labels[i]->setVisible(true);
    m_numbers[i]->setVisible(true);
    m_numbers[i]->setRange(low, high);
    m_numbers[i]->setValue((*args)[i].get<int>());
  };
  if (editable) {
    switch (m_code) {
    case 14:
      number(0, -1000, 1000);
      number(1, -1000, 1000);
      break;
    case 15:
    case 27:
    case 28:
      number(0, 1, 9999);
      break;
    case 29:
      number(0, 1, 6);
      break;
    case 30:
      number(0, 1, 5);
      break;
    case 41:
      number(1, 0, 7);
      break;
    case 42:
      number(0, 0, 255);
      break;
    case 43:
      number(0, 0, 3);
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
  m_parameterLabel->setText(m_code < 0 ? tr("Unknown command. Its settings will be preserved.") : tr(names[m_code]));
  if (m_audio->isVisible() && row >= 0) {
    const auto& name = m_route["list"][row]["parameters"][0]["name"].get_ref<const std::string&>();
    m_audio->setText(name.empty() ? tr("(None)") : name);
  }
  if (m_code == 41)
    m_parameterLabel->setText(tr("Character sheet"));
  m_labels[1]->setText(m_code == 14 ? tr("Y offset") : tr("Index"));
  switch (m_code) {
  case 14:
    m_labels[0]->setText(tr("X offset"));
    break;
  case 15:
    m_labels[0]->setText(tr("Frames"));
    break;
  case 27:
  case 28:
    m_labels[0]->setText(tr("Switch ID"));
    break;
  case 29:
    m_labels[0]->setText(tr("Speed"));
    break;
  case 30:
    m_labels[0]->setText(tr("Frequency"));
    break;
  case 42:
    m_labels[0]->setText(tr("Opacity"));
    break;
  case 43: {
    constexpr std::array blend{trNoop("Normal"), trNoop("Additive"), trNoop("Multiply"), trNoop("Screen")};
    if (m_numbers[0]->isVisible())
      m_labels[0]->setText(tr(blend[m_numbers[0]->value()]));
    break;
  }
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

int MoveRouteDialog::firstStep() const { return util::min(m_anchor, m_commands->currentRow()); }

int MoveRouteDialog::pastStep() const {
  // The end command belongs to the route and never travels on the clipboard.
  return util::min(m_commands->count() - 1, util::max(m_anchor, m_commands->currentRow()) + 1);
}

void MoveRouteDialog::selectStep(int row, bool extend) {
  if (row < 0 || row >= m_commands->count())
    return;
  const int anchor = extend ? m_anchor : row;
  m_commands->setCurrentRow(row);
  m_anchor = anchor;
  m_commands->setSelectionRange(firstStep(), util::max(row, m_anchor));
  updateButtons();
}

void MoveRouteDialog::record() {
  const int row = m_commands->currentRow();
  if (!m_history.empty() && m_history[m_revision].route == m_route && m_history[m_revision].target == m_targetId) {
    m_history[m_revision].row = row;
    m_history[m_revision].anchor = m_anchor;
    return;
  }
  if (!m_history.empty())
    m_history.resize(m_revision + 1);
  if (m_history.size() == 128)
    m_history.pop_front();
  m_history.push_back({m_route, row, m_anchor, m_targetId});
  m_revision = m_history.size() - 1;
  m_undo->setEnabled(m_revision > 0);
  m_redo->setEnabled(false);
}

void MoveRouteDialog::restore(bool redo) {
  record();
  if (redo ? m_revision + 1 >= m_history.size() : m_revision == 0)
    return;
  m_revision = redo ? m_revision + 1 : m_revision - 1;
  const auto& state = m_history[m_revision];
  m_route = state.route;
  if (state.target != m_targetId) {
    m_targetId = state.target;
    populateTargets();
    previewTarget();
  }
  m_loading = true;
  for (size_t i = 0; i < keys.size(); ++i)
    m_flags[i]->setChecked(m_route.contains(keys[i]) && m_route[keys[i]] == true);
  m_loading = false;
  refresh(state.anchor);
  selectStep(state.row, true);
  m_undo->setEnabled(m_revision > 0);
  m_redo->setEnabled(m_revision + 1 < m_history.size());
}

void MoveRouteDialog::insertCommand(int code, int before, const std::vector<int>& path) {
  if (code < 1 || code >= int(names.size()) || before < 0 || before >= m_commands->count())
    return;
  auto steps = Json::array();
  for (int move : path)
    steps.push_back({{"code", move}, {"parameters", Json::array()}});
  steps.push_back({{"code", code}, {"parameters", defaults(code)}});
  insertSteps(steps, before);
}

bool MoveRouteDialog::handlePlacement(const render::InputEvent& event) {
  if (!m_placement->isVisible())
    return false;
  using enum render::InputEventType;
  const Vec2 point{event.x, event.y};
  if (event.type == FocusLost || event.type == KeyEscape || (event.type == MouseDown && (!m_placement->geometry().contains(point) || event.button != 1))) {
    m_placement->setVisible(false);
    return true;
  }
  if (m_placement->handleScrollBarEvent(event))
    return true;
  if (event.type == MouseMove)
    m_placement->handleMouseMove(point);
  if (event.type == MouseWheel)
    m_placement->handleWheel(event.y, m_pointer);
  const int last = m_placement->count() - 1;
  if (event.type == KeyUp || event.type == KeyDown || event.type == KeyHome || event.type == KeyEnd) {
    const int row = event.type == KeyHome ? 0 : event.type == KeyEnd ? last : m_placement->currentRow() + (event.type == KeyUp ? -1 : 1);
    m_placement->setCurrentRow(util::clamp(row, 0, last));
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
  if (!steps.is_array() || steps.empty())
    return;
  for (const auto& step : steps) {
    const int code = codeOf(step);
    if (code <= 0 || (!step.contains("parameters") ? !defaults(code).empty() : !validParameters(code, step["parameters"])))
      return;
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
  if (firstStep() >= pastStep())
    return;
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
  if (first >= end || first + offset < 0 || end + offset >= m_commands->count())
    return;
  record();
  auto& list = m_route["list"].get_ref<Json::array_t&>();
  if (offset < 0)
    std::rotate(list.begin() + first - 1, list.begin() + first, list.begin() + end);
  else
    std::rotate(list.begin() + first, list.begin() + end, list.begin() + end + 1);
  refresh(first + offset);
  selectStep(end + offset - 1, true);
  record();
}

void MoveRouteDialog::handle(const render::InputEvent& event, Rect viewport) {
  if (!isOpen())
    return;
  if (m_imagePicker.handle(event))
    return;
  if (m_picker.isOpen()) {
    m_picker.handle(event, viewport);
    return;
  }
  using enum render::InputEventType;
  if (m_target->handlePopupEvent(event))
    return;
  if (event.type == MouseMove)
    m_pointer = {event.x, event.y};
  if (handlePlacement(event))
    return;
  if (m_preview->isVisible()) {
    if (event.type == MouseDown)
      syncPreview();
    if (m_preview->handle(event))
      return;
  }
  if (event.type != MouseMove && event.type != MouseLeave)
    record();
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
        if (auto steps = clipboard.get(kind))
          insertSteps(*steps);
      } else if (firstStep() < pastStep()) {
        const auto& list = m_route["list"];
        const auto copied = clipboard.set(kind, Json(list.begin() + firstStep(), list.begin() + pastStep()));
        if (copied && event.type == KeyCut)
          removeSteps();
      }
      return;
    }
    if (event.type == KeyUp || event.type == KeyDown || event.type == KeyHome || event.type == KeyEnd) {
      const int last = m_commands->count() - 1;
      const int row = event.type == KeyHome ? 0 : event.type == KeyEnd ? last : m_commands->currentRow() + (event.type == KeyUp ? -1 : 1);
      selectStep(util::clamp(row, 0, last), event.shift);
      return;
    }
  }
  if (event.type == KeyEscape) {
    reject();
    return;
  }
  if (handleMove(event, viewport) || handleViewScrollBars(event, {m_commands, m_choices}))
    return;
  // The focused script field consumes wheel events regardless of pointer position.
  if (event.type == MouseWheel && FocusChain(*this).handleEvent(event))
    return;
  if (event.type == MouseWheel && (m_commands->handleWheel(event.y, m_pointer) || m_choices->handleWheel(event.y, m_pointer)))
    return;
  const Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_target->setHovered(m_target->isEnabled() && m_target->geometry().contains(point));
    for (auto* spin : m_numbers)
      if (spin->isVisible())
        spin->handleMouseMove(point);
    m_parameters->setHovered(m_parameters->geometry().contains(point));
    m_commands->handleMouseMove(point);
    m_choices->handleMouseMove(point);
    for (auto* widget : FocusChain(*this).tabStops())
      if (auto* button = dynamic_cast<AbstractButton*>(widget))
        button->setHovered(button->geometry().contains(point));
  }
  if (event.type == MouseDown && event.button == 1)
    FocusChain(*this).handleEvent(event);
  if (event.type != KeyTab && m_parameters->handleEvent(event))
    return;
  FocusChain focus(*this);
  if (event.type != MouseDown && focus.handleEvent(event))
    return;
  if (event.type == MouseDown && event.button == 1) {
    if (focus.current() == m_target && m_target->isEnabled() && m_target->geometry().contains(point))
      m_showTargets = true;
    else if (auto* button = dynamic_cast<AbstractButton*>(focus.current()))
      button->click();
    else if (auto* spin = dynamic_cast<SpinBox*>(focus.current()))
      spin->handleClick(point);
    else if (const int row = m_commands->rowAt(point); row >= 0)
      selectStep(row, event.shift);
    else if (m_choices->handleClick(point) && event.clicks == 2)
      m_insert->click();
  } else if (event.type == KeyEnter && focus.current() == m_target && m_target->isEnabled())
    m_showTargets = true;
  else if (event.type == KeyEnter && focus.current() == m_choices)
    m_insert->click();
}

void MoveRouteDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  const bool hasMap = m_map && m_map->document.width > 0 && m_map->document.height > 0;
  const bool wide = hasMap && viewport.width >= 890;
  layoutIn(viewport, {wide ? 1120.f : 740.f, 680});
  const auto area = contentsRect().inset(Margins::uniform(12));
  const float gap = 10;
  const float previewWidth = wide ? util::max(300.f, area.width * .41f) : 0;
  const float editorWidth = area.width - (wide ? previewWidth + gap : 0);
  const float left = util::max(202.f, (editorWidth - gap) * .5f);
  const float right = area.x + left + gap;
  const float width = editorWidth - left - gap;
  const float bottom = area.bottom() - 43;
  const float top = area.y + 34;
  const float optionsHeight = util::min(116.f, area.height * .26f);
  const float optionsY = bottom - optionsHeight;
  const float y = optionsY - 37;

  // Keep the map visible alongside both lists where it fits. On narrower
  // screens the Preview button switches the command palette to the map.
  m_togglePreview->setVisible(hasMap && !wide);
  const bool compactPreview = m_togglePreview->isVisible() && m_togglePreview->isChecked();
  m_preview->setVisible(wide || compactPreview);
  m_choiceLabel->setVisible(!compactPreview);
  m_choices->setVisible(!compactPreview);
  m_insert->setVisible(!compactPreview);
  m_routeLabel->setGeometry({area.x, area.y, 54, 27});
  m_target->setGeometry({area.x + 56, area.y, left - 56, 27});
  m_commands->setGeometry({area.x, top, left, util::max(1.f, y - top - 6)});
  const float step = (left + 6) / 3;
  m_up->setGeometry({area.x, y, step - 6, 30});
  m_down->setGeometry({area.x + step, y, step - 6, 30});
  m_delete->setGeometry({area.x + step * 2, y, step - 6, 30});
  m_options->setGeometry({area.x, optionsY, left, optionsHeight});
  const auto options = m_options->contentsRect();
  const float flagHeight = options.height / 3;
  for (size_t i = 0; i < m_flags.size(); ++i)
    m_flags[i]->setGeometry({options.x + 5, options.y + flagHeight * i, options.width - 10, flagHeight});

  m_choiceLabel->setGeometry({right, area.y, width - (m_togglePreview->isVisible() ? 88 : 0), 27});
  m_togglePreview->setGeometry({right + width - 84, area.y, 84, 27});
  m_choices->setGeometry({right, top, width, util::max(1.f, y - top - 6)});
  m_insert->setGeometry({right, y, width, 30});
  m_parameterLabel->setGeometry({right, optionsY, width, 23});
  const float fieldY = optionsY + 26;
  const float fieldHeight = util::min(78.f, bottom - fieldY);
  const float inset = m_character->isVisible() ? fieldHeight + 5 : 0;
  m_character->setGeometry({right, fieldY, fieldHeight, fieldHeight});
  m_parameters->setGeometry({right + inset, fieldY, width - inset, m_code == 41 ? fieldHeight - 34 : fieldHeight});
  m_audio->setGeometry({right, fieldY, width, 30});
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    const float x = right + inset;
    const float label = util::min(103.f, (width - inset) * .44f);
    const float line = fieldY + (m_code == 41 ? fieldHeight - 30 : i * 34);
    m_labels[i]->setGeometry({x, line, label, 30});
    m_numbers[i]->setGeometry({x + label + 4, line, width - inset - label - 4, 30});
  }
  if (compactPreview) {
    m_preview->setGeometry({right, top, width, optionsY - top - 4});
  } else {
    m_preview->setGeometry({area.right() - previewWidth, area.y, previewWidth, bottom - area.y});
  }
  syncPreview();
  record();
  m_footer.layout({area.x, area.bottom() - 34, area.width, 34}, m_buttons, {m_undo, m_redo});
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  setModifiedTitle(*this, m_route != m_baseline || m_targetId != m_initialTarget);
  Dialog::render(renderer, theme);
  const int active = m_preview->isVisible() ? m_preview->activeStep() : -1;
  if (active >= 0 && active < m_commands->count() && !m_placement->isVisible()) {
    const auto highlight = [&](ListWidget* list, int row) {
      if (!list->isVisible() || row < 0 || row >= list->count())
        return;
      if (active != m_playbackRow)
        list->scrollToRow(row);
      const auto bounds = list->rowRect(row);
      renderer.pushClipRect(list->geometry());
      renderer.drawRect(bounds.inset(Margins::uniform(1)), Color::fromHex(0xffd246, .18f), Color::fromHex(0xffd246), 3, 1.5f);
      renderer.popClipRect();
    };
    highlight(m_commands, active);
    highlight(m_choices, codeOf(m_route["list"][active]) - 1);
  }
  m_playbackRow = active;
  if (std::exchange(m_showTargets, false))
    m_target->showPopup(renderer);
  m_target->pollPopupEvents();
  m_target->renderPopup(renderer, theme);
  m_picker.render(renderer, theme);
  m_imagePicker.render(renderer, theme);
}
} // namespace editor
