#pragma once

#include "Database/JsonTransaction.hpp"
#include "Database/RecordNames.hpp"
#include "Database/Serializable/ISerializable.hpp"
#include "Database/Serializable/Task.hpp"
#include "Utils/AtomicFile.hpp"

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

class FileQueue {
public:
  using TaskCallback = std::function<void(std::shared_ptr<ISerializable>)>;
  using Operation = ISerializable::Operation;

  struct Progress {
    int completed{};
    int total{};
    int failed{};
    std::string path;
    Operation operation{Operation::Read};
    bool ready{};
  };

  FileQueue() = default;
  virtual ~FileQueue();

  // Pending tasks keep their original base directory.
  void setBasepath(std::string_view basePath);
  [[nodiscard]] std::string getBasepath() const;

  // Serializers belong exclusively to the queue until their callback or reset.
  // Synchronous requests drain earlier work before running on the caller.
  bool enqueue(const std::shared_ptr<ISerializable>& fileData, const TaskCallback& callback, bool sync = false);

  // Read-only ID lookup for command labels. Never publish a partial database object.
  bool enqueueRecordNames(std::string_view path, std::function<void(rpgm::RecordNames)> callback, std::shared_ptr<const rpgm::JsonTransaction> snapshot = {});

  // Stop scheduling work, wait for active serializers and discard unpublished results.
  void reset();
  [[nodiscard]] bool hasTasks() const;
  [[nodiscard]] bool hasTask(std::string_view path) const;

  // Snapshot all fields together for a consistent progress display.
  [[nodiscard]] Progress snapshot() const;
  [[nodiscard]] float progress() const;
  [[nodiscard]] int currentTaskNumber() const;

  [[nodiscard]] int totalTasks() const {
    return snapshot().total;
  }

  [[nodiscard]] std::string currentTaskName() const {
    return snapshot().path;
  }

  [[nodiscard]] Operation operationType() const {
    return snapshot().operation;
  }

  // The owner thread publishes results in enqueue order. proc() polls once,
  // while wait() sleeps between completions and drains callback-enqueued work.
  void proc();
  void wait();

  static FileQueue& instance() {
    static FileQueue instance;
    return instance;
  }

private:
  enum class Stage {
    Queued,
    Running,
    Ready
  };

  struct Job {
    Task task;
    std::filesystem::path path;
    std::unique_ptr<rpgm::AtomicFile> output;
    Stage stage{Stage::Queued};
    bool success{};
  };

  static void process(Job& job);
  static bool publish(Job& job);
  static void logFailure(const Job& job);
  void worker();
  Job* nextJob();

  // Callbacks may enqueue work or reset the queue. Workers only take m_mutex.
  std::recursive_mutex m_dispatch;
  mutable std::mutex m_mutex;
  std::condition_variable m_changed;
  std::string m_basePath;
  Progress m_progress;
  std::deque<Job> m_jobs;
  bool m_resetting{};
  bool m_stopping{};
  int m_active{};
  std::vector<std::jthread> m_workers;
};
