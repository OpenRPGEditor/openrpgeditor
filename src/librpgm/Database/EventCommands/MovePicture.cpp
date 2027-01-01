#include "Database/EventCommands/MovePicture.hpp"
#include "Database/Database.hpp"
#include "Database/PictureEasing.hpp"
#include <cstddef>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace {
constexpr std::size_t EASING_INDEX = 12;
} // namespace

MovePictureCommand::MovePictureCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(picture);
  reserved = parameters.at(1);
  parameters.at(2).get_to(origin);
  parameters.at(3).get_to(pictureLocation);
  parameters.at(4).get_to(x);
  parameters.at(5).get_to(y);
  parameters.at(6).get_to(width);
  parameters.at(7).get_to(height);
  parameters.at(8).get_to(opacity);
  parameters.at(9).get_to(blendMode);
  parameters.at(10).get_to(duration);
  parameters.at(11).get_to(waitForCompletion);

  // MV ends at waitForCompletion. Leave unfamiliar trailing values to CommandParser.
  if (parameters.size() > EASING_INDEX) {
    const auto& value = parameters.at(EASING_INDEX);
    if (value.is_number_integer() && value >= magic_enum::enum_integer(PictureEasing::Linear) && value <= magic_enum::enum_integer(PictureEasing::SlowStartAndEnd)) {
      easing = value.get<PictureEasing>();
    }
  }
}

void MovePictureCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(picture);
  out.push_back(reserved);
  out.push_back(origin);
  out.push_back(pictureLocation);
  out.push_back(x);
  out.push_back(y);
  out.push_back(width);
  out.push_back(height);
  out.push_back(opacity);
  out.push_back(blendMode);
  out.push_back(duration);
  out.push_back(waitForCompletion);

  if (easing) {
    out.push_back(magic_enum::enum_integer(*easing));
  }
}

std::string MovePictureCommand::stringRep(const Database& db, const bool colored) const {
  std::string suffix;
  if (waitForCompletion) {
    suffix = ColorFormatter::getColor(FormatColor::Gray, colored) + " " + db.parentheses(trNOOP("Wait")) + ColorFormatter::popColor(colored);
  }

  if (pictureLocation == PictureDesignationSource::Designation_with_variables) {
    std::string varX = db.system ? db.system->variable(x) : std::string{};
    std::string varY = db.system ? db.system->variable(y) : std::string{};
    varX = varX.empty() ? std::format("#{:04}", x) : varX;
    varY = varY.empty() ? std::format("#{:04}", y) : varY;
    return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Move Picture") + COLON.data() +
           std::format("#{}, {} ({{{}}},{{{}}}), ({}%, {}%), {}, {}, {}", picture, DecodeEnumName(origin), varX, varY, width, height, opacity, DecodeEnumName(blendMode), db.framesText(duration)) +
           ColorFormatter::popColor(colored) + suffix;
  }

  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Move Picture") + COLON.data() +
         std::format("#{}, {} ({},{}), ({}%, {}%), {}, {}, {}", picture, DecodeEnumName(origin), x, y, width, height, opacity, DecodeEnumName(blendMode), db.framesText(duration)) +
         ColorFormatter::popColor(colored) + suffix;
}
