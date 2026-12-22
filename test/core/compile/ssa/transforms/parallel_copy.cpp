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

#include "core/compile/ir_ssa/transforms/parallel_copy.hpp"
#include <array>
#include <catch/catch.hpp>
#include <numeric>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/builder.hpp"

TEST_CASE("IL parallel copy sequencing", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  Function fn;
  Builder builder(fn);
  const Ref a = builder.new_tmp(ValueClass::I16), b = builder.new_tmp(ValueClass::I16);
  const Ref c = builder.new_tmp(ValueClass::I16), d = builder.new_tmp(ValueClass::I16);
  const Ref x = builder.new_tmp(ValueClass::I32), y = builder.new_tmp(ValueClass::I32);
  const Ref constant = builder.get_con(Con{i64{100}});

  struct Row {
    std::string_view name;
    std::vector<std::pair<Ref, Ref>> param_args;
    std::size_t copy_count;
  };
  const std::array rows{
      Row{"chain", {{b, c}, {a, b}}, 2},
      Row{"swap", {{x, y}, {y, x}}, 3},
      Row{"cycle of three with an outside reader", {{a, b}, {b, c}, {c, a}, {d, a}}, 5},
      Row{"one argument for two parameters", {{a, c}, {b, c}}, 2},
      Row{"constant", {{a, constant}, {b, a}}, 2},
      Row{"parameter as its own argument", {{a, a}}, 0},
  };
  for (const auto &[name, param_args, copy_count] : rows) {
    CAPTURE(name);
    std::vector<TmpID> params;
    std::vector<Ref> args;
    for (const auto &[param, arg] : param_args) {
      params.push_back(param.tmp_id());
      args.push_back(arg);
    }
    const std::vector<Ins> copies = sequence_copies(fn, params, args);
    CHECK(copies.size() == copy_count);

    // Distinct values reveal a copy from the wrong source.
    std::vector<i64> values(fn.tmps.size());
    std::iota(values.begin(), values.end(), 0);
    const auto read = [&](Ref ref) { return ref.is_tmp() ? values[ref.index] : integer_constant(fn, ref).value(); };
    std::vector<i64> expected;
    for (const Ref arg : args) expected.push_back(read(arg));
    for (const Ins &copy : copies) {
      CHECK(copy.op.op == Op::Copy);
      CHECK(copy.cls == fn.tmps[copy.to.index].cls);
      if (copy.args[0].is_tmp()) CHECK(copy.cls == fn.tmps[copy.args[0].index].cls);
      values[copy.to.index] = read(copy.args[0]);
    }
    for (std::size_t i = 0; i < params.size(); ++i) CHECK(values[params[i].value] == expected[i]);
  }
}
