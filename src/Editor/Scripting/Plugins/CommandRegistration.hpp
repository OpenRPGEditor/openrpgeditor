#ifndef ORE_COMMAND_REGISTRATION_HPP
#define ORE_COMMAND_REGISTRATION_HPP

#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace ore::script {
class PluginUi;
struct CommandSource;

// AngelScript passes registered enums as 32-bit integers.
// NOLINTNEXTLINE(performance-enum-size)
enum class CommandEngine : int {
  None,
  MV,
  MZ,
  Both,
};

// The command token is the first word in MV and the internal command ID in MZ.
// The display name is for people and never participates in lookup.
struct CommandRegistration {
  CommandEngine engines{};
  std::string plugin;
  std::string command;
  std::string name;
  std::weak_ptr<const CommandSource> source;

  [[nodiscard]] bool supports(CommandEngine engine) const {
    return (engine == CommandEngine::MV || engine == CommandEngine::MZ) && (engines == engine || engines == CommandEngine::Both);
  }

  [[nodiscard]] bool matches(const nlohmann::ordered_json& item) const;
  [[nodiscard]] nlohmann::ordered_json draft(const nlohmann::ordered_json& item, CommandEngine engine) const;
};

struct CommandEditors {
  using Open = std::function<bool(const nlohmann::ordered_json&, PluginUi&)>;
  using List = std::function<std::vector<CommandRegistration>(CommandEngine)>;

  using Providers = std::function<std::vector<const PluginUi*>()>;
  [[nodiscard]] static CommandEditors resolve(Providers providers);

  Open open;
  List list;
};
} // namespace ore::script

#endif
