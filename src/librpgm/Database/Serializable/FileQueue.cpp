#include "Database/Serializable/FileQueue.hpp"
#include "Database/EditStamp.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/RecordNames.hpp"
#include "Utils/Log.hpp"
#include <fstream>
#include <functional>
#include <ios>
#include <memory>
#include <utility>

namespace fs = std::filesystem;

namespace {
class RecordNameReader final : public ISerializable {
public:
  explicit RecordNameReader(std::string_view path)
  : ISerializable(path, Operation::Read) {}

  void deserialize(std::ifstream& stream) override {
    if (const auto& snapshot = input()) {
      if (!rpgm::indexRecordNames(&snapshot->value(), names)) {
        stream.setstate(std::ios::failbit);
      }

      return;
    }

    const auto rows = rpgm::readRecordNames(stream);
    if (!rpgm::indexRecordNames(&rows, names)) {
      stream.setstate(std::ios::failbit);
    }
  }

  void serialize(std::ofstream& output) const override {
    output.setstate(std::ios::failbit);
  }

  rpgm::RecordNames names;
};
} // namespace

bool FileQueue::enqueueRecordNames(std::string_view path, std::function<void(rpgm::RecordNames)> callback, std::shared_ptr<const rpgm::JsonTransaction> snapshot) {
  if (!callback) {
    return false;
  }

  auto reader = std::make_shared<RecordNameReader>(path);
  reader->setInput(std::move(snapshot));
  return enqueue(reader, [reader, callback = std::move(callback)](const auto&) {
    callback(std::move(reader->names));
  });
}

FileQueue::~FileQueue() {
  {
    std::lock_guard lock(m_mutex);
    m_stopping = true;
  }

  m_changed.notify_all();
  m_workers.clear();
}

void FileQueue::setBasepath(std::string_view basePath) {
  std::lock_guard lock(m_mutex);
  m_basePath = basePath;
}

std::string FileQueue::getBasepath() const {
  std::lock_guard lock(m_mutex);
  return m_basePath;
}

bool FileQueue::enqueue(const std::shared_ptr<ISerializable>& fileData, const TaskCallback& callback, bool sync) {
  if (!fileData || fileData->filepath().empty()) {
    return false;
  }

  if (sync) {
    std::lock_guard dispatch(m_dispatch);
    wait();
    const auto base = getBasepath();
    if (base.empty()) {
      return false;
    }

    Job job{Task(fileData, callback), fs::path(base) / fileData->filepath()};
    process(job);
    if (!publish(job)) {
      logFailure(job);
      return false;
    }

    if (callback) {
      callback(fileData);
    }

    return true;
  }

  {
    std::lock_guard lock(m_mutex);
    if (m_basePath.empty() || m_resetting || m_stopping) {
      return false;
    }

    const auto path = fs::path(m_basePath) / fileData->filepath();
    if (std::ranges::any_of(m_jobs, [&](const Job& job) {
          return job.task.operation() == fileData->operation() && job.path == path;
        })) {
      return false;
    }

    if (m_workers.empty()) {
      const auto count = std::clamp(std::thread::hardware_concurrency(), 2u, 4u);
      for (unsigned i = 0; i < count; ++i) {
        m_workers.emplace_back([this] {
          worker();
        });
      }
    }

    m_jobs.push_back({Task(fileData, callback), path});
    ++m_progress.total;
  }

  m_changed.notify_all();
  return true;
}

bool FileQueue::hasTasks() const {
  std::lock_guard lock(m_mutex);
  return !m_jobs.empty();
}

bool FileQueue::hasTask(std::string_view path) const {
  std::lock_guard lock(m_mutex);
  return std::ranges::any_of(m_jobs, [&](const Job& job) {
    return job.task.filepath() == path;
  });
}

FileQueue::Progress FileQueue::snapshot() const {
  std::lock_guard lock(m_mutex);
  auto status = m_progress;
  if (!m_jobs.empty()) {
    status.path = m_jobs.front().task.filepath();
    status.operation = m_jobs.front().task.operation();
    status.ready = m_jobs.front().stage == Stage::Ready;
  }

  return status;
}

float FileQueue::progress() const {
  std::lock_guard lock(m_mutex);
  return m_progress.total ? 100.f * m_progress.completed / m_progress.total : 0.f;
}

int FileQueue::currentTaskNumber() const {
  std::lock_guard lock(m_mutex);
  return std::min(m_progress.total, m_progress.completed + 1);
}

void FileQueue::reset() {
  std::lock_guard dispatch(m_dispatch);
  std::deque<Job> cancelled;
  {
    std::unique_lock lock(m_mutex);
    m_resetting = true;
    m_changed.wait(lock, [this] {
      return !m_active;
    });

    cancelled.swap(m_jobs);
    m_progress = {};
    m_resetting = false;
  }

  m_changed.notify_all();
}

FileQueue::Job* FileQueue::nextJob() {
  if (m_resetting || m_stopping) {
    return nullptr;
  }

  // Reads can overlap. A write is a barrier until the owner publishes it.
  for (auto& job : m_jobs) {
    if (job.task.operation() == Operation::Write) {
      return &job == &m_jobs.front() && job.stage == Stage::Queued ? &job : nullptr;
    }

    if (job.stage == Stage::Queued) {
      return &job;
    }
  }

  return nullptr;
}

void FileQueue::worker() {
  std::unique_lock lock(m_mutex);
  for (;;) {
    m_changed.wait(lock, [this] {
      return m_stopping || nextJob();
    });

    if (m_stopping) {
      return;
    }

    auto& job = *nextJob();
    job.stage = Stage::Running;
    ++m_active;
    // deque preserves references on insertion and removal at either end.
    lock.unlock();
    process(job);
    lock.lock();
    --m_active;
    job.stage = Stage::Ready;
    m_changed.notify_all();
  }
}

void FileQueue::proc() {
  std::lock_guard dispatch(m_dispatch);
  Job* ready;
  {
    std::lock_guard lock(m_mutex);
    if (m_jobs.empty() || m_jobs.front().stage != Stage::Ready) {
      return;
    }

    ready = &m_jobs.front();
  }

  // Keep the write barrier in the queue until the replacement is durable.
  const bool success = publish(*ready);
  Job job;
  {
    std::lock_guard lock(m_mutex);
    job = std::move(m_jobs.front());
    m_jobs.pop_front();
    ++m_progress.completed;
    if (!success) {
      ++m_progress.failed;
    }
  }

  m_changed.notify_all();
  if (!success) {
    logFailure(job);
    return;
  }

  if (auto callback = job.task.callback()) {
    callback(job.task.fileData());
  }
}

void FileQueue::wait() {
  for (;;) {
    std::unique_lock lock(m_mutex);
    m_changed.wait(lock, [this] {
      return m_jobs.empty() || m_jobs.front().stage == Stage::Ready;
    });

    if (m_jobs.empty()) {
      return;
    }

    lock.unlock();
    proc();
  }
}

void FileQueue::process(Job& job) {
  if (job.task.operation() == Operation::Read) {
    std::ifstream input;
    if (!job.task.fileData()->input()) {
      input.open(job.path, std::ios::binary);
    }

    if (input) {
      const EditStamp::Loading loading;
      job.task.fileData()->deserialize(input);
      job.success = !input.fail();
    }

    return;
  }

  job.output = std::make_unique<rpgm::AtomicFile>(job.path);
  job.success = job.output->stage([&job](std::ofstream& output) {
    job.task.fileData()->serialize(output);
  });
}

bool FileQueue::publish(Job& job) {
  return job.success && (!job.output || job.output->commit());
}

void FileQueue::logFailure(const Job& job) {
  RPGM_WARN("Unable to {} {}", job.task.operation() == Operation::Read ? "read" : "write", job.task.filepath());
}
