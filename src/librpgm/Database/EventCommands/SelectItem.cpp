#include "Database/EventCommands/SelectItem.hpp"

#include "Database/Database.hpp"
#include "Database/Globals.hpp"
#include <nlohmann/json.hpp>
#include <optional>

SelectItemCommand::SelectItemCommand(const std::optional<int>& _indent, const nlohmann::ordered_json& parameters)
: IEventCommand(_indent) {
  parameters.at(0).get_to(item);
  // MV and MZ both default to Key Item. Preserve how the project encoded it.
  if (parameters.size() == 1) {
    m_encoding = TypeEncoding::Omitted;
  } else if (parameters.at(1) == 0) {
    m_encoding = TypeEncoding::Zero;
  } else {
    parameters.at(1).get_to(type);
  }
}

void SelectItemCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(item);
  if (type != ItemType::Key_Item || m_encoding == TypeEncoding::Explicit) {
    out.push_back(type);
  } else if (m_encoding == TypeEncoding::Zero) {
    out.push_back(0);
  }
}

std::string SelectItemCommand::stringRep(const Database& db, const bool colored) const {
  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Select Item") + COLON.data() + db.variableNameOrId(item) + ", " + DecodeEnumName(type) +
         ColorFormatter::popColor(colored);
}
