#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/**
 * A parameter, or a plugin command's argument, as a game plugin's header describes it with @param or @arg and the
 * tags after it.
 */
struct PluginHeaderParameter {
  std::string name;
  // @text, the name the editor shows; the name if there's none
  std::string text;
  std::string description;
  /**
   * @type, as written: string, multiline_string, number, boolean, select, combo, file, note, actor, switch, variable,
   * common_event and the other database types, struct<Name>, and any of them with [] for a list of them.
   */
  std::string type{"string"};
  std::string defaultValue;
  std::optional<double> min;
  std::optional<double> max;
  int decimals{0};
  std::string dir;
  std::string on{"ON"};
  std::string off{"OFF"};
  // @option and its @value, or the option itself if it has none
  std::vector<std::pair<std::string, std::string>> options;
  std::string parent;
  bool require{false};

  [[nodiscard]] const std::string& displayName() const {
    return text.empty() ? name : text;
  }

  // A list of values: the type ends in []
  [[nodiscard]] bool isList() const {
    return type.ends_with("[]");
  }

  // The type without [], and the name inside struct<...> for a struct
  [[nodiscard]] std::string baseType() const;
  [[nodiscard]] std::string structName() const;
};

/**
 * A plugin command an MZ plugin's header declares with @command, and its arguments.
 */
struct PluginHeaderCommand {
  std::string name;
  std::string text;
  std::string description;
  std::vector<PluginHeaderParameter> arguments;

  [[nodiscard]] const std::string& displayName() const {
    return text.empty() ? name : text;
  }
};

/**
 * What a game plugin's header says about it: the comment block that starts with "/*:" at the top of its .js file, in
 * the project's language if it has one ("/*:ja"), and the structs its parameters use ("/*~struct~Name:").
 */
struct PluginHeader {
  std::string target;
  std::string description;
  std::string author;
  std::string url;
  std::string help;
  std::vector<PluginHeaderParameter> parameters;
  std::vector<PluginHeaderCommand> commands;
  std::map<std::string, std::vector<PluginHeaderParameter>> structs;

  /**
   * Parses a plugin's source. @p locale, as System's locale ("ja_JP"), picks the blocks in that language over the
   * default ones.
   */
  static PluginHeader parse(std::string_view source, std::string_view locale = {});
  // Reads and parses a plugin's file; nothing if it can't be read
  static std::optional<PluginHeader> load(const std::filesystem::path& file, std::string_view locale = {});

  [[nodiscard]] const PluginHeaderCommand* command(std::string_view name) const;
};
