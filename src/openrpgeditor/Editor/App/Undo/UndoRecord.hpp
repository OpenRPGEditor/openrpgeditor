#pragma once

#include <nlohmann/json.hpp>

#include <functional>
#include <string>

/**
 * One record of the database, like an actor or a common event, as the database's undo history sees it: something that
 * can be saved as JSON and put back from it.
 */
struct UndoRecord {
  // Tells records apart, like "actor:3"
  std::string key;
  // Names the record in the undo step, like "Actor 0003"
  std::string name;
  std::function<nlohmann::ordered_json()> save;
  std::function<void(const nlohmann::ordered_json&)> restore;

  /**
   * The record of type @p T that @p lookup finds when it's called. Looking it up each time, rather than keeping a
   * pointer, keeps the record working after its list has been resized.
   */
  template <typename T>
  static UndoRecord make(std::string key, std::string name, std::function<T*()> lookup) {
    return {
        .key = std::move(key),
        .name = std::move(name),
        .save =
            [lookup] {
              nlohmann::ordered_json json;
              if (const T* record = lookup()) {
                json = *record;
              }
              return json;
            },
        .restore =
            [lookup](const nlohmann::ordered_json& json) {
              if (T* record = lookup(); record && !json.is_null()) {
                from_json(json, *record);
                record->setModified();
              }
            },
    };
  }
};
