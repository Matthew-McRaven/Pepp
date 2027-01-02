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
#include "core/ds/alloc/asan.hpp"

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
  SECTION("allocations are aligned and keep their values across chunk growth") {
    ObjectArena arena(64);
    (void)arena.allocate(1, 1);
    CHECK(reinterpret_cast<std::uintptr_t>(arena.allocate(8, 16)) % 16 == 0);
    std::vector<int *> ints;
    for (int i = 0; i < 100; i++) ints.push_back(arena.make<int>(i));
    auto *big = static_cast<char *>(arena.allocate(4096));
    big[0] = 'a';
    big[4095] = 'z';
    CHECK(arena.capacity() >= 4096);
    for (int i = 0; i < 100; i++) CHECK(*ints[i] == i);
  }
  SECTION("reset destroys objects in reverse order, and the destructor destroys the rest") {
    int live = 0;
    std::vector<int> order;
    {
      ObjectArena arena(64);
      const auto generation = arena.generation();
      for (int i = 0; i < 3; i++) arena.make<Counted>(live, &order, i);
      CHECK(live == 3);
      CHECK(arena.generation() == generation);
      const auto capacity = arena.capacity();
      arena.reset();
      CHECK(order == std::vector<int>{2, 1, 0});
      CHECK(arena.generation() != generation);
      CHECK(arena.capacity() < capacity);
      CHECK(*arena.make<int>(7) == 7);
      arena.make<Counted>(live);
      arena.make<std::string>("a string long enough to defeat the small string optimization");
      CHECK(live == 1);
    }
    CHECK(live == 0);
  }
  SECTION("copy_array and copy_texts return independent copies") {
    ObjectArena arena;
    std::vector<int> ints{1, 2, 3};
    const auto copied_ints = arena.copy_array(std::span<const int>(ints));
    ints.assign(3, 0);
    CHECK(std::vector<int>(copied_ints.begin(), copied_ints.end()) == std::vector<int>{1, 2, 3});
    CHECK(arena.copy_array(std::span<const int>{}).empty());

    std::vector<std::string> texts{"ab", "", "c"};
    const auto copied_texts = arena.copy_texts(texts);
    texts.assign(3, "x");
    CHECK(std::vector<std::string_view>(copied_texts.begin(), copied_texts.end()) ==
          std::vector<std::string_view>{"ab", "", "c"});
    CHECK(arena.copy_texts({}).empty());
  }
#ifdef PEPP_ASAN
  SECTION("ASan poisons memory freed by reset") {
    ObjectArena arena;
    int *p = arena.make<int>(1);
    CHECK(!__asan_address_is_poisoned(p));
    arena.reset();
    CHECK(__asan_address_is_poisoned(p));
  }
#endif
}
