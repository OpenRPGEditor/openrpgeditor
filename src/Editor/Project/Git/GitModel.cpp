#include "Editor/Project/Git/GitModel.hpp"
#include "Editor/Project/Git/GitProcess.hpp"
#include "Editor/Project/Git/GitRepository.hpp"
#include <atomic>
#include <filesystem>
#include <optional>
#include <string>

#include <stop_token>
#include <utility>

namespace editor::git {
void GitModel::setProject(std::filesystem::path root) {
  requestBase({});
  m_state = {};
  m_root = std::move(root);
  if (busy()) {
    m_worker.request_stop();
  } else {
    start(Operation::Refresh);
  }
}

void GitModel::requestBase(std::string blob) {
  if (m_reader.joinable()) {
    // Rapid file clicks coalesce into one pending read. Never join a live
    // process on the UI thread or publish a previous project's response.
    m_reader.request_stop();
    m_requested = std::move(blob);
    return;
  }

  if (blob.empty()) {
    return;
  }

  m_read.store(false, std::memory_order_relaxed);
  m_reader = std::jthread([this, root = m_root, blob = std::move(blob)](std::stop_token stop) {
    auto result = Process(root, std::move(stop)).run({"cat-file", "blob", blob});
    if (result) {
      m_base = std::move(result.out);
    }

    m_read.store(true, std::memory_order_release);
  });
}

std::optional<std::string> GitModel::pollBase() {
  if (!loadingBase() || !m_read.load(std::memory_order_acquire)) {
    return std::nullopt;
  }

  const bool canceled = m_reader.get_stop_token().stop_requested();
  m_reader.join();
  auto base = std::exchange(m_base, std::nullopt);
  if (canceled) {
    requestBase(std::exchange(m_requested, {}));
    return std::nullopt;
  }

  return base;
}

bool GitModel::writing() const {
  return busy() && m_operation != Operation::Refresh && m_operation != Operation::Diff && m_operation != Operation::History;
}

bool GitModel::start(Operation operation, int row, std::string message) {
  if (busy() || m_root.empty() || (operation != Operation::Refresh && !available())) {
    return false;
  }

  m_operation = operation;
  m_finished.store(false, std::memory_order_relaxed);
  m_worker = std::jthread([this, root = m_root, operation, row, message = std::move(message), expected = m_state](std::stop_token stop) {
    const Repository repository(root, std::move(stop));
    m_incoming = repository.execute(operation, expected, row, message);
    m_finished.store(true, std::memory_order_release);
  });

  return true;
}

std::optional<Completion> GitModel::poll() {
  if (!busy() || !m_finished.load(std::memory_order_acquire)) {
    return std::nullopt;
  }

  const bool switched = m_worker.get_stop_token().stop_requested();
  m_worker.join();
  if (switched) {
    // Even a successful pull belongs to the previous project. Do not signal
    // a reload or publish its paths while discovering the latest project.
    m_incoming = {};
    start(Operation::Refresh);
    return std::nullopt;
  }

  Completion result{.operation = m_operation, .failure = m_incoming.failure, .detail = std::move(m_incoming.detail)};
  if (!result.showing() || !result) {
    if (m_incoming.state.available() || result.failure == Failure::Unavailable || result.failure == Failure::UnsafeConfig) {
      result.headChanged = m_incoming.state.head != m_state.head;
      m_state = std::move(m_incoming.state);
    }
  }

  m_incoming = {};
  return result;
}
} // namespace editor::git
