#pragma once

#include "glacier/widgets/input/ScriptEditor.hpp"

#include <map>
#include <string>
#include <string_view>

namespace ore::script {
// An immutable snapshot during editing. A query overlays declarations and
// lexical scopes from the current draft. It never evaluates an expression.
class ScriptTypes {
public:
  enum class Language {
    AngelScript,
    JavaScript,
  };

  using Members = std::map<std::string, glacier::ScriptCompletion, std::less<>>;

  explicit ScriptTypes(Language language = Language::AngelScript)
  : m_language(language) {}

  void add(std::string_view owner, std::string name, std::string type, std::string declaration = {});
  void inherit(std::string name, std::string base);
  void include(std::string_view source);
  [[nodiscard]] const Members& members(std::string_view owner) const;
  [[nodiscard]] std::string_view base(std::string_view type) const;
  [[nodiscard]] glacier::ScriptResolution resolve(std::string_view source, size_t cursor) const;

private:
  Language m_language;
  std::map<std::string, Members, std::less<>> m_scopes;
  std::map<std::string, std::string, std::less<>> m_bases;
};
} // namespace ore::script
