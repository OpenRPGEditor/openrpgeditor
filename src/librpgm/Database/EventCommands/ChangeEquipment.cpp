#include "Database/EventCommands/ChangeEquipment.hpp"
#include "Database/Database.hpp"
#include "Utils/Translation.hpp"

ChangeEquipmentCommand::ChangeEquipmentCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(actorId);
  parameters.at(1).get_to(equipType);
  parameters.at(2).get_to(equipment);
}

void ChangeEquipmentCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(actorId);
  out.push_back(equipType);
  out.push_back(equipment);
}

std::string ChangeEquipmentCommand::stringRep(const Database& db, const bool colored) const {
  const auto actorName = db.actorNameOrId(actorId);
  const int type = equipType > 0 ? db.slotIdToEquipId(actorId, equipType - 1) : equipType;
  const auto equipTypeName = db.equipTypeNameOrId(type);
  const auto equipName = db.itemDisplayName(type <= 1, equipment);
  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Change Equipment") + COLON.data() +
         std::format("{}, {} = {}", actorName, equipTypeName, equipName) + ColorFormatter::popColor(colored);
}
