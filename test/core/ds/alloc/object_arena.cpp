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
#include <catch/catch.hpp>
#include <span>
#include <string>
#include <vector>

#if defined(__SANITIZE_ADDRESS__)
#define TEST_ARENA_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define TEST_ARENA_ASAN 1
#endif
#endif
#ifdef TEST_ARENA_ASAN
#include <sanitizer/asan_interface.h>
#endif

namespace {
struct Counted {
  explicit Counted(int &live, std::vector<int> *order = nullptr, int id = 0) : live(live), order(order), id(id) {
    ++live;
  }
  ~Counted() {
    --live;
    if (order) order->push_back(id);
  }
  int &live;
  std::vector<int> *order;
  int id;
};
} // namespace

TEST_CASE("ObjectArena", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  using pepp::bts::ObjectArena;
  SECTION("allocations honor alignment") {
    ObjectArena arena;
    (void)arena.allocate(1, 1);
    auto p = reinterpret_cast<std::uintptr_t>(arena.allocate(8, 16));
    CHECK(p % 16 == 0);
  }
  SECTION("objects keep their values across chunk growth") {
    ObjectArena arena(64);
    std::vector<int *> ints;
    for (int i = 0; i < 1000; i++) ints.push_back(arena.make<int>(i));
    for (int i = 0; i < 1000; i++) CHECK(*ints[i] == i);
  }
  SECTION("a request larger than a chunk still succeeds") {
    ObjectArena arena(64);
    auto *big = static_cast<char *>(arena.allocate(4096));
    big[0] = 'a';
    big[4095] = 'z';
    CHECK(arena.capacity() >= 4096);
  }
  SECTION("reset destroys non-trivial objects in reverse order") {
    int live = 0;
    std::vector<int> order;
    ObjectArena arena;
    for (int i = 0; i < 3; i++) arena.make<Counted>(live, &order, i);
    CHECK(live == 3);
    arena.reset();
    CHECK(live == 0);
    CHECK(order == std::vector<int>{2, 1, 0});
  }
  SECTION("the destructor destroys remaining objects") {
    int live = 0;
    {
      ObjectArena arena;
      arena.make<Counted>(live);
      arena.make<std::string>("a string long enough to defeat the small string optimization");
    }
    CHECK(live == 0);
  }
  SECTION("an arena is reusable after reset") {
    ObjectArena arena(64);
    const auto generation = arena.generation();
    for (int i = 0; i < 100; i++) arena.make<int>(i);
    CHECK(arena.generation() == generation);
    const auto before = arena.capacity();
    arena.reset();
    CHECK(arena.generation() != generation);
    CHECK(arena.capacity() < before);
    CHECK(*arena.make<int>(7) == 7);
  }
  SECTION("release frees the objects allocated after a mark") {
    // The outer finalizer node is allocated first, yet heads the list.
    struct Nesting : Counted {
      Nesting(ObjectArena &arena, int &live, std::vector<int> &order) : Counted(live, &order, 1) {
        (void)arena.allocate(128);
        arena.make<Counted>(live, &order, 2);
      }
    };
    int live = 0;
    std::vector<int> order;
    ObjectArena arena(128);
    const auto empty_mark = arena.mark();
    arena.make<Counted>(live, &order, 0);
    const auto mark = arena.mark();
    const auto generation = arena.generation();
    const auto before = arena.capacity();
    int *p = arena.make<int>(1);
    arena.make<Nesting>(arena, live, order);
    arena.release(mark);
    CHECK(order == std::vector<int>{1, 2});
    CHECK(arena.generation() != generation);
    CHECK(arena.capacity() == before);
    CHECK(arena.make<int>(3) == p);
    arena.release(empty_mark);
    CHECK(live == 0);
    CHECK(arena.capacity() == 0);
  }
  SECTION("copy_array copies items and tolerates an empty array") {
    ObjectArena arena;
    std::vector<int> source{1, 2, 3};
    const auto copy = arena.copy_array(std::span<const int>(source));
    source.assign(3, 0);
    CHECK(std::vector<int>(copy.begin(), copy.end()) == std::vector<int>{1, 2, 3});
    CHECK(arena.copy_array(std::span<const int>{}).empty());
  }
  SECTION("copy_texts copies the texts and the array of views") {
    ObjectArena arena;
    std::vector<std::string> source{"ab", "", "c"};
    const auto copy = arena.copy_texts(source);
    source.assign(3, "x");
    CHECK(std::vector<std::string_view>(copy.begin(), copy.end()) == std::vector<std::string_view>{"ab", "", "c"});
    CHECK(arena.copy_texts({}).empty());
  }
#ifdef TEST_ARENA_ASAN
  SECTION("ASan poisons memory freed by reset and release") {
    ObjectArena arena;
    int *p = arena.make<int>(1);
    CHECK(!__asan_address_is_poisoned(p));
    arena.reset();
    CHECK(__asan_address_is_poisoned(p));
    const auto mark = arena.mark();
    int *q = arena.make<int>(2);
    CHECK(!__asan_address_is_poisoned(q));
    arena.release(mark);
    CHECK(__asan_address_is_poisoned(q));
  }
#endif
}
