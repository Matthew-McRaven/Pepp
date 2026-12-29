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
#include "core/compile/remarks/pass_log.hpp"
#include <catch/catch.hpp>
#include <chrono>
#include <nlohmann/json.hpp>

TEST_CASE("Pass log JSON preserves run order and remarks", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::Pass;
  using namespace pepp::tc::remarks;
  static constexpr RemarkInfo info{RemarkType::Passed, "Inlined", "@{} inlined with cost {}"};
  const Remark remark{.name = 0, .arguments = {"f", 2u}, .location = RemarkLocation{"main.c", 3}};
  const PassLog log{{
      {.pass = Pass::Input,
       .functions = {{.name = "main", .counters = {2}}},
       .counters = {2},
       .text = "declare @helper(i16) -> i16\n"},
      {.pass = Pass::Promote,
       .functions = {{.name = "main",
                      .counters = {1, 1},
                      .text = "^start:\n  ret 0\n",
                      .changed = true,
                      .remarks = {remark}}},
       .counters = {1, 1},
       .duration = std::chrono::nanoseconds{42}},
  }};
  const auto counter_name = [](Pass pass, u32 index) -> std::string_view {
    if (index == 0) return "instructions";
    else if (index == 1 && pass == Pass::Promote) return "slots_promoted";
    return {};
  };
  const auto remark_info = [](Pass, u32) -> const RemarkInfo & { return info; };

  CHECK(to_string(remark, info) == "passed Inlined at main.c:3: @f inlined with cost 2");

  CHECK(pass_log_json(log, counter_name, remark_info) == nlohmann::json::parse(R"({
    "runs": [
      {
        "index": 0, "pass": "input", "counters": {"instructions": 2},
        "text": "declare @helper(i16) -> i16\n",
        "functions": [{"name": "main", "counters": {"instructions": 2}, "changed": false, "remarks": []}]
      },
      {
        "index": 1, "pass": "promote", "counters": {"instructions": 1, "slots_promoted": 1},
        "duration_ns": 42,
        "functions": [{
          "name": "main", "counters": {"instructions": 1, "slots_promoted": 1}, "changed": true,
          "text": "^start:\n  ret 0\n",
          "remarks": [{
            "type": "passed", "name": "Inlined", "message": "@f inlined with cost 2",
            "location": {"file": "main.c", "line": 3}
          }]
        }]
      }
    ]
  })"));
}
