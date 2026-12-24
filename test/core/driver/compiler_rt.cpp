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

#include "core/driver/compiler_rt.hpp"
#include <catch/catch.hpp>
#include <fmt/format.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "../compile/backend/pep10/run_main.hpp"
#include "../formats/tar/make_storage.hpp"
#include "core/formats/tar/packed_tar.hpp"
#include "core/resources/crt/crt.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"

namespace {
using namespace pepp;

std::unique_ptr<TarFilesystemProvider>
tar_files(const std::vector<std::pair<std::string, std::string>> &files) {
  bts::PackedGrowableTar writer;
  for (const auto &[path, text] : files) REQUIRE(writer.add_file(path, make_storage(text)));
  auto tar = bts::to_input_tar(writer);
  REQUIRE(tar);
  return TarFilesystemProvider::from_tar(std::move(*tar));
}
} // namespace

TEST_CASE("Pep/10 compiler-rt", "[scope:core][scope:core.driver][kind:int][arch:pep10]") {
  SECTION("Embedded sources") {
    const std::string divide = R"(
main:    SUBSP   2,i
         LDWA    10,i
         STWA    0,s
         LDWA    -1234,i
         CALL    __divhi3
         ADDSP   2,i
         RET
)";
    CHECK(run_main(divide, tc::pep10_compiler_rt()).a == static_cast<u16>(-123));
  }

  SECTION("Assembly replaces C") {
    const auto files = tar_files({{"compiler-rt/value.c", "int value(void) { return 1; }\n"},
                                  {"compiler-rt/pep10/value.pep", ".EXPORT value\nvalue: LDWA 2,i\nRET\n"}});
    const auto archive = tc::build_pep10_compiler_rt(*files);
    REQUIRE(archive);
    CHECK(run_main("main: CALL value\nRET\n", *archive).a == 2);
  }

  SECTION("Errors") {
    const auto files = tar_files({{"compiler-rt/value.c", "\nint value(void) { return x; }\n"}});
    const auto undeclared = tc::build_pep10_compiler_rt(*files);
    REQUIRE(!undeclared);
    CHECK(undeclared.error().starts_with("compiler-rt/value.c:2: "));
    CHECK(!tc::build_pep10_compiler_rt(TarFilesystemProvider(nullptr)));
  }
}

TEST_CASE("Pep/10 assembly routines", "[scope:core][scope:core.driver][kind:int][arch:pep10]") {
  // Vary the signs and sizes of the operands to select different paths of the assembly.
  const std::string check = R"(
unsigned c_udivhi3(unsigned, unsigned), c_umodhi3(unsigned, unsigned);
int c_divhi3(int, int), c_modhi3(int, int), c_mulhi3(int, int);
long c_mulsi3(long, long);
unsigned long c_udivsi3(unsigned long, unsigned long), c_umodsi3(unsigned long, unsigned long);
long c_divsi3(long, long), c_modsi3(long, long);
long c_ashlsi3(long, int), c_ashrsi3(long, int);
long long c_muldi3(long long, long long);
const unsigned values[] = {0,      1,      2,      7,      10,     255,    256,    1000,
                           0x3FFF, 0x4000, 0x4001, 0x7FFF, 0x8000, 0x8001, 0xC003, 0xFFFF};
const unsigned long long_values[] = {0,       7,         1000,       0x4000,     0x4001,     0xC003,
                                     0x10003, 0x2345678, 0x7ABC1234, 0x80000000, 0xFFFF0000, 0xFFFFFFF9};
const long shift_values[] = {0x12345678, 0x89ABCDEF, 0x80000000, 0x00FF80FF, -1};
const unsigned long long long_long_values[] = {
    0, 3, 0xFFFF, 0x10000, 0xFFFFFFFF, 0x500000007, 0x123456789ABCDEF0, 0x8000000000000000, 0xFEDCBA9876543211,
    0xFFFF0000FFFF0001, 0xFFFFFFFFFFFFFFFF};
// Returns the one-based index of the first pair whose assembly and C results differ, or 0.
int check(void) {
  const int count = sizeof values / sizeof *values;
  int index = 0;
  for (int i = 0; i < count; ++i)
    for (int j = 0; j < count; ++j) {
      const unsigned a = values[i], b = values[j];
      ++index;
      if (a / b != c_udivhi3(a, b) || a % b != c_umodhi3(a, b)) return index;
      if ((int)a / (int)b != c_divhi3(a, b) || (int)a % (int)b != c_modhi3(a, b)) return index;
      // The outer loop counter reaches every entry of the jump table in mulhi3.pep.
      if (a * b != c_mulhi3(a, b) || i * b != c_mulhi3(i, b)) return index;
      const unsigned long high_a = (unsigned long)a << 16 | b, high_b = (unsigned long)b << 16 | a;
      if (high_a * high_b != c_mulsi3(high_a, high_b) || (unsigned long)a * b != c_mulsi3(a, b)) return index;
    }
  return 0;
}
// Returns the one-based index of the first pair of long values whose assembly and C results differ, or 0.
int check_long(void) {
  const int count = sizeof long_values / sizeof *long_values;
  int index = 0;
  for (int i = 0; i < count; ++i)
    for (int j = 0; j < count; ++j) {
      const unsigned long a = long_values[i], b = long_values[j];
      ++index;
      if (a / b != c_udivsi3(a, b) || a % b != c_umodsi3(a, b)) return index;
      if ((long)a / (long)b != c_divsi3(a, b) || (long)a % (long)b != c_modsi3(a, b)) return index;
    }
  return 0;
}
// Returns the one-based index of the first pair of value and count whose assembly and C results differ, or 0.
int check_shift(void) {
  int index = 0;
  for (int i = 0; i < sizeof shift_values / sizeof *shift_values; ++i)
    for (int count = -1; count <= 34; ++count) {
      const long a = shift_values[i];
      ++index;
      if (a << count != c_ashlsi3(a, count) || a >> count != c_ashrsi3(a, count)) return index;
    }
  return 0;
}
// Returns the one-based index of the first pair of long long values whose assembly and C products differ, or 0.
int check_long_long(void) {
  const int count = sizeof long_long_values / sizeof *long_long_values;
  int index = 0;
  for (int i = 0; i < count; ++i)
    for (int j = 0; j < count; ++j) {
      const unsigned long long a = long_long_values[i], b = long_long_values[j];
      ++index;
      if (a * b != c_muldi3(a, b)) return index;
    }
  return 0;
}
)";
  const std::vector<std::string> names = {"divhi3",  "modhi3",  "udivhi3",    "umodhi3", "udivmodhi4",
                                          "mulhi3",  "mulsi3",  "udivmodsi4", "divsi3",  "modsi3",
                                          "udivsi3", "umodsi3", "ashlsi3",    "ashrsi3", "muldi3"};
  std::string renames;
  for (const auto &name : names) renames += fmt::format("#define __{0} c_{0}\n", name);

  // Assembly replaces a C file of the same name, so include each C file from one with a different name.
  std::vector<std::pair<std::string, std::string>> files = {{"compiler-rt/check.c", check}};
  const auto &sources = crt::sources();
  const auto add = [&](const std::string &path) { files.emplace_back(path, sources.read_file(path)); };
  add("compiler-rt/int_lib.h");
  for (const auto &name : names) {
    add(fmt::format("compiler-rt/{}.c", name));
    add(fmt::format("compiler-rt/pep10/{}.pep", name));
    files.emplace_back(fmt::format("compiler-rt/c_{}.c", name), fmt::format("{}#include \"{}.c\"\n", renames, name));
  }
  const auto archive = tc::build_pep10_compiler_rt(*tar_files(files));
  REQUIRE(archive);
  CHECK(run_main("main: CALL check\nRET\n", *archive).a == 0);
  CHECK(run_main("main: CALL check_long\nRET\n", *archive).a == 0);
  CHECK(run_main("main: CALL check_shift\nRET\n", *archive).a == 0);
  CHECK(run_main("main: CALL check_long_long\nRET\n", *archive).a == 0);

  // The calls from C above leave 0 in the byte past the arguments, so pass -1 there to test the mask in mulsi3.pep.
  const std::string multiply = R"(
main:    SUBSP   10,i
         LDWA    0,i
         STWA    0,s
         STWA    4,s
         LDWA    1000,i
         STWA    2,s
         LDWA    2,i
         STWA    6,s
         LDWA    -1,i
         STWA    8,s
         CALL    __mulsi3
         ADDSP   10,i
         RET
)";
  CHECK(run_main(multiply, *archive).x == 0);
}
