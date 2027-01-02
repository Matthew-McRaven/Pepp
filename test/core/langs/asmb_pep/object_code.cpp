/*
 * Copyright (c) 2023-2024 J. Stanley Warford, Matthew McRaven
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

#include "core/langs/asmb_pep/object_code.hpp"
#include <algorithm>
#include <string>
#include "asmb_parser.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb_pep/parser.hpp"

namespace {
using asmb_test::parse;
} // namespace

TEST_CASE("Pepp ASM object code .SCALL",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::asmb_pep::Parser;
  using namespace pepp::tc;
  pepp::tc::asmb::Context ctx;

  const auto results = parse<Parser>(ctx, R"(
    .SCALL DECI
    .scall deco)");
  REQUIRE(results.size() == 3);
  auto code = pepp::tc::asmb::flatten_macros(ctx, results);
  pepp::tc::DiagnosticTable diag;
  auto result = pepp::tc::asmb_pep::split_to_sections(diag, code, *ctx.symbol_table());
  CHECK(diag.count() == 0);
  auto const &scalls = result.system_calls;
  CHECK(scalls.size() == 2);
  const auto contains = [&](const std::string &target) {
    auto t = std::find(scalls.cbegin(), scalls.cend(), target);
    return t != scalls.cend();
  };
  CHECK(contains("DECI"));
  CHECK(!contains("deci"));
  CHECK(contains("deco"));
  CHECK(!contains("DECO"));
}
