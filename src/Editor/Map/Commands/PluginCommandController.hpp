#ifndef ORE_PLUGIN_COMMAND_CONTROLLER_HPP
#define ORE_PLUGIN_COMMAND_CONTROLLER_HPP

#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>
#include <vector>

namespace editor {
class PluginCommandController final {
public:
  using Json = nlohmann::ordered_json;
  using OpenEditor = std::function<bool(const Json&, ore::script::PluginUi&)>;
  enum class Result : std::uint8_t {
    Accepted,
    Invalid,
    StandardEditor,
  };

  [[nodiscard]] bool open(const Json& command, const OpenEditor& openEditor, ore::script::PluginUi& panel);
  [[nodiscard]] bool modified(const ore::script::PluginUi& panel) const;
  [[nodiscard]] Result apply(ore::script::PluginUi& panel);

  [[nodiscard]] const Json& command() const {
    return m_command;
  }

private:
  Json m_command;
  std::vector<std::pair<std::string, std::string>> m_initialValues;
};
} // namespace editor

#endif
