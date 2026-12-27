#include "Editor/App/Managers/DownloadManager.hpp"

#include "Editor/App/Managers/DownloadTransport.hpp"
#include <atomic>
#include <chrono>
#include <cstdio> // IWYU pragma: keep
#include <filesystem>
#include <print>
#include <semaphore>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>

namespace {
using editor::DownloadManager;
namespace transfer = editor::download;
using transfer::Phase;
using Clock = std::chrono::steady_clock;

#define CHECK(condition)                                                                                                                                                                               \
  if (const bool passed = static_cast<bool>(condition); !passed) {                                                                                                                                     \
    std::println(stderr, "{} failed at line {} ({})", __FILE__, __LINE__, #condition);                                                                                                                 \
    return false;                                                                                                                                                                                      \
  }

bool until(DownloadManager& manager, auto ready) {
  const auto end = Clock::now() + std::chrono::seconds(5);
  while (Clock::now() < end) {
    manager.poll();
    if (ready()) {
      return true;
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }

  return false;
}

bool simultaneousShutdown() {
  std::error_code error;
  const auto directory = std::filesystem::current_path(error);
  CHECK(!error);
  std::binary_semaphore installStopped{0};
  std::binary_semaphore lookupStopped{0};
  std::atomic_int completed{};
  const auto finish = [&](const std::stop_token& stop, std::binary_semaphore& self, std::binary_semaphore& peer) {
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    while (!stop.stop_requested() && Clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    self.release();
    if (stop.stop_requested() && peer.try_acquire_until(deadline)) {
      ++completed;
    }
  };

  {
    DownloadManager manager(
        directory,
        [&](const auto&, const auto&, const std::stop_token& stop, const transfer::Report&) -> transfer::Result {
          finish(stop, installStopped, lookupStopped);
          return {.phase = Phase::Cancelled, .error = {}};
        },
        [&](const std::stop_token& stop) -> transfer::Catalog {
          finish(stop, lookupStopped, installStopped);
          return {};
        });
    CHECK(manager.enqueue({.version = "0.120.0", .platform = transfer::Platform::Linux, .architecture = transfer::Architecture::X64, .edition = transfer::Edition::SDK}));
    manager.poll();
    CHECK(manager.refresh());
  }

  return completed.load() == 2;
}

bool catalogChecks() {
  const transfer::Package sdk{.version = "0.120.0", .platform = transfer::Platform::Linux, .architecture = transfer::Architecture::X64, .edition = transfer::Edition::SDK};
  std::atomic_int calls{};
  DownloadManager manager({}, {}, [&](const std::stop_token& stop) -> transfer::Catalog {
    const int attempt = ++calls;
    if (attempt == 2) {
      while (!stop.stop_requested()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }

      // Completing after cancellation must not replace a previous list.
      return {.packages = {{.version = "0.99.0", .platform = sdk.platform, .architecture = sdk.architecture, .edition = sdk.edition}}, .error = {}};
    }

    if (attempt == 3) {
      return {.packages = {}, .code = transfer::Error::Network, .error = {}};
    }

    return {.packages = {sdk}, .error = {}};
  });

  CHECK(manager.canRefresh() && !manager.refreshing() && !manager.cancelRefresh());
  manager.poll();
  CHECK(calls.load() == 0 && manager.catalog().packages.empty());
  CHECK(manager.refresh() && manager.busy() && !manager.refresh());
  CHECK(until(manager, [&] {
    return !manager.busy();
  }));
  CHECK(manager.catalog().packages.size() == 1 && manager.catalog().packages.front() == sdk);
  const auto revision = manager.catalogRevision();
  CHECK(manager.refresh() && manager.cancelRefresh() && manager.cancellingRefresh() && !manager.cancelRefresh());
  CHECK(until(manager, [&] {
    return !manager.refreshing();
  }));
  CHECK(manager.catalog().packages.front() == sdk && manager.catalogRevision() > revision);
  CHECK(manager.refresh());
  CHECK(until(manager, [&] {
    return !manager.refreshing();
  }));
  CHECK(manager.catalog().code == transfer::Error::Network && manager.catalog().packages.front() == sdk);
  CHECK(manager.refresh());
  CHECK(until(manager, [&] {
    return !manager.refreshing();
  }));
  CHECK(manager.catalog().code == transfer::Error::None && calls.load() == 4 && manager.entries().empty());
  return true;
}

bool exercise() {
  std::error_code error;
  const auto directory = std::filesystem::temp_directory_path(error) / "mock version root";
  CHECK(!error);
  const transfer::Package runtime{.version = "0.120.0", .platform = transfer::Platform::Linux, .architecture = transfer::Architecture::X64, .edition = transfer::Edition::Runtime};
  auto sdk = runtime;
  sdk.edition = transfer::Edition::SDK;
  DownloadManager unavailable(directory, {});
  CHECK(!unavailable.available() && !unavailable.enqueue(runtime) && !unavailable.busy());
  CHECK(!unavailable.canRefresh() && !unavailable.refresh());

  std::atomic_int calls{};
  DownloadManager manager(directory, [&](const transfer::Package& package, const std::filesystem::path& root, const std::stop_token& stop, const transfer::Report& report) -> transfer::Result {
    if (root != directory) {
      return {.phase = Phase::Failed, .error = "Incorrect folder", .code = transfer::Error::Storage};
    }

    const int attempt = ++calls;
    report({.phase = Phase::Downloading, .received = 84, .total = 420});
    if (attempt == 1) {
      while (!stop.stop_requested()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }

      return {.phase = Phase::Cancelled, .error = {}};
    }

    if (attempt == 2 && package == sdk) {
      return {.phase = Phase::Failed, .error = "Checksum mismatch", .code = transfer::Error::Checksum};
    }

    report({.phase = Phase::Verifying, .received = 420, .total = 420});
    report({.phase = Phase::Extracting, .received = 420, .total = 420});
    return {.phase = Phase::Installed, .error = {}};
  });
  CHECK(manager.available() && manager.entries().empty());
  auto invalid = runtime;
  invalid.version = "../0.120.0";
  CHECK(!manager.enqueue(invalid));
  const auto first = manager.enqueue(runtime);
  const auto second = manager.enqueue(sdk);
  CHECK(first && second && first != second && manager.enqueue(runtime) == first);
  CHECK(manager.entries().size() == 2 && calls.load() == 0 && manager.busy());
  CHECK(manager.cancel(second) && manager.find(second)->canRetry());
  CHECK(manager.retry(second) && !manager.retry(second));
  CHECK(until(manager, [&] {
    return manager.find(first)->progress.received == 84;
  }));
  CHECK(manager.find(first)->progress.total == 420 && manager.find(second)->progress.phase == Phase::Queued);
  CHECK(!manager.remove(first) && manager.cancel(first) && !manager.cancel(first));
  CHECK(until(manager, [&] {
    return !manager.busy();
  }));
  CHECK(calls.load() == 2 && manager.find(first)->progress.phase == Phase::Cancelled);
  CHECK(manager.find(second)->code == transfer::Error::Checksum && !manager.find(second)->error.empty());
  CHECK(manager.retry(second) && manager.find(second)->error.empty() && manager.find(second)->progress.received == 0);
  CHECK(manager.remove(first) && !manager.find(first));
  CHECK(until(manager, [&] {
    return !manager.busy();
  }));
  CHECK(manager.installations() == 1 && calls.load() == 3 && manager.find(second)->progress.phase == Phase::Installed);
  CHECK(!manager.retry(second) && !manager.cancel(second) && manager.enqueue(sdk) == second);
  CHECK(manager.remove(second) && manager.entries().empty() && !manager.remove(second));

  std::atomic_bool stopped{};
  {
    DownloadManager active(directory, [&](const auto&, const auto&, const std::stop_token& stop, const transfer::Report&) -> transfer::Result {
      while (!stop.stop_requested()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }

      stopped = true;
      return {.phase = Phase::Cancelled, .error = {}};
    });
    CHECK(active.enqueue(runtime));
    active.poll();
  }

  return stopped;
}
} // namespace

int main() {
  return exercise() && catalogChecks() && simultaneousShutdown() ? 0 : 1;
}
