/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once
#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>
namespace pepp::bts {

// An owner of fixed-size entries stored as an array (e.g., ELF symbols, relocations). entry_at must accept every
// index below entry_count().
template <typename Owner>
concept FixedEntries = requires(const Owner &owner, size_t index) {
  { owner.entry_count() } -> std::convertible_to<size_t>;
  { owner.entry_at(index) } -> std::same_as<typename Owner::value_type>;
};

// A random-access iterator over an owner's entries. Owner must model FixedEntries.
template <typename Owner> class FixedEntryIterator {
public:
  using iterator_concept = std::random_access_iterator_tag;
  // operator* returns a value rather than a reference, which break legacy iterators.
  // std::prev and std::advance(it, -1) will return it unchanged. Use std::ranges::prev or iterator arithmetic instead.
  using iterator_category = std::input_iterator_tag;
  using difference_type = std::ptrdiff_t;
  using value_type = typename Owner::value_type;
  using pointer = void;
  using reference = value_type;

  FixedEntryIterator() = default;
  // Constrained here rather than on the class, because FixedEntryRange<Owner> declares const_iterator before Owner is
  // complete.
  FixedEntryIterator(const Owner *owner, size_t index) noexcept
    requires FixedEntries<Owner>
      : _owner(owner), _index(index) {}
  reference operator*() const { return _owner->entry_at(_index); }
  reference operator[](difference_type n) const { return *(*this + n); }
  FixedEntryIterator &operator++() noexcept { return *this += 1; }
  FixedEntryIterator operator++(int) noexcept { return std::exchange(*this, *this + 1); }
  FixedEntryIterator &operator--() noexcept { return *this -= 1; }
  FixedEntryIterator operator--(int) noexcept { return std::exchange(*this, *this - 1); }
  // Unsigned wraparound makes a negative n move backward.
  FixedEntryIterator &operator+=(difference_type n) noexcept {
    _index += n;
    return *this;
  }
  FixedEntryIterator &operator-=(difference_type n) noexcept {
    _index -= n;
    return *this;
  }
  friend FixedEntryIterator operator+(FixedEntryIterator it, difference_type n) noexcept { return it += n; }
  friend FixedEntryIterator operator+(difference_type n, FixedEntryIterator it) noexcept { return it += n; }
  friend FixedEntryIterator operator-(FixedEntryIterator it, difference_type n) noexcept { return it -= n; }
  friend difference_type operator-(const FixedEntryIterator &lhs, const FixedEntryIterator &rhs) noexcept {
    return static_cast<difference_type>(lhs._index - rhs._index);
  }
  // Compares indices only, so both iterators must come from the same owner.
  bool operator==(const FixedEntryIterator &other) const noexcept { return _index == other._index; }
  std::strong_ordering operator<=>(const FixedEntryIterator &other) const noexcept { return _index <=> other._index; }
  size_t index() const noexcept { return _index; }

private:
  const Owner *_owner = nullptr;
  size_t _index = 0;
};

// When used as a CRTP mixin, makes derived iterable. Derived must satisfy FixedEntries.
template <typename Derived> class FixedEntryRange {
public:
  using const_iterator = FixedEntryIterator<Derived>;
  const_iterator begin() const noexcept { return const_iterator(self(), 0); }
  const_iterator end() const { return const_iterator(self(), self()->entry_count()); }
  const_iterator cbegin() const noexcept { return begin(); }
  const_iterator cend() const { return end(); }

private:
  const Derived *self() const noexcept { return static_cast<const Derived *>(this); }
};

// An owner of variable-size entries laid end to end (e.g., DWARF units, ELF notes). entry_at returns nullopt if no
// entry starts at offset. Otherwise, it returns the entry and sets next to the offset of the following entry.
template <typename Owner>
concept VarEntries = requires(const Owner &owner, size_t offset, size_t &next) {
  { owner.entry_at(offset, next) } -> std::same_as<std::optional<typename Owner::value_type>>;
};

// A forward iterator over an owner's entries, starting at offset 0. Iteration ends when entry_at returns nullopt or
// next does not pass offset. If value_type has has_value() (e.g., std::expected), the iterator yields an entry without
// a value as an error, then advances to end().
template <typename Owner> class VarEntryIterator {
public:
  using iterator_category = std::forward_iterator_tag;
  using difference_type = std::ptrdiff_t;
  using value_type = typename Owner::value_type;
  using pointer = const value_type *;
  using reference = const value_type &;

  // The end iterator.
  VarEntryIterator() = default;
  // Constrained here rather than on the class, because VarEntryRange<Owner> declares const_iterator before Owner is
  // complete.
  VarEntryIterator(const Owner *owner, size_t offset)
    requires VarEntries<Owner>
      : _owner(owner) {
    seek(offset);
  }
  reference operator*() const noexcept { return *_entry; }
  pointer operator->() const noexcept { return &*_entry; }
  VarEntryIterator &operator++();
  VarEntryIterator operator++(int);
  // Every iterator past the last entry equals end().
  bool operator==(const VarEntryIterator &other) const noexcept {
    return _entry.has_value() == other._entry.has_value() && (!_entry || _offset == other._offset);
  }
  // Offset in the section of the current entry.
  size_t offset() const noexcept { return _offset; }

private:
  void seek(size_t offset) {
    _offset = offset;
    _entry = _owner->entry_at(offset, _next);
  }
  const Owner *_owner = nullptr;
  size_t _offset = 0, _next = 0;
  std::optional<value_type> _entry;
};

// When used as a CRTP mixin, makes derived iterable. Derived must satisfy VarEntries.
template <typename Derived> class VarEntryRange {
public:
  using const_iterator = VarEntryIterator<Derived>;
  const_iterator begin() const { return const_iterator(self(), 0); }
  const_iterator end() const noexcept { return const_iterator(); }
  const_iterator cbegin() const { return begin(); }
  const_iterator cend() const noexcept { return end(); }

private:
  const Derived *self() const noexcept { return static_cast<const Derived *>(this); }
};

template <typename Owner> auto VarEntryIterator<Owner>::operator++() -> VarEntryIterator & {
  bool failed = false;
  if constexpr (requires(const value_type &entry) { entry.has_value(); }) failed = !_entry->has_value();
  if (failed || _next <= _offset) _entry.reset();
  else seek(_next);
  return *this;
}

template <typename Owner> auto VarEntryIterator<Owner>::operator++(int) -> VarEntryIterator {
  auto ret = *this;
  ++*this;
  return ret;
}

} // namespace pepp::bts
