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

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>
#include "core/ds/opaque_handle.hpp"

namespace pepp::bts {
// A bump allocator that frees every object at once, destroying non-trivial objects in reverse creation order.
class ObjectArena {
public:
  using Generation = pepp::OpaqueHandle<struct ObjectArenaGenerationTag, std::uint64_t>;
  static constexpr std::size_t DEFAULT_CHUNK_SIZE = 8192;

  explicit ObjectArena(std::size_t chunk_size = DEFAULT_CHUNK_SIZE);
  ~ObjectArena();
  ObjectArena(const ObjectArena &) = delete;
  ObjectArena &operator=(const ObjectArena &) = delete;
  ObjectArena(ObjectArena &&) = delete;
  ObjectArena &operator=(ObjectArena &&) = delete;

  // Returns uninitialized memory valid until reset(). A request larger than chunk_size create a new chunk.
  void *allocate(std::size_t size, std::size_t align = alignof(std::max_align_t));
  // Destroy all objects and release extra chunks, keeping the first for reuse.
  void reset() noexcept;
  Generation generation() const noexcept { return _generation; }
  // Return total chunk capacity in bytes, including unused tails.
  std::size_t capacity() const;

  // Construct a T valid until reset(). If the constructor throws, make registers no finalizer.
  template <typename T, typename... Args> T *make(Args &&...args) {
    static_assert(!std::is_array_v<T>, "ObjectArena constructs single objects");
    if constexpr (std::is_trivially_destructible_v<T>) {
      return ::new (allocate(sizeof(T), alignof(T))) T(std::forward<Args>(args)...);
    } else {
      // Reserve the node first so that nothing can throw between construction and registration.
      auto *node = static_cast<Finalizer *>(allocate(sizeof(Finalizer), alignof(Finalizer)));
      T *obj = ::new (allocate(sizeof(T), alignof(T))) T(std::forward<Args>(args)...);
      node->object = obj;
      node->destroy = [](void *o) noexcept { static_cast<T *>(o)->~T(); };
      node->next = _finalizers;
      _finalizers = node;
      return obj;
    }
  }

  // Copy trivially copyable items into the arena. The copy is valid until reset().
  template <typename T> std::span<T> copy_array(std::span<const T> items) {
    static_assert(std::is_trivially_destructible_v<T> && std::is_trivially_copyable_v<T>,
                  "ObjectArena copies arrays without running constructors or destructors");
    if (items.empty()) return {};
    auto *copy = static_cast<T *>(allocate(items.size_bytes(), alignof(T)));
    std::uninitialized_copy(items.begin(), items.end(), copy);
    return {copy, items.size()};
  }

private:
  struct Chunk {
    std::unique_ptr<std::byte[]> data;
    std::size_t size;
  };
  // Linked list in reverse creation-order.
  struct Finalizer {
    void *object;
    // Must be noexcept because it is called in dtor of Arena.
    void (*destroy)(void *) noexcept;
    Finalizer *next;
  };

  // Returns nullptr if the current chunk cannot fit the request.
  void *bump(std::size_t size, std::size_t align);
  void add_chunk(std::size_t size);

  std::size_t _chunk_size;
  std::vector<Chunk> _chunks;
  std::byte *_cursor = nullptr, *_end = nullptr;
  Finalizer *_finalizers = nullptr;
  Generation _generation{1};
};
} // namespace pepp::bts
