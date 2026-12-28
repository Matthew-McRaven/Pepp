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
#include <limits>
#include <stdexcept>
#include <string>
#include "core/compile/ir_ssa/aggregate_type.hpp"

namespace pepp::tc::c {

namespace {
// Returns a name no type of the module has yet.
bts::StringID unique_type_name(ModuleState &state, const RecordType &record) {
  const std::string tag = record.tag() ? std::string(state.ctx.idents().text(record.tag())) : "anon";
  return state.unique_symbol((record.kind() == StructOrUnion::Struct ? "struct." : "union.") + tag);
}
} // namespace

std::expected<ssa::TypeID, Unimplemented> get_or_create_record_type(ModuleState &state, const RecordType &record,
                                                                    SourceSite site) {
  if (const auto cached = state.record_types.find(&record); cached != state.record_types.end()) return cached->second;
  else if (!record.is_complete()) return std::unexpected(Unimplemented{site, UnimplementedCode::IncompleteRecord});
  const ObjectLayout layout = record.layout();
  // The verifier rejects a field with no elements.
  if (layout.size == 0 || layout.size > std::numeric_limits<u32>::max())
    return std::unexpected(Unimplemented{site, UnimplementedCode::RecordSize});
  ssa::Module &module = state.module;
  const ssa::Field bytes[] = {{ssa::DataType{ssa::Encoding::Bits, 8}, static_cast<u32>(layout.size)}};
  const ssa::AggregateType type{.name = unique_type_name(state, record),
                                .fields = module.arena.copy_array<ssa::Field>(bytes),
                                .declared_alignment = layout.align,
                                .layout = layout};
  if (ssa::object_layout(type, module.types, module.layout) != layout)
    throw std::logic_error("get_or_create_record_type: the IL layout differs from the C layout");
  const ssa::TypeID id{static_cast<u32>(module.types.size())};
  module.types.push_back(type);
  state.record_types.emplace(&record, id);
  return id;
}

} // namespace pepp::tc::c
