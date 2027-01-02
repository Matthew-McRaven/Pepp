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

#include "core/langs/c/lower/record_type.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string>
#include "core/compile/ir_tac/aggregate_type.hpp"

namespace pepp::tc::c {

namespace {
// Returns a name no type of the module has yet.
bts::StringID unique_type_name(ModuleState &state, const RecordType &record) {
  const std::string tag = record.tag() ? std::string(state.ctx.idents().text(record.tag())) : "anon";
  return state.unique_symbol((record.kind() == StructOrUnion::Struct ? "struct." : "union.") + tag);
}
} // namespace

tac::TypeID get_or_create_record_type(ModuleState &state, const RecordType &record, SourceSite site) {
  if (const auto cached = state.record_types.find(&record); cached != state.record_types.end()) return cached->second;
  else if (!record.is_complete()) throw LowerError{LowerErrorCode::IncompleteRecord, site};
  ObjectLayout layout = record.layout();
  // The verifier rejects a field with no elements.
  if (layout.size == 0 || layout.size > std::numeric_limits<u32>::max())
    throw std::logic_error("get_or_create_record_type: the record's size is zero or exceeds u32");
  tac::Module &module = state.module;
  // Only arguments and results use an IL record type, and a frame aligns their memory to at most max_align.
  layout.align = std::min<u32>(layout.align, module.subtarget.layout.max_align);
  const tac::Field bytes[] = {{tac::DataType{tac::Encoding::Bits, 8}, static_cast<u32>(layout.size)}};
  const tac::AggregateType type{.name = unique_type_name(state, record),
                                .fields = module.arena.copy_array<tac::Field>(bytes),
                                .declared_alignment = layout.align,
                                .layout = layout};
  if (tac::object_layout(type, module.types, module.subtarget.layout) != layout)
    throw std::logic_error("get_or_create_record_type: the IL layout differs from the C layout");
  const tac::TypeID id{static_cast<u32>(module.types.size())};
  module.types.push_back(type);
  state.record_types.emplace(&record, id);
  return id;
}

} // namespace pepp::tc::c
