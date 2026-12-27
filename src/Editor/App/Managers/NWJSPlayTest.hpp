#ifndef ORE_NWJS_PLAY_TEST_HPP
#define ORE_NWJS_PLAY_TEST_HPP

#include "glacier/core/Process.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace editor {
// A play-test owns only the child process and its private staging directory.
// The project and debugger can close independently.
class NWJSPlayTest final {
public:
  enum class Error : std::uint8_t {
    None,
    Busy,
    Project,
    Manifest,
    Temporary,
    Assets,
    Runtime,
    Launch,
    Exited,
  };

  NWJSPlayTest() = default;
  NWJSPlayTest(const NWJSPlayTest&) = delete;
  NWJSPlayTest& operator=(const NWJSPlayTest&) = delete;
  NWJSPlayTest(NWJSPlayTest&&) = delete;
  NWJSPlayTest& operator=(NWJSPlayTest&&) = delete;
  ~NWJSPlayTest();

  [[nodiscard]] bool launch(const std::filesystem::path& root, std::string_view saved, std::uint16_t port = 9222);
  void poll();
  void stop();

  [[nodiscard]] bool running() const {
    return m_running;
  }

  [[nodiscard]] std::uint16_t port() const {
    return m_port;
  }

  [[nodiscard]] Error lastError() const {
    return m_error;
  }

  [[nodiscard]] std::string error() const;

private:
  bool fail(Error error);
  void cleanup();
  glacier::Process m_process;
  std::filesystem::path m_directory;
  std::uint16_t m_port{9222};
  bool m_running{};
  Error m_error{};
};
} // namespace editor

#endif
