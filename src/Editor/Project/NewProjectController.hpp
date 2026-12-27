#ifndef ORE_EDITOR_PROJECT_NEW_PROJECT_CONTROLLER_HPP
#define ORE_EDITOR_PROJECT_NEW_PROJECT_CONTROLLER_HPP

#include "Database/ProjectFiles.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <thread>
#include <utility>

namespace editor {
class NewProjectController final {
public:
  enum class Result : std::uint8_t {
    Pending,
    Created,
    Cancelled,
    Failed,
  };

  [[nodiscard]] bool busy() const {
    return m_worker.joinable();
  }

  [[nodiscard]] bool start(ProjectFiles::NewProject request, int version) {
    if (busy() || !request.initialData || !ProjectFiles::available(request.example, request.isMZ, *request.initialData, request.allowMissingEngines)) {
      return false;
    }

    m_done.store(false, std::memory_order_relaxed);
    m_worker = std::jthread([this, request = std::move(request), version](const std::stop_token& stop) mutable {
      request.version = ProjectFiles::initialVersion(request.example, request.isMZ, version);
      m_result = ProjectFiles::create(request, stop);
      m_done.store(true, std::memory_order_release);
    });
    return true;
  }

  void cancel() {
    m_worker.request_stop();
  }

  [[nodiscard]] Result poll(std::filesystem::path& selected) {
    if (!busy() || !m_done.load(std::memory_order_acquire)) {
      return Result::Pending;
    }

    const bool stopped = m_worker.get_stop_token().stop_requested();
    m_worker.join();
    // A completed atomic publication takes precedence over a late cancellation.
    if (m_result) {
      selected = std::move(*m_result);
      return Result::Created;
    }

    return stopped ? Result::Cancelled : Result::Failed;
  }

private:
  std::optional<std::filesystem::path> m_result;
  std::atomic_bool m_done;
  // Destroy the worker first so it joins before its result storage goes away.
  std::jthread m_worker;
};
} // namespace editor

#endif
