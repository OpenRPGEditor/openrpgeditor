#pragma once

#include <format>

#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Map/Commands/EventFieldController.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"

inline bool testEventCommandForm() {
  using Json = nlohmann::ordered_json;
  constexpr glacier::Rect wide{0, 0, 1024, 768};
  constexpr glacier::Rect compact{0, 0, 440, 245};
  editor::EventCommandDialog form;
  form.open({{"code", 311}, {"parameters", {0, 1, 0, 0, 9, false}}, {"extension", 7}});
  form.layout(wide);
  auto* source = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
  auto* amount = dynamic_cast<glacier::SpinBox*>(form.findChild("field4"));
  auto* knockout = dynamic_cast<glacier::CheckBox*>(form.findChild("field5"));
  auto* fields = dynamic_cast<glacier::TableView*>(form.findChild("fields"));
  if (!source || !amount || !knockout || !fields || fields->isVisible() || source->geometry().height <= 0 || amount->geometry().y <= source->geometry().bottom()) {
    return false;
  }

  amount->setValue(42);
  knockout->click();
  source->setCurrentIndex(1);
  const Json changed = {{"code", 311}, {"parameters", {1, 1, 0, 0, 42, true}}, {"extension", 7}};
  if (form.command() != changed) {
    return false;
  }

  form.layout(compact);
  if (!fields->isVisible() || fields->rowCount() != 6 || amount->isVisible() || fields->geometry().height < 20) {
    return false;
  }

  fields->setSelectedRow(4);
  form.layout(wide);
  if (form.findChild("field4") != amount || amount->value() != 42 || form.command() != changed) {
    return false;
  }

  // A locale change rebuilds choices and labels without editing the command.
  auto& translator = glacier::translations();
  const bool pseudo = translator.pseudoTranslationEnabled();
  translator.setPseudoTranslationEnabled(!pseudo);
  form.layout(wide);
  translator.setPseudoTranslationEnabled(pseudo);
  form.layout(wide);
  if (form.command() != changed || !knockout->isChecked()) {
    return false;
  }

  form.open({{"code", 311}, {"parameters", {0, 0, 0, 0, 0, false}}, {"extension", 7}});
  form.layout(wide);
  auto* amountSource = dynamic_cast<glacier::ComboBox*>(form.findChild("field3"));
  if (amountSource == nullptr) {
    return false;
  }

  source->setCurrentIndex(1);
  amountSource->setCurrentIndex(1);
  if (form.command().at("parameters") != Json{1, 1, 0, 1, 1, false} || amount->value() != 1) {
    return false;
  }

  amount->setValue(8);
  source->setCurrentIndex(0);
  amountSource->setCurrentIndex(0);
  if (form.command().at("parameters") != Json{0, 0, 0, 0, 0, false} || form.command().at("extension") != 7) {
    return false;
  }

  amountSource->setCurrentIndex(1);
  if (form.command().at("parameters").at(4) != 8 || amount->value() != 8) {
    return false;
  }

  auto* change = dynamic_cast<glacier::PushButton*>(form.findChild("changeCommand"));
  const auto chooseCommand = [&](const char* name) {
    if (change == nullptr || !change->isEnabled()) {
      return false;
    }

    change->click();
    const auto& picker = form.commandPicker();
    auto* button = dynamic_cast<glacier::PushButton*>(form.commandPicker().findChild(name));
    if (!picker.isOpen() || button == nullptr || !button->isVisible()) {
      return false;
    }

    button->click();
    form.layout(wide);
    return !picker.isOpen() && form.isOpen();
  };

  if (!chooseCommand("command312") || form.command().at("code") != 312) {
    return false;
  }

  amount->setValue(37);
  amountSource->setCurrentIndex(1);
  amount->setValue(12);
  if (!chooseCommand("command311") || amount->value() != 8) {
    return false;
  }

  amountSource->setCurrentIndex(0);
  if (amount->value() != 0 || form.command().at("parameters").at(4) != 0 || form.command().at("extension") != 7) {
    return false;
  }

  if (!chooseCommand("command312") || amount->value() != 12) {
    return false;
  }

  amountSource->setCurrentIndex(0);
  if (amount->value() != 37) {
    return false;
  }

  form.open({{"code", 311}, {"parameters", {0, 0, 0, 0, 4, false}}});
  form.layout(wide);
  amountSource->setCurrentIndex(1);
  if (amount->value() != 4) {
    return false;
  }

  // Leave a high row selected and switch to a shorter command.
  if (!chooseCommand("command125") || form.command().at("parameters") != Json{0, 0, 0}) {
    return false;
  }

  if (!chooseCommand("command311") || amount->value() != 4 || form.command().at("parameters") != Json{0, 0, 0, 1, 4, false}) {
    return false;
  }

  Json transfer = {{"parameters", {0, 2, 0, 0, 6, 1}}};
  editor::EventFieldController controller(transfer);
  controller.load(201);
  controller.select(0, 1);
  if (transfer.at("parameters") != Json{1, 2, 1, 1, 6, 1} || !controller.error().empty()) {
    return false;
  }

  controller.select(0, 0);
  if (transfer.at("parameters") != Json{0, 2, 0, 0, 6, 1}) {
    return false;
  }

  transfer = {{"parameters", {2, "Picture", 0, 0, -50, 0, 100, 100, 255, 0}}};
  controller.load(231);
  controller.select(3, 1);
  if (transfer.at("parameters").at(4) != 1 || transfer.at("parameters").at(5) != 1 || !controller.error().empty()) {
    return false;
  }

  controller.select(3, 0);
  if (transfer.at("parameters").at(4) != -50 || transfer.at("parameters").at(5) != 0) {
    return false;
  }

  form.open({{"code", 111}, {"parameters", {0, 1, 0}}}, true);
  form.layout(wide);
  auto* branch = dynamic_cast<glacier::CheckBox*>(form.findChild("createElseBranch"));
  if (!branch || !branch->isVisible() || !form.wantsElseBranch() || amount->isVisible()) {
    return false;
  }

  branch->click();
  if (form.wantsElseBranch()) {
    return false;
  }

  form.open({{"code", 101}, {"parameters", {"Actor", 1, 0, 2}}}, false, "First\nSecond");
  form.layout(wide);
  auto* face = dynamic_cast<glacier::SpinBox*>(form.findChild("faceIndex"));
  auto* dialogue = dynamic_cast<glacier::ScriptEditor*>(form.findChild("dialogue"));
  auto* name = dynamic_cast<glacier::ScriptEditor*>(form.findChild("speaker"));
  auto* batch = dynamic_cast<glacier::CheckBox*>(form.findChild("batch"));
  auto* position = dynamic_cast<glacier::ComboBox*>(form.findChild("position"));
  auto* preview = dynamic_cast<glacier::PushButton*>(form.findChild("preview"));
  auto* ok = dynamic_cast<glacier::PushButton*>(form.findChild("ok"));
  if (!face || !dialogue || !name || !batch || !position || !preview || !ok || name->parentWidget()->isVisible() || dialogue->text() != "First\nSecond") {
    return false;
  }

  face->setValue(5);
  position->setCurrentIndex(1);
  dialogue->setText("A\nB\nC\nD\nE");
  if (ok->isEnabled() || form.command()["parameters"] != Json::array({"Actor", 5, 0, 1})) {
    return false;
  }

  batch->click();
  preview->click();
  if (!ok->isEnabled() || dialogue->isVisible() || !form.batchEntry()) {
    return false;
  }

  preview->click();
  preview->click();
  if (!dialogue->isVisible() || form.dialogue() != "A\nB\nC\nD\nE") {
    return false;
  }

  form.setMZ(true);
  form.open({{"code", 101}, {"parameters", {"Actor", 1, 0, 2, "Hero"}}});
  form.layout(wide);
  if (!name->parentWidget()->isVisible() || name->text() != "Hero" || form.batchEntry() || !form.dialogue().empty()) {
    return false;
  }

  name->setText("New hero");
  if (form.command()["parameters"][4] != "New hero") {
    return false;
  }

  form.setMZ(false);
  form.open({{"code", 121}, {"parameters", {2, 4, 1}}});
  form.layout(wide);
  auto* single = dynamic_cast<glacier::RadioButton*>(form.findChild("single"));
  auto* range = dynamic_cast<glacier::RadioButton*>(form.findChild("range"));
  auto* on = dynamic_cast<glacier::RadioButton*>(form.findChild("switchOn"));
  auto* off = dynamic_cast<glacier::RadioButton*>(form.findChild("switchOff"));
  auto* first = dynamic_cast<glacier::SpinBox*>(form.findChild("firstSwitch"));
  auto* last = dynamic_cast<glacier::SpinBox*>(form.findChild("lastSwitch"));
  auto* id = dynamic_cast<glacier::SpinBox*>(form.findChild("singleId"));
  auto* pick = dynamic_cast<glacier::PushButton*>(form.findChild("pickSwitch"));
  if (!single || !range || !on || !off || !first || !last || !id || !pick || !range->isChecked() || !off->isChecked() || pick->isVisible()) {
    return false;
  }

  single->click();
  id->setValue(7);
  on->click();
  if (first->isEnabled() || form.command()["parameters"] != Json::array({7, 7, 0})) {
    return false;
  }

  range->click();
  if (!first->isEnabled() || form.command()["parameters"] != Json::array({2, 4, 0})) {
    return false;
  }

  first->setValue(8);
  if (last->value() != 8) {
    return false;
  }

  last->setValue(3);
  if (ok->isEnabled()) {
    return false;
  }

  editor::EventPageExtras extras;
  extras.refreshObjects([](bool, auto& names) -> editor::ObjectPicker::Commit {
    names = {{1, "Gate"}, {2, "Bridge"}};
    return {};
  });

  form.setSwitchSource(&extras);
  form.open({{"code", 121}, {"parameters", {1, 1, 0}}});
  form.layout(wide);
  if (!pick->isVisible() || !pick->isEnabled() || !pick->text().contains("Gate")) {
    return false;
  }

  pick->click();
  form.handle({.type = glacier::render::InputEventType::KeyDown}, wide);
  form.handle({.type = glacier::render::InputEventType::KeyEnter}, wide);
  if (form.command()["parameters"] != Json::array({2, 2, 0}) || !pick->text().contains("Bridge")) {
    return false;
  }

  form.open({{"code", 122}, {"parameters", {1, 1, 0, 0, 7, "extra"}}});
  form.layout(wide);
  auto* add = dynamic_cast<glacier::RadioButton*>(form.findChild("opAdd"));
  auto* variable = dynamic_cast<glacier::RadioButton*>(form.findChild("useVariable"));
  auto* random = dynamic_cast<glacier::RadioButton*>(form.findChild("useRandom"));
  auto* game = dynamic_cast<glacier::RadioButton*>(form.findChild("useGameData"));
  auto* script = dynamic_cast<glacier::RadioButton*>(form.findChild("useScript"));
  auto* choose = dynamic_cast<glacier::PushButton*>(form.findChild("chooseVariable"));
  auto* minimum = dynamic_cast<glacier::SpinBox*>(form.findChild("minimum"));
  auto* maximum = dynamic_cast<glacier::SpinBox*>(form.findChild("maximum"));
  auto* category = dynamic_cast<glacier::ComboBox*>(form.findChild("category"));
  auto* expression = dynamic_cast<glacier::ScriptEditor*>(form.findChild("expression"));
  if (!add || !variable || !random || !game || !script || !choose || !minimum || !maximum || !category || !expression || !ok->isEnabled()) {
    return false;
  }

  add->click();
  if (form.command()["parameters"] != Json::array({1, 1, 1, 0, 7, "extra"})) {
    return false;
  }

  variable->click();
  choose->click();
  form.handle({.type = glacier::render::InputEventType::KeyDown}, wide);
  form.handle({.type = glacier::render::InputEventType::KeyEnter}, wide);
  if (form.command()["parameters"] != Json::array({1, 1, 1, 1, 2, "extra"})) {
    return false;
  }

  random->click();
  minimum->setValue(5);
  if (ok->isEnabled()) {
    return false;
  }

  maximum->setValue(12);
  if (!ok->isEnabled() || form.command()["parameters"] != Json::array({1, 1, 1, 2, 5, 12, "extra"})) {
    return false;
  }

  game->click();
  category->setCurrentIndex(3);
  if (form.command()["parameters"] != Json::array({1, 1, 1, 3, 3, 1, 0, "extra"})) {
    return false;
  }

  script->click();
  expression->setText("Math.PI");
  if (form.command()["parameters"] != Json::array({1, 1, 1, 4, "Math.PI", "extra"})) {
    return false;
  }

  random->click();
  if (form.command()["parameters"] != Json::array({1, 1, 1, 2, 5, 12, "extra"})) {
    return false;
  }

  form.open({{"code", 111}, {"parameters", {0, 1, 0}}});
  form.layout(wide);
  auto* tabs = dynamic_cast<glacier::TabWidget*>(form.findChild("branchTabs"));
  auto* firstName = dynamic_cast<glacier::PushButton*>(form.findChild("switchName"));
  auto* other = dynamic_cast<glacier::RadioButton*>(form.findChild("variableTest"));
  auto* operand = dynamic_cast<glacier::PushButton*>(form.findChild("compareName"));
  auto* comparison = dynamic_cast<glacier::ComboBox*>(form.findChild("comparison"));
  auto* letter = dynamic_cast<glacier::ComboBox*>(form.findChild("letter"));
  auto* minutes = dynamic_cast<glacier::SpinBox*>(form.findChild("minutes"));
  auto* seconds = dynamic_cast<glacier::SpinBox*>(form.findChild("seconds"));
  auto* byName = dynamic_cast<glacier::RadioButton*>(form.findChild("actorTest1"));
  auto* actorName = dynamic_cast<glacier::LineEdit*>(form.findChild("actorName"));
  auto* enemyState = dynamic_cast<glacier::RadioButton*>(form.findChild("enemyState"));
  auto* include = dynamic_cast<glacier::CheckBox*>(form.findChild("weaponEquipped"));
  auto* keyState = dynamic_cast<glacier::ComboBox*>(form.findChild("keyState"));
  if (!tabs || tabs->count() != 4 || !firstName || !other || !operand || !comparison || !letter || !minutes || !seconds || !byName || !actorName || !enemyState || !include || !keyState) {
    return false;
  }

  using enum glacier::render::InputEventType;
  const auto clickControl = [&](glacier::Widget& control) {
    form.layout(wide);
    const auto center = glacier::util::rectCenter(control.geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      form.handle({.type = type, .x = center.x, .y = center.y, .button = 1}, wide);
    }
  };

  const auto selectCondition = [&](int index) {
    form.layout(wide);
    auto* button = dynamic_cast<glacier::RadioButton*>(form.findChild(std::format("condition{}", index)));
    if (button == nullptr || button->geometry().height <= 0.F) {
      return false;
    }

    const auto before = form.command();
    const auto center = glacier::util::rectCenter(button->geometry());
    form.handle({.type = MouseDown, .x = center.x, .y = center.y, .button = 1}, wide);
    if (!button->isPressed() || form.command() != before) {
      return false;
    }

    form.handle({.type = MouseMove, .x = 1, .y = center.y, .leftButtonHeld = true}, wide);
    form.handle({.type = MouseUp, .x = 1, .y = center.y, .button = 1}, wide);
    if (button->isPressed() || form.command() != before) {
      return false;
    }

    for (const auto interruption : {FocusLost, MouseMove, MouseLeave}) {
      form.handle({.type = MouseDown, .x = center.x, .y = center.y, .button = 1}, wide);
      form.handle({.type = interruption, .x = center.x, .y = center.y, .leftButtonHeld = false}, wide);
      form.handle({.type = MouseUp, .x = center.x, .y = center.y, .button = 1}, wide);
      if (button->isPressed() || form.command() != before) {
        return false;
      }
    }

    clickControl(*button);
    return button->isChecked() && form.command().at("parameters").at(0) == index;
  };

  clickControl(*firstName);
  form.handle({.type = glacier::render::InputEventType::KeyDown}, wide);
  form.handle({.type = glacier::render::InputEventType::KeyEnter}, wide);
  if (form.command().at("parameters") != Json::array({0, 2, 0}) || !selectCondition(1)) {
    return false;
  }

  clickControl(*other);
  auto* constant = dynamic_cast<glacier::RadioButton*>(form.findChild("constantTest"));
  auto* variableName = dynamic_cast<glacier::PushButton*>(form.findChild("variableName"));
  if (constant == nullptr || variableName == nullptr || !operand->isEnabled()) {
    return false;
  }

  clickControl(*constant);
  if (operand->isEnabled() || form.command().at("parameters").at(2) != 0) {
    return false;
  }

  clickControl(*variableName);
  form.handle({.type = KeyDown}, wide);
  form.handle({.type = KeyEnter}, wide);
  if (form.command().at("parameters").at(1) != 2) {
    return false;
  }

  clickControl(*other);
  comparison->setCurrentIndex(5);
  clickControl(*operand);
  form.handle({.type = glacier::render::InputEventType::KeyDown}, wide);
  form.handle({.type = glacier::render::InputEventType::KeyEnter}, wide);
  if (form.command().at("parameters") != Json::array({1, 2, 1, 2, 5}) || !selectCondition(2)) {
    return false;
  }

  letter->setCurrentIndex(2);
  if (form.command().at("parameters") != Json::array({2, "C", 0}) || !selectCondition(3)) {
    return false;
  }

  minutes->setValue(2);
  seconds->setValue(9);
  if (form.command().at("parameters") != Json::array({3, 129, 0})) {
    return false;
  }

  form.handle({.type = glacier::render::InputEventType::KeyTab, .control = true}, wide);
  if (tabs->currentIndex() != 1 || form.command().at("parameters") != Json::array({3, 129, 0}) || !selectCondition(4)) {
    return false;
  }

  for (int test : {2, 3, 4, 5, 6, 0}) {
    auto* radio = dynamic_cast<glacier::RadioButton*>(form.findChild(std::format("actorTest{}", test)));
    if (radio == nullptr) {
      return false;
    }

    clickControl(*radio);
    const auto expected = test == 0 ? Json::array({4, 1, 0}) : Json::array({4, 1, test, 1});
    if (!radio->isChecked() || form.command().at("parameters") != expected) {
      return false;
    }
  }

  clickControl(*byName);
  actorName->setText("Hero");
  if (form.command().at("parameters") != Json::array({4, 1, 1, "Hero"})) {
    return false;
  }

  const auto point = tabs->tabRect(2);
  form.handle({.type = glacier::render::InputEventType::MouseDown, .x = point.x + 12, .y = point.y + 10, .button = 1}, wide);
  if (tabs->currentIndex() != 2 || !selectCondition(5)) {
    return false;
  }

  clickControl(*enemyState);
  if (form.command().at("parameters") != Json::array({5, 0, 1, 1})) {
    return false;
  }

  auto* appeared = dynamic_cast<glacier::RadioButton*>(form.findChild("appeared"));
  if (appeared == nullptr) {
    return false;
  }

  clickControl(*appeared);
  if (form.command().at("parameters") != Json::array({5, 0, 0}) || !selectCondition(6) || !selectCondition(13)) {
    return false;
  }

  tabs->setCurrentIndex(3);
  if (!selectCondition(7) || !selectCondition(8) || !selectCondition(9)) {
    return false;
  }

  clickControl(*include);
  if (form.command().at("parameters") != Json::array({9, 1, true}) || !selectCondition(10)) {
    return false;
  }

  auto* equipped = dynamic_cast<glacier::CheckBox*>(form.findChild("armorEquipped"));
  if (equipped == nullptr) {
    return false;
  }

  clickControl(*equipped);
  if (form.command().at("parameters") != Json::array({10, 1, true}) || !selectCondition(11) || keyState->isVisible() || !selectCondition(12)) {
    return false;
  }

  tabs->setCurrentIndex(0);
  if (!selectCondition(0) || form.command().at("parameters") != Json::array({0, 2, 0}) || !selectCondition(1) || form.command().at("parameters") != Json::array({1, 2, 1, 2, 5})) {
    return false;
  }

  form.setMZ(true);
  form.open({{"code", 111}, {"parameters", {11, "ok", 1}}});
  form.layout(wide);
  if (!keyState->isVisible() || tabs->currentIndex() != 3) {
    return false;
  }

  keyState->setCurrentIndex(2);
  if (form.command()["parameters"] != Json::array({11, "ok", 2})) {
    return false;
  }

  form.setMZ(false);
  form.open({{"code", 123}, {"parameters", {"C", 1}}});
  form.layout(wide);
  auto* letterChoice = dynamic_cast<glacier::ComboBox*>(form.findChild("selfLetter"));
  if (!letterChoice || letterChoice->currentIndex() != 2 || !off->isChecked()) {
    return false;
  }

  letterChoice->setCurrentIndex(3);
  on->click();
  if (form.command()["parameters"] != Json::array({"D", 0})) {
    return false;
  }

  form.open({{"code", 124}, {"parameters", {1}}});
  form.layout(wide);
  auto* start = dynamic_cast<glacier::RadioButton*>(form.findChild("timerStart"));
  auto* stop = dynamic_cast<glacier::RadioButton*>(form.findChild("timerStop"));
  auto* min = dynamic_cast<glacier::SpinBox*>(form.findChild("timerMinutes"));
  auto* sec = dynamic_cast<glacier::SpinBox*>(form.findChild("timerSeconds"));
  if (!start || !stop || !min || !sec || !stop->isChecked() || min->isEnabled() || sec->isEnabled() || form.command()["parameters"] != Json::array({1})) {
    return false;
  }

  start->click();
  min->setValue(99);
  sec->setValue(59);
  if (form.command()["parameters"] != Json::array({0, 5999})) {
    return false;
  }

  stop->click();
  if (form.command()["parameters"] != Json::array({1})) {
    return false;
  }

  start->click();
  if (form.command()["parameters"] != Json::array({0, 5999})) {
    return false;
  }

  form.open({{"code", 102}, {"parameters", {{"Yes", "No"}, -1}}});
  form.layout(wide);
  auto* option1 = dynamic_cast<glacier::LineEdit*>(form.findChild("choice0"));
  auto* option2 = dynamic_cast<glacier::LineEdit*>(form.findChild("choice1"));
  auto* option3 = dynamic_cast<glacier::LineEdit*>(form.findChild("choice2"));
  auto* preferred = dynamic_cast<glacier::ComboBox*>(form.findChild("choiceDefault"));
  auto* cancel = dynamic_cast<glacier::ComboBox*>(form.findChild("choiceCancel"));
  auto* backdrop = dynamic_cast<glacier::ComboBox*>(form.findChild("choiceBackground"));
  if (!option1 || !option2 || !option3 || !preferred || !cancel || !backdrop || !option1->isFocused() || preferred->currentIndex() != 1 || cancel->currentIndex() != 1) {
    return false;
  }

  form.handle({.type = glacier::render::InputEventType::TextInput, .text = "!"}, wide);
  if (form.command()["parameters"] != Json::array({{"Yes!", "No"}, -1})) {
    return false;
  }

  form.handle({.type = glacier::render::InputEventType::KeyBackspace}, wide);
  option3->setText("Maybe");
  cancel->setCurrentIndex(0);
  preferred->setCurrentIndex(3);
  backdrop->setCurrentIndex(2);
  if (form.command()["parameters"] != Json::array({{"Yes", "No", "Maybe"}, -2, 2, 2, 2})) {
    return false;
  }

  option2->setText("");
  if (ok->isEnabled()) {
    return false;
  }

  option2->setText("No");
  option3->setText("");
  if (ok->isEnabled()) {
    return false;
  }

  preferred->setCurrentIndex(0);
  if (!ok->isEnabled()) {
    return false;
  }

  form.open({{"code", 103}, {"parameters", {1, 1}}});
  form.layout(wide);
  auto* storeIn = dynamic_cast<glacier::PushButton*>(form.findChild("storeIn"));
  auto* digits = dynamic_cast<glacier::SpinBox*>(form.findChild("digits"));
  if (!storeIn || !digits || !storeIn->isFocused()) {
    return false;
  }

  storeIn->click();
  form.handle({.type = glacier::render::InputEventType::KeyDown}, wide);
  form.handle({.type = glacier::render::InputEventType::KeyEnter}, wide);
  digits->setValue(8);
  if (form.command()["parameters"] != Json::array({2, 8})) {
    return false;
  }

  form.open({{"code", 104}, {"parameters", {1, 2, "extra"}}});
  form.layout(wide);
  auto* itemType = dynamic_cast<glacier::ComboBox*>(form.findChild("itemType"));
  if (!itemType || itemType->currentIndex() != 1) {
    return false;
  }

  itemType->setCurrentIndex(3);
  if (form.command()["parameters"] != Json::array({1, 4, "extra"})) {
    return false;
  }

  form.open({{"code", 105}, {"parameters", {2, false}}}, false, "First\nSecond");
  form.layout(wide);
  auto* speed = dynamic_cast<glacier::SpinBox*>(form.findChild("scrollSpeed"));
  auto* fast = dynamic_cast<glacier::CheckBox*>(form.findChild("noFast"));
  auto* scroll = dynamic_cast<glacier::ScriptEditor*>(form.findChild("scrollText"));
  auto* play = dynamic_cast<glacier::PushButton*>(form.findChild("scrollPreview"));
  if (!speed || !fast || !scroll || !play || !form.isScrolling() || !scroll->isFocused() || form.dialogue() != "First\nSecond") {
    return false;
  }

  speed->setValue(7);
  fast->click();
  scroll->setText("a\nb\nc\nd\ne");
  if (form.command()["parameters"] != Json::array({7, true}) || !ok->isEnabled() || form.batchEntry()) {
    return false;
  }

  play->click();
  if (scroll->isVisible()) {
    return false;
  }

  form.handle({.type = glacier::render::InputEventType::KeyEscape}, wide);
  if (!scroll->isVisible() || !form.isOpen() || form.dialogue() != "a\nb\nc\nd\ne") {
    return false;
  }

  form.setSwitchSource(nullptr);
  form.open({{"code", 230}, {"parameters", {60}}});
  form.layout(wide);
  auto* frames = dynamic_cast<glacier::SpinBox*>(form.findChild("number0"));
  if (!frames || !frames->isVisible() || frames->value() != 60 || branch->isVisible() || fields->isVisible()) {
    return false;
  }

  const auto center = glacier::util::rectCenter(frames->geometry());
  form.handle({.type = MouseDown, .x = center.x, .y = center.y, .button = 1}, wide);
  form.handle({.type = MouseUp, .x = center.x, .y = center.y, .button = 1}, wide);
  form.handle({.type = KeySelectAll, .control = true}, wide);
  form.handle({.type = TextInput, .text = "12"}, wide);
  form.handle({.type = KeyEscape}, wide);
  if (!form.isOpen() || frames->value() != 60 || form.command().at("parameters") != Json::array({60})) {
    return false;
  }

  form.handle({.type = KeySelectAll, .control = true}, wide);
  form.handle({.type = TextInput, .text = "30"}, wide);
  form.handle({.type = KeyEnter}, wide);
  if (!form.isOpen() || frames->value() != 30 || form.command().at("parameters") != Json::array({30})) {
    return false;
  }

  form.handle({.type = KeyEscape}, wide);
  return !form.isOpen();
}
