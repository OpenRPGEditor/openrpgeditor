#pragma once

#include "Database/CommandSequence.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/ChangeGold.hpp"
#include "Database/EventCommands/ForceAction.hpp"
#include "Database/EventCommands/MovePicture.hpp"
#include "Database/EventCommands/ShopProcessing.hpp"
#include "Database/Globals.hpp"
#include "Database/PictureEasing.hpp"
#include <array>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <utility>

#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Map/Commands/EventFieldController.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "glacier/core/Object.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"

inline bool checkBattleAnimation(editor::EventCommandDialog& form, glacier::Rect viewport) {
  using Json = nlohmann::ordered_json;
  using enum glacier::render::InputEventType;
  const auto code = magic_enum::enum_integer(EventCode::Show_Battle_Animation);
  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    form.open({{"code", code}, {"parameters", {4, 2, false, "extension"}}});
    form.layout(viewport);
    auto* enemy = dynamic_cast<glacier::SpinBox*>(form.findChild("field0"));
    auto* animation = dynamic_cast<glacier::SpinBox*>(form.findChild("field1"));
    auto* all = dynamic_cast<glacier::CheckBox*>(form.findChild("field2"));
    if (enemy == nullptr || animation == nullptr || all == nullptr || !enemy->isEnabled()) {
      return false;
    }

    const auto increment = [&] {
      const auto point = glacier::util::rectCenter(enemy->plusButtonRect());
      form.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true}, viewport);
      form.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, viewport);
    };

    all->setChecked(true);
    form.layout(viewport);
    increment();
    animation->setValue(9);
    if (enemy->isEnabled() || !animation->isEnabled() || form.command().at("parameters") != Json{4, 9, true, "extension"}) {
      return false;
    }

    all->setChecked(false);
    form.layout(viewport);
    increment();
    if (!enemy->isEnabled() || form.command().at("parameters") != Json{5, 9, false, "extension"}) {
      return false;
    }

    enemy->setValue(12);
    if (form.command().at("parameters").front() != 12) {
      return false;
    }

    form.reject();
  }

  return true;
}

inline bool checkShopProducts(editor::EventCommandDialog& form, glacier::Rect viewport) {
  using Json = nlohmann::ordered_json;
  const auto code = magic_enum::enum_integer(EventCode::Shop_Processing);
  const auto custom = magic_enum::enum_integer(PriceType::Specific);
  const int initial = ShopProcessingGoodCommand{}.id;
  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    const Json original{magic_enum::enum_integer(ShopType::Item), 10245, custom, 700, true, "extension"};
    form.open({{"code", code}, {"parameters", original}});
    form.layout(viewport);
    auto* type = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
    auto* product = dynamic_cast<glacier::SpinBox*>(form.findChild("field1"));
    if (type == nullptr || product == nullptr) {
      return false;
    }

    const auto select = [&](ShopType kind, int id) {
      const auto index = magic_enum::enum_integer(kind);
      type->setCurrentIndex(index);
      return product->value() == id && form.command().at("parameters") == Json{index, id, custom, 700, true, "extension"};
    };

    if (!select(ShopType::Weapon, initial)) {
      return false;
    }

    product->setValue(27);
    if (!select(ShopType::Armor, initial)) {
      return false;
    }

    product->setValue(48);
    if (!select(ShopType::Item, 10245) || !select(ShopType::Weapon, 27) || !select(ShopType::Armor, 48)) {
      return false;
    }

    form.reject();
  }

  return true;
}

inline bool checkPictureEasing(editor::EventCommandDialog& form, glacier::Rect viewport) {
  using Json = nlohmann::ordered_json;
  const auto code = magic_enum::enum_integer(EventCode::Move_Picture);
  auto original = Json::array();
  MovePictureCommand{}.serializeParameters(original);

  const auto open = [&](bool mz, const Json& args) {
    form.setMZ(mz);
    form.open({{"code", code}, {"parameters", args}});
    form.layout(viewport);
    return dynamic_cast<glacier::ComboBox*>(form.findChild("field11"));
  };

  for (const bool mz : {false, true}) {
    for (const auto& tail : {Json(77), Json("plugin"), Json(true), Json{{"key", 1}}}) {
      auto args = original;
      args.push_back(tail);
      const auto* easing = open(mz, args);
      const auto* ok = dynamic_cast<glacier::PushButton*>(form.findChild("ok"));
      if ((easing != nullptr && easing->isVisible()) || ok == nullptr || !ok->isEnabled() || form.command().at("parameters") != args) {
        return false;
      }

      form.reject();
    }
  }

  const auto slowEnd = magic_enum::enum_index(PictureEasing::SlowEnd);
  if (!slowEnd) {
    return false;
  }

  auto* easing = open(true, original);
  if (easing == nullptr || !easing->isVisible() || easing->currentIndex() != 0 || form.command().at("parameters") != original) {
    return false;
  }

  auto expected = original;
  expected.push_back(magic_enum::enum_integer(PictureEasing::SlowEnd));
  easing->setCurrentIndex(static_cast<int>(*slowEnd));
  if (form.command().at("parameters") != expected) {
    return false;
  }

  form.reject();
  expected.push_back("extension");
  const auto* mv = open(false, expected);
  if ((mv != nullptr && mv->isVisible()) || form.command().at("parameters") != expected) {
    return false;
  }

  form.reject();
  easing = open(true, expected);
  if (easing == nullptr || easing->currentIndex() != static_cast<int>(*slowEnd) || easing->items().size() != magic_enum::enum_count<PictureEasing>()) {
    return false;
  }

  int index{};
  for (const auto value : magic_enum::enum_values<PictureEasing>()) {
    easing->setCurrentIndex(index++);
    expected.at(original.size()) = magic_enum::enum_integer(value);
    if (form.command().at("parameters") != expected) {
      return false;
    }
  }

  form.reject();
  return true;
}

inline bool checkScrollMap(editor::EventCommandDialog& form, glacier::Rect viewport) {
  using Json = nlohmann::ordered_json;
  using enum glacier::render::InputEventType;
  const int code = magic_enum::enum_integer(EventCode::Scroll_Map);
  const int down = magic_enum::enum_integer(Direction::Down);
  const int normal = magic_enum::enum_integer(MovementSpeed::Normal);
  const Json original = {down, 4, normal};
  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    form.open({{"code", code}, {"parameters", original}});
    form.layout(viewport);
    auto* speed = dynamic_cast<glacier::ComboBox*>(form.findChild("field2"));
    if (speed == nullptr || speed->items().size() != magic_enum::enum_count<MovementSpeed>() || form.command().at("parameters") != original) {
      return false;
    }

    const int initial = speed->currentIndex();
    int index{};
    for (const auto value : magic_enum::enum_values<MovementSpeed>()) {
      speed->setCurrentIndex(index++);
      if (form.command().at("parameters") != Json{down, 4, magic_enum::enum_integer(value)}) {
        return false;
      }
    }

    speed->setCurrentIndex(initial);
    if (form.command().at("parameters") != original) {
      return false;
    }

    form.layout(viewport);
    const auto* wait = dynamic_cast<glacier::CheckBox*>(form.findChild("field3"));
    if (mz) {
      if (wait == nullptr || !wait->isVisible() || wait->isChecked()) {
        return false;
      }

      const auto center = glacier::util::rectCenter(wait->geometry());
      form.handle({.type = MouseDown, .x = center.x, .y = center.y, .button = 1, .leftButtonHeld = true}, viewport);
      form.handle({.type = MouseUp, .x = center.x, .y = center.y, .button = 1}, viewport);
      if (form.command().at("parameters") != Json{down, 4, normal, true}) {
        return false;
      }
    } else if (wait != nullptr && wait->isVisible()) {
      return false;
    }

    form.reject();
    const Json extended = {down, 4, normal, "plugin"};
    form.open({{"code", code}, {"parameters", extended}});
    form.layout(viewport);
    const auto* extra = dynamic_cast<glacier::Widget*>(form.findChild("field3"));
    if ((extra != nullptr && extra->isVisible()) || form.command().at("parameters") != extended) {
      return false;
    }

    form.reject();
  }

  return true;
}

inline bool checkShakeControls(editor::EventCommandDialog& form, glacier::Rect viewport) {
  using Json = nlohmann::ordered_json;
  using enum glacier::render::InputEventType;
  const auto code = magic_enum::enum_integer(EventCode::Shake_Screen);
  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    form.open({{"code", code}, {"parameters", {3, 8, 24, false, "extension"}}});
    form.layout(viewport);
    for (const int row : {0, 1}) {
      auto* spin = dynamic_cast<glacier::SpinBox*>(form.findChild("field" + std::to_string(row)));
      if (spin == nullptr || spin->parent() == nullptr) {
        return false;
      }

      const auto* slider = dynamic_cast<const glacier::Slider*>(spin->parent()->findChild("toneSlider"));
      if (slider == nullptr || !slider->isVisible() || slider->value() != static_cast<float>(spin->value()) || slider->geometry().right() > spin->geometry().x) {
        return false;
      }

      const auto track = slider->trackRect();
      const auto point = glacier::util::rectCenter(track);
      const float end = row == 0 ? track.x : track.right();
      form.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true}, viewport);
      form.handle({.type = MouseMove, .x = end, .y = point.y, .leftButtonHeld = true}, viewport);
      form.handle({.type = MouseUp, .x = end, .y = point.y, .button = 1}, viewport);
      if (spin->value() != (row == 0 ? 1 : 9)) {
        return false;
      }

      spin->setValue(row == 0 ? 6 : 4);
      if (slider->value() != static_cast<float>(spin->value())) {
        return false;
      }
    }

    if (form.command().at("parameters") != Json{6, 4, 24, false, "extension"}) {
      return false;
    }

    form.reject();
  }

  return true;
}

inline bool checkWeatherControls(editor::EventCommandDialog& form, glacier::Rect viewport) {
  using Json = nlohmann::ordered_json;
  using enum glacier::render::InputEventType;
  const auto code = magic_enum::enum_integer(EventCode::Set_Weather_Effect);
  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    form.open({{"code", code}, {"parameters", {"none", 0, 0, false, "extension"}}});
    form.layout(viewport);
    auto* type = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
    auto* power = dynamic_cast<glacier::SpinBox*>(form.findChild("field1"));
    if (type == nullptr || power == nullptr || power->parent() == nullptr || type->items().size() != magic_enum::enum_count<WeatherEffect>()) {
      return false;
    }

    const auto* slider = dynamic_cast<const glacier::Slider*>(power->parent()->findChild("toneSlider"));
    if (slider == nullptr || !slider->isVisible() || slider->value() != 0.F || power->value() != 0 || slider->geometry().right() > power->geometry().x) {
      return false;
    }

    for (const auto& [effect, name] :
         std::array{std::pair{WeatherEffect::Rain, "rain"}, std::pair{WeatherEffect::Storm, "storm"}, std::pair{WeatherEffect::Snow, "snow"}, std::pair{WeatherEffect::None, "none"}}) {
      type->setCurrentIndex(magic_enum::enum_integer(effect));
      form.layout(viewport);
      if (form.command().at("parameters") != Json{name, 0, 0, false, "extension"}) {
        return false;
      }
    }

    type->setCurrentIndex(magic_enum::enum_integer(WeatherEffect::Rain));
    form.layout(viewport);
    const auto track = slider->trackRect();
    const auto point = glacier::util::rectCenter(track);
    form.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true}, viewport);
    form.handle({.type = MouseMove, .x = track.right(), .y = point.y, .leftButtonHeld = true}, viewport);
    form.handle({.type = MouseUp, .x = track.right(), .y = point.y, .button = 1}, viewport);
    if (power->value() != 9 || form.command().at("parameters") != Json{"rain", 9, 0, false, "extension"}) {
      return false;
    }

    power->setValue(6);
    if (slider->value() != 6.F || form.command().at("parameters") != Json{"rain", 6, 0, false, "extension"}) {
      return false;
    }

    form.reject();
  }

  return true;
}

inline bool checkCompactField(editor::EventCommandDialog& form, int row, std::string_view control, bool enabled) {
  constexpr glacier::Rect compact{.width = 440, .height = 245};
  form.layout(compact);
  auto* table = dynamic_cast<glacier::TableView*>(form.findChild("fields"));
  if (table == nullptr || !table->isVisible()) {
    return false;
  }

  table->setSelectedRow(row);
  const auto* widget = dynamic_cast<const glacier::Widget*>(form.findChild(control));
  return widget != nullptr && widget->isVisible() && widget->isEnabled() == enabled;
}

inline bool checkParallaxLoops(editor::EventCommandDialog& form, glacier::Rect viewport) {
  using Json = nlohmann::ordered_json;
  constexpr auto code = magic_enum::enum_integer(EventCode::Change_Parallax);
  const Json original{{"code", code}, {"parameters", {"Forest", true, false, 6, -3}}, {"extension", 7}};
  form.open(original);
  form.layout(viewport);
  auto* horizontal = dynamic_cast<glacier::CheckBox*>(form.findChild("field1"));
  auto* vertical = dynamic_cast<glacier::CheckBox*>(form.findChild("field2"));
  const auto* speedX = dynamic_cast<const glacier::SpinBox*>(form.findChild("field3"));
  auto* speedY = dynamic_cast<glacier::SpinBox*>(form.findChild("field4"));
  if (horizontal == nullptr || vertical == nullptr || speedX == nullptr || speedY == nullptr || !speedX->isEnabled() || speedY->isEnabled()) {
    return false;
  }

  if (!checkCompactField(form, 4, "parameters", false) || !checkCompactField(form, 3, "parameters", true)) {
    return false;
  }

  form.layout(viewport);
  speedY->setValue(8);
  if (form.command() != original) {
    return false;
  }

  vertical->click();
  if (!speedX->isEnabled() || !speedY->isEnabled() || speedY->value() != -3) {
    return false;
  }

  horizontal->click();
  if (speedX->isEnabled() || !speedY->isEnabled()) {
    return false;
  }

  speedY->setValue(-9);
  vertical->click();
  if (speedX->isEnabled() || speedY->isEnabled()) {
    return false;
  }

  horizontal->click();
  auto expected = original;
  expected.at("parameters").back() = -9;
  const bool preserved = form.command() == expected && speedX->value() == 6;
  form.reject();
  return preserved;
}

inline bool checkLevelMessage(editor::EventCommandDialog& form, glacier::Rect viewport, EventCode code) {
  using Json = nlohmann::ordered_json;
  constexpr auto decrease = magic_enum::enum_integer(QuantityChangeOp::_daa__del_Decrease);
  constexpr auto increase = magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase);
  constexpr auto actor = magic_enum::enum_integer(ActorComparisonSource::Fixed);
  constexpr auto constant = magic_enum::enum_integer(QuantityChangeSource::Constant);
  const Json original{{"code", magic_enum::enum_integer(code)}, {"parameters", {actor, 1, decrease, constant, 9, true}}};
  form.open(original);
  form.layout(viewport);
  auto* operation = dynamic_cast<glacier::ComboBox*>(form.findChild("field2"));
  auto* show = dynamic_cast<glacier::CheckBox*>(form.findChild("field5"));
  if (operation == nullptr || show == nullptr || show->isEnabled() || !show->isChecked()) {
    return false;
  }

  if (!checkCompactField(form, 5, "options", false)) {
    return false;
  }

  form.layout(viewport);
  show->click();
  if (form.command() != original) {
    return false;
  }

  operation->setCurrentIndex(increase);
  if (!show->isEnabled() || !show->isChecked()) {
    return false;
  }

  show->click();
  operation->setCurrentIndex(decrease);
  auto expected = original;
  expected.at("parameters").back() = false;
  const bool preserved = !show->isEnabled() && !show->isChecked() && form.command() == expected;
  form.reject();
  return preserved;
}

inline bool testEventCommandForm() {
  using Json = nlohmann::ordered_json;
  constexpr glacier::Rect wide{0, 0, 1024, 768};
  constexpr glacier::Rect compact{0, 0, 440, 245};
  Json committed;
  editor::EventCommandDialog form;
  form.open({{"code", 138}, {"parameters", Json::array({Json::array({-42, 11, 75, 0})})}});
  form.layout(wide);
  auto* red = dynamic_cast<glacier::SpinBox*>(form.findChild("field0"));
  auto* slider = dynamic_cast<glacier::Slider*>(form.findChild("toneSlider"));
  const auto* tonePreview = dynamic_cast<const glacier::Widget*>(form.findChild("windowPreview"));
  if (red == nullptr || slider == nullptr || tonePreview == nullptr || !tonePreview->isVisible() || !slider->isVisible() || slider->value() != -42.F || tonePreview->geometry().width != 96.F ||
      tonePreview->geometry().height != 96.F || red->geometry().right() > tonePreview->geometry().x) {
    return false;
  }

  slider->setValue(137);
  if (red->value() != 137 || form.command().at("parameters").front() != Json::array({137, 11, 75, 0})) {
    return false;
  }

  red->setValue(-255);
  if (slider->value() != -255.F) {
    return false;
  }

  form.reject();
  form.open({{"code", 311}, {"parameters", {0, 1, 0, 0, 9, false}}, {"extension", 7}});
  form.layout(wide);
  if (tonePreview->isVisible() || slider->isVisible()) {
    return false;
  }

  auto* source = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
  auto* amount = dynamic_cast<glacier::SpinBox*>(form.findChild("field4"));
  auto* knockout = dynamic_cast<glacier::CheckBox*>(form.findChild("field5"));
  auto* fields = dynamic_cast<glacier::TableView*>(form.findChild("fields"));
  if (!source || !amount || !knockout || !fields || fields->isVisible() || source->geometry().height <= 0 || amount->geometry().y <= source->geometry().bottom()) {
    return false;
  }

  const int increase = magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase);
  const int decrease = magic_enum::enum_integer(QuantityChangeOp::_daa__del_Decrease);
  auto* operation = dynamic_cast<glacier::ComboBox*>(form.findChild("field2"));
  if (operation == nullptr || knockout->isEnabled()) {
    return false;
  }

  amount->setValue(42);
  operation->setCurrentIndex(decrease);
  if (!knockout->isEnabled()) {
    return false;
  }

  knockout->click();
  operation->setCurrentIndex(increase);
  if (knockout->isEnabled() || !knockout->isChecked()) {
    return false;
  }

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
  auto gold = Json::array();
  ChangeGoldCommand{}.serializeParameters(gold);
  if (!chooseCommand("command125") || form.command().at("parameters") != gold) {
    return false;
  }

  if (!chooseCommand("command311") || amount->value() != 4 || form.command().at("parameters") != Json{0, 0, 0, 1, 4, false}) {
    return false;
  }

  for (const auto code : {EventCode::Change_Save_Access, EventCode::Change_Menu_Access, EventCode::Change_Encounter, EventCode::Change_Formation_Access, EventCode::Change_Map_Display_Name}) {
    const bool display = code == EventCode::Change_Map_Display_Name;
    const int enabled = display ? magic_enum::enum_integer(ValueControl::ON) : magic_enum::enum_integer(AccessMode::Enable);
    const int disabled = display ? magic_enum::enum_integer(ValueControl::OFF) : magic_enum::enum_integer(AccessMode::Disable);
    Json access = {{"parameters", {disabled}}};
    editor::EventFieldController fields(access);
    fields.load(magic_enum::enum_integer(code));
    if (fields.fields().size() != 1 || fields.fields().front().options.size() != 2) {
      return false;
    }

    for (const auto index : {1U, 0U}) {
      const std::string_view label = fields.fields().front().options.at(index).second;
      fields.select(0, index);
      if ((label != "Enable" && label != "Disable") || access.at("parameters").at(0) != (label == "Enable" ? enabled : disabled)) {
        return false;
      }
    }
  }

  for (const bool mz : {false, true}) {
    const int enemy = magic_enum::enum_integer(SubjectComparisonSource::Enemy);
    const int actor = magic_enum::enum_integer(SubjectComparisonSource::Actor);
    const auto random = magic_enum::enum_integer(ForceActionCommand::Target::Random);
    const auto last = magic_enum::enum_integer(ForceActionCommand::Target::Last);
    form.setMZ(mz);
    form.open({{"code", magic_enum::enum_integer(EventCode::Force_Action)}, {"parameters", {enemy, 0, 1, random, "extension"}}});
    form.layout(wide);
    auto* subject = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
    auto* target = dynamic_cast<glacier::ComboBox*>(form.findChild("field3"));
    if (subject == nullptr || target == nullptr || target->currentIndex() != 1) {
      return false;
    }

    subject->setCurrentIndex(actor);
    auto* source = dynamic_cast<glacier::SpinBox*>(form.findChild("field1"));
    auto* skill = dynamic_cast<glacier::SpinBox*>(form.findChild("field2"));
    if (source == nullptr || source->value() != 1 || skill == nullptr) {
      return false;
    }

    source->setValue(10342);
    skill->setValue(8123);
    target->setCurrentIndex(2);
    form.layout(wide);
    auto* index = dynamic_cast<glacier::SpinBox*>(form.findChild("field4"));
    if (index == nullptr || !index->isVisible()) {
      return false;
    }

    index->setValue(14);
    target->setCurrentIndex(0);
    subject->setCurrentIndex(enemy);
    if (form.command().at("parameters") != Json{enemy, 0, 8123, last, "extension"}) {
      return false;
    }

    target->setCurrentIndex(2);
    subject->setCurrentIndex(actor);
    if (form.command().at("parameters") != Json{actor, 10342, 8123, 14, "extension"}) {
      return false;
    }
  }

  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    Json enemy = {{"code", magic_enum::enum_integer(EventCode::Change_Enemy_HP)}, {"parameters", {-1, increase, 0, 5, true}}};
    editor::EventFieldController enemyFields(enemy);
    enemyFields.load(magic_enum::enum_integer(EventCode::Change_Enemy_HP), mz);
    enemyFields.select(4, 0);
    if (enemyFields.fieldEnabled(enemyFields.fields().at(4)) || enemy.at("parameters").at(4) != true) {
      return false;
    }

    enemyFields.select(1, decrease);
    enemyFields.select(4, 0);
    if (!enemyFields.fieldEnabled(enemyFields.fields().at(4)) || enemy.at("parameters").at(4) != false) {
      return false;
    }
  }

  if (!checkPictureEasing(form, wide)) {
    return false;
  }

  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    if (!checkParallaxLoops(form, wide) || !checkLevelMessage(form, wide, EventCode::Change_EXP) || !checkLevelMessage(form, wide, EventCode::Change_Level)) {
      return false;
    }
  }

  if (!checkBattleAnimation(form, wide) || !checkScrollMap(form, wide) || !checkWeatherControls(form, wide) || !checkShakeControls(form, wide) || !checkShopProducts(form, wide)) {
    return false;
  }

  const int location = magic_enum::enum_integer(EventCode::Get_Location_Info);
  const int direct = magic_enum::enum_integer(LocationSource::Direct_designation);
  const int variables = magic_enum::enum_integer(LocationSource::Designation_with_variables);
  const int character = magic_enum::enum_integer(LocationSource::Character);
  const int region = magic_enum::enum_integer(TileType::Region_ID);
  form.setMZ(false);
  form.open({{"code", location}, {"parameters", {3, region, direct, 0, 17}}});
  form.layout(wide);
  const auto* info = dynamic_cast<glacier::ComboBox*>(form.findChild("field1"));
  auto* mode = dynamic_cast<glacier::ComboBox*>(form.findChild("field2"));
  if (info == nullptr || mode == nullptr || mode->items().size() != 2 || info->items().size() != magic_enum::enum_count<TileType>()) {
    return false;
  }

  mode->setCurrentIndex(variables);
  if (form.command().at("parameters") != Json{3, region, variables, 1, 1}) {
    return false;
  }

  mode->setCurrentIndex(direct);
  if (form.command().at("parameters") != Json{3, region, direct, 0, 17}) {
    return false;
  }

  form.setMZ(true);
  for (const auto& params : {Json{3, region, character, -1}, Json{3, region, character, -1, nullptr, "extension"}}) {
    form.open({{"code", location}, {"parameters", params}});
    form.layout(wide);
    mode = dynamic_cast<glacier::ComboBox*>(form.findChild("field2"));
    if (mode == nullptr || mode->items().size() != 3 || mode->currentIndex() != character) {
      return false;
    }

    mode->setCurrentIndex(variables);
    const auto& args = form.command().at("parameters");
    if (args.at(3) != 1 || args.at(4) != 1) {
      return false;
    }

    mode->setCurrentIndex(character);
    if (form.command().at("parameters") != params) {
      return false;
    }
  }

  form.setMZ(false);
  Json transfer = {{"parameters", {0, 2, 0, 0, 6, 1}}};
  editor::EventFieldController controller(transfer);
  controller.load(magic_enum::enum_integer(EventCode::Transfer_Player));
  controller.select(0, 1);
  if (transfer.at("parameters") != Json{1, 2, 1, 1, 6, 1} || !controller.error().empty()) {
    return false;
  }

  controller.select(0, 0);
  if (transfer.at("parameters") != Json{0, 2, 0, 0, 6, 1}) {
    return false;
  }

  transfer = {{"parameters", {2, "Picture", 0, 0, -50, 0, 100, 100, 255, 0}}};
  controller.load(magic_enum::enum_integer(EventCode::Show_Picture));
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

  using enum glacier::render::InputEventType;
  const auto clickControl = [&](glacier::Widget& control) {
    form.layout(wide);
    const auto center = glacier::util::rectCenter(control.geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      form.handle({.type = type, .x = center.x, .y = center.y, .button = 1}, wide);
    }
  };

  const auto enterNumber = [&](glacier::SpinBox& field, int number) {
    clickControl(field);
    form.handle({.type = KeySelectAll, .control = true}, wide);
    form.handle({.type = TextInput, .text = std::to_string(number)}, wide);
    form.handle({.type = KeyEnter}, wide);
    return form.isOpen() && field.value() == number;
  };

  form.setMZ(false);
  form.open({{"code", 121}, {"parameters", {10001, 10007, 1}}});
  form.layout(wide);
  auto* startId = dynamic_cast<glacier::SpinBox*>(form.findChild("firstSwitch"));
  if (startId == nullptr || !startId->isVisible() || startId->value() != 10001 || !enterNumber(*startId, 10009) || form.command().at("parameters") != Json::array({10009, 10009, 1})) {
    return false;
  }

  form.open({{"code", 122}, {"parameters", {10002, 10002, 0, 1, 10004}}});
  form.layout(wide);
  auto* operandId = dynamic_cast<glacier::SpinBox*>(form.findChild("operandId"));
  if (operandId == nullptr || !operandId->isVisible() || operandId->value() != 10004 || !enterNumber(*operandId, 10005) ||
      form.command().at("parameters") != Json::array({10002, 10002, 0, 1, 10005})) {
    return false;
  }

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

  clickControl(*single);
  if (!enterNumber(*id, 7)) {
    return false;
  }

  clickControl(*on);
  if (first->isEnabled() || form.command().at("parameters") != Json::array({7, 7, 0})) {
    return false;
  }

  clickControl(*off);
  if (form.command().at("parameters") != Json::array({7, 7, 1})) {
    return false;
  }

  clickControl(*on);
  clickControl(*range);
  if (!first->isEnabled() || form.command().at("parameters") != Json::array({2, 4, 0})) {
    return false;
  }

  if (!enterNumber(*first, 8) || last->value() != 8) {
    return false;
  }

  if (!enterNumber(*last, 3) || ok->isEnabled()) {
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

  clickControl(*pick);
  form.handle({.type = glacier::render::InputEventType::KeyDown}, wide);
  form.handle({.type = glacier::render::InputEventType::KeyEnter}, wide);
  if (form.command().at("parameters") != Json::array({2, 2, 0}) || !pick->text().contains("Bridge")) {
    return false;
  }

  form.open({{"code", 122}, {"parameters", {1, 1, 0, 0, 7, "extra"}}});
  form.layout(wide);
  auto* constantSource = dynamic_cast<glacier::RadioButton*>(form.findChild("useConstant"));
  auto* amountField = dynamic_cast<glacier::SpinBox*>(form.findChild("constant"));
  auto* data = dynamic_cast<glacier::SpinBox*>(form.findChild("dataId"));
  auto* dataSource = dynamic_cast<glacier::ComboBox*>(form.findChild("dataSource"));
  auto* property = dynamic_cast<glacier::SpinBox*>(form.findChild("propertyId"));
  auto* variable = dynamic_cast<glacier::RadioButton*>(form.findChild("useVariable"));
  auto* random = dynamic_cast<glacier::RadioButton*>(form.findChild("useRandom"));
  auto* game = dynamic_cast<glacier::RadioButton*>(form.findChild("useGameData"));
  auto* script = dynamic_cast<glacier::RadioButton*>(form.findChild("useScript"));
  auto* choose = dynamic_cast<glacier::PushButton*>(form.findChild("chooseVariable"));
  auto* minimum = dynamic_cast<glacier::SpinBox*>(form.findChild("minimum"));
  auto* maximum = dynamic_cast<glacier::SpinBox*>(form.findChild("maximum"));
  auto* category = dynamic_cast<glacier::ComboBox*>(form.findChild("category"));
  auto* expression = dynamic_cast<glacier::ScriptEditor*>(form.findChild("expression"));
  if (constantSource == nullptr || amountField == nullptr || data == nullptr || dataSource == nullptr || property == nullptr || variable == nullptr || random == nullptr || game == nullptr ||
      script == nullptr || choose == nullptr || minimum == nullptr || maximum == nullptr || category == nullptr || expression == nullptr || !ok->isEnabled()) {
    return false;
  }

  constexpr std::array operations{"opSet", "opAdd", "opSub", "opMul", "opDiv", "opMod"};
  for (const auto index : {2U, 3U, 4U, 5U, 0U, 1U}) {
    auto* operation = dynamic_cast<glacier::RadioButton*>(form.findChild(operations.at(index)));
    if (operation == nullptr) {
      return false;
    }

    clickControl(*operation);
    if (!operation->isChecked() || form.command().at("parameters") != Json::array({1, 1, index, 0, 7, "extra"})) {
      return false;
    }
  }

  if (!enterNumber(*amountField, -8)) {
    return false;
  }

  form.handle({.type = MouseWheel, .y = 1}, wide);
  if (form.command().at("parameters") != Json::array({1, 1, 1, 0, -7, "extra"})) {
    return false;
  }

  clickControl(*variable);
  clickControl(*choose);
  form.handle({.type = KeyDown}, wide);
  form.handle({.type = KeyEscape}, wide);
  if (!form.isOpen() || form.command().at("parameters") != Json::array({1, 1, 1, 1, 1, "extra"})) {
    return false;
  }

  clickControl(*choose);
  form.handle({.type = glacier::render::InputEventType::KeyDown}, wide);
  form.handle({.type = glacier::render::InputEventType::KeyEnter}, wide);
  if (form.command().at("parameters") != Json::array({1, 1, 1, 1, 2, "extra"})) {
    return false;
  }

  clickControl(*random);
  if (!enterNumber(*minimum, 5) || ok->isEnabled()) {
    return false;
  }

  if (!enterNumber(*maximum, 12) || !ok->isEnabled() || form.command().at("parameters") != Json::array({1, 1, 1, 2, 5, 12, "extra"})) {
    return false;
  }

  clickControl(*game);
  if (category->items().size() != 8) {
    return false;
  }

  for (int step = 0; step < 16 && !category->isFocused(); ++step) {
    form.handle({.type = KeyTab}, wide);
  }

  if (!category->isFocused()) {
    return false;
  }

  for (int step = 0; step < 3; ++step) {
    form.handle({.type = KeyDown}, wide);
  }

  if (form.command().at("parameters") != Json::array({1, 1, 1, 3, 3, 1, 0, "extra"})) {
    return false;
  }

  form.layout(wide);
  if (!enterNumber(*data, 12) || !dataSource->isVisible() || property->isVisible() || dataSource->items().size() != magic_enum::enum_count<ActorDataSource>()) {
    return false;
  }

  for (int step = 0; step < 16 && !dataSource->isFocused(); ++step) {
    form.handle({.type = KeyTab}, wide);
  }

  if (!dataSource->isFocused()) {
    return false;
  }

  for (int step = 0; step < magic_enum::enum_integer(ActorDataSource::Max_HP); ++step) {
    form.handle({.type = KeyDown}, wide);
  }

  if (dataSource->currentText() != DecodeEnumName(ActorDataSource::Max_HP) || form.command().at("parameters") != Json::array({1, 1, 1, 3, 3, 12, 4, "extra"})) {
    return false;
  }

  const auto actor = form.command();
  category->setCurrentIndex(magic_enum::enum_integer(GameDataType::Enemy));
  auto* dataTarget = dynamic_cast<glacier::ComboBox*>(form.findChild("dataTarget"));
  if (dataTarget == nullptr || !dataTarget->isVisible() || data->isVisible()) {
    return false;
  }

  dataTarget->setCurrentIndex(static_cast<int>(dataTarget->items().size()) - 1);
  if (!data->isVisible() || data->value() != 0 || property->value() != 0 || !enterNumber(*data, 2)) {
    return false;
  }

  dataSource->setCurrentIndex(magic_enum::enum_integer(EnemyDataSource::MP));
  const auto enemy = form.command();
  category->setCurrentIndex(magic_enum::enum_integer(GameDataType::Actor));
  if (form.command() != actor || data->value() != 12 || property->value() != magic_enum::enum_integer(ActorDataSource::Max_HP)) {
    return false;
  }

  category->setCurrentIndex(magic_enum::enum_integer(GameDataType::Enemy));
  if (form.command() != enemy || data->value() != 2 || property->value() != magic_enum::enum_integer(EnemyDataSource::MP)) {
    return false;
  }

  clickControl(*script);
  clickControl(*expression);
  form.handle({.type = TextInput, .text = "Math.PI"}, wide);
  if (form.command().at("parameters") != Json::array({1, 1, 1, 4, "Math.PI", "extra"})) {
    return false;
  }

  clickControl(*random);
  if (form.command().at("parameters") != Json::array({1, 1, 1, 2, 5, 12, "extra"})) {
    return false;
  }

  clickControl(*constantSource);
  if (form.command().at("parameters") != Json::array({1, 1, 1, 0, -7, "extra"}) || expression->isEnabled() || minimum->isEnabled()) {
    return false;
  }

  // Preserve a pasted MZ Last operand, but never offer it for a fresh MV command.
  for (const bool mz : {true, false}) {
    form.setMZ(mz);
    const auto code = magic_enum::enum_integer(EventCode::Control_Variables);
    const auto operation = magic_enum::enum_integer(VariableControlOperation::_set__del_Set);
    const auto operand = magic_enum::enum_integer(VariableControlOperand::Game_Data);
    const auto openData = [&](GameDataType type, int id, int selector) {
      const auto args = Json::array({1, 1, operation, operand, magic_enum::enum_integer(type), id, selector, "extra"});
      form.open({{"code", code}, {"parameters", args}});
      form.layout(wide);
      return form.command().at("parameters") == args && category->currentIndex() == magic_enum::enum_integer(type);
    };

    if (!openData(GameDataType::Last, magic_enum::enum_integer(LastDataSource::Last_Subject_Actor_ID), 99) || data->isVisible() || property->isVisible() ||
        dataSource->currentText() != DecodeEnumName(LastDataSource::Last_Subject_Actor_ID)) {
      return false;
    }

    const int target = magic_enum::enum_integer(LastDataSource::Last_Target_Actor_ID);
    dataSource->setCurrentIndex(target);
    if (form.command().at("parameters") != Json::array({1, 1, operation, operand, magic_enum::enum_integer(GameDataType::Last), target, 99, "extra"})) {
      return false;
    }

    for (const auto type : {GameDataType::Actor, GameDataType::Enemy}) {
      const int tp = type == GameDataType::Actor ? magic_enum::enum_integer(ActorDataSource::TP) : magic_enum::enum_integer(EnemyDataSource::TP);
      if (!openData(type, 1, tp) || dataSource->currentText() != "TP") {
        return false;
      }
    }

    if (!openData(GameDataType::Character, -1, 947) || dataSource->currentText() != "#947") {
      return false;
    }

    const int unknown = dataSource->currentIndex();
    dataSource->setCurrentIndex(magic_enum::enum_integer(CharacterDataSource::Direction));
    dataSource->setCurrentIndex(unknown);
    if (property->value() != 947) {
      return false;
    }

    dataSource->setCurrentIndex(static_cast<int>(dataSource->items().size()) - 1);
    if (!property->isVisible() || !enterNumber(*property, 948) || form.command().at("parameters").at(6) != 948) {
      return false;
    }

    if (!openData(GameDataType::Other, magic_enum::enum_integer(OtherDataSource::Gold), 99) || dataSource->currentText() != DecodeEnumName(OtherDataSource::Gold) || data->isVisible()) {
      return false;
    }

    if (!openData(GameDataType::Item, 1, 0) || category->items().size() != magic_enum::enum_count<GameDataType>() - (mz ? 0 : 1) || dataSource->isVisible() || property->isVisible()) {
      return false;
    }

    category->setCurrentIndex(magic_enum::enum_integer(GameDataType::Actor));
    if (data->value() != 1 || property->value() != 0) {
      return false;
    }

    category->setCurrentIndex(magic_enum::enum_integer(GameDataType::Enemy));
    if (data->value() != 0 || property->value() != 0) {
      return false;
    }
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
  clickControl(*on);
  if (form.command().at("parameters") != Json::array({"D", 0})) {
    return false;
  }

  form.open({{"code", 124}, {"parameters", {1}}});
  form.layout(wide);
  auto* start = dynamic_cast<glacier::RadioButton*>(form.findChild("timerStart"));
  auto* stop = dynamic_cast<glacier::RadioButton*>(form.findChild("timerStop"));
  auto* timerMinutes = dynamic_cast<glacier::SpinBox*>(form.findChild("timerMinutes"));
  auto* timerSeconds = dynamic_cast<glacier::SpinBox*>(form.findChild("timerSeconds"));
  if (start == nullptr || stop == nullptr || timerMinutes == nullptr || timerSeconds == nullptr || !stop->isChecked() || timerMinutes->isEnabled() || timerSeconds->isEnabled() ||
      form.command().at("parameters") != Json::array({1})) {
    return false;
  }

  clickControl(*start);
  if (!enterNumber(*timerMinutes, 99) || !enterNumber(*timerSeconds, 59) || form.command().at("parameters") != Json::array({0, 5999})) {
    return false;
  }

  clickControl(*stop);
  if (form.command().at("parameters") != Json::array({1})) {
    return false;
  }

  clickControl(*start);
  if (form.command().at("parameters") != Json::array({0, 5999})) {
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

  clickControl(*storeIn);
  form.handle({.type = glacier::render::InputEventType::KeyDown}, wide);
  form.handle({.type = glacier::render::InputEventType::KeyEnter}, wide);
  if (!enterNumber(*digits, 8) || form.command().at("parameters") != Json::array({2, 8})) {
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

  const int keyItem = magic_enum::enum_integer(ItemType::Key_Item) - magic_enum::enum_integer(ItemType::Regular_Item);
  for (const auto& args : {Json{1}, Json{1, 0, "extra"}}) {
    form.open({{"code", magic_enum::enum_integer(EventCode::Select_Item)}, {"parameters", args}});
    form.layout(wide);
    if (!itemType->isVisible() || itemType->currentIndex() != keyItem || !ok->isEnabled() || form.command().at("parameters") != args) {
      return false;
    }

    clickControl(*storeIn);
    form.handle({.type = KeyDown}, wide);
    form.handle({.type = KeyEnter}, wide);
    auto expected = args;
    expected.at(0) = 2;
    if (form.command().at("parameters") != expected) {
      return false;
    }

    itemType->setCurrentIndex(0);
    if (form.command().at("parameters").at(1) != magic_enum::enum_integer(ItemType::Regular_Item)) {
      return false;
    }

    itemType->setCurrentIndex(keyItem);
    if (form.command().at("parameters") != expected) {
      return false;
    }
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

  if (!enterNumber(*speed, 7)) {
    return false;
  }

  clickControl(*fast);
  scroll->setText("a\nb\nc\nd\ne");
  if (form.command()["parameters"] != Json::array({7, true}) || !ok->isEnabled() || form.batchEntry()) {
    return false;
  }

  clickControl(*play);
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
  if (form.isOpen()) {
    return false;
  }

  form.setCommitHandler([&committed](const Json& command, rpgm::CommandSequence::Edit) {
    committed = command;
    return editor::EventCommandDialog::CommitResult::Applied;
  });

  const auto checkCommit = [&](EventCode code, const Json& parameters) {
    const Json command = {{"code", magic_enum::enum_integer(code)}, {"indent", 1}, {"parameters", parameters}};
    committed.clear();
    form.open(command);
    form.layout(wide);
    if (!ok->isEnabled()) {
      return false;
    }

    ok->click();
    return !form.isOpen() && committed == command;
  };

  const Json tone = {-48, 15, 36, 128};
  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    const int down = magic_enum::enum_integer(Direction::Down);
    const int normal = magic_enum::enum_integer(MovementSpeed::Normal);
    if (!checkCommit(EventCode::Scroll_Map, {down, 4, normal}) || !checkCommit(EventCode::Scroll_Map, {down, 4, normal, true, "extension"})) {
      return false;
    }

    if (!checkCommit(EventCode::Shake_Screen, {3, 8, 24, false, "extension"})) {
      return false;
    }

    const int actorId = magic_enum::enum_integer(SubjectComparisonSource::Actor);
    for (const auto& targetIndex : Json{magic_enum::enum_integer(ForceActionCommand::Target::Last), magic_enum::enum_integer(ForceActionCommand::Target::Random), 0, 14}) {
      if (!checkCommit(EventCode::Force_Action, {actorId, 10342, 8123, targetIndex, "extension"})) {
        return false;
      }
    }

    for (const auto& parameters :
         {Json{"none", 0, 0, false}, Json{"rain", 6, 0, true}, Json{"storm", 9, 60, true, "extension"}, Json{"snow", 2, 60, false}, Json{"AshFall", 4, 60, true, "extension"}}) {
      if (!checkCommit(EventCode::Set_Weather_Effect, parameters)) {
        return false;
      }
    }

    for (const bool wait : {false, true}) {
      if (!checkCommit(EventCode::Tint_Screen, {tone, 0, wait}) || !checkCommit(EventCode::Tint_Picture, {1, tone, 0, wait})) {
        return false;
      }
    }

    form.open({{"code", magic_enum::enum_integer(EventCode::Flash_Screen)}, {"parameters", {{255, 255, 255, 170}, 0, false}}});
    form.layout(wide);
    if (ok->isEnabled()) {
      return false;
    }

    form.reject();
  }

  return true;
}
