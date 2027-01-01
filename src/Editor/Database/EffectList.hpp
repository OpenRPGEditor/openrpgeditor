#pragma once
#include "Database/DatabaseGeneration.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include <optional>
#include <vector>

#include "glacier/widgets/core/Widget.hpp"
#include <filesystem>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <string_view>

namespace glacier {
class ComboBox;
}

namespace editor {
// One lookup index per database window. Entries, selection and undo history
// remain local to the individual editors.
class EffectChoices {
public:
  void setProject(const std::filesystem::path& path, const nlohmann::ordered_json* events = nullptr);

  // Only open pages supply drafts. Missing pages retain their project labels.
  struct Drafts {
    const nlohmann::ordered_json* system{};
    const nlohmann::ordered_json* skills{};
    const nlohmann::ordered_json* states{};
    const nlohmann::ordered_json* commonEvents{};
  };

  void setDrafts(const Drafts& drafts);
  void renameRecord(std::string_view kind, std::string_view path, std::string_view name);
  void setSystemTypes(const nlohmann::ordered_json& system);

  void setGroupedObjects(bool grouped) {
    m_grouped = grouped;
  }

  [[nodiscard]] bool groupedObjects() const {
    return m_grouped;
  }

  [[nodiscard]] int iconSize() const {
    return m_iconSize;
  }

  [[nodiscard]] bool isMZ() const {
    return m_mz;
  }

  [[nodiscard]] const std::map<std::string, std::vector<std::string>, std::less<>>& names() const {
    return m_names;
  }

  glacier::Signal<> changed;

private:
  bool updateSystemTypes(const nlohmann::ordered_json& system);

  rpgm::DatabaseGeneration m_generation;
  std::filesystem::path m_project;
  std::map<std::string, std::vector<std::string>, std::less<>> m_names;
  bool m_mz{};
  bool m_grouped{};
  int m_iconSize{};
};

void populateDamageElements(glacier::ComboBox& combo, const EffectChoices& choices, int selected, std::vector<int>& ids);

class EffectList final : public glacier::Widget {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "EffectList", .category = "Database", .baseClass = "Widget", .customRendering = true};

  explicit EffectList(std::shared_ptr<EffectChoices> choices = {});
  [[nodiscard]] std::shared_ptr<EffectChoices> choices() const;
  ~EffectList() override;
  void setProject(const std::filesystem::path& dataDirectory, const nlohmann::ordered_json* events = nullptr);
  void setEntries(bool traits, const nlohmann::ordered_json& entries, bool reset = false);
  [[nodiscard]] bool selectEntry(int row);
  [[nodiscard]] std::optional<DatabasePages::RowHistory> rowChange() const;
  [[nodiscard]] bool isEditing() const;
  void poll();
  bool handle(glacier::render::Renderer&, const glacier::render::InputEvent&, glacier::Vec2 cursor);
  void renderOverlay(glacier::render::Renderer&, const glacier::Theme&);
  void setGeometry(const glacier::Rect& rect) override;

  [[nodiscard]] glacier::Size sizeHint() const override {
    return {350, 190};
  }

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "EffectList";
  }

  glacier::Signal<nlohmann::ordered_json> changed;

protected:
  void paint(glacier::render::Renderer&, const glacier::Theme&) override;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
