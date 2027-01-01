#include "Database/EventCommands/TransferPlayer.hpp"

#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include <nlohmann/json.hpp>
#include <optional>

TransferPlayerCommand::TransferPlayerCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent)
, m_omitDirection(parameters.size() < 5)
, m_omitFade(parameters.size() < 6) {
  parameters.at(0).get_to(mode);
  parameters.at(1).get_to(mapId);
  parameters.at(2).get_to(x);
  parameters.at(3).get_to(y);
  if (!m_omitDirection) {
    parameters.at(4).get_to(direction);
  }

  // MV and MZ only start a fade for an explicit black or white transition.
  if (m_omitFade) {
    fade = Fade::None;
  } else {
    parameters.at(5).get_to(fade);
  }
}

void TransferPlayerCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(mode);
  out.push_back(mapId);
  out.push_back(x);
  out.push_back(y);
  const bool writeFade = !m_omitFade || fade != Fade::None;
  if (!m_omitDirection || direction != Direction::Retain || writeFade) {
    out.push_back(direction);
  }

  if (writeFade) {
    out.push_back(fade);
  }
}

std::string TransferPlayerCommand::stringRep(const Database& db, const bool colored) const {
  std::string suffix;

  if (direction != Direction::Retain || fade != Fade::Black) {
    suffix += ColorFormatter::getColor(FormatColor::Gray, colored) + " (";
  }

  if (direction != Direction::Retain) {
    suffix += rpgm::i18n::tr("Direction") + ": " + DecodeEnumName(direction);
  }

  if (fade != Fade::Black) {
    if (direction != Direction::Retain) {
      suffix += ", ";
    }

    suffix += rpgm::i18n::tr("Fade") + ": " + DecodeEnumName(fade);
  }

  if (direction != Direction::Retain || fade != Fade::Black) {
    suffix += ")" + ColorFormatter::popColor(colored);
  }

  if (mode == TransferMode::Variable_Designation) {
    auto varMap = db.variableNameOrId(mapId);
    auto varX = db.variableNameOrId(x);
    auto varY = db.variableNameOrId(y);
    return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Transfer Player") + COLON.data() +
           std::format("{{{}}} ({{{}}},{{{}}})", varMap, varX, varY) + ColorFormatter::popColor(colored) + suffix;
  }

  const auto mapName = db.mapNameOrId(mapId);
  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Transfer Player") + COLON.data() + mapName + std::format(" ({},{})", x, y) +
         ColorFormatter::popColor(colored) + suffix;
}
