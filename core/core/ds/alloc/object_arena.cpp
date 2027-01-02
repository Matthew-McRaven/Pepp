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

#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/alloc/asan.hpp"

pepp::bts::ObjectArena::ObjectArena(std::size_t chunk_size) : _chunk_size(chunk_size) {}

pepp::bts::ObjectArena::~ObjectArena() {
  reset();
#ifdef PEPP_ASAN
  // Memory returned to the system must not stay poisoned, or a later malloc would trip over it.
  for (const auto &c : _chunks) PEPP_ASAN_UNPOISON(c.data.get(), c.size);
#endif
}

void *pepp::bts::ObjectArena::allocate(std::size_t size, std::size_t align) {
  if (void *p = bump(size, align)) return p;
  // Pad so the aligned block fits wherever the chunk lands.
  const std::size_t needed = size + align;
  add_chunk(needed > _chunk_size ? needed : _chunk_size);
  return bump(size, align);
}

void pepp::bts::ObjectArena::reset() noexcept {
  for (const Finalizer *f = _finalizers; f; f = f->next) f->destroy(f->object);
  _finalizers = nullptr;
  if (!_chunks.empty()) {
    // Unpoison before erasing, since the allocator reuses this memory.
#ifdef PEPP_ASAN
    for (std::size_t i = 1; i < _chunks.size(); i++) PEPP_ASAN_UNPOISON(_chunks[i].data.get(), _chunks[i].size);
#endif
    _chunks.erase(_chunks.begin() + 1, _chunks.end());
    _cursor = _chunks.front().data.get();
    _end = _cursor + _chunks.front().size;
#ifdef PEPP_ASAN
    PEPP_ASAN_POISON(_cursor, _chunks.front().size);
#endif
  }
  ++_generation.value;
}

std::size_t pepp::bts::ObjectArena::capacity() const {
  std::size_t total = 0;
  for (const auto &c : _chunks) total += c.size;
  return total;
}

void *pepp::bts::ObjectArena::bump(std::size_t size, std::size_t align) {
  // Compute padding from the address, but derive the result from _cursor to keep its provenance.
  const auto address = reinterpret_cast<std::uintptr_t>(_cursor);
  const auto aligned = (address + align - 1) & ~(static_cast<std::uintptr_t>(align) - 1);
  const auto padding = aligned - address;
  if (_cursor == nullptr || padding + size > static_cast<std::size_t>(_end - _cursor)) return nullptr;
  std::byte *result = _cursor + padding;
  _cursor = result + size;
#ifdef PEPP_ASAN
  PEPP_ASAN_UNPOISON(result, size);
#endif
  return result;
}

void pepp::bts::ObjectArena::add_chunk(std::size_t size) {
  // Value-initializing the chunk would only be overwritten by the caller.
  _chunks.push_back({std::make_unique_for_overwrite<std::byte[]>(size), size});
  _cursor = _chunks.back().data.get();
  _end = _cursor + size;
#ifdef PEPP_ASAN
  PEPP_ASAN_POISON(_cursor, size);
#endif
}
