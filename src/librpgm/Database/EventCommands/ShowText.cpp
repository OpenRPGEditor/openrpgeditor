#include "Database/EventCommands/ShowText.hpp"

#include "Database/Database.hpp"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <string>

NextTextCommand::NextTextCommand(const std::optional<int>& _indent, const nlohmann::ordered_json& parameters)
: IEventCommand(_indent) {
  parameters.at(0).get_to(text);
}

void NextTextCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(text);
}

ShowTextCommand::ShowTextCommand(const std::optional<int>& _indent, const nlohmann::ordered_json& parameters)
: IEventCommand(_indent) {
  parameters.at(0).get_to(faceImage);
  parameters.at(1).get_to(faceIndex);
  parameters.at(2).get_to(background);
  parameters.at(3).get_to(position);
  if (parameters.size() > 4 && parameters.at(4).is_string()) {
    speaker = parameters.at(4).get<std::string>();
  }
}

void ShowTextCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(faceImage);
  out.push_back(faceIndex);
  out.push_back(background);
  out.push_back(position);
  if (speaker) {
    out.push_back(*speaker);
  }
}

std::string ShowTextCommand::stringRep(const Database& db, const bool colored) const {
  const auto name = UndectorateEnumName(code());
  std::string ret = indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + name + COLON.data() + ColorFormatter::popColor(colored) +
                    ColorFormatter::getColor(FormatColor::Gray, colored) + db.imageText(faceImage, faceIndex) + ", " + DecodeEnumName(background) + ", " + DecodeEnumName(position) +
                    ColorFormatter::popColor(colored);

  if (speaker && !speaker->empty()) {
    auto label = *speaker;
    std::ranges::replace(label, '\n', ' ');
    std::ranges::replace(label, '\r', ' ');
    ret += ", " + label;
  }

  for (const auto& t : text) {
    if (!ret.empty()) {
      ret += "\n";
    }

    ret += indentText(indent()) + symbol(t->code()) + ColorFormatter::getColorCode(t->code(), colored) + std::string(name.length(), ' ') + COLON.data() + t->text + ColorFormatter::popColor(colored);
  }

  return ret;
}
