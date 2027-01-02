#include "Utils/EnumRegistry.hpp"
#include "Database/Enums.hpp"
#include "Database/Globals.hpp"
#include "RegistryNames.hpp"
#include "Utils/EnumEntry.hpp"
#include "Utils/Translation.hpp"

#include <cstdint>
#include <cstdlib>
#include <print>
#include <string>
#include <string_view>
#include <type_traits>

namespace {
static_assert(std::is_same_v<std::underlying_type_t<TimerComparisonType>, int>);
static_assert(std::is_same_v<std::underlying_type_t<VariableComparisonType>, int>);
static_assert(std::is_same_v<std::underlying_type_t<GoldComparisonType>, int>);
static_assert(std::is_same_v<std::underlying_type_t<VariableControlOperation>, int>);
static_assert(std::is_same_v<std::underlying_type_t<PartyMemberOperation>, int>);
static_assert(std::is_same_v<std::underlying_type_t<SkillOperation>, int>);
static_assert(std::is_same_v<std::underlying_type_t<QuantityChangeOp>, int>);

enum class Action : std::int8_t {
  Back = -1,
  Jump = 42,
};

bool checkBuiltins() {
  const auto& registry = rpgm::EnumRegistry::instance();
  const auto* comparison = registry.find("VariableComparisonType");
  const auto* entry = registry.find(VariableComparisonType::GreaterThanOrEqualTo);
  if (comparison == nullptr || entry == nullptr || comparison != registry.find<VariableComparisonType>() || comparison->find("GreaterThanOrEqualTo") != entry ||
      comparison->find("GreaterthanorEqualto") != entry || comparison->find(1) != entry || comparison->find(-1) != nullptr || comparison->find("Missing") != nullptr) {
    return false;
  }

  for (const auto& name : registry.names()) {
    const auto* type = registry.find(name);
    if (type == nullptr || type->entries().empty()) {
      return false;
    }

    for (const auto& item : type->entries()) {
      if (type->find(item.name) != &item || type->find(item.identifier) != &item || type->find(item.value) != &item) {
        return false;
      }
    }
  }

  return comparison->entries().front().name == "EqualTo" && entry->label() == "≥" && entry->description() == "Greater than or Equal to";
}

bool checkRegistration() {
  auto& registry = rpgm::EnumRegistry::instance();
  if (registry.find<Action>() != nullptr ||
      !registry.registerEnum<Action>("Action", {{.value = -1, .name = "Back"}, {.value = 42, .name = "Jump", .source = "↑", .detail = "Jump up", .identifier = "jump"}})) {
    return false;
  }

  const auto* entry = registry.find(Action::Jump);
  if (entry == nullptr || registry.find("Action") != registry.find<Action>() || !registry.registerEnum("Custom", {{.value = 42, .name = "Jump", .source = "Other"}})) {
    return false;
  }

  const auto* custom = registry.find("Custom");
  if (custom == nullptr || custom->find(42) == nullptr || custom->find(42)->label() != "Other" || registry.find(Action::Jump) != entry || DecodeEnumName(Action::Back) != "Back") {
    return false;
  }

  rpgm::i18n::setTranslator([](std::string_view text) {
    return std::string("tr ") + std::string(text);
  });

  const bool translated = DecodeEnumName(Action::Jump) == "tr ↑" && UndectorateEnumName(Action::Jump) == "tr Jump up" && EnumIdentifier(Action::Jump) == "jump";
  rpgm::i18n::setTranslator(nullptr);
  return translated && entry->label() == "↑" && !registry.registerEnum<Action>("Alias", {{.value = 42, .name = "Other"}}) && registry.find("Alias") == nullptr;
}

bool checkGeneratedBatch() {
  rpgm::EnumRegistry byName;
  if (!byName.registerEnum("EnumRegistry", {{.value = 3, .name = "Original"}}) || rpgm::registerRegistryNames(byName) || byName.find("EnumEntry") != nullptr || byName.find<EnumEntry>() != nullptr ||
      byName.find("EnumRegistry")->find(3) == nullptr) {
    return false;
  }

  rpgm::EnumRegistry byType;
  if (!byType.registerEnum<EnumRegistry>("Existing", {{.value = 7, .name = "Other"}}) || rpgm::registerRegistryNames(byType) || byType.find("EnumEntry") != nullptr ||
      byType.find<EnumEntry>() != nullptr) {
    return false;
  }

  rpgm::EnumRegistry registry;
  if (!rpgm::registerRegistryNames(registry)) {
    return false;
  }

  const auto* first = registry.find(EnumEntry::First);
  const auto* last = registry.find(EnumRegistry::Last);
  return first != nullptr && last != nullptr && first->name == "First" && last->value == 7 && !rpgm::registerRegistryNames(registry) && registry.find(EnumEntry::First) == first;
}

bool checkFailures() {
  rpgm::EnumRegistry registry;
  return !registry.registerEnum("Empty", {}) && !registry.registerEnum<Action>("Overflow", {{.value = 256, .name = "TooBig"}}) &&
         !registry.registerEnum("Duplicate", {{.value = 1, .name = "First"}, {.value = 1, .name = "Other"}}) &&
         !registry.registerEnum("Ambiguous", {{.value = 1, .name = "First", .identifier = "Second"}, {.value = 2, .name = "Second"}}) && registry.names().empty() &&
         registry.registerEnum("Valid", {{.value = 1, .name = "First"}}) && !registry.registerEnum("Valid", {{.value = 2, .name = "Other"}}) && registry.find("Valid")->find("First") != nullptr;
}
} // namespace

int main() {
  if (!checkBuiltins() || !checkRegistration() || !checkGeneratedBatch() || !checkFailures()) {
    std::println(stderr, "Enum registry lookup, translation or registration failed");
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
