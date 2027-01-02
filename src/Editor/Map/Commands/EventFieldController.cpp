#include "Editor/Map/Commands/EventFieldController.hpp"
#include "Database/Actor.hpp"
#include "Database/Actors.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/Database.hpp"
#include "Database/Enums.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/BattleProcessing.hpp"
#include "Database/EventCommands/ChangeActorImage.hpp"
#include "Database/EventCommands/ChangeVehicleImage.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/ForceAction.hpp"
#include "Database/EventCommands/SetWeatherEffect.hpp"
#include "Database/EventCommands/ShopProcessing.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/PictureEasing.hpp"
#include "Database/System.hpp"
#include "Database/Vehicle.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/Map/Commands/CharacterTargetsPriv.hpp"
#include "Editor/Map/Commands/CommandReference.hpp"
#include "Editor/Map/Commands/TroopMemberChoicesPriv.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Target = ForceActionCommand::Target;
using Json = nlohmann::ordered_json;
using Item = EventFieldController::Option;
using Options = std::vector<Item>;

constexpr Item enumOption(auto value, const char* label) {
  return {magic_enum::enum_integer(value), label};
}

const Options ON_OFF{enumOption(ValueControl::ON, trNoop("ON")), enumOption(ValueControl::OFF, trNoop("OFF"))};
const Options CHANGE{enumOption(QuantityChangeOp::Increase, trNoop("Increase")), enumOption(QuantityChangeOp::Decrease, trNoop("Decrease"))};
const Options SOURCE{enumOption(QuantityChangeSource::Constant, trNoop("Constant")), enumOption(QuantityChangeSource::Variable, trNoop("Variable"))};
const Options DIRECTIONS{
    enumOption(Direction::Retain, trNoop("Retain")), enumOption(Direction::Down, trNoop("Down")), enumOption(Direction::Left, trNoop("Left")),
    enumOption(Direction::Right, trNoop("Right")),   enumOption(Direction::Up, trNoop("Up")),
};

enum class ImageOperand : std::uint8_t {
  Target,
  CharacterSheet,
  CharacterIndex,
  FaceSheet,
  FaceIndex,
  BattlerImage,
};

constexpr size_t imageIndex(ImageOperand field) {
  return magic_enum::enum_integer(field);
}

const Vehicle* vehicleFor(const System& system, VehicleType type) {
  switch (type) {
  case VehicleType::Boat:
    return &system.boat();
  case VehicleType::Ship:
    return &system.ship();
  case VehicleType::Airship:
    return &system.airship();
  }

  return nullptr;
}
} // namespace

void EventFieldController::useTargetImages(EventCode code, Json& args) {
  if ((code != EventCode::Change_Actor_Images && code != EventCode::Change_Vehicle_Image) || !validCommandParameters(magic_enum::enum_integer(code), args)) {
    return;
  }

  const auto* db = Database::instance();
  if (db == nullptr) {
    return;
  }

  Json images = Json::array();
  if (code == EventCode::Change_Actor_Images) {
    ChangeActorImageCommand command(std::nullopt, args);
    const auto* actor = db->actors ? db->actors->actor(command.actor) : nullptr;
    if (actor == nullptr) {
      return;
    }

    command.charPicture = actor->characterName();
    command.charIndex = actor->characterIndex();
    command.facePicture = actor->faceName();
    command.faceIndex = actor->faceIndex();
    command.battlerPicture = actor->battlerName();
    command.serializeParameters(images);
  } else {
    ChangeVehicleImageCommand command(std::nullopt, args);
    const auto* vehicle = db->system ? vehicleFor(*db->system, command.vehicle) : nullptr;
    if (vehicle == nullptr) {
      return;
    }

    command.picture = vehicle->characterName();
    command.pictureIndex = vehicle->characterIndex();
    command.serializeParameters(images);
  }

  // Replace only engine image operands. Preserve the target and any plugin tail.
  for (size_t index = imageIndex(ImageOperand::CharacterSheet); index < images.size(); ++index) {
    args.at(index) = std::move(images.at(index));
  }
}

void EventFieldController::setNumber(const Field& field, int number) {
  auto& value = parameter(field);
  if (value == number) {
    return;
  }

  value = number;
  if (field.index == imageIndex(ImageOperand::Target)) {
    useTargetImages(m_code, m_command.get().at("parameters"));
  }
}

bool EventFieldController::hasCommandImage() const {
  const auto args = m_command.get().find("parameters");
  if (args == m_command.get().end() || !args->is_array()) {
    return false;
  }

  switch (m_code) {
  case EventCode::Change_Battle_Back:
    return args->size() >= 2 && args->at(0).is_string() && args->at(1).is_string();
  case EventCode::Change_Parallax:
    return !args->empty() && args->at(0).is_string();
  case EventCode::Show_Picture:
    return args->size() >= 2 && args->at(1).is_string();
  default:
    return false;
  }
}

bool EventFieldController::hasImage(size_t row) const {
  if (row >= m_fields.size()) {
    return false;
  }

  const auto index = m_fields.at(row).index;
  const bool actor = m_code == EventCode::Change_Actor_Images &&
                     (index == imageIndex(ImageOperand::CharacterSheet) || index == imageIndex(ImageOperand::FaceSheet) || index == imageIndex(ImageOperand::BattlerImage));
  const bool vehicle = m_code == EventCode::Change_Vehicle_Image && index == imageIndex(ImageOperand::CharacterSheet);
  return (actor || vehicle) && validCommandParameters(magic_enum::enum_integer(m_code), m_command.get().at("parameters"));
}

void EventFieldController::openCommandImage(ImagePicker& picker) {
  if (!hasCommandImage()) {
    return;
  }

  const auto& args = m_command.get().at("parameters");
  m_image = m_code == EventCode::Show_Picture ? 1 : 0;
  const auto& name = args.at(*m_image).get_ref<const std::string&>();
  if (m_code == EventCode::Change_Battle_Back) {
    picker.openPair("battlebacks1", "battlebacks2", name, args.at(1).get_ref<const std::string&>());
  } else {
    picker.open(m_code == EventCode::Show_Picture ? "pictures" : "parallaxes", name);
  }
}

void EventFieldController::openImage(size_t row, ImagePicker& picker) {
  if (!hasImage(row)) {
    return;
  }

  const auto& args = m_command.get().at("parameters");
  const auto index = m_fields.at(row).index;
  const auto& name = args.at(index).get_ref<const std::string&>();
  m_image = index;
  if (index == imageIndex(ImageOperand::CharacterSheet)) {
    picker.openCharacter({{"characterName", name}, {"characterIndex", args.at(imageIndex(ImageOperand::CharacterIndex))}});
  } else if (index == imageIndex(ImageOperand::FaceSheet)) {
    picker.openFace(name, args.at(imageIndex(ImageOperand::FaceIndex)).get<int>());
  } else {
    picker.open("sv_actors", name);
  }
}

void EventFieldController::acceptImage(const ImagePicker& picker) {
  if (!m_image) {
    return;
  }

  auto& args = m_command.get().at("parameters");
  const auto index = *m_image;
  m_image.reset();
  args.at(index) = picker.selectedImage();
  if (m_code == EventCode::Change_Battle_Back) {
    args.at(1) = picker.selectedImage2();
  }

  if (m_code != EventCode::Change_Actor_Images && m_code != EventCode::Change_Vehicle_Image) {
    return;
  }

  if (index == imageIndex(ImageOperand::CharacterSheet)) {
    args.at(imageIndex(ImageOperand::CharacterIndex)) = picker.image().value("characterIndex", 0);
  } else if (index == imageIndex(ImageOperand::FaceSheet)) {
    args.at(imageIndex(ImageOperand::FaceIndex)) = picker.faceIndex();
  }
}

void EventFieldController::setTroopMembers(const std::vector<std::string>& names) {
  m_members = names.empty() ? std::vector<std::string>{} : troopMemberChoices(names);
}

void EventFieldController::reset() {
  m_image.reset();
  m_targetIndex = 0;
  m_locations.clear();
  m_conditions.clear();
  m_fields.clear();
  m_operands.clear();
}

void EventFieldController::load(int code, bool mz) {
  m_mz = mz;
  m_code = static_cast<EventCode>(code);
  rebuild();
}

void EventFieldController::select(size_t row, size_t option) {
  if (row >= m_fields.size()) {
    return;
  }

  auto& args = m_command.get().at("parameters");
  const auto& field = m_fields.at(row);
  if (!fieldEnabled(field)) {
    return;
  }

  if (field.index >= args.size() && !field.defaultValue.is_null()) {
    if (field.defaultValue.is_boolean() && option == 1) {
      args.push_back(true);
    } else if (option < field.options.size() && field.options.at(option).first != field.defaultValue) {
      if (m_code == EventCode::Set_Event_Location && args.size() == 3) {
        args.push_back(0);
      } else if (m_code == EventCode::Transfer_Player && args.size() == 4 && field.index == 5) {
        args.push_back(magic_enum::enum_integer(Direction::Retain));
      }

      args.push_back(field.options.at(option).first);
    }

    return;
  }

  auto& value = parameter(field);
  if (value.is_boolean()) {
    if (option <= 1) {
      value = option == 1;
    }

    return;
  }

  if (option >= field.options.size()) {
    return;
  }

  if (m_code == EventCode::Set_Weather_Effect && field.index == 0) {
    const auto effect = magic_enum::enum_cast<WeatherEffect>(field.options.at(option).first);
    if (effect) {
      value = SetWeatherEffectCommand::effectName(*effect);
      m_weatherType = magic_enum::enum_integer(*effect);
    }

    return;
  }

  if (!rpgm::wholeNumber(value)) {
    return;
  }

  const int next = field.options.at(option).first;
  if (m_code == EventCode::Force_Action && field.index == 3) {
    if (args.at(field.index) >= magic_enum::enum_integer(Target::Index)) {
      m_targetIndex = args.at(field.index).get<int>();
    }

    args.at(field.index) = next == magic_enum::enum_integer(Target::Index) ? m_targetIndex : next;
    rebuild();
    return;
  }

  if (m_code == EventCode::Conditional_Branch && field.index == 0) {
    m_conditions[value.get<int>()] = args;
    const auto saved = m_conditions.find(next);
    args = saved != m_conditions.end() ? saved->second : ConditionalBranchCommand::defaultParameters().at(next);
    rebuild();
    return;
  }

  if (m_code == EventCode::Get_Location_Info && field.index == 2) {
    // MZ character locations omit Y. Keep any imported padding and extension fields intact.
    m_locations.insert_or_assign(value.get<int>(), Json(args.begin() + 3, args.end()));
    value = next;
    const auto saved = m_locations.find(next);
    if (saved != m_locations.end()) {
      args.erase(args.begin() + 3, args.end());
      args.insert(args.end(), saved->second.begin(), saved->second.end());
    } else if (next == magic_enum::enum_integer(LocationSource::Character)) {
      args.at(3) = 0;
      if (args.size() == 5) {
        args.erase(4);
      } else if (args.size() > 5) {
        args.at(4) = 0;
      }
    } else {
      const int initial = next == magic_enum::enum_integer(LocationSource::Designation_with_variables) ? 1 : 0;
      args.at(3) = initial;
      if (args.size() == 4) {
        args.push_back(initial);
      } else {
        args.at(4) = initial;
      }
    }

    rebuild();
    return;
  }

  constexpr size_t destination = 1;
  if (m_code == EventCode::Set_Event_Location && field.index == destination) {
    if (value == next || !validCommandParameters(magic_enum::enum_integer(m_code), args)) {
      return;
    }

    // Store the mode and its operands together. Target, facing and plugin fields are shared.
    constexpr size_t facing = 4;
    const auto first = args.begin() + destination;
    const auto last = args.size() > facing ? args.begin() + facing : args.end();
    m_operands.insert_or_assign(std::tuple{m_code, 0, field.index, value.get<int>()}, Json(first, last));
    const auto saved = m_operands.find({m_code, 0, field.index, next});
    if (saved != m_operands.end()) {
      const auto& draft = saved->second;
      const bool pad = draft.size() == 2 && last != args.end();
      const auto start = args.erase(first, last);
      args.insert(start, draft.begin(), draft.end());
      if (pad) {
        args.insert(args.begin() + facing - 1, Json(0));
      }
    } else {
      value = next;
      if (args.size() == 3) {
        args.push_back(0);
      } else if (args.at(3).is_null()) {
        args.at(3) = 0;
      }

      if (next == magic_enum::enum_integer(TransferMode::Variable_Designation)) {
        for (size_t index = field.index + 1; index < facing; ++index) {
          auto& operand = args.at(index);
          if (operand < 1 || operand > ObjectLimits::UNLIMITED) {
            operand = 1;
          }
        }
      }
    }

    rebuild();
    return;
  }

  // Keep each source's draft independent, including zero coordinates and the entire party.
  const int condition = m_code == EventCode::Conditional_Branch ? args.at(0).get<int>() : 0;
  const size_t first = field.index + 1;
  const size_t limit = std::min(args.size(), first + field.dependents);
  for (size_t index = first; index < limit; ++index) {
    auto& operand = args.at(index);
    if (!rpgm::wholeNumber(operand)) {
      continue;
    }

    m_operands.insert_or_assign(std::tuple{m_code, condition, index, value.get<int>()}, operand);
    const auto saved = m_operands.find({m_code, condition, index, next});
    if (saved != m_operands.end()) {
      operand = saved->second;
    } else if (m_code == EventCode::Battle_Processing) {
      if (next != magic_enum::enum_integer(BattleProcessType::Same_as_random_encounter)) {
        operand = BattleProcessingCommand{}.id;
      }
    } else if (m_code == EventCode::Shop_Processing) {
      operand = ShopProcessingGoodCommand{}.id;
    } else if (m_code == EventCode::Force_Action) {
      operand = next == magic_enum::enum_integer(SubjectComparisonSource::Actor) ? 1 : 0;
    } else if (next == magic_enum::enum_integer(QuantityChangeSource::Variable) && (operand < 1 || operand > ObjectLimits::UNLIMITED)) {
      operand = 1;
    }
  }

  setNumber(field, next);
  const bool actor = m_code == EventCode::Conditional_Branch && args.at(0) == magic_enum::enum_integer(ConditionType::Actor);
  if (m_code == EventCode::Conditional_Branch && field.index == 2 &&
      ((actor && next != magic_enum::enum_integer(ActorConditionType::In_The_Party)) ||
       (args.at(0) == magic_enum::enum_integer(ConditionType::Enemy) && next != magic_enum::enum_integer(EnemyConditionType::Appeared)))) {
    const bool name = actor && next == magic_enum::enum_integer(ActorConditionType::Name);
    if (args.size() < 4) {
      args.push_back(name ? Json("") : Json(1));
    } else if (args.at(3).is_string() != name) {
      args.at(3) = name ? Json("") : Json(1);
    }
  }

  if (m_code == EventCode::Control_Timer && next == magic_enum::enum_integer(TimerControl::Start) && m_command.get().at("parameters").size() == 1) {
    m_command.get().at("parameters").push_back(60);
  }

  rebuild();
}

void EventFieldController::rebuild() {
  m_fields.clear();
  if (!m_command.get().contains("parameters") || !m_command.get().at("parameters").is_array()) {
    return;
  }

  auto& args = m_command.get().at("parameters");
  using Kind = CommandReference::Kind;
  auto field = [&](size_t index, const char* label, int low = 0, int high = 9999, Options options = {}, size_t dependents = 0, std::optional<Kind> record = {}) {
    if (index >= args.size()) {
      return;
    }

    const auto& value = args.at(index);
    if (!rpgm::wholeNumber(value) && !value.is_string() && !value.is_boolean()) {
      return;
    }

    m_fields.push_back({.index = index, .label = label, .low = low, .high = high, .options = std::move(options), .key = {}, .component = {}, .dependents = dependents, .record = record});
  };

  const auto reference = [&](size_t index, const char* label, int minimum = 1) {
    field(index, label, minimum, ObjectLimits::UNLIMITED);
  };

  const auto record = [&](size_t index, const char* label, Kind kind) {
    field(index, label, 1, ObjectLimits::UNLIMITED, {}, 0, kind);
  };

  auto select = [&](size_t index, const char* label, Options options, size_t dependents = 0) {
    field(index, label, 0, 0, std::move(options), dependents);
  };

  const auto character = [&](std::size_t index, const char* label, bool player) {
    const int minimum = player ? CharacterTargets::PLAYER : CharacterTargets::THIS_EVENT;
    if (!m_characters.hasMap() || index >= args.size() || !rpgm::wholeNumber(args.at(index)) || args.at(index).get<int>() < minimum) {
      reference(index, label, minimum);
      return;
    }

    select(index, label, m_characters.choices(player, args.at(index).get<int>()));
    m_fields.back().literalOptions = true;
  };

  const auto member = [&](std::size_t index, bool allowEntireTroop) {
    constexpr int entireTroop = -1;
    const int minimum = allowEntireTroop || m_code == EventCode::Show_Battle_Animation ? entireTroop : 0;
    if (m_members.empty() || index >= args.size() || !rpgm::wholeNumber(args.at(index)) || args.at(index) < minimum || args.at(index) > ObjectLimits::UNLIMITED) {
      reference(index, trNoop("Enemy index"), minimum);
      return;
    }

    Options choices;
    if (allowEntireTroop) {
      choices.emplace_back(entireTroop, trNoop("Entire Troop"));
    }

    for (std::size_t slot = 0; slot < m_members.size(); ++slot) {
      choices.emplace_back(static_cast<int>(slot), m_members.at(slot));
    }

    const int current = args.at(index).get<int>();
    if (std::cmp_greater_equal(current, m_members.size())) {
      choices.emplace_back(current, std::format("#{}", static_cast<long long>(current) + 1));
    } else if (current == entireTroop && !allowEntireTroop) {
      // Imported battle animations can use -1 instead of the separate all-enemies flag.
      choices.emplace_back(entireTroop, trNoop("Entire Troop"));
    }

    select(index, trNoop("Enemy"), std::move(choices));
    m_fields.back().troopMember = true;
  };

  const auto transferOption = [&](size_t index, const char* label, auto initial, Options options) {
    if (args.size() <= index && validCommandParameters(magic_enum::enum_integer(m_code), args)) {
      m_fields.push_back({.index = index, .label = label, .low = 0, .high = 0, .options = std::move(options), .key = {}, .component = {}, .defaultValue = magic_enum::enum_integer(initial)});
    } else {
      select(index, label, std::move(options));
    }
  };

  const auto direction = [&] {
    transferOption(4, trNoop("Direction"), Direction::Retain, DIRECTIONS);
  };

  // MV plugins can use these slots. In MZ, present omitted options without changing the command.
  const auto optionalField = [&](size_t index, const char* label, const Json& initial, Options options = {}) {
    if (args.size() < index) {
      return;
    }

    if (args.size() > index) {
      const auto& value = args.at(index);
      const bool known = rpgm::wholeNumber(value) && std::ranges::any_of(options, [&](const auto& option) {
                           return value == option.first;
                         });

      if (initial.is_boolean() ? !value.is_boolean() : !known) {
        return;
      }
    }

    m_fields.push_back({.index = index, .label = label, .low = 0, .high = 0, .options = std::move(options), .key = {}, .component = {}, .defaultValue = initial});
  };

  const auto mzOption = [&](size_t index, const char* label, const Json& initial, Options options = {}) {
    if (m_mz) {
      optionalField(index, label, initial, std::move(options));
    }
  };

  auto is = [&](size_t index, auto value) {
    return index < args.size() && args.at(index) == magic_enum::enum_integer(value);
  };

  const auto coordinates = [&](size_t index, bool variables, int minimum = 0) {
    if (variables) {
      record(index, trNoop("X variable ID"), Kind::Variable);
      record(index + 1, trNoop("Y variable ID"), Kind::Variable);
    } else {
      field(index, trNoop("X"), minimum);
      field(index + 1, trNoop("Y"), minimum);
    }
  };

  const auto destination = [&](size_t mode) {
    const bool variables = is(mode, TransferMode::Variable_Designation);
    if (variables) {
      record(mode + 1, trNoop("Map variable ID"), Kind::Variable);
    } else {
      reference(mode + 1, trNoop("Map ID"));
    }

    coordinates(mode + 2, variables);
  };

  const auto quantity = [&](size_t index) {
    select(index, trNoop("Operation"), CHANGE);
    select(index + 1, trNoop("Amount source"), SOURCE, 1);
    if (is(index + 1, QuantityChangeSource::Variable)) {
      record(index + 2, trNoop("Variable ID"), Kind::Variable);
    } else {
      field(index + 2, trNoop("Amount"), 0, 99999999);
    }
  };

  switch (m_code) {
  default:
    break;
  case EventCode::Change_Weapons:
  case EventCode::Change_Armors:
    if (m_code == EventCode::Change_Weapons) {
      record(0, trNoop("Weapon ID"), Kind::Weapon);
    } else {
      record(0, trNoop("Armor ID"), Kind::Armor);
    }

    quantity(1);
    field(4, trNoop("Include equipment"));
    break;
  case EventCode::Change_Party_Member:
    record(0, trNoop("Actor ID"), Kind::Actor);
    select(1, trNoop("Operation"), {enumOption(PartyMemberOperation::Add, trNoop("Add")), enumOption(PartyMemberOperation::Remove, trNoop("Remove"))});
    field(2, trNoop("Initialize"));
    break;
  case EventCode::Change_Save_Access:
  case EventCode::Change_Menu_Access:
  case EventCode::Change_Encounter:
  case EventCode::Change_Formation_Access:
    select(0, trNoop("Access"), {enumOption(AccessMode::Disable, trNoop("Disable")), enumOption(AccessMode::Enable, trNoop("Enable"))});
    break;
  case EventCode::Change_Map_Display_Name:
    select(0, trNoop("Access"), {enumOption(ValueControl::ON, trNoop("Enable")), enumOption(ValueControl::OFF, trNoop("Disable"))});
    break;
  case EventCode::Change_Window_Color:
  case EventCode::Tint_Screen:
  case EventCode::Flash_Screen:
  case EventCode::Tint_Picture: {
    const size_t offset = m_code == EventCode::Tint_Picture ? 1 : 0;
    if (offset != 0) {
      field(0, trNoop("Picture ID"), 1, 100);
    }

    if (args.size() > offset && args.at(offset).is_array()) {
      const auto& color = args.at(offset);
      constexpr std::array labels{trNoop("Red"), trNoop("Green"), trNoop("Blue"), trNoop("Gray")};
      for (size_t index = 0; index < color.size() && index < 4; ++index) {
        if (rpgm::wholeNumber(color.at(index))) {
          m_fields.push_back({
              .index = offset,
              .label = index == magic_enum::enum_integer(ColorTone::Gray) && m_code == EventCode::Flash_Screen ? trNoop("Intensity") : labels.at(index),
              .low = index == magic_enum::enum_integer(ColorTone::Gray) || m_code == EventCode::Flash_Screen ? 0 : -255,
              .high = 255,
              .options = {},
              .key = {},
              .component = index,
          });
        }
      }
    }

    if (m_code != EventCode::Change_Window_Color) {
      field(offset + 1, trNoop("Frames"), m_code == EventCode::Flash_Screen ? 1 : 0, 999);
      field(offset + 2, trNoop("Wait for completion"));
    }

    break;
  }
  case EventCode::Set_Vehicle_Location:
    select(0, trNoop("Vehicle"), {enumOption(VehicleType::Boat, trNoop("Boat")), enumOption(VehicleType::Ship, trNoop("Ship")), enumOption(VehicleType::Airship, trNoop("Airship"))});
    select(1, trNoop("Destination"), {enumOption(TransferMode::Direct, trNoop("Direct")), enumOption(TransferMode::Variable_Designation, trNoop("Variables"))}, 3);
    destination(1);
    break;
  case EventCode::Set_Event_Location: {
    character(0, trNoop("Event"), false);
    select(1, trNoop("Destination"),
           {
               enumOption(TransferMode::Direct, trNoop("Direct")),
               enumOption(TransferMode::Variable_Designation, trNoop("Variables")),
               enumOption(TransferMode::Exchange_With_Another_Event, trNoop("Exchange")),
           });
    if (is(1, TransferMode::Exchange_With_Another_Event)) {
      character(2, trNoop("Exchange with event"), false);
    } else {
      coordinates(2, is(1, TransferMode::Variable_Designation));
    }

    direction();
    break;
  }
  case EventCode::Scroll_Map:
    select(0, trNoop("Direction"),
           {enumOption(Direction::Down, trNoop("Down")), enumOption(Direction::Left, trNoop("Left")), enumOption(Direction::Right, trNoop("Right")), enumOption(Direction::Up, trNoop("Up"))});
    field(1, trNoop("Distance"), 1, 100);
    select(2, trNoop("Speed"),
           {
               enumOption(MovementSpeed::x8_Slower, trNoop("1/8 Speed")),
               enumOption(MovementSpeed::x4_Slower, trNoop("1/4 Speed")),
               enumOption(MovementSpeed::x2_Slower, trNoop("1/2 Speed")),
               enumOption(MovementSpeed::Normal, trNoop("Normal")),
               enumOption(MovementSpeed::x2_Faster, trNoop("2× Speed")),
               enumOption(MovementSpeed::x4_Faster, trNoop("4× Speed")),
           });

    mzOption(3, trNoop("Wait for completion"), false);
    break;
  case EventCode::Change_Transparency:
  case EventCode::Change_Player_Followers:
    select(0, trNoop("State"), ON_OFF);
    break;
  case EventCode::Show_Animation:
  case EventCode::Show_Balloon_Icon:
    character(0, trNoop("Character"), true);
    if (m_code == EventCode::Show_Animation) {
      record(1, trNoop("Animation ID"), Kind::Animation);
    } else if (args.size() > 1 && rpgm::wholeNumber(args.at(1)) && magic_enum::enum_contains<BalloonIcon>(args.at(1).get<int>())) {
      Options icons;
      for (const auto icon : magic_enum::enum_values<BalloonIcon>()) {
        icons.emplace_back(magic_enum::enum_integer(icon), DecodeEnumName(icon));
      }

      select(1, trNoop("Balloon Icon"), std::move(icons));
      m_fields.back().literalOptions = true;
    } else {
      reference(1, trNoop("Balloon ID"));
    }

    optionalField(2, trNoop("Wait for completion"), false);
    break;
  case EventCode::Shake_Screen:
    field(0, trNoop("Power"), 1, 9);
    field(1, trNoop("Speed"), 1, 9);
    field(2, trNoop("Frames"), 1, 999);
    field(3, trNoop("Wait for completion"));
    break;
  case EventCode::Show_Picture:
  case EventCode::Move_Picture:
    field(0, trNoop("Picture ID"), 1, 100);
    if (m_code == EventCode::Show_Picture) {
      field(1, trNoop("Picture name"));
    }

    select(2, trNoop("Origin"), {enumOption(PictureOrigin::Upper_Left, trNoop("Upper left")), enumOption(PictureOrigin::Center, trNoop("Center"))});
    select(3, trNoop("Position"), {enumOption(PictureDesignationSource::Direct_designation, trNoop("Direct")), enumOption(PictureDesignationSource::Designation_with_variables, trNoop("Variables"))},
           2);
    coordinates(4, is(3, PictureDesignationSource::Designation_with_variables), -9999);
    field(6, trNoop("Width (%)"), -2000, 2000);
    field(7, trNoop("Height (%)"), -2000, 2000);
    field(8, trNoop("Opacity"), 0, 255);
    select(
        9, trNoop("Blend mode"),
        {enumOption(Blend::Normal, trNoop("Normal")), enumOption(Blend::Additive, trNoop("Additive")), enumOption(Blend::Multiply, trNoop("Multiply")), enumOption(Blend::Screen, trNoop("Screen"))});
    if (m_code == EventCode::Move_Picture) {
      field(10, trNoop("Frames"), 1, 999);
      field(11, trNoop("Wait for completion"));
      mzOption(12, trNoop("Easing"), magic_enum::enum_integer(PictureEasing::Linear),
               {
                   enumOption(PictureEasing::Linear, trNoop("Linear")),
                   enumOption(PictureEasing::SlowStart, trNoop("Slow start")),
                   enumOption(PictureEasing::SlowEnd, trNoop("Slow end")),
                   enumOption(PictureEasing::SlowStartAndEnd, trNoop("Slow start and end")),
               });
    }

    break;
  case EventCode::Rotate_Picture:
  case EventCode::Erase_Picture:
    field(0, trNoop("Picture ID"), 1, 100);
    if (m_code == EventCode::Rotate_Picture) {
      field(1, trNoop("Speed"), -90, 90);
    }

    break;
  case EventCode::Set_Weather_Effect: {
    const bool valid = validCommandParameters(magic_enum::enum_integer(m_code), args);
    const auto stock = valid ? SetWeatherEffectCommand::stockEffect(args.at(0).get_ref<const std::string&>()) : std::nullopt;
    if (stock) {
      m_weatherType = magic_enum::enum_integer(*stock);
      select(0, trNoop("Weather"),
             {
                 enumOption(WeatherEffect::None, trNoop("None")),
                 enumOption(WeatherEffect::Rain, trNoop("Rain")),
                 enumOption(WeatherEffect::Storm, trNoop("Storm")),
                 enumOption(WeatherEffect::Snow, trNoop("Snow")),
             });
    } else {
      // Preserve an imported plugin name while editing the other operands.
      m_weatherType = valid ? args.at(0) : Json{};
      field(0, trNoop("Weather"));
    }

    field(1, trNoop("Power"), 0, 9);
    field(2, trNoop("Frames"), 0, 999);
    field(3, trNoop("Wait for completion"));
    break;
  }
  case EventCode::Play_Movie:
    field(0, trNoop("Movie name"));
    break;
  case EventCode::Change_Tileset:
    record(0, trNoop("Tileset ID"), Kind::Tileset);
    break;
  case EventCode::Change_Battle_Back:
    field(0, trNoop("Floor image"));
    field(1, trNoop("Wall image"));
    break;
  case EventCode::Change_Parallax:
    field(0, trNoop("Parallax name"));
    field(1, trNoop("Loop horizontally"));
    field(2, trNoop("Loop vertically"));
    field(3, trNoop("Horizontal speed"), -32, 32);
    field(4, trNoop("Vertical speed"), -32, 32);
    break;
  case EventCode::Get_Location_Info: {
    if (!validCommandParameters(magic_enum::enum_integer(m_code), args)) {
      break;
    }

    record(0, trNoop("Variable ID"), Kind::Variable);
    select(1, trNoop("Information"),
           {
               enumOption(TileType::Terrain_Tag, trNoop("Terrain Tag")),
               enumOption(TileType::Event_ID, trNoop("Event ID")),
               enumOption(TileType::Tile_ID_Layer_1, trNoop("Tile ID Layer 1")),
               enumOption(TileType::Tile_ID_Layer_2, trNoop("Tile ID Layer 2")),
               enumOption(TileType::Tile_ID_Layer_3, trNoop("Tile ID Layer 3")),
               enumOption(TileType::Tile_ID_Layer_4, trNoop("Tile ID Layer 4")),
               enumOption(TileType::Region_ID, trNoop("Region ID")),
           });
    Options sources{enumOption(LocationSource::Direct_designation, trNoop("Direct designation")), enumOption(LocationSource::Designation_with_variables, trNoop("Designation with variables"))};
    if (m_mz) {
      sources.push_back(enumOption(LocationSource::Character, trNoop("Character")));
    }

    select(2, trNoop("Location"), std::move(sources));
    if (is(2, LocationSource::Character)) {
      character(3, trNoop("Character"), true);
    } else {
      coordinates(3, is(2, LocationSource::Designation_with_variables));
    }

    break;
  }
  case EventCode::Shop_Processing:
    select(0, trNoop("Type"), {enumOption(ShopType::Item, trNoop("Item")), enumOption(ShopType::Weapon, trNoop("Weapon")), enumOption(ShopType::Armor, trNoop("Armor"))}, 1);
    if (is(0, ShopType::Item)) {
      record(1, trNoop("Product ID"), Kind::Item);
    } else if (is(0, ShopType::Weapon)) {
      record(1, trNoop("Product ID"), Kind::Weapon);
    } else if (is(0, ShopType::Armor)) {
      record(1, trNoop("Product ID"), Kind::Armor);
    } else {
      reference(1, trNoop("Product ID"));
    }

    select(2, trNoop("Price"), {enumOption(PriceType::Standard, trNoop("Standard")), enumOption(PriceType::Specific, trNoop("Custom"))});
    if (is(2, PriceType::Specific)) {
      field(3, trNoop("Amount"), 0, 99999999);
    }

    field(4, trNoop("Purchase only"));
    break;
  case EventCode::Name_Input_Processing:
    record(0, trNoop("Actor ID"), Kind::Actor);
    field(1, trNoop("Maximum characters"), 1, 16);
    break;
  case EventCode::Change_HP:
  case EventCode::Change_MP:
  case EventCode::Change_State:
  case EventCode::Recover_All:
  case EventCode::Change_EXP:
  case EventCode::Change_Level:
  case EventCode::Change_Parameter:
  case EventCode::Change_Skill:
  case EventCode::Change_TP:
    select(0, trNoop("Actor"), {enumOption(ActorComparisonSource::Fixed, trNoop("Direct")), enumOption(ActorComparisonSource::Variable, trNoop("Variable"))}, 1);
    if (is(0, ActorComparisonSource::Variable)) {
      record(1, trNoop("Variable ID"), Kind::Variable);
    } else {
      field(1, trNoop("Actor ID (0 entire party)"), 0, ObjectLimits::UNLIMITED, {}, 0, Kind::PartyTarget);
    }

    if (m_code == EventCode::Change_State || m_code == EventCode::Change_Skill) {
      if (m_code == EventCode::Change_Skill) {
        select(2, trNoop("Operation"), {enumOption(SkillOperation::Learn, trNoop("Learn")), enumOption(SkillOperation::Forget, trNoop("Forget"))});
      } else {
        select(2, trNoop("Operation"), {enumOption(PartyMemberOperation::Add, trNoop("Add")), enumOption(PartyMemberOperation::Remove, trNoop("Remove"))});
      }
      record(3, m_code == EventCode::Change_State ? trNoop("State ID") : trNoop("Skill ID"), m_code == EventCode::Change_State ? Kind::State : Kind::Skill);
    } else if (m_code == EventCode::Change_Parameter) {
      select(2, trNoop("Parameter"),
             {
                 enumOption(ParameterSource::Max_HP, trNoop("Max HP")),
                 enumOption(ParameterSource::Max_MP, trNoop("Max MP")),
                 enumOption(ParameterSource::Attack, trNoop("Attack")),
                 enumOption(ParameterSource::Defense, trNoop("Defense")),
                 enumOption(ParameterSource::M_pe_Attack, trNoop("Magic attack")),
                 enumOption(ParameterSource::M_pe_Defense, trNoop("Magic defense")),
                 enumOption(ParameterSource::Agility, trNoop("Agility")),
                 enumOption(ParameterSource::Luck, trNoop("Luck")),
             });
      quantity(3);
    } else if (m_code != EventCode::Recover_All) {
      quantity(2);
      if (m_code == EventCode::Change_HP) {
        field(5, trNoop("Allow knockout"));
      }

      if (m_code == EventCode::Change_EXP || m_code == EventCode::Change_Level) {
        field(5, trNoop("Show level up"));
      }
    }

    break;
  case EventCode::Change_Equipment:
    record(0, trNoop("Actor ID"), Kind::Actor);
    record(1, trNoop("Equipment slot"), Kind::EquipmentSlot);
    field(2, trNoop("Equipment ID (0 none)"), 0, ObjectLimits::UNLIMITED, {}, 0, Kind::EquipmentItem);
    break;
  case EventCode::Change_Name:
  case EventCode::Change_Nickname:
  case EventCode::Change_Profile: {
    record(0, trNoop("Actor ID"), Kind::Actor);
    const char* const identity = m_code == EventCode::Change_Nickname ? trNoop("Nickname") : trNoop("Profile");
    field(1, m_code == EventCode::Change_Name ? trNoop("Name") : identity);

    break;
  }
  case EventCode::Change_Class:
    record(0, trNoop("Actor ID"), Kind::Actor);
    record(1, trNoop("Class ID"), Kind::Class);
    field(2, trNoop("Keep level"));
    break;
  case EventCode::Change_Actor_Images:
    record(imageIndex(ImageOperand::Target), trNoop("Actor ID"), Kind::Actor);
    field(imageIndex(ImageOperand::CharacterSheet), trNoop("Character sheet"));
    field(imageIndex(ImageOperand::CharacterIndex), trNoop("Character index"), 0, 7);
    field(imageIndex(ImageOperand::FaceSheet), trNoop("Face sheet"));
    field(imageIndex(ImageOperand::FaceIndex), trNoop("Face index"), 0, 7);
    field(imageIndex(ImageOperand::BattlerImage), trNoop("Battler image"));
    break;
  case EventCode::Change_Vehicle_Image:
    select(imageIndex(ImageOperand::Target), trNoop("Vehicle"),
           {enumOption(VehicleType::Boat, trNoop("Boat")), enumOption(VehicleType::Ship, trNoop("Ship")), enumOption(VehicleType::Airship, trNoop("Airship"))});
    field(imageIndex(ImageOperand::CharacterSheet), trNoop("Character sheet"));
    field(imageIndex(ImageOperand::CharacterIndex), trNoop("Character index"), 0, 7);
    break;
  case EventCode::Change_Enemy_HP:
  case EventCode::Change_Enemy_MP:
  case EventCode::Change_Enemy_State:
  case EventCode::Enemy_Recover_All:
  case EventCode::Enemy_Appear:
  case EventCode::Enemy_Transform:
  case EventCode::Change_Enemy_TP:
    member(0, m_code != EventCode::Enemy_Appear && m_code != EventCode::Enemy_Transform);
    if (m_code == EventCode::Change_Enemy_HP || m_code == EventCode::Change_Enemy_MP || m_code == EventCode::Change_Enemy_TP) {
      quantity(1);
    }

    if (m_code == EventCode::Change_Enemy_HP) {
      field(4, trNoop("Allow knockout"));
    }

    if (m_code == EventCode::Change_Enemy_State) {
      select(1, trNoop("Operation"), {enumOption(PartyMemberOperation::Add, trNoop("Add")), enumOption(PartyMemberOperation::Remove, trNoop("Remove"))});
      record(2, trNoop("State ID"), Kind::State);
    }

    if (m_code == EventCode::Enemy_Transform) {
      record(1, trNoop("Enemy ID"), Kind::Enemy);
    }

    break;
  case EventCode::Show_Battle_Animation: {
    member(0, false);
    record(1, trNoop("Animation ID"), Kind::Animation);
    field(2, trNoop("All enemies"));
    break;
  }
  case EventCode::Force_Action: {
    if (!validCommandParameters(magic_enum::enum_integer(m_code), args)) {
      break;
    }

    select(0, trNoop("Subject"), {enumOption(SubjectComparisonSource::Enemy, trNoop("Enemy")), enumOption(SubjectComparisonSource::Actor, trNoop("Actor"))}, 1);
    if (is(0, SubjectComparisonSource::Actor)) {
      record(1, trNoop("Actor ID"), Kind::Actor);
    } else {
      member(1, false);
    }

    record(2, trNoop("Skill ID"), Kind::Skill);
    // The engine stores the targeting mode and the explicit index in one parameter.
    const int target = args.at(3).get<int>();
    m_targetMode = std::min<int>(target, magic_enum::enum_integer(Target::Index));
    select(3, trNoop("Target"), {enumOption(Target::Last, trNoop("Last Target")), enumOption(Target::Random, trNoop("Random")), enumOption(Target::Index, trNoop("Index"))});
    if (target >= magic_enum::enum_integer(Target::Index)) {
      reference(3, trNoop("Target index"), 0);
    }

    break;
  }
  case EventCode::Show_Choices:
    if (!args.empty() && args.at(0).is_array() && std::ranges::all_of(args.at(0), [](const Json& item) {
          return item.is_string();
        })) {
      m_fields.push_back({.index = 0, .label = trNoop("Choices (one per line)"), .low = 0, .high = 0, .options = {}, .key = {}, .component = {}});
    }

    field(1, trNoop("Cancel choice"), -2, 5);
    field(2, trNoop("Default choice"), -1, 5);
    select(3, trNoop("Position"),
           {enumOption(ChoiceWindowPosition::Left, trNoop("Left")), enumOption(ChoiceWindowPosition::Middle, trNoop("Middle")), enumOption(ChoiceWindowPosition::Right, trNoop("Right"))});
    select(4, trNoop("Background"),
           {enumOption(TextBackground::Window, trNoop("Window")), enumOption(TextBackground::Dim, trNoop("Dim")), enumOption(TextBackground::Transparent, trNoop("Transparent"))});
    break;
  case EventCode::Input_Number:
    record(0, trNoop("Variable ID"), Kind::Variable);
    field(1, trNoop("Digits"), 1, 8);
    break;
  case EventCode::Select_Item:
    record(0, trNoop("Variable ID"), Kind::Variable);
    select(1, trNoop("Item type"),
           {
               enumOption(ItemType::Regular_Item, trNoop("Regular Item")),
               enumOption(ItemType::Key_Item, trNoop("Key Item")),
               enumOption(ItemType::Hidden_Item_A, trNoop("Hidden Item A")),
               enumOption(ItemType::Hidden_Item_B, trNoop("Hidden Item B")),
           });
    break;
  case EventCode::Show_Scrolling_Text:
    field(0, trNoop("Speed"), 1, 8);
    field(1, trNoop("Disable fast-forward"));
    break;
  case EventCode::Conditional_Branch: {
    static const Options conditions{
        enumOption(ConditionType::Switch, trNoop("Switch")),       enumOption(ConditionType::Variable, trNoop("Variable")), enumOption(ConditionType::Self_Switch, trNoop("Self Switch")),
        enumOption(ConditionType::Timer, trNoop("Timer")),         enumOption(ConditionType::Actor, trNoop("Actor")),       enumOption(ConditionType::Enemy, trNoop("Enemy")),
        enumOption(ConditionType::Character, trNoop("Character")), enumOption(ConditionType::Gold, trNoop("Gold")),         enumOption(ConditionType::Item, trNoop("Item")),
        enumOption(ConditionType::Weapon, trNoop("Weapon")),       enumOption(ConditionType::Armor, trNoop("Armor")),       enumOption(ConditionType::Button, trNoop("Button")),
        enumOption(ConditionType::Script, trNoop("Script")),       enumOption(ConditionType::Vehicle, trNoop("Vehicle")),
    };
    if (args.empty() || !rpgm::wholeNumber(args.at(0)) || args.at(0) < magic_enum::enum_integer(ConditionType::Switch) || args.at(0) > magic_enum::enum_integer(ConditionType::Vehicle)) {
      break;
    }

    select(0, trNoop("Condition"), conditions);
    const auto type = static_cast<ConditionType>(args.at(0).get<int>());
    if (type == ConditionType::Switch) {
      record(1, trNoop("Switch ID"), Kind::Switch);
      select(2, trNoop("State"), ON_OFF);
    } else if (type == ConditionType::Variable) {
      record(1, trNoop("Variable ID"), Kind::Variable);
      select(2, trNoop("Compare with"), {enumOption(VariableComparisonSource::Constant, trNoop("Constant")), enumOption(VariableComparisonSource::Variable, trNoop("Variable"))}, 1);
      if (is(2, VariableComparisonSource::Variable)) {
        record(3, trNoop("Variable ID"), Kind::Variable);
      } else {
        field(3, trNoop("Value"), -99999999, 99999999);
      }

      select(4, trNoop("Comparison"),
             {
                 enumOption(VariableComparisonType::EqualTo, "="),
                 enumOption(VariableComparisonType::GreaterThanOrEqualTo, "≥"),
                 enumOption(VariableComparisonType::LessThanOrEqualTo, "≤"),
                 enumOption(VariableComparisonType::GreaterThan, ">"),
                 enumOption(VariableComparisonType::LessThan, "<"),
                 enumOption(VariableComparisonType::NotEqualTo, "≠"),
             });
    } else if (type == ConditionType::Self_Switch) {
      field(1, trNoop("Self switch (A–D)"));
      select(2, trNoop("State"), ON_OFF);
    } else if (type == ConditionType::Timer) {
      field(1, trNoop("Seconds"), 0, 5999);
      select(2, trNoop("Comparison"), {enumOption(TimerComparisonType::GreaterThanOrEqualTo, trNoop("At least")), enumOption(TimerComparisonType::LessThanOrEqualTo, trNoop("At most"))});
    } else if (type == ConditionType::Actor || type == ConditionType::Enemy) {
      if (type == ConditionType::Actor) {
        record(1, trNoop("Actor ID"), Kind::Actor);
        select(2, trNoop("Test"),
               {
                   enumOption(ActorConditionType::In_The_Party, trNoop("In party")),
                   enumOption(ActorConditionType::Name, trNoop("Name")),
                   enumOption(ActorConditionType::Class, trNoop("Class")),
                   enumOption(ActorConditionType::Skill, trNoop("Skill")),
                   enumOption(ActorConditionType::Weapon, trNoop("Weapon")),
                   enumOption(ActorConditionType::Armor, trNoop("Armor")),
                   enumOption(ActorConditionType::State, trNoop("State")),
               });
      } else {
        member(1, false);
        select(2, trNoop("Test"), {enumOption(EnemyConditionType::Appeared, trNoop("Appeared")), enumOption(EnemyConditionType::State, trNoop("State"))});
      }

      if (type == ConditionType::Enemy) {
        if (is(2, EnemyConditionType::State)) {
          record(3, trNoop("State"), Kind::State);
        } else if (!is(2, EnemyConditionType::Appeared)) {
          reference(3, trNoop("Condition ID"));
        }
      } else if (is(2, ActorConditionType::Name)) {
        field(3, trNoop("Name"));
      } else if (is(2, ActorConditionType::Class)) {
        record(3, trNoop("Class"), Kind::Class);
      } else if (is(2, ActorConditionType::Skill)) {
        record(3, trNoop("Skill"), Kind::Skill);
      } else if (is(2, ActorConditionType::Weapon)) {
        record(3, trNoop("Weapon"), Kind::Weapon);
      } else if (is(2, ActorConditionType::Armor)) {
        record(3, trNoop("Armor"), Kind::Armor);
      } else if (is(2, ActorConditionType::State)) {
        record(3, trNoop("State"), Kind::State);
      } else if (!is(2, ActorConditionType::In_The_Party)) {
        reference(3, trNoop("Condition ID"));
      }
    } else if (type == ConditionType::Vehicle) {
      select(1, trNoop("Vehicle"), {enumOption(VehicleType::Boat, trNoop("Boat")), enumOption(VehicleType::Ship, trNoop("Ship")), enumOption(VehicleType::Airship, trNoop("Airship"))});
    } else if (type == ConditionType::Character) {
      character(1, trNoop("Character"), true);
      select(2, trNoop("Facing"), DIRECTIONS);
    } else if (type == ConditionType::Gold) {
      field(1, trNoop("Gold"), 0, 99999999);
      select(2, trNoop("Comparison"),
             {
                 enumOption(GoldComparisonType::GreaterThanOrEqualTo, trNoop("At least")),
                 enumOption(GoldComparisonType::LessThanOrEqualTo, trNoop("At most")),
                 enumOption(GoldComparisonType::LessThan, trNoop("Less than")),
             });
    } else {
      const auto* label = conditions.at(magic_enum::enum_integer(type)).second.c_str();
      if (type == ConditionType::Item) {
        record(1, label, Kind::Item);
      } else if (type == ConditionType::Weapon) {
        record(1, label, Kind::Weapon);
      } else if (type == ConditionType::Armor) {
        record(1, label, Kind::Armor);
      } else {
        reference(1, label, 0);
      }

      if (type == ConditionType::Weapon || type == ConditionType::Armor) {
        field(2, trNoop("Include equipment"));
      }

      if (type == ConditionType::Button) {
        select(2, trNoop("Button state"),
               {
                   enumOption(ConditionalBranchCommand::ButtonState::Pressed, trNoop("Pressed")),
                   enumOption(ConditionalBranchCommand::ButtonState::Triggered, trNoop("Triggered")),
                   enumOption(ConditionalBranchCommand::ButtonState::Repeated, trNoop("Repeated")),
               });
      }
    }

    break;
  }
  case EventCode::Common_Event:
    record(0, trNoop("Common event ID"), Kind::CommonEvent);
    break;
  case EventCode::Control_Variables:
    record(0, trNoop("First variable"), Kind::Variable);
    record(1, trNoop("Last variable"), Kind::Variable);
    select(2, trNoop("Operation"),
           {
               enumOption(VariableControlOperation::Set, trNoop("Set")),
               enumOption(VariableControlOperation::Add, trNoop("Add")),
               enumOption(VariableControlOperation::Sub, trNoop("Subtract")),
               enumOption(VariableControlOperation::Mul, trNoop("Multiply")),
               enumOption(VariableControlOperation::Div, trNoop("Divide")),
               enumOption(VariableControlOperation::Mod, trNoop("Modulo")),
           });
    if (is(3, VariableControlOperand::Constant) || is(3, VariableControlOperand::Variable)) {
      select(3, trNoop("Operand"), {enumOption(VariableControlOperand::Constant, trNoop("Constant")), enumOption(VariableControlOperand::Variable, trNoop("Variable"))}, 1);
    }

    if (is(3, VariableControlOperand::Random)) {
      field(4, trNoop("Minimum"), -99999999, 99999999);
      field(5, trNoop("Maximum"), -99999999, 99999999);
    } else if (is(3, VariableControlOperand::Game_Data)) {
      const auto type = args.size() > 4 && rpgm::wholeNumber(args.at(4)) ? magic_enum::enum_cast<GameDataType>(args.at(4).get<int>()) : std::nullopt;
      if (const auto kind = type.and_then(CommandReference::gameDataKind)) {
        record(5, trNoop("Data ID"), *kind);
      } else {
        reference(5, trNoop("Data ID"), 0);
      }

      field(6, trNoop("Property"));
    } else if (is(3, VariableControlOperand::Variable)) {
      record(4, trNoop("Variable ID"), Kind::Variable);
    } else {
      field(4, is(3, VariableControlOperand::Script) ? trNoop("Script") : trNoop("Value"), -99999999, 99999999);
    }

    break;
  case EventCode::Control_Self_Switch:
    field(0, trNoop("Self switch (A–D)"));
    select(1, trNoop("State"), ON_OFF);
    break;
  case EventCode::Control_Timer:
    select(0, trNoop("Timer"), {enumOption(TimerControl::Start, trNoop("Start")), enumOption(TimerControl::Stop, trNoop("Stop"))});
    if (is(0, TimerControl::Start)) {
      field(1, trNoop("Seconds"), 0, 5999);
    }

    break;
  case EventCode::Change_Gold:
    quantity(0);
    break;
  case EventCode::Change_Items:
    record(0, trNoop("Item ID"), Kind::Item);
    quantity(1);
    break;
  case EventCode::Change_Vehicle_BGM:
    select(0, trNoop("Vehicle"), {enumOption(VehicleType::Boat, trNoop("Boat")), enumOption(VehicleType::Ship, trNoop("Ship")), enumOption(VehicleType::Airship, trNoop("Airship"))});
    break;
  case EventCode::Transfer_Player:
    select(0, trNoop("Destination"), {enumOption(TransferMode::Direct, trNoop("Direct")), enumOption(TransferMode::Variable_Designation, trNoop("Variables"))}, 3);
    destination(0);
    direction();
    transferOption(5, trNoop("Fade"), Fade::None, {enumOption(Fade::Black, trNoop("Black")), enumOption(Fade::White, trNoop("White")), enumOption(Fade::None, trNoop("None"))});
    break;
  case EventCode::Set_Movement_Route:
    field(0, trNoop("Target (−1 player, 0 this event)"), -1);
    break;
  case EventCode::Fadeout_BGM:
  case EventCode::Fadeout_BGS:
    field(0, trNoop("Seconds"), 1, 60);
    break;
  case EventCode::Battle_Processing:
    select(0, trNoop("Encounter"),
           {
               enumOption(BattleProcessType::Direct_designation, trNoop("Direct")),
               enumOption(BattleProcessType::Designation_with_variables, trNoop("Variable")),
               enumOption(BattleProcessType::Same_as_random_encounter, trNoop("Random encounter")),
           },
           1);
    if (is(0, BattleProcessType::Designation_with_variables)) {
      record(1, trNoop("Variable ID"), Kind::Variable);
    } else if (is(0, BattleProcessType::Direct_designation)) {
      record(1, trNoop("Troop ID"), Kind::Troop);
    } else if (!is(0, BattleProcessType::Same_as_random_encounter)) {
      reference(1, trNoop("Troop ID"));
    }

    field(2, trNoop("Allow escape"));
    field(3, trNoop("Allow defeat"));
    break;
  case EventCode::Plugin_Command_del_MZ:
    field(0, trNoop("Plugin"));
    field(1, trNoop("Command"));
    field(2, trNoop("Display name"));
    if (args.size() > 3 && args.at(3).is_object()) {
      for (const auto& [key, value] : args.at(3).items()) {
        if (value.is_string()) {
          m_fields.push_back({.index = 3, .label = key, .low = 0, .high = 0, .options = {}, .key = key, .component = {}});
        }
      }
    }

    break;
  }
}

bool EventFieldController::hasSlider(const Field& field) const {
  if (!rpgm::wholeNumber(fieldValue(field))) {
    return false;
  }

  switch (m_code) {
  case EventCode::Shake_Screen:
    return field.index < 2;
  case EventCode::Set_Weather_Effect:
    return field.index == 1;
  case EventCode::Change_Window_Color:
    return field.component && *field.component < magic_enum::enum_integer(ColorTone::Gray);
  case EventCode::Flash_Screen:
    return field.component.has_value();
  default:
    return false;
  }
}

bool EventFieldController::fieldEnabled(const Field& field) const {
  const auto& args = m_command.get().at("parameters");
  if (m_code == EventCode::Show_Battle_Animation && field.index == 0) {
    return args.size() < 3 || args.at(2) != true;
  }

  if (m_code == EventCode::Change_Parallax) {
    constexpr size_t loopX = 1;
    constexpr size_t loopY = 2;
    constexpr size_t speedX = 3;
    constexpr size_t speedY = 4;
    if (field.index == speedX) {
      return args.size() > loopX && args.at(loopX) == true;
    }

    if (field.index == speedY) {
      return args.size() > loopY && args.at(loopY) == true;
    }
  }

  if (m_code == EventCode::Change_EXP || m_code == EventCode::Change_Level) {
    constexpr size_t operation = 2;
    constexpr size_t showLevelUp = 5;
    if (field.index == showLevelUp) {
      return args.size() > operation && args.at(operation) == magic_enum::enum_integer(QuantityChangeOp::Increase);
    }
  }

  if (m_code == EventCode::Change_HP && field.index == 5) {
    return args.at(2) == magic_enum::enum_integer(QuantityChangeOp::Decrease);
  }

  if (m_code == EventCode::Change_Enemy_HP && field.index == 4) {
    return args.at(1) == magic_enum::enum_integer(QuantityChangeOp::Decrease);
  }

  return true;
}

CommandReference::Source EventFieldController::recordSource(CommandReference::Kind kind) const {
  CommandReference::Source source{.kind = kind};
  if (m_code == EventCode::Change_Equipment) {
    const auto& args = m_command.get().at("parameters");
    if (args.size() >= 2 && rpgm::wholeNumber(args.at(0)) && rpgm::wholeNumber(args.at(1))) {
      source.actor = args.at(0).get<int>();
      source.slot = args.at(1).get<int>();
    }
  }

  return source;
}

const Json& EventFieldController::fieldValue(const Field& field) const {
  if (m_code == EventCode::Set_Weather_Effect && field.index == 0 && !field.options.empty()) {
    return m_weatherType;
  }

  if (m_code == EventCode::Force_Action && field.index == 3 && !field.options.empty()) {
    return m_targetMode;
  }

  if (!field.defaultValue.is_null() && field.index >= m_command.get().at("parameters").size()) {
    return field.defaultValue;
  }

  return parameter(field);
}

Json& EventFieldController::parameter(const Field& field) const {
  auto& value = m_command.get().at("parameters").at(field.index);
  if (field.component) {
    return value.at(*field.component);
  }

  return field.key ? value.at(*field.key) : value;
}

bool EventFieldController::edit(size_t row, std::string_view text) {
  if (row >= m_fields.size()) {
    return false;
  }

  const auto& field = m_fields.at(row);
  if (!fieldEnabled(field) || !field.defaultValue.is_null()) {
    return false;
  }

  auto& value = parameter(field);
  if (value.is_string()) {
    value = std::string(text);
  } else if (value.is_array()) {
    Json choices = Json::array();
    while (true) {
      const auto newline = text.find('\n');
      choices.push_back(std::string(text.substr(0, newline)));
      if (newline == std::string_view::npos) {
        break;
      }

      text.remove_prefix(newline + 1);
    }

    value = std::move(choices);
  } else {
    int number{};
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto [ptr, error] = std::from_chars(begin, end, number);
    if (error != std::errc{} || ptr != end || number < field.low || number > field.high) {
      return false;
    }

    setNumber(field, number);
  }

  return true;
}

std::string EventFieldController::error() const {
  if (m_fields.empty()) {
    return {};
  }

  const auto& args = m_command.get().at("parameters");
  for (const auto& field : m_fields) {
    const auto& value = fieldValue(field);
    if (!fieldEnabled(field) || !rpgm::wholeNumber(value)) {
      continue;
    }

    if (field.options.empty()) {
      if (value < field.low || value > field.high) {
        return trNoop("Value outside the allowed range.");
      }
    } else if (std::ranges::none_of(field.options, [&](const auto& option) {
                 return value == option.first;
               })) {
      return trNoop("Select a valid option.");
    }
  }

  if (m_code == EventCode::Show_Choices && args.at(0).is_array()) {
    if (args.at(0).empty() || args.at(0).size() > 6) {
      return trNoop("Enter one to six choices.");
    }

    for (size_t index = 1; index <= 2 && index < args.size(); ++index) {
      if (rpgm::wholeNumber(args.at(index)) && args.at(index) >= static_cast<int>(args.at(0).size())) {
        return trNoop("Choice index exceeds the number of choices.");
      }
    }
  }

  if (m_code == EventCode::Control_Variables && args.size() > 1 && args.at(0) > args.at(1)) {
    return trNoop("First variable must not exceed the last.");
  }

  if (m_code == EventCode::Control_Variables && args.size() > 5 && args.at(3) == magic_enum::enum_integer(VariableControlOperand::Random) && args.at(4) > args.at(5)) {
    return trNoop("Minimum must not exceed maximum.");
  }

  if (m_code == EventCode::Control_Self_Switch || (m_code == EventCode::Conditional_Branch && args.size() > 1 && args.at(0) == magic_enum::enum_integer(ConditionType::Self_Switch))) {
    const auto& letter = args.at(m_code == EventCode::Control_Self_Switch ? 0 : 1);
    if (letter != "A" && letter != "B" && letter != "C" && letter != "D") {
      return trNoop("Choose self switch A, B, C or D.");
    }
  }

  if (m_code == EventCode::Set_Weather_Effect) {
    const auto& name = args.at(0);
    if (!name.is_string() || (name != m_weatherType && !SetWeatherEffectCommand::stockEffect(name.get_ref<const std::string&>()))) {
      return trNoop("Choose none, rain, storm or snow.");
    }
  }

  if (m_code == EventCode::Plugin_Command_del_MZ &&
      (args.size() < 2 || !args.at(0).is_string() || !args.at(1).is_string() || args.at(0).get_ref<const std::string&>().empty() || args.at(1).get_ref<const std::string&>().empty())) {
    return trNoop("Enter a plugin and a command name.");
  }
  return {};
}

} // namespace editor
