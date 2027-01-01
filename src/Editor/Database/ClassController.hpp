#ifndef ORE_CLASS_CONTROLLER_HPP
#define ORE_CLASS_CONTROLLER_HPP

#include "Database/Class.hpp"
#include "Database/ClassCurves.hpp"
#include "Database/ClassLearnings.hpp"
#include "Database/EditStamp.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordBindingPriv.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor::record {
class ClassController {
public:
  explicit ClassController(Selection& selected)
  : m_selected(&selected) {}

  void setName(std::string_view name) const {
    static_cast<void>(m_selected->set("name", std::string(name)));
  }

  void setNote(std::string_view note) const {
    static_cast<void>(m_selected->set("note", std::string(note)));
  }

  void load() {
    const auto& object = m_selected->value();
    m_binding = RecordBinding(*m_selected);
    m_learnings = field(object, "learnings");
    m_parameters = rpgm::curves::parameters(field(object, "params"));
    m_experience = rpgm::curves::experience(field(object, "expParams"));
  }

  [[nodiscard]] const rpgm::curves::Levels& curve(std::size_t index) const {
    return m_parameters.at(index);
  }

  [[nodiscard]] const rpgm::curves::Experience& experience() const {
    return m_experience;
  }

  [[nodiscard]] bool applyParameter(std::size_t index, const rpgm::curves::Levels& draft) const {
    if (!m_binding.matches(*m_selected) || index >= m_parameters.size()) {
      return false;
    }

    const auto& source = field(m_selected->value(), "params");
    auto values = rpgm::curves::parameters(source);
    return merge(values.at(index), curve(index), draft) && (draft == curve(index) || m_selected->set("params", rpgm::curves::writeParameters(source, values)));
  }

  [[nodiscard]] bool applyExperience(const rpgm::curves::Experience& draft) const {
    if (!m_binding.matches(*m_selected)) {
      return false;
    }

    const auto& source = field(m_selected->value(), "expParams");
    auto values = rpgm::curves::experience(source);
    return merge(values, m_experience, draft) && (draft == m_experience || m_selected->set("expParams", rpgm::curves::writeExperience(source, values)));
  }

  [[nodiscard]] std::optional<Class::Learning> openLearning(int index, int selectedRow) {
    if (!currentLearning(index)) {
      return std::nullopt;
    }

    m_index = index;
    m_previousRow = index < 0 ? selectedRow : index;
    if (index == -1) {
      return Class::Learning{};
    }

    return rpgm::ClassLearnings(m_selected->value()).at(static_cast<std::size_t>(index));
  }

  [[nodiscard]] bool applyLearning(int level, int skill, const std::string& note) {
    const auto& object = m_selected->value();
    if (!currentLearning(m_index)) {
      return false;
    }

    Class::Learning entry;
    {
      // Only the committed selection change should signal a database edit.
      const EditStamp::Loading draft;
      entry.setLevel(level);
      entry.setSkillId(skill);
      entry.setNote(note);
    }

    int position = m_index;
    auto rows = rpgm::ClassLearnings(object).withLearning(m_index, entry, &position);
    const DatabasePages::RowHistory selection{.before = m_previousRow, .after = position};
    if (!rows || !m_selected->set("learnings", std::move(*rows), selection)) {
      return false;
    }

    m_index = position;
    return true;
  }

  [[nodiscard]] int learningIndex() const {
    return m_index;
  }

  [[nodiscard]] bool removeLearning(int index) const {
    if (index < 0 || !currentLearning(index)) {
      return false;
    }

    auto rows = rpgm::ClassLearnings(m_selected->value()).withoutLearning(index);
    if (!rows) {
      return false;
    }

    const DatabasePages::RowHistory selection{.before = index, .after = std::cmp_less(index, rows->size()) ? index : index - 1};
    return m_selected->set("learnings", std::move(*rows), selection);
  }

private:
  // Compare only the displayed slot. Other skills and class fields can change independently.
  [[nodiscard]] bool currentLearning(int index) const {
    if (!m_binding.matches(*m_selected)) {
      return false;
    }

    if (index == -1) {
      return true;
    }

    const auto& rows = field(m_selected->value(), "learnings");
    if (index < 0 || !m_learnings.is_array() || !rows.is_array()) {
      return false;
    }

    const auto slot = static_cast<std::size_t>(index);
    return slot < m_learnings.size() && slot < rows.size() && m_learnings.at(slot) == rows.at(slot);
  }

  // A graph edit owns just the levels it changed. Never write a partial curve on conflict.
  template <std::size_t Size>
  static bool merge(std::array<int, Size>& values, const std::array<int, Size>& original, const std::array<int, Size>& draft) {
    for (std::size_t slot = 0; slot < Size; ++slot) {
      if (original.at(slot) == draft.at(slot)) {
        continue;
      }

      if (values.at(slot) != original.at(slot) && values.at(slot) != draft.at(slot)) {
        return false;
      }

      values.at(slot) = draft.at(slot);
    }

    return true;
  }

  Selection* m_selected;
  RecordBinding m_binding;
  int m_index{-1};
  int m_previousRow{-1};
  Json m_learnings;
  rpgm::curves::Parameters m_parameters{};
  rpgm::curves::Experience m_experience{};
};
} // namespace editor::record

#endif
