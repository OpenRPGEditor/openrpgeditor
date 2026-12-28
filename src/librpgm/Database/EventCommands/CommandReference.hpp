#pragma once
#include "Database/Globals.hpp"
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class Audio;
class IEventCommand;
struct ScriptCommand;

// One field walk for both discovery and replacement. During replacement only
// changes actually applied count as hits (a range may contain an ID but cannot
// express an arbitrary substitution).
class CommandReference {
public:
  CommandReference(SearchType type, int id, std::optional<int> replacement = {})
  : m_type(type)
  , m_id(id)
  , m_newId(replacement) {}

  CommandReference(SearchType type, const std::string& text, const std::string* replacement = nullptr)
  : m_type(type)
  , m_text(&text)
  , m_newText(replacement) {}

  CommandReference(SearchType type, const std::unordered_map<int, int>& replacements)
  : m_type(type)
  , m_replacements(&replacements) {}

  void field(SearchType type, int& value);
  void destination(TransferMode mode, int& map, int& x, int& y);
  void range(SearchType type, int& first, int& last);
  void text(std::string& value, SearchType type = SearchType::Text);
  void message(std::string& value);
  void script(std::string& value);
  void script(ScriptCommand& command, std::vector<bool>* rows = nullptr);
  void audio(Audio& value);
  void goods(ShopType type, int& id);
  void equipment(int actor, int slot, int& id);
  void child(IEventCommand& command);

  template <class Range>
  void children(const Range& commands) {
    if (!m_rowOnly) {
      for (const auto& command : commands) {
        if (command) {
          child(*command);
        }
      }
    }
  }

  [[nodiscard]] bool rowOnly() const {
    return m_rowOnly;
  }

  [[nodiscard]] bool matched() const {
    return m_found;
  }

private:
  friend class IEventCommand;
  bool m_rowOnly{};
  SearchType m_type;
  int m_id{};
  std::optional<int> m_newId;
  const std::string* m_text{};
  const std::string* m_newText{};
  const std::unordered_map<int, int>* m_replacements{};
  bool m_found{};
};
