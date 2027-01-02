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

#include <algorithm>
#include <memory>
#include <vector>
#include "core/compile/ir_tac/aggregate_type.hpp"
#include "core/compile/ir_tac/data.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/signature.hpp"
#include "core/compile/ir_tac/tac_form.hpp"
#include "core/compile/target/subtarget.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/hashed_string_pool.hpp"

namespace pepp::tc::tac {

// A function declared without a body.
struct Declaration {
  bts::StringID name;
  // Allocate the parameters from the Module's arena.
  Signature signature;
};

// One translation unit.
struct Module {
  bts::ObjectArena arena;
  bts::HashedStringPool names{arena};
  Subtarget subtarget{.layout = pep10_data_layout()};
  // The parser, C lowering and run_passes() set this form.
  TACForm form = TACForm::NonSSA;
  // Indexed by TypeID. Index 0 is unused. Each entry follows the types used by its fields.
  std::vector<AggregateType> types{AggregateType{}};
  std::vector<Declaration> declarations;
  std::vector<DataDefinition> data;
  std::vector<std::unique_ptr<Function>> functions;
};

// Returns the size and alignment of an argument or result after promotion. The module must define its aggregate type.
inline ObjectLayout argument_layout(const AbiParam &param, const Module &module) {
  if (param.aggregate) return module.types[param.aggregate.value].layout;
  const u32 size = promoted_size(param.type, module.subtarget.layout);
  return {size, std::min<u32>(size, module.subtarget.layout.max_align)};
}

inline u64 item_size(const DataItem &item, const Module &module) {
  if (const auto *value = std::get_if<DataValue>(&item)) return value->type.bits / 8;
  else if (const auto *zeros = std::get_if<DataZeros>(&item)) return zeros->count;
  return module.names.text(std::get<DataString>(item).bytes).size();
}

inline u64 object_size(const DataDefinition &data, const Module &module) {
  u64 ret = 0;
  for (const DataItem &item : data.items) ret += item_size(item, module);
  return ret;
}

} // namespace pepp::tc::tac
