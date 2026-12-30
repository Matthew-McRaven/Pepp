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

#include "core/compile/target/target_transform_info.hpp"
#include "core/compile/target/subtarget.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc {
namespace {
constexpr TargetTransformInfo pep_target_transform_info{
    .element_address_cost = 4,
    .constant_offset_cost = 3,
    .index_load_cost = 1,
    .max_mul_adds = {0, 0, 3, 0, 1},
};

TargetTransformInfo riscv_target_transform_info(riscv::Extensions extensions) {
  using namespace bits;
  // GCC 15.2's limits at -O2. Without mul, GCC expands every 32-bit multiplier, using at most 15 adds.
  if (any(extensions & riscv::Extensions::Zmmul)) return {.max_mul_adds = {0, 0, 0, 0, 1, 0, 0, 0, 1}};
  return {.max_mul_adds = {0, 0, 0, 0, 15, 0, 0, 0, 3}};
}
} // namespace

TargetTransformInfo find_target_transform_info(const Subtarget &subtarget) {
  switch (subtarget.layout.arch) {
  case Architecture::PEP8: [[fallthrough]];
  case Architecture::PEP9: [[fallthrough]];
  case Architecture::PEP10: return pep_target_transform_info;
  case Architecture::RISCV: return riscv_target_transform_info(subtarget.extensions);
  default: return {};
  }
}

} // namespace pepp::tc
