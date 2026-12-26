#include "Database/EventCommands/ChangeWindowColor.hpp"

ChangeWindowColorCommand::ChangeWindowColorCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  auto colors = parameters.at(0);
  colors[0].get_to(r);
  colors[1].get_to(g);
  colors[2].get_to(b);
}

void ChangeWindowColorCommand::serializeParameters(nlohmann::ordered_json& out) const {
  auto colors = nlohmann::ordered_json::array();
  colors.push_back(r);
  colors.push_back(g);
  colors.push_back(b);
  out.push_back(colors);
}

std::string ChangeWindowColorCommand::stringRep(const Database& db, const bool colored) const {
  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Change Window Color") + COLON.data() + std::format("({}, {}, {})", r, g, b) +
         ColorFormatter::popColor(colored);
}