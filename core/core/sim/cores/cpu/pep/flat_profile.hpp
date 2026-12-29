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
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/formats/elf/packed_input_group.hpp"
#include "core/integers.h"
#include "core/math/geom/interval.hpp"

struct FunctionSteps {
  // Valid until the FlatProfile changes.
  std::string_view name;
  u64 steps = 0;
  bool operator==(const FunctionSteps &) const = default;
};

// The steps executed in each function of a program, without those of its callees.
class FlatProfile {
public:
  // Throws std::runtime_error if the debugging information is malformed.
  void add_program(const pepp::bts::AnyElfGroup &group);
  // Count the steps in all loadable segments of an operating system as one function.
  void add_operating_system(const pepp::bts::AnyElfGroup &group);
  // Returns true if add_program() found a DW_TAG_subprogram with a contiguous range.
  bool has_debug_info() const { return _has_debug_info; }
  // Returns the executed functions, most steps first. The counts are indexed by address.
  std::vector<FunctionSteps> functions(std::span<const u64> counts) const;

private:
  struct Range {
    pepp::core::Interval<u64> addresses;
    std::size_t name_index = 0;
  };
  static constexpr std::size_t _operating_system = 0, _unknown = 1;
  std::vector<std::string> _names{"<operating system>", "<unknown>"};
  std::vector<Range> _ranges;
  bool _has_debug_info = false;
};
