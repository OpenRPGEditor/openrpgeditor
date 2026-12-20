#pragma once

#include "Database/CommonEvents.hpp"
#include "Database/Enemies.hpp"
#include "Database/Items.hpp"
#include "Database/States.hpp"

inline bool collectionChanges() {
  const auto checkSize = [](auto& records) {
    records.resize(-1);
    records.resize(0);
    if (records.count() != 0 || records.isModified()) {
      return false;
    }

    {
      const EditStamp::Loading loading;
      records.resize(3);
    }

    if (records.count() != 3 || records.isModified()) {
      return false;
    }

    const auto earlier = EditStamp::current();
    records.resize(1);
    records.markSaved(earlier);
    if (!records.isModified() || !records.hasPendingChanges() || records.count() != 1) {
      return false;
    }

    records.resize(4);
    records.restoreOriginal();
    if (records.count() != 3 || records.isModified()) {
      return false;
    }

    records.resize(2);
    records.acceptChanges();
    records.restoreOriginal();
    if (records.count() != 2 || !records.isModified() || records.hasPendingChanges()) {
      return false;
    }

    records.markSaved();
    records.resize(2);
    return !records.isModified();
  };

  Items items;
  States states;
  Enemies enemies;
  CommonEvents events;
  if (!checkSize(items) || !checkSize(states) || !checkSize(enemies) || !checkSize(events)) {
    return false;
  }

  if (!events.event(1) || !events.event(2) || events.event(0) || events.event(1)->commands().size() != 1 || events.event(1)->commands().front()->code() != EventCode::Event_Dummy) {
    return false;
  }

  events.event(1)->setName("first");
  events.event(2)->setName("second");
  events.event(1)->setSwitchId(4);
  events.markSaved();
  events.swapReference(0, 1);
  events.swapReference(-1, 2);
  events.swapReference(2, 3);
  events.swapReference(1, 1);
  if (events.isModified()) {
    return false;
  }

  events.event(1)->setSwitchId(6);
  events.swapReference(1, 2);
  if (!events.isModified() || events.event(2)->name() != "first" || events.event(1)->name() != "second") {
    return false;
  }

  events.resize(1);
  events.restoreOriginal();
  if (events.isModified() || events.event(1)->name() != "first" || events.event(1)->switchId() != 4 || events.event(2)->name() != "second") {
    return false;
  }

  events.events()[2].reset();
  events.swapReference(1, 2);
  if (!events.isModified() || events.event(1) || !events.event(2) || events.event(2)->name() != "first") {
    return false;
  }

  events.restoreOriginal();
  if (events.isModified() || !events.event(1) || events.event(2)) {
    return false;
  }

  events.events()[1].reset();
  events.swapReference(1, 2);
  return !events.isModified();
}
