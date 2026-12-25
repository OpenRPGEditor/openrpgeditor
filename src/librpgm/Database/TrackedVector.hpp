#pragma once
#include "Database/EditStamp.hpp"

#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

template <typename T>
class TrackedVector {
public:
  using value_type = T;
  using size_type = std::size_t;

  using iterator = typename std::vector<T>::iterator;
  using const_iterator = typename std::vector<T>::const_iterator;
  using reference = typename std::vector<T>::reference;
  using const_reference = typename std::vector<T>::const_reference;

  TrackedVector() = default;

  TrackedVector(std::initializer_list<T> list)
  : m_data(list) {}

  TrackedVector(const_iterator first, const_iterator last)
  : m_data(first, last) {}

  bool is_dirty() const {
    return m_modified;
  }

  /**
   * Records a change made to an element in place, which the vector can't see by itself.
   */
  void touch() {
    mark_dirty();
  }

  /**
   * Clears the changed state, unless the vector changed after @p savedAt.
   */
  void clear_dirty(const std::uint64_t savedAt = EditStamp::current()) {
    if (m_lastChange <= savedAt) {
      m_modified = false;
    }
  }

  template <typename... Args>
  reference emplace_back(Args&&... args) {
    mark_dirty();
    return m_data.emplace_back(std::forward<Args>(args)...);
  }

  // Reading through non-const access isn't a change. Code that changes an element in place, through a reference or an
  // iterator, calls touch() so the change is tracked.
  reference front() {
    return m_data.front();
  }

  const_reference front() const {
    return m_data.front();
  }

  reference back() {
    return m_data.back();
  }

  const_reference back() const {
    return m_data.back();
  }

  reference at(size_type index) {
    return m_data.at(index);
  }

  const_reference at(size_type index) const {
    return m_data.at(index);
  }

  iterator begin() {
    return m_data.begin();
  }

  iterator end() {
    return m_data.end();
  }

  // Const iterators guarantee no modifications
  const_iterator begin() const {
    return m_data.begin();
  }

  const_iterator end() const {
    return m_data.end();
  }

  const_iterator cbegin() const {
    return m_data.cbegin();
  }

  const_iterator cend() const {
    return m_data.cend();
  }

  void push_back(const T& value) {
    mark_dirty();
    m_data.push_back(value);
  }

  void push_back(T&& value) {
    mark_dirty();
    m_data.push_back(std::move(value));
  }

  iterator insert(iterator position, const T& value) {
    mark_dirty();
    return m_data.insert(position, value);
  }

  template <typename InputIterator>
  iterator insert(const_iterator position, InputIterator first, InputIterator last) {
    mark_dirty();
    return m_data.insert(position, first, last);
  }

  iterator erase(iterator position) {
    mark_dirty();
    return m_data.erase(position);
  }

  iterator erase(const_iterator first, const_iterator last) {
    mark_dirty();
    return m_data.erase(first, last);
  }

  T& operator[](size_type index) {
    return m_data[index];
  }

  const T& operator[](size_type index) const {
    return m_data[index];
  }

  size_type size() const {
    return m_data.size();
  }

  bool empty() const {
    return m_data.empty();
  }

  void clear() {
    if (empty()) {
      return;
    }

    mark_dirty();
    m_data.clear();
  }

  void reserve(size_type capacity) {
    m_data.reserve(capacity);
  }

  void resize(size_type capacity) {
    mark_dirty();
    m_data.resize(capacity);
  }

  void resize(size_type capacity, const value_type& value) {
    mark_dirty();
    m_data.resize(capacity, value);
  }

  bool operator==(const TrackedVector& rhs) const {
    return m_data == rhs.m_data;
  }

  bool operator!=(const TrackedVector& rhs) const {
    return m_data != rhs.m_data;
  }

private:
  std::vector<T> m_data;
  bool m_modified = false;
  std::uint64_t m_lastChange = 0;

  void mark_dirty() {
    if (EditStamp::loading()) {
      return;
    }

    m_modified = true;
    m_lastChange = EditStamp::next();
  }
};