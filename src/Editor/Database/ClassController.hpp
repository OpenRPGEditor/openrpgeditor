#ifndef ORE_CLASS_CONTROLLER_HPP
#define ORE_CLASS_CONTROLLER_HPP

#include "Database/Class.hpp"
#include "Database/ClassCurves.hpp"
#include "Database/ClassLearnings.hpp"
#include "Database/EditStamp.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

namespace editor::record {
class ClassController {
public:
  explicit ClassController(Selection& selected)
  : m_selected(&selected) {}

  void setTraits(Json entries) const {
    static_cast<void>(m_selected->set("traits", std::move(entries)));
  }

  void setName(std::string_view name) const {
    static_cast<void>(m_selected->set("name", std::string(name)));
  }

  void setNote(std::string_view note) const {
    static_cast<void>(m_selected->set("note", std::string(note)));
  }

  void load() {
    const auto& object = m_selected->value();
    m_file = m_selected->pages.file();
    m_path = m_selected->path;
    m_id = integer(object, "id");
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
    if (!current() || index >= m_parameters.size()) {
      return false;
    }

    const auto& source = field(m_selected->value(), "params");
    auto values = rpgm::curves::parameters(source);
    return merge(values.at(index), curve(index), draft) && (draft == curve(index) || m_selected->set("params", rpgm::curves::writeParameters(source, values)));
  }

  [[nodiscard]] bool applyExperience(const rpgm::curves::Experience& draft) const {
    if (!current()) {
      return false;
    }

    const auto& source = field(m_selected->value(), "expParams");
    auto values = rpgm::curves::experience(source);
    return merge(values, m_experience, draft) && (draft == m_experience || m_selected->set("expParams", rpgm::curves::writeExperience(source, values)));
  }

  [[nodiscard]] Class::Learning openLearning(int index) {
    m_index = index;
    const auto& object = m_selected->value();
    if (index < 0) {
      m_original = {};
      return {};
    }

    const auto slot = static_cast<std::size_t>(index);
    m_original = at(field(object, "learnings"), slot);
    return rpgm::ClassLearnings(object).at(slot);
  }

  [[nodiscard]] bool applyLearning(int level, int skill, const std::string& note) {
    const auto& object = m_selected->value();
    if (!current() || (m_index >= 0 && m_original != at(field(object, "learnings"), static_cast<std::size_t>(m_index)))) {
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
    if (!rows || !m_selected->set("learnings", std::move(*rows))) {
      return false;
    }

    m_index = position;
    return true;
  }

  [[nodiscard]] int learningIndex() const {
    return m_index;
  }

  [[nodiscard]] bool removeLearning(int index) const {
    if (!current()) {
      return false;
    }

    auto rows = rpgm::ClassLearnings(m_selected->value()).withoutLearning(index);
    return rows && m_selected->set("learnings", std::move(*rows));
  }

private:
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

  [[nodiscard]] bool current() const {
    const auto& object = m_selected->value();
    return object.is_object() && m_path == m_selected->path && m_file == m_selected->pages.file() && m_id == integer(object, "id");
  }

  Selection* m_selected;
  std::filesystem::path m_file;
  std::string m_path;
  int m_id{};
  int m_index{-1};
  Json m_original;
  rpgm::curves::Parameters m_parameters{};
  rpgm::curves::Experience m_experience{};
};
} // namespace editor::record

#endif
