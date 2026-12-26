#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/SearchResult.hpp"
#include <map>
#include <string>
#include <vector>

/**
 * Finds where in the project something is used: a switch, variable, actor or other database entry by its ID, or text
 * such as a script or an audio file's name. It looks through loaded maps' events, their page conditions and commands,
 * the common events, and the effects and traits of database records.
 */
class ReferenceSearch {
public:
  ReferenceSearch() = default;

  explicit ReferenceSearch(std::shared_ptr<ReferenceSearchData> data)
  : m_data(std::move(data)) {}

  [[nodiscard]] const std::vector<SearchResult>& getEvents() const {
    return m_results;
  }

  [[nodiscard]] const std::vector<SearchResult>& getCommands() const {
    return m_list;
  }

  [[nodiscard]] const std::vector<SearchResult>& getCommons() const {
    return m_common;
  }

  [[nodiscard]] const std::vector<SearchResult>& getEffects() const {
    return m_effects;
  }

  [[nodiscard]] const std::vector<SearchResult>& getTraits() const {
    return m_traits;
  }

  void findAllReferences(int targetId, SearchType type);
  void findAllReferences(const std::string& text, SearchType type);
  void searchAllCommonByTarget(int targetId, SearchType type);
  void searchAllCommonByText(const std::string& text, SearchType type);
  void searchAllListsByTarget(int targetId, SearchType type);
  void searchAllListsByText(const std::string& text, SearchType type);
  void searchAllEffectsByTarget(int targetId, SearchType type);
  void searchAllTraitsByTarget(int targetId, SearchType type);

  int getCommonSize() const {
    return m_common.size();
  }

  int getListSize() const {
    return m_list.size();
  }

  int getEventSize() const {
    return m_results.size();
  }

  int totalSize() const {
    return getCommonSize() + getListSize() + getEventSize() + static_cast<int>(m_effects.size() + m_traits.size());
  }

  void clear() {
    m_results.clear();
    m_list.clear();
    m_common.clear();
    m_effects.clear();
    m_traits.clear();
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

  std::vector<SearchResult> m_results;
  std::vector<SearchResult> m_list;
  std::vector<SearchResult> m_common;
  std::vector<SearchResult> m_effects;
  std::vector<SearchResult> m_traits;
};
