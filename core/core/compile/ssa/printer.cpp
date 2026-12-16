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

#include "core/compile/ssa/printer.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <concepts>
#include <ranges>
#include <span>
#include <unordered_set>
#include <vector>
#include "core/compile/ssa/lexer.hpp"
#include "fmt/format.h"
#include "fmt/ranges.h"

namespace pepp::tc::ssa {

namespace {
// Markers for a value, type or block missing from malformed IL. MLIR prints the same text from Value::print(),
// AsmPrinter::Impl::printType(), SSANameState::printValueID() and Block::printAsOperand().
constexpr const char *null_value = "<<NULL VALUE>>";
constexpr const char *null_type = "<<NULL TYPE>>";
constexpr const char *unknown_value = "<<UNKNOWN SSA VALUE>>";
constexpr const char *unlinked_block = "<<UNLINKED BLOCK>>";

// The context for printing one function.
struct Printer {
  const Function &fn;
  const Module &module;
  const support::SourceFileTable &sources;
  // Indexed by TmpID. Index 0 is unused.
  std::vector<std::string> tmp_names;
  // Indexed by Block::id.
  std::vector<std::string> block_names;
};

// Returns a unique name and records it as taken. Appends a period and the first unused number to a repeated name.
// Replaces an empty name with the next unused number, prefixed for blocks (e.g., bb0).
std::string unique_name(std::string_view name, std::string_view prefix, u32 &next_number,
                        std::unordered_set<std::string> &taken) {
  std::string ret{name};
  for (u32 suffix = 1; ret.empty() || !taken.insert(ret).second;)
    ret = name.empty() ? fmt::format("{}{}", prefix, next_number++) : fmt::format("{}.{}", name, suffix++);
  return ret;
}

// Returns a unique name for each temporary, indexed by TmpID. Numbers unnamed parameters and results in printed order,
// then temporaries without a definition.
std::vector<std::string> tmp_names(const Function &fn, const Module &module) {
  std::vector<std::string> ret(fn.tmps.size());
  std::unordered_set<std::string> taken;
  u32 next_number = 0;
  const auto add = [&](TmpID id) {
    if (fn.is_valid(Ref::tmp(id)) && ret[id.value].empty())
      ret[id.value] = unique_name(module.names.text(fn.tmps[id.value].name), "", next_number, taken);
  };
  for (const Block *block : fn.blocks) {
    for (const TmpID param : block->params) add(param);
    for (const Ins &ins : block->ins)
      if (ins.to) add(ins.to.tmp_id());
  }
  for (u32 id = 1; id < fn.tmps.size(); ++id) add(TmpID{id});
  return ret;
}

// Returns a unique label for each block, indexed by Block::id. Unnamed blocks become bbN.
std::vector<std::string> block_names(const Function &fn, const Module &module) {
  std::vector<std::string> ret;
  std::unordered_set<std::string> taken;
  u32 next_number = 0;
  for (const Block *block : fn.blocks)
    ret.push_back(unique_name(module.names.text(block->name), "bb", next_number, taken));
  return ret;
}

// Returns the symbol after an '@'. Quotes and escapes a symbol holding any character other than an ASCII letter,
// digit, '_', '.' or '$'.
std::string global_name(std::string_view name) {
  return std::ranges::all_of(name, is_ident_char) ? fmt::format("@{}", name) : fmt::format("@{:?}", name);
}

// Returns the shortest decimal that reads back as the value. For infinities and NaNs, returns Cranelift's form without
// the plus sign (e.g., -Inf, NaN, NaN:0x1, sNaN:0x1).
template <std::floating_point T> std::string float_text(T value) {
  if (std::isfinite(value)) return fmt::format("{}", value);
  const std::string_view sign = std::signbit(value) ? "-" : "";
  if (std::isinf(value)) return fmt::format("{}Inf", sign);
  const auto raw = std::bit_cast<FloatBits<T>>(value);
  const auto payload = raw & (quiet_bit<T> - 1);
  const std::string_view kind = raw & quiet_bit<T> ? "NaN" : "sNaN";
  return payload ? fmt::format("{}{}:{:#x}", sign, kind, payload) : fmt::format("{}{}", sign, kind);
}

std::string to_string(const Con &con, const Module &module) {
  if (const auto *integer = std::get_if<i64>(&con.value)) return fmt::format("{}", *integer);
  else if (const auto *single = std::get_if<float>(&con.value)) return float_text(*single);
  else if (const auto *wide = std::get_if<double>(&con.value)) return float_text(*wide);
  else if (const auto *address = std::get_if<SymbolAddress>(&con.value)) {
    const auto offset = address->offset ? fmt::format("{:+}", address->offset) : "";
    return global_name(module.names.text(address->symbol)) + offset;
  }
  return "undef";
}

std::string to_string(const Printer &printer, Ref ref);

// Returns the Refs as a parenthesized, comma-separated list (e.g., (%x, 2)). Returns a marker in place of a Call ref,
// since only an instruction's operand may name a call site.
std::string ref_list(const Printer &printer, std::span<const Ref> refs) {
  const auto text = [&](Ref ref) { return ref.kind == RefKind::Call ? unknown_value : to_string(printer, ref); };
  return fmt::format("({})", fmt::join(refs | std::views::transform(text), ", "));
}

std::string to_string(const Printer &printer, Ref ref) {
  if (!printer.fn.is_valid(ref)) return unknown_value;
  switch (ref.kind) {
  case RefKind::Tmp: return "%" + printer.tmp_names[ref.index];
  case RefKind::Con: return to_string(printer.fn.cons[ref.index], printer.module);
  case RefKind::Call: return ref_list(printer, printer.fn.calls[ref.index].args);
  }
  return {};
}

// Returns the text form of the operation (e.g., cmp.slt, load.s8).
std::string to_string(const Operation &operation) {
  const auto &info = op_info(operation.op);
  std::string ret{info.name};
  if (info.format == OperationFormat::Compare) ret += fmt::format(".{}", predicate_name(operation.predicate()));
  if (has_type_suffix(operation)) ret += fmt::format(".{}", to_string(operation.type()));
  return ret;
}

// Returns the entries as an attribute dictionary (e.g., {align = 2}).
std::string dictionary(std::span<const std::string> entries) {
  return fmt::format("{{{}}}", fmt::join(entries, ", "));
}

// Returns a space and the instruction's attribute dictionary. If the instruction has no attributes, returns an empty
// string.
std::string attributes(const Printer &printer, const Ins &ins) {
  std::vector<std::string> entries;
  if (op_info(ins.op.op).format == OperationFormat::Alignment)
    entries.push_back(fmt::format("align = {}", ins.op.alignment()));
  if (const SourceLocationID id = ins.location(); id.value >= printer.fn.locations.size())
    entries.push_back(fmt::format("loc = {}", null_value));
  else if (id) {
    const auto &at = printer.fn.locations[id.value];
    const auto file = printer.sources.name(at.file);
    const auto column = at.span.lower().column + 1;
    entries.push_back(fmt::format("loc = [{:?}, {}, {}]", file, at.physical_line(), column));
  }
  return entries.empty() ? "" : " " + dictionary(entries);
}

// Returns the temporary's class. For a temporary missing from the function, returns a null type.
std::string tmp_type(const Printer &printer, Ref ref) {
  return printer.fn.is_valid(ref) ? to_string(printer.fn.tmps[ref.index].cls) : null_type;
}

// Returns a temporary's class. For any other operand, returns the class required by the operation. Returns a null type
// for a temporary missing from the function or an operand without a required class.
std::string operand_type(const Printer &printer, const Ins &ins, Ref ref, OperandConstraint constraint) {
  if (ref.kind == RefKind::Tmp) return tmp_type(printer, ref);
  const auto cls = operand_class(constraint, ins.cls, printer.module.layout, ins.op.unchecked_type());
  return cls ? to_string(*cls) : null_type;
}

// Returns the type after a '!'. For a TypeID outside the Module, returns a marker that the reader rejects.
std::string type_name(TypeID id, const Module &module) {
  if (!id || id.value >= module.types.size()) return null_type;
  return fmt::format("!{}", module.names.text(module.types[id.value].name));
}

// Returns the data type. For a StructArgument, appends the byval entry.
std::string to_string(const AbiParam &param, const Module &module) {
  auto ret = to_string(param.type);
  if (param.purpose == ArgumentPurpose::StructArgument)
    ret += " " + dictionary(std::array{fmt::format("byval = {}", type_name(param.aggregate, module))});
  return ret;
}

// Returns the result's aggregate type. Without an aggregate, returns the data type.
std::string result_text(const AbiParam &result, const Module &module) {
  return result.aggregate ? type_name(result.aggregate, module) : to_string(result.type);
}

std::vector<std::string> param_types(const Signature &signature, const Module &module) {
  std::vector<std::string> ret;
  for (const AbiParam &param : signature.params) ret.push_back(to_string(param, module));
  return ret;
}

// Returns " : (operand types) -> result type". For a call, uses the callee's signature, which keeps the data types
// (e.g., s8) lost in value classes. If the second operand is not a call site of the function, returns a marker as the
// operand types.
std::string trailing_type(const Printer &printer, const Ins &ins) {
  const auto &info = op_info(ins.op.op);
  std::vector<std::string> operands;
  std::string result = ins.to ? to_string(ins.cls) : "()";
  if (info.second_operand == OperandConstraint::CallSite) {
    const Ref site = ins.args[1];
    if (site.kind != RefKind::Call || !printer.fn.is_valid(site)) operands = {unknown_value};
    else {
      const Signature &signature = printer.fn.calls[site.index].signature;
      operands = param_types(signature, printer.module);
      result = signature.result.type.bits ? result_text(signature.result, printer.module) : "()";
    }
  } else {
    const auto constraints = info.operand_constraints();
    for (std::size_t i = 0; i < ins.args.size(); ++i)
      if (ins.args[i]) operands.push_back(operand_type(printer, ins, ins.args[i], constraints[i]));
  }
  return fmt::format(" : ({}) -> {}", fmt::join(operands, ", "), result);
}

std::string operand_list(std::span<const std::string> operands) {
  return operands.empty() ? "" : fmt::format(" {}", fmt::join(operands, ", "));
}

std::string to_string(const Printer &printer, const Ins &ins) {
  const auto result = ins.to ? to_string(printer, ins.to) + " = " : "";
  std::vector<std::string> operands;
  for (const Ref arg : ins.args) {
    // Append the argument list to the callee, as in @f(%x).
    if (arg.kind == RefKind::Call && !operands.empty()) operands.back() += to_string(printer, arg);
    else if (arg) operands.push_back(to_string(printer, arg));
  }
  return fmt::format("  {}{}{}{}{}\n", result, to_string(ins.op), operand_list(operands), attributes(printer, ins),
                     trailing_type(printer, ins));
}

// Returns the label after a '^', or a marker for a Block missing from the function.
std::string block_label(const Printer &printer, const Block *block) {
  return printer.fn.is_valid(block) ? "^" + printer.block_names[block->id] : unlinked_block;
}

// Returns a jump target in MLIR's block syntax (e.g., ^loop(%x)).
std::string to_string(const Printer &printer, const BlockCall &target) {
  const auto args = target.args.empty() ? "" : ref_list(printer, target.args);
  return block_label(printer, target.block) + args;
}

std::string to_string(const Printer &printer, const Jump &jump) {
  std::vector<std::string> operands;
  if (jump.arg) operands.push_back(to_string(printer, jump.arg));
  for (const BlockCall &target : jump.successors()) operands.push_back(to_string(printer, target));
  return fmt::format("  {}{}\n", jump_info(jump.op).name, operand_list(operands));
}

// Returns a parameter and its type (e.g., %i: i16).
std::string typed_param(std::string_view name, std::string_view type) { return fmt::format("{}: {}", name, type); }

std::string to_string(const Printer &printer, const Block &block) {
  std::vector<std::string> params;
  // Omit the start block's parameters, since the define line lists them.
  if (&block != printer.fn.start())
    for (const TmpID param : block.params)
      params.push_back(typed_param(to_string(printer, Ref::tmp(param)), tmp_type(printer, Ref::tmp(param))));
  const auto list = params.empty() ? "" : fmt::format("({})", fmt::join(params, ", "));
  auto ret = fmt::format("{}{}:\n", block_label(printer, &block), list);
  for (const Ins &ins : block.ins) ret += to_string(printer, ins);
  if (block.jump.op != JumpOp::None) ret += to_string(printer, block.jump);
  return ret;
}

// Returns the linkage's keyword and a space. For External, returns an empty string, as LLVM writes no keyword for it.
std::string_view linkage_prefix(Linkage linkage) {
  switch (linkage) {
  case Linkage::Internal: return "internal ";
  case Linkage::External: break;
  case Linkage::Common: return "common ";
  }
  return "";
}

// Returns the parameters in parentheses. Adds '...' last for a variadic signature.
std::string param_list(std::vector<std::string> params, bool variadic) {
  if (variadic) params.emplace_back("...");
  return fmt::format("({})", fmt::join(params, ", "));
}

// Returns the arrow and the result type (e.g., " -> i32"). If there is no result, returns an empty string.
std::string result_arrow(const AbiParam &result, const Module &module) {
  return result.type.bits ? fmt::format(" -> {}", result_text(result, module)) : "";
}

std::string declare_line(const Declaration &declaration, const Module &module) {
  const Signature &signature = declaration.signature;
  auto params = param_types(signature, module);
  const auto name = global_name(module.names.text(declaration.name));
  return fmt::format("declare {}{}{}\n", name, param_list(std::move(params), signature.variadic),
                     result_arrow(signature.result, module));
}

// Appends the section's attributes to a dictionary's entries.
void section_entries(std::vector<std::string> &entries, const Section &section, const Module &module) {
  if (const auto name = module.names.text(section.name); !name.empty())
    entries.push_back(fmt::format("section = {:?}", name));
  if (const auto flags = module.names.text(section.flags); !flags.empty())
    entries.push_back(fmt::format("section_flags = {:?}", flags));
}

// Returns the bytes as a string-literal with each byte above 0x7f written as \x. Formats one byte at a time, since
// fmt's {:?} writes some multibyte code points as one \x, which reads back as one byte.
std::string string_literal(std::string_view bytes) {
  std::string ret = "\"";
  for (const char c : bytes) {
    const auto byte = static_cast<u8>(c);
    if (byte >= 0x80) ret += fmt::format("\\x{:02x}", byte);
    else {
      const auto quoted = fmt::format("{:?}", std::string_view(&c, 1));
      ret.append(quoted, 1, quoted.size() - 2);
    }
  }
  return ret + '"';
}

std::string to_string(const DataItem &item, const Module &module) {
  if (const auto *value = std::get_if<DataValue>(&item))
    return fmt::format("{} {}", to_string(value->type), to_string(value->value, module));
  else if (const auto *zeros = std::get_if<DataZeros>(&item))
    return fmt::format("[{} x i8] zeroinitializer", zeros->count);
  const auto bytes = module.names.text(std::get<DataString>(item).bytes);
  return fmt::format("[{} x i8] c{}", bytes.size(), string_literal(bytes));
}

std::string to_string(const Field &field, const Module &module) {
  const auto *id = std::get_if<TypeID>(&field.type);
  const auto element = id ? type_name(*id, module) : to_string(std::get<DataType>(field.type));
  return field.count == 1 ? element : fmt::format("[{} x {}]", field.count, element);
}

// Returns the line defining an aggregate type.
std::string type_line(TypeID id, const Module &module) {
  const AggregateType &type = module.types[id.value];
  std::vector<std::string> fields;
  for (const Field &field : type.fields) fields.push_back(to_string(field, module));
  const auto attributes = type.declared_alignment == 1
                              ? ""
                              : " " + dictionary(std::array{fmt::format("align = {}", type.declared_alignment)});
  return fmt::format("{} = {{ {} }}{}\n", type_name(id, module), fmt::join(fields, ", "), attributes);
}

// Returns the line defining an object.
std::string data_line(const DataDefinition &data, const Module &module) {
  std::vector<std::string> items;
  for (const DataItem &item : data.items) items.push_back(to_string(item, module));
  std::vector<std::string> entries;
  if (data.alignment != 1) entries.push_back(fmt::format("align = {}", data.alignment));
  section_entries(entries, data.section, module);
  if (data.duration == StorageDuration::Thread) entries.emplace_back("thread_local");
  const auto attributes = entries.empty() ? "" : " " + dictionary(entries);
  return fmt::format("{} = {}{} <{{ {} }}>{}\n", global_name(module.names.text(data.name)),
                     linkage_prefix(data.linkage), data.constant ? "constant" : "global", fmt::join(items, ", "),
                     attributes);
}

// Returns the line opening the function, with its linkage, signature and section.
std::string define_line(const Printer &printer) {
  const Function &fn = printer.fn;
  std::vector<std::string> params;
  const Block *start = fn.start();
  const std::size_t block_param_count = start ? start->params.size() : 0;
  const std::size_t signature_param_count = fn.signature.params.size();
  // Only a malformed function has different numbers of start block and signature parameters.
  for (std::size_t i = 0; i < std::max(block_param_count, signature_param_count); ++i) {
    const std::string param_name = i < block_param_count ? to_string(printer, Ref::tmp(start->params[i])) : null_value;
    const std::string param_type =
        i < signature_param_count ? to_string(fn.signature.params[i], printer.module) : null_type;
    params.push_back(typed_param(param_name, param_type));
  }

  std::vector<std::string> entries;
  section_entries(entries, fn.section, printer.module);
  const auto function_attributes = entries.empty() ? "" : " attributes " + dictionary(entries);

  const auto name = global_name(printer.module.names.text(fn.name));
  return fmt::format("define {}{}{}{}{} {{\n", linkage_prefix(fn.linkage), name,
                     param_list(std::move(params), fn.signature.variadic),
                     result_arrow(fn.signature.result, printer.module), function_attributes);
}
} // namespace

std::string to_string(const Function &fn, const Module &module, const support::SourceFileTable &sources) {
  const Printer printer{fn, module, sources, tmp_names(fn, module), block_names(fn, module)};
  std::vector<std::string> blocks;
  for (const Block *block : fn.blocks) blocks.push_back(to_string(printer, *block));
  return fmt::format("{}{}}}\n", define_line(printer), fmt::join(blocks, "\n"));
}

std::string to_string(const Module &module, const support::SourceFileTable &sources) {
  std::vector<std::string> items;
  if (const auto target = c::data_layout_name(module.layout); !target.empty())
    items.push_back(fmt::format("target {}\n", target));
  std::string types;
  for (u32 i = 1; i < module.types.size(); ++i) types += type_line(TypeID{i}, module);
  if (!types.empty()) items.push_back(std::move(types));
  std::string declarations;
  for (const Declaration &declaration : module.declarations) declarations += declare_line(declaration, module);
  if (!declarations.empty()) items.push_back(std::move(declarations));
  std::string definitions;
  for (const DataDefinition &data : module.data) definitions += data_line(data, module);
  if (!definitions.empty()) items.push_back(std::move(definitions));
  for (const auto &fn : module.functions) items.push_back(to_string(*fn, module, sources));
  return fmt::format("{}", fmt::join(items, "\n"));
}

} // namespace pepp::tc::ssa
