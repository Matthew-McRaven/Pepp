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

#include <algorithm>
#include <bit>
#include <functional>
#include <iterator>
#include <ranges>
#include <span>
#include <stdexcept>
#include <vector>
#include "core/integers.h"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::bts {

// A bit set sized at construction.
class DynamicBitset {
public:
  class SetBitsIterator;

  explicit DynamicBitset(std::size_t size);

  std::size_t size() const noexcept;
  // test(), set() and reset() of one position throw std::out_of_range past the last bit.
  bool test(std::size_t pos) const;
  DynamicBitset &set(std::size_t pos);
  DynamicBitset &reset(std::size_t pos);
  std::size_t count() const noexcept;

  // &=, |= and the bit-set overload of reset() throw std::logic_error if the sizes differ.
  DynamicBitset &operator&=(const DynamicBitset &rhs);
  DynamicBitset &operator|=(const DynamicBitset &rhs);
  DynamicBitset &reset(const DynamicBitset &rhs);
  bool operator==(const DynamicBitset &) const = default;

  // Returns a std::ranges::subrange of SetBitsIterator. Assigning to or destroying the bit set invalidates it.
  auto set_bits() const noexcept;

private:
  static constexpr std::size_t word_bits = 64;
  static constexpr u64 bit(std::size_t pos) noexcept;
  std::size_t word_index(std::size_t pos) const;
  template <class BinaryOp> DynamicBitset &combine(const DynamicBitset &rhs, BinaryOp op);

  std::size_t _size;
  std::vector<u64> _words;
};

// An iterator over the positions of the set bits in increasing order. It does not see changes to a word it has already
// loaded.
class DynamicBitset::SetBitsIterator {
public:
  using iterator_concept = std::forward_iterator_tag;
  using value_type = std::size_t;
  using difference_type = std::ptrdiff_t;

  SetBitsIterator() = default;
  explicit SetBitsIterator(std::span<const u64> words) noexcept;
  std::size_t operator*() const noexcept;
  SetBitsIterator &operator++() noexcept;
  SetBitsIterator operator++(int) noexcept;
  bool operator==(std::default_sentinel_t) const noexcept;
  bool operator==(const SetBitsIterator &other) const noexcept;

private:
  void skip_zero_words() noexcept;

  std::span<const u64> _words;
  // The index of the next word to load.
  std::size_t _next = 0;
  // The unvisited bits of the current word.
  u64 _word = 0;
};

inline DynamicBitset::SetBitsIterator::SetBitsIterator(std::span<const u64> words) noexcept : _words(words) {
  skip_zero_words();
}

inline std::size_t DynamicBitset::SetBitsIterator::operator*() const noexcept {
  return (_next - 1) * word_bits + static_cast<std::size_t>(std::countr_zero(_word));
}

inline DynamicBitset::SetBitsIterator &DynamicBitset::SetBitsIterator::operator++() noexcept {
  _word &= _word - 1;
  skip_zero_words();
  return *this;
}

inline DynamicBitset::SetBitsIterator DynamicBitset::SetBitsIterator::operator++(int) noexcept {
  SetBitsIterator ret = *this;
  ++*this;
  return ret;
}

inline bool DynamicBitset::SetBitsIterator::operator==(std::default_sentinel_t) const noexcept { return _word == 0; }

inline bool DynamicBitset::SetBitsIterator::operator==(const SetBitsIterator &other) const noexcept {
  return _next == other._next && _word == other._word;
}

inline void DynamicBitset::SetBitsIterator::skip_zero_words() noexcept {
  while (_word == 0 && _next < _words.size()) _word = _words[_next++];
}

inline DynamicBitset::DynamicBitset(std::size_t size) : _size(size), _words(bits::ceil_div(size, word_bits)) {}

inline std::size_t DynamicBitset::size() const noexcept { return _size; }

inline bool DynamicBitset::test(std::size_t pos) const { return _words.at(word_index(pos)) & bit(pos); }

inline DynamicBitset &DynamicBitset::set(std::size_t pos) {
  _words.at(word_index(pos)) |= bit(pos);
  return *this;
}

inline DynamicBitset &DynamicBitset::reset(std::size_t pos) {
  _words.at(word_index(pos)) &= ~bit(pos);
  return *this;
}

inline std::size_t DynamicBitset::count() const noexcept {
  std::size_t ret = 0;
  for (const u64 word : _words) ret += static_cast<std::size_t>(std::popcount(word));
  return ret;
}

inline DynamicBitset &DynamicBitset::operator&=(const DynamicBitset &rhs) { return combine(rhs, std::bit_and<>{}); }

inline DynamicBitset &DynamicBitset::operator|=(const DynamicBitset &rhs) { return combine(rhs, std::bit_or<>{}); }

inline DynamicBitset &DynamicBitset::reset(const DynamicBitset &rhs) {
  return combine(rhs, [](u64 left, u64 right) { return left & ~right; });
}

inline auto DynamicBitset::set_bits() const noexcept {
  return std::ranges::subrange<SetBitsIterator, std::default_sentinel_t>{SetBitsIterator(_words),
                                                                         std::default_sentinel};
}

constexpr u64 DynamicBitset::bit(std::size_t pos) noexcept { return u64{1} << (pos % word_bits); }

inline std::size_t DynamicBitset::word_index(std::size_t pos) const {
  if (pos >= _size) throw std::out_of_range("DynamicBitset: position past the last bit");
  return pos / word_bits;
}

template <class BinaryOp> DynamicBitset &DynamicBitset::combine(const DynamicBitset &rhs, BinaryOp op) {
  if (_size != rhs._size) throw std::logic_error("DynamicBitset: the operands differ in size");
  std::ranges::transform(_words, rhs._words, _words.begin(), op);
  return *this;
}

} // namespace pepp::bts
