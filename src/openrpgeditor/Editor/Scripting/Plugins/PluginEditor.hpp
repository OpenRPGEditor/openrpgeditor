#pragma once
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/Glacier.hpp"
#include <filesystem>

namespace editor {
class PluginEditor final : public glacier::Widget {
public:
  using Path = std::filesystem::path;
  explicit PluginEditor(ore::script::PluginUi::RegisterBindings bindings = {});
  void discover(const Path& projectPlugins, const Path& userPlugins);
  bool create(const Path& directory);
  bool open(const Path& file, const Path& layout = {});
  bool save();
  bool run();
  [[nodiscard]] bool modified() const;
  [[nodiscard]] int projectCount() const { return int(m_projects.size()); }
  [[nodiscard]] glacier::ScriptEditor& script() { return m_script; }
  [[nodiscard]] glacier::LayoutEditor& designer() { return m_design; }
  [[nodiscard]] ore::script::PluginUi& preview() { return m_runtime; }
  [[nodiscard]] std::string_view status() const { return m_status.text(); }
  void setGeometry(const glacier::Rect& area) override;
  bool handleEvent(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  struct Project {
    Path file, layout;
    std::string name, version, identifier, author;
  };
  enum class Mode { Script, Design, Preview };
  static bool describe(const Path& file, Project& result);
  bool read(Project project);
  bool fail(std::string message);
  void action(std::string_view id);
  void select(Mode mode);
  void refresh();
  void showMessages();
  ore::script::PluginUi::RegisterBindings m_bindings;
  glacier::JsonLayout m_tools;
  glacier::ScriptEditor m_script;
  glacier::LayoutEditor m_design;
  ore::script::PluginUi m_runtime;
  glacier::TableView m_list, m_messages;
  glacier::Label m_title, m_status;
  glacier::FileDialog m_dialog;
  Path m_projectRoot, m_userRoot;
  std::vector<Project> m_projects;
  Project m_current;
  std::string m_savedScript, m_savedLayout;
  Mode m_mode = Mode::Script;
  bool m_creating{}, m_ready{}, m_hasLayout{};
  glacier::Vec2 m_pointer{};
};
} // namespace editor
