#ifndef RPGM_DATABASE_REFERENCESEARCH_HPP
#define RPGM_DATABASE_REFERENCESEARCH_HPP

#include "Database/EventCode.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Database/SearchResult.hpp"
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct ConditionalBranchCommand;

/**
 * Finds where in the project something is used: a switch, variable, actor or other database entry by its ID, or text
 * such as a script or an audio file's name. It looks through loaded maps' events, their page conditions and commands,
 * troop members and battle pages, common events, and effects, traits and skills learned by classes.
 */
class ReferenceSearch {
public:
  ReferenceSearch() = default;

  explicit ReferenceSearch(std::shared_ptr<ReferenceSearchData> data)
  : m_data(std::move(data)) {}

  [[nodiscard]] const std::vector<SearchResult>& getMaps() const {
    return m_maps;
  }

  [[nodiscard]] const std::vector<SearchResult>& getEvents() const {
    return m_results;
  }

  [[nodiscard]] const std::vector<SearchResult>& getCommands() const {
    return m_list;
  }

  [[nodiscard]] const std::vector<SearchResult>& getCommons() const {
    return m_common;
  }

  [[nodiscard]] const std::vector<SearchResult>& getTroops() const {
    return m_troops;
  }

  [[nodiscard]] const std::vector<SearchResult>& getEffects() const {
    return m_effects;
  }

  [[nodiscard]] const std::vector<SearchResult>& getTraits() const {
    return m_traits;
  }

  [[nodiscard]] const std::vector<SearchResult>& getLearnings() const {
    return m_learnings;
  }

  // Recheck the original source row and query before navigating after an edit.
  [[nodiscard]] static bool matches(const SearchResult& result, int id, SearchType type);
  [[nodiscard]] static bool matches(const SearchResult& result, const std::string& text, SearchType type);

  [[nodiscard]] static bool isComment(EventCode code);

  // Serialized map pages and loaded commands must agree on interpreter waits.
  [[nodiscard]] static bool preservesQuery(EventCode code, const nlohmann::ordered_json& parameters);

  [[nodiscard]] static bool preservesQuery(const IEventCommand& row, int variable);

  // Follow a comparison backwards through independent writes and exact copies.
  [[nodiscard]] static std::optional<int> queryInput(const IEventCommand& row, int variable);

  // The source slot can differ from the tested slot after a copy.
  [[nodiscard]] static bool matchesTarget(IEventCommand& row, const IEventCommand* previous, int id, SearchType type, std::optional<int> sourceSlot = {});
  [[nodiscard]] static std::optional<int> comparedConstant(const ConditionalBranchCommand& branch, int variable);

  void findAllReferences(int targetId, SearchType type);
  void findAllReferences(const std::string& text, SearchType type);
  void searchAllCommonByTarget(int targetId, SearchType type);
  void searchAllCommonByText(const std::string& text, SearchType type);
  void searchAllListsByTarget(int targetId, SearchType type);
  void searchAllListsByText(const std::string& text, SearchType type);
  void searchAllEffectsByTarget(int targetId, SearchType type);
  void searchAllTraitsByTarget(int targetId, SearchType type);

  [[nodiscard]] int getCommonSize() const {
    return static_cast<int>(m_common.size());
  }

  [[nodiscard]] int getListSize() const {
    return static_cast<int>(m_list.size());
  }

  [[nodiscard]] int getEventSize() const {
    return static_cast<int>(m_results.size());
  }

  [[nodiscard]] int totalSize() const {
    return getCommonSize() + getListSize() + getEventSize() + static_cast<int>(m_maps.size() + m_troops.size() + m_effects.size() + m_traits.size() + m_learnings.size());
  }

  void clear() {
    m_maps.clear();
    m_results.clear();
    m_list.clear();
    m_common.clear();
    m_troops.clear();
    m_effects.clear();
    m_traits.clear();
    m_learnings.clear();
  }

private:
  std::shared_ptr<ReferenceSearchData> m_data;

  void attach(std::vector<SearchResult>& results) const {
    if (m_data) {
      for (auto& result : results) {
        result.m_data = m_data;
      }
    }
  }

  std::vector<SearchResult> m_maps;
  std::vector<SearchResult> m_results;
  std::vector<SearchResult> m_list;
  std::vector<SearchResult> m_common;
  std::vector<SearchResult> m_troops;
  std::vector<SearchResult> m_effects;
  std::vector<SearchResult> m_traits;
  std::vector<SearchResult> m_learnings;

  void searchLearnings(int target, SearchType type);
};

#endif
