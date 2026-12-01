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
#include <concepts>
#include <cstddef>
#include <iterator>
#include <optional>
namespace pepp::bts::detail {

// A reader of a DWARF section's units. On success, unit_at sets next to the offset of the following unit.
template <typename T>
concept UnitReader = requires(const T &owner, size_t offset, size_t &next) {
  { owner.section_size() } -> std::convertible_to<size_t>;
  { owner.unit_at(offset, next) } -> std::same_as<typename T::value_type>;
  { owner.unit_at(offset, next).has_value() } -> std::convertible_to<bool>;
};

// A forward iterator over pieces of a DWARF section. After yielding an error, it advances to the end iterator.
// As long as owner defines section_size and unit_at, this iterator will adapt any unit type.
template <typename Owner> class UnitIterator {
public:
  using iterator_category = std::forward_iterator_tag;
  using difference_type = std::ptrdiff_t;
  using value_type = typename Owner::value_type;
  using pointer = const value_type *;
  using reference = const value_type &;

  // The end iterator.
  UnitIterator() = default;
  // Constraint only applied at construction. Owners always include a forward-reference to this iterator type (i.e.,
  // using const_iterator = detail::UnitIterator<LineProgramUnitReader>). The owner is incomplete at that time, so a
  // class-level constraint would wrongfully fail.
  UnitIterator(const Owner *owner, size_t offset)
    requires UnitReader<Owner>;
  reference operator*() const noexcept;
  pointer operator->() const noexcept;
  UnitIterator &operator++();
  UnitIterator operator++(int);
  bool operator==(const UnitIterator &other) const noexcept;
  // Offset in the section of the current unit.
  size_t offset() const noexcept { return _offset; }

private:
  void load(size_t offset);
  const Owner *_owner = nullptr;
  size_t _offset = 0, _next = 0;
  std::optional<value_type> _unit;
};

template <typename Owner>
UnitIterator<Owner>::UnitIterator(const Owner *owner, size_t offset)
  requires UnitReader<Owner>
    : _owner(owner) {
  load(offset);
}

template <typename Owner> auto UnitIterator<Owner>::operator*() const noexcept -> reference { return *_unit; }

template <typename Owner> auto UnitIterator<Owner>::operator->() const noexcept -> pointer { return &*_unit; }

template <typename Owner> auto UnitIterator<Owner>::operator++() -> UnitIterator & {
  if (_unit->has_value()) load(_next);
  else _unit.reset();
  return *this;
}

template <typename Owner> auto UnitIterator<Owner>::operator++(int) -> UnitIterator {
  auto ret = *this;
  ++*this;
  return ret;
}

template <typename Owner> bool UnitIterator<Owner>::operator==(const UnitIterator &other) const noexcept {
  return _unit.has_value() == other._unit.has_value() && (!_unit || _offset == other._offset);
}

template <typename Owner> void UnitIterator<Owner>::load(size_t offset) {
  _offset = offset;
  if (offset < _owner->section_size()) _unit = _owner->unit_at(offset, _next);
  else _unit.reset();
}

} // namespace pepp::bts::detail
