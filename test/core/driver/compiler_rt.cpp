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
#include <initializer_list>
#include <memory>
#include <string_view>
#include <utility>
#include "../compile/backend/pep10/run_main.hpp"
#include "../formats/tar/make_storage.hpp"
#include "core/formats/tar/packed_tar.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"

namespace {
using namespace pepp;

std::unique_ptr<TarFilesystemProvider>
tar_files(std::initializer_list<std::pair<std::string_view, std::string_view>> files) {
  bts::PackedGrowableTar writer;
  for (const auto &[path, text] : files) REQUIRE(writer.add_file(path, make_storage(text)));
  auto tar = bts::to_input_tar(writer);
  REQUIRE(tar);
  return TarFilesystemProvider::from_tar(std::move(*tar));
}
} // namespace

TEST_CASE("Pep/10 compiler-rt", "[scope:core][scope:core.driver][kind:int][arch:pep10]") {
  SECTION("Embedded sources") {
    constexpr std::string_view divide = R"(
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
