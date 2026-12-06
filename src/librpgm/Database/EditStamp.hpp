#pragma once

#include <cstdint>

/**
 * A counter that goes up with every edit to the database. Edits are stamped with it so a save can tell the edits it
 * wrote from the ones made while it was being written.
 */
namespace EditStamp {
inline std::uint64_t& counter() {
  static std::uint64_t value = 0;
  return value;
}

/**
 * The stamp of the latest edit. A save taking a snapshot of the data records this, everything stamped up to it is in
 * the snapshot.
 */
inline std::uint64_t current() { return counter(); }

/**
 * Stamps a new edit.
 */
inline std::uint64_t next() { return ++counter(); }
} // namespace EditStamp
