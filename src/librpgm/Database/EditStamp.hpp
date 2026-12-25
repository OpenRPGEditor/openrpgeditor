#pragma once

#include <atomic>
#include <cstdint>

/**
 * A counter that goes up with every edit to the database. Edits are stamped with it so a save can tell the edits it
 * wrote from the ones made while it was being written.
 */
namespace EditStamp {
// Loading builds a private snapshot. Setters reached through from_json must
// never notify the editor or mark that snapshot as a user edit.
inline thread_local unsigned loadingDepth{};

struct Loading {
  Loading() {
    ++loadingDepth;
  }

  ~Loading() {
    --loadingDepth;
  }

  Loading(const Loading&) = delete;
  Loading& operator=(const Loading&) = delete;
};

inline bool loading() {
  return loadingDepth != 0;
}

inline std::atomic_uint64_t& counter() {
  static std::atomic_uint64_t value{};
  return value;
}

/**
 * The stamp of the latest edit. A save taking a snapshot of the data records this, everything stamped up to it is in
 * the snapshot.
 */
inline std::uint64_t current() {
  return counter().load(std::memory_order_relaxed);
}

/**
 * Stamps a new edit.
 */
inline std::uint64_t next() {
  return counter().fetch_add(1, std::memory_order_relaxed) + 1;
}
} // namespace EditStamp
