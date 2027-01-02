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
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "core/formats/tar/packed_tar.hpp"
#include "core/resources/tar_filesystem_provider.hpp"
#include "make_storage.hpp"
#include "run_main.hpp"

namespace {
using namespace pepp;

std::unique_ptr<TarFilesystemProvider>
tar_files(const std::vector<std::pair<std::string, std::string>> &files) {
  bts::PackedGrowableTar writer;
  for (const auto &[path, text] : files) REQUIRE(writer.add_file(path, make_storage(text)));
  auto tar = bts::to_input_tar(writer);
  REQUIRE(tar);
  return TarFilesystemProvider::from_tar(std::move(*tar)).value();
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

    // mulsi3.pep reads a byte past its arguments and must mask it off. C cannot set that byte, so pass -1 there.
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
    CHECK(run_main(multiply, tc::pep10_compiler_rt()).x == 0);
  }

  SECTION("Assembly replaces C") {
    const auto files = tar_files({{"compiler-rt/value.c", "int value(void) { return 1; }\n"},
                                  {"compiler-rt/pep10/value.pep", ".EXPORT value\nvalue: LDWA 2,i\nRET\n"}});
    const auto archive = tc::build_compiler_rt(*files, {.layout = tc::pep10_data_layout()});
    REQUIRE(archive);
    CHECK(run_main("main: CALL value\nRET\n", *archive).a == 2);
  }

  SECTION("Errors") {
    CHECK(!tc::build_compiler_rt(TarFilesystemProvider(nullptr), {.layout = tc::pep10_data_layout()}));

    const auto caller_files = tar_files(
        {{"compiler-rt/udivhi3.c", "unsigned __udivmodhi4(unsigned num, unsigned den, int modwanted);\n"
                                   "unsigned __udivhi3(unsigned a, unsigned b) { return __udivmodhi4(a, b, 0); }\n"},
         {"compiler-rt/pep10/udivmodhi4.pep", ".EXPORT __udivmodhi4\n__udivmodhi4: RET\n"}});
    const auto rejected = tc::build_compiler_rt(*caller_files, {.layout = tc::pep10_data_layout()});
    REQUIRE(!rejected);
    CHECK(rejected.error() == "compiler-rt/udivhi3.c: C cannot call the assembly version of __udivmodhi4");
  }
}

TEST_CASE("Pep/10 compiler-rt compile errors", "[scope:core][scope:core.driver][kind:int][arch:pep10][!throws]") {
  const auto files = tar_files({{"compiler-rt/value.c", "\nint value(void) { return x; }\n"}});
  const auto undeclared = tc::build_compiler_rt(*files, {.layout = tc::pep10_data_layout()});
  REQUIRE(!undeclared);
  CHECK(undeclared.error().starts_with("compiler-rt/value.c:2:26: error: "));
}
