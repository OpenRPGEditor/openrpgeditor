#pragma once
#include <filesystem>
#include <stop_token>
#include <string>
#include <vector>

namespace editor::git {
struct Output {
  int code = -1;
  std::string out;
  std::string error;
  bool truncated{};

  explicit operator bool() const {
    return code == 0 && !truncated;
  }
};

// This process boundary belongs to the editor, never to the script API.
class Process {
public:
  explicit Process(std::filesystem::path directory, std::stop_token stop = {});
  [[nodiscard]] Output run(std::vector<std::string> args) const;

private:
  std::filesystem::path m_root;
  std::string m_binary;
  std::stop_token m_stop;
};
} // namespace editor::git
