#include "Database/EventCommands/Plugin.hpp"

PluginCommandMV::PluginCommandMV(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(command);
}

void PluginCommandMV::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(command);
}

std::string PluginCommandMV::stringRep(const Database& db, const bool colored) const {
  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Plugin Command") + colon.data() + command + ColorFormatter::popColor(colored);
}

NextPluginCommandMZ::NextPluginCommandMZ(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  if (!parameters.empty() && parameters.at(0).is_string()) {
    parameters.at(0).get_to(text);
  }
}

void NextPluginCommandMZ::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(text);
}

PluginCommandMZ::PluginCommandMZ(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  const auto string = [&](const std::size_t index) {
    return index < parameters.size() && parameters[index].is_string() ? parameters[index].get<std::string>() : std::string{};
  };

  pluginName = string(0);
  commandName = string(1);
  commandText = string(2);
  if (parameters.size() > 3 && parameters[3].is_object()) {
    arguments = parameters[3];
  }
}

PluginCommandMZ::PluginCommandMZ(const PluginCommandMZ& other)
: IEventCommand(other)
, pluginName(other.pluginName)
, commandName(other.commandName)
, commandText(other.commandText)
, arguments(other.arguments) {
  // The lines are the copy's own, so editing one doesn't change the other
  for (const auto& line : other.lines) {
    lines.push_back(std::make_shared<NextPluginCommandMZ>(*line));
  }
}

PluginCommandMZ& PluginCommandMZ::operator=(const PluginCommandMZ& other) {
  if (this != &other) {
    PluginCommandMZ copy(other);
    IEventCommand::operator=(copy);
    pluginName = std::move(copy.pluginName);
    commandName = std::move(copy.commandName);
    commandText = std::move(copy.commandText);
    arguments = std::move(copy.arguments);
    lines = std::move(copy.lines);
  }

  return *this;
}

void PluginCommandMZ::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(pluginName);
  out.push_back(commandName);
  out.push_back(commandText);
  out.push_back(arguments);
}

std::string PluginCommandMZ::stringRep(const Database& db, const bool colored) const {
  const auto name = trNOOP("Plugin Command");
  std::string ret = indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + name + colon.data() + pluginName + ", " +
                    (commandText.empty() ? commandName : commandText) + ColorFormatter::popColor(colored);
  for (const auto& line : lines) {
    ret += "\n" + indentText(indent()) + symbol(line->code()) + ColorFormatter::getColorCode(line->code(), colored) + std::string(name.length(), ' ') + colon.data() + line->text +
           ColorFormatter::popColor(colored);
  }

  return ret;
}

std::vector<std::string> PluginCommandMZ::stringValues() const {
  std::vector<std::string> values{pluginName, commandName};
  for (const auto& [name, value] : arguments.items()) {
    values.push_back(value.is_string() ? value.get<std::string>() : value.dump());
  }

  return values;
}

std::vector<std::string> PluginCommandMZ::stringValueNames() const {
  std::vector<std::string> names{"plugin", "command"};
  for (const auto& [name, value] : arguments.items()) {
    names.push_back(name);
  }

  return names;
}

std::string PluginCommandMZ::argument(const std::string& name) const {
  const auto it = arguments.find(name);
  if (it == arguments.end()) {
    return {};
  }

  return it->is_string() ? it->get<std::string>() : it->dump();
}

void PluginCommandMZ::setArgument(const std::string& name, const std::string& value) {
  arguments[name] = value;
}

void PluginCommandMZ::setLines(const std::vector<std::string>& texts) {
  lines.clear();
  for (const std::string& text : texts) {
    auto line = std::make_shared<NextPluginCommandMZ>();
    line->text = text;
    if (indent()) {
      line->setIndent(*indent());
    }

    lines.push_back(std::move(line));
  }
}

void PluginCommandMZ::setIndent(const int indent) {
  IEventCommand::setIndent(indent);
  for (const auto& line : lines) {
    line->setIndent(indent);
  }
}
