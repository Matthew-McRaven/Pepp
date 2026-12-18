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
#include <variant>
#include <vector>
#include "core/compile/ssa/aggregate_type.hpp"
#include "core/compile/ssa/verifier.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::c {

namespace {
ssa::Field padding_field(u64 bytes) { return {ssa::DataType{ssa::Encoding::Bits, 8}, static_cast<u32>(bytes)}; }

// Returns the field of a member, with nested arrays as one field with a count, or Unimplemented if it has no field.
std::expected<ssa::Field, Unimplemented> member_field(ModuleState &state, QualifiedType type, SourceSite site) {
  u64 count = 1;
  while (const auto *array = std::get_if<const ArrayType *>(&type.type)) {
    if (!(*array)->count) return std::unexpected(Unimplemented{site, "a flexible array member"});
    count *= *(*array)->count;
    type = (*array)->element;
  }
  if (count == 0 || count > std::numeric_limits<u32>::max())
    return std::unexpected(Unimplemented{site, "an array member of this length"});
  const auto element_count = static_cast<u32>(count);
  if (const auto *record = std::get_if<const RecordType *>(&type.type)) {
    const auto id = get_or_create_record_type(state, **record, site);
    if (!id) return std::unexpected(id.error());
    return ssa::Field{*id, element_count};
  } else if (const auto access = object_access(type.type, state.ctx.layout()))
    return ssa::Field{ssa::DataType{ssa::Encoding::Bits, static_cast<u8>(8 * access->layout.size)}, element_count};
  else return std::unexpected(Unimplemented{site, "a member of this type"});
}

// Returns the fields of a structure, with a field of padding bytes before each member that needs one.
std::expected<std::vector<ssa::Field>, Unimplemented> structure_fields(ModuleState &state, const RecordType &record,
                                                                      SourceSite site) {
  const DataLayout &layout = state.ctx.layout();
  std::vector<ssa::Field> fields;
  u64 cursor = 0;
  for (const Member &member : record.members()) {
    const auto object = object_layout(member.type.type, layout);
    if (!object) return std::unexpected(Unimplemented{site, "a member with no size"});
    const auto field = member_field(state, member.type, site);
    if (!field) return std::unexpected(field.error());
    if (member.offset > bits::align_up(cursor, object->align)) fields.push_back(padding_field(member.offset - cursor));
    fields.push_back(*field);
    cursor = member.offset + object->size;
  }
  return fields;
}

// Returns a field for the most aligned member of a union (the largest on a tie), then padding up to the union's size.
std::expected<std::vector<ssa::Field>, Unimplemented> union_fields(ModuleState &state, const RecordType &record,
                                                                  SourceSite site) {
  const DataLayout &layout = state.ctx.layout();
  if (record.members().empty()) return std::unexpected(Unimplemented{site, "a union with no members"});
  const Member *most_aligned = nullptr;
  ObjectLayout most_aligned_layout{};
  for (const Member &member : record.members()) {
    const auto object = object_layout(member.type.type, layout);
    if (!object) return std::unexpected(Unimplemented{site, "a member with no size"});
    else if (!most_aligned || object->align > most_aligned_layout.align ||
             (object->align == most_aligned_layout.align && object->size > most_aligned_layout.size)) {
      most_aligned = &member;
      most_aligned_layout = *object;
    }
  }
  const auto field = member_field(state, most_aligned->type, site);
  if (!field) return std::unexpected(field.error());
  std::vector<ssa::Field> fields{*field};
  if (record.layout().size > most_aligned_layout.size)
    fields.push_back(padding_field(record.layout().size - most_aligned_layout.size));
  return fields;
}

// Returns a name no type of the module has yet.
bts::StringID unique_type_name(ModuleState &state, const RecordType &record) {
  ssa::Module &module = state.module;
  const std::string tag = record.tag() ? std::string(state.ctx.idents().text(record.tag())) : "anon";
  const std::string base = (record.kind() == StructOrUnion::Struct ? "struct." : "union.") + tag;
  const auto is_taken = [&](bts::StringID name) {
    return std::ranges::any_of(module.types, [&](const ssa::AggregateType &type) { return type.name == name; });
  };
  bts::StringID name = module.names.intern(base);
  for (u32 suffix = 1; is_taken(name); ++suffix) name = module.names.intern(base + "." + std::to_string(suffix));
  return name;
}
} // namespace

std::expected<ssa::TypeID, Unimplemented> get_or_create_record_type(ModuleState &state, const RecordType &record,
                                                                    SourceSite site) {
  if (const auto cached = state.record_types.find(&record); cached != state.record_types.end()) return cached->second;
  else if (!record.is_complete()) return std::unexpected(Unimplemented{site, "an incomplete record"});
  else if (std::ranges::any_of(record.members(), [](const Member &member) { return member.width.has_value(); }))
    return std::unexpected(Unimplemented{site, "a bit-field member"});
  const auto fields = record.kind() == StructOrUnion::Struct ? structure_fields(state, record, site)
                                                             : union_fields(state, record, site);
  if (!fields) return std::unexpected(fields.error());
  ssa::Module &module = state.module;
  ssa::AggregateType type{.name = unique_type_name(state, record),
                          .fields = module.arena.copy_array<ssa::Field>(*fields),
                          .declared_alignment = record.layout().align};
  const auto layout = ssa::object_layout(type, module.types, module.layout);
  if (!layout) return std::unexpected(Unimplemented{site, "a record of this size"});
  else if (layout->size != record.layout().size || layout->align != record.layout().align)
    throw std::logic_error("get_or_create_record_type: the IL layout differs from the C layout");
  type.layout = *layout;
  const ssa::TypeID id{static_cast<u32>(module.types.size())};
  module.types.push_back(type);
  if (const auto errors = ssa::verify(id, module); !errors.empty())
    throw std::logic_error("get_or_create_record_type: " +
                           ssa::to_string(errors.front().code, errors.front().argument));
  state.record_types.emplace(&record, id);
  return id;
}

} // namespace pepp::tc::c
