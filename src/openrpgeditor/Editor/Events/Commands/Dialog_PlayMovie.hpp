#pragma once
#include "Database/EventCommands/PlayMovie.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Project/Directory.hpp"

#include <optional>

struct Dialog_PlayMovie : EventCommandDialog<PlayMovieCommand> {
  Dialog_PlayMovie() = delete;
  explicit Dialog_PlayMovie(const std::string& name, const std::shared_ptr<PlayMovieCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "PlayMovie", 32, 18) {
    m_movieDir.emplace("movies", ".mp4", m_command->name); // TODO: Add multiple filter format, include .webm
    refresh();
    // The movie the command plays is selected to begin with
    const auto fileName = std::filesystem::path(m_command->name).filename().generic_string();
    if (const auto it = std::ranges::find(m_movies, fileName); !fileName.empty() && it != m_movies.end()) {
      m_selected = static_cast<int>(it - m_movies.begin()) + 1;
      m_movie = m_command->name;
    }
  }

protected:
  void drawContents() override;
  void save() override { m_command->name = m_movie; }

private:
  void refresh();

  // 0 is None, the movies follow from 1
  int m_selected = 0;
  std::string m_movie;
  std::vector<std::string> m_movies;

  int m_selectedFolder{-1};
  std::optional<Directory> m_movieDir;
  std::vector<std::string> m_folders;
};
