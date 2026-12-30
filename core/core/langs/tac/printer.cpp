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

#include "core/langs/tac/printer.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <concepts>
#include <optional>
#include <ranges>
#include <span>
#include <vector>
#include "core/compile/ir_tac/names.hpp"
#include "core/compile/ir_tac/tac_form.hpp"
#include "core/compile/target/register_info.hpp"
#include "core/langs/tac/lexer.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "fmt/format.h"
#include "fmt/ranges.h"

namespace pepp::tc::tac {

namespace {
// Markers printed in place of the bad parts of malformed IL.
constexpr const char *null_value = "<<NULL VALUE>>";
constexpr const char *null_type = "<<NULL TYPE>>";
constexpr const char *unknown_value = "<<UNKNOWN SSA VALUE>>";
constexpr const char *unlinked_block = "<<UNLINKED BLOCK>>";

struct Printer {
  const Function &fn;
  const Module &module;
  const support::SourceFileTable &sources;
  PrintOptions options;
  // Indexed by TmpID. Index 0 is unused.
  std::vector<std::string> tmp_names;
  // Indexed by Block::id.
  std::vector<std::string> block_names;
};

// Escapes byte by byte, since fmt's {:?} writes U+00A0 as one \x escape, which the lexer decodes as one byte.
std::string string_literal(std::string_view bytes) {
  std::string ret = "\"";
  for (const char c : bytes) {
    const auto byte = static_cast<u8>(c);
    if (bits::is_ascii_print(c) && c != '"' && c != '\\') ret += c;
    else if (byte >= 0x80) ret += fmt::format("\\x{:02x}", byte);
    else {
      const auto quoted = fmt::format("{:?}", std::string_view(&c, 1));
      ret.append(quoted, 1, quoted.size() - 2);
    }
  }
  return ret + '"';
}

// Prefixes '@'. Quotes the name if it is empty or is_ident_char() rejects any character.
std::string global_name(std::string_view name) {
  return !name.empty() && std::ranges::all_of(name, is_ident_char) ? fmt::format("@{}", name)
                                                                   : "@" + string_literal(name);
}

// Returns the shortest decimal that reads back as the value, or Cranelift's form of an infinity or NaN (e.g., -Inf,
// NaN, NaN:0x1, sNaN:0x1).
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

// Returns text such as (%x, 2), with a marker for a Call ref, since only an instruction's operand may name a call site.
std::string ref_list(const Printer &printer, std::span<const Ref> refs) {
  const auto text = [&](Ref ref) { return ref.kind == RefKind::Call ? unknown_value : to_string(printer, ref); };
  return fmt::format("({})", fmt::join(refs | std::views::transform(text), ", "));
}

// Returns text such as $a0.
std::string register_text(const Printer &printer, RegID reg) {
  const auto name = register_name(printer.module.subtarget.layout.arch, reg.value);
  return name.empty() ? unknown_value : fmt::format("${}", name);
}

std::string to_string(const Printer &printer, Ref ref) {
  if (!printer.fn.is_valid(ref)) return unknown_value;
  switch (ref.kind) {
  case RefKind::Tmp: return "%" + printer.tmp_names[ref.index];
  case RefKind::Con: return to_string(printer.fn.cons[ref.index], printer.module);
  case RefKind::Call: return ref_list(printer, printer.fn.calls[ref.index].args);
  case RefKind::Reg: return register_text(printer, ref.reg_id());
  case RefKind::Slot: return fmt::format("$stack.{}", ref.index - 1);
  case RefKind::Mem: {
    const auto &[base, offset] = printer.fn.mems[ref.index];
    return base.kind == RefKind::Mem ? unknown_value : fmt::format("{}{:+}", to_string(printer, base), offset);
  }
  }
  return {};
}

// Returns text such as {align = 2}.
std::string dictionary(std::span<const std::string> entries) {
  return fmt::format("{{{}}}", fmt::join(entries, ", "));
}

// Returns a loc entry, or an empty string if the ID is 0 or the options omit locations.
std::string location_entry(const Printer &printer, SourceLocationID id) {
  if (!id || !printer.options.debug_info) return "";
  const auto *at = printer.fn.find_location(id, printer.sources);
  if (!at) return fmt::format("loc = {}", null_value);
  const auto &source = at->source;
  const auto column = source.span.lower().column + 1;
  return fmt::format("loc = [{}, {}, {}]", string_literal(printer.sources.name(source.file)), source.physical_line(),
                     column);
}

// Includes a leading space. Returns an empty string if there are no attributes.
std::string attributes(const Printer &printer, const Ins &ins) {
  std::vector<std::string> entries;
  if (const auto format = opcode_info(ins.op.opcode).format; format == OperationFormat::Alignment)
    entries.push_back(fmt::format("align = {}", ins.op.alignment()));
  else if (format == OperationFormat::Size) {
    entries.push_back(fmt::format("size = {}", ins.op.size()));
    if (ins.op.alignment() > 1) entries.push_back(fmt::format("align = {}", ins.op.alignment()));
  }
  if (is_volatile(ins.op)) entries.push_back("volatile");
  if (auto location = location_entry(printer, ins.location()); !location.empty())
    entries.push_back(std::move(location));
  return entries.empty() ? "" : " " + dictionary(entries);
}

// Returns the class, or a marker for a temporary missing from the function.
std::string tmp_type(const Printer &printer, Ref ref) {
  return printer.fn.is_valid(ref) ? to_string(printer.fn.tmps[ref.index].cls) : null_type;
}

// Returns a temporary's class, or the class required of any other operand, or nullopt if there is none.
std::optional<ValueClass> operand_value_class(const Printer &printer, const Ins &ins, Ref ref,
                                              OperandConstraint constraint) {
  if (ref.kind != RefKind::Tmp)
    return operand_class(constraint, ins.cls, printer.module.subtarget.layout, ins.op.unchecked_type());
  return printer.fn.is_valid(ref) ? std::optional{printer.fn.tmps[ref.index].cls} : std::nullopt;
}

// Returns text such as cmp.slt or load.s8.
std::string operation_text(const Printer &printer, const Ins &ins) {
  const auto &info = opcode_info(ins.op.opcode);
  std::string ret{info.name};
  if (info.format == OperationFormat::Compare) {
    const Predicate predicate = ins.op.predicate();
    ret += fmt::format(".{}", predicate == Predicate::None ? null_value : predicate_name(predicate));
  }
  const auto first = operand_value_class(printer, ins, ins.args[0], info.first_operand);
  if (has_type_suffix(ins.op, first.value_or(ValueClass::None))) ret += fmt::format(".{}", to_string(ins.op.type()));
  return ret;
}

// Returns '!' and the type's name, or a marker rejected by the parser if the TypeID is outside the Module.
std::string type_name(TypeID id, const Module &module) {
  if (!id || id.value >= module.types.size()) return null_type;
  return fmt::format("!{}", module.names.text(module.types[id.value].name));
}

// For a StructArgument, appends the byval dictionary.
std::string to_string(const AbiParam &param, const Module &module) {
  auto ret = to_string(param.type);
  if (param.is_byval())
    ret += " " + dictionary(std::array{fmt::format("byval = {}", type_name(param.aggregate, module))});
  return ret;
}

// Returns the aggregate type, if any, in place of the data type.
std::string result_text(const AbiParam &result, const Module &module) {
  return result.aggregate ? type_name(result.aggregate, module) : to_string(result.type);
}

std::vector<std::string> param_types(const Signature &signature, const Module &module) {
  std::vector<std::string> ret;
  for (const AbiParam &param : signature.params) ret.push_back(to_string(param, module));
  return ret;
}

std::vector<std::string> operand_types(const Printer &printer, const Ins &ins) {
  const auto constraints = opcode_info(ins.op.opcode).operand_constraints();
  std::vector<std::string> ret;
  for (std::size_t i = 0; i < ins.args.size(); ++i) {
    if (!ins.args[i]) continue;
    const auto cls = operand_value_class(printer, ins, ins.args[i], constraints[i]);
    ret.push_back(cls ? to_string(*cls) : null_type);
  }
  return ret;
}

// Returns parameters or their types in parentheses, with '...' before the unnamed arguments of a variadic call.
std::string param_list(std::vector<std::string> params, const Signature &signature) {
  if (signature.variadic)
    params.emplace(params.end() - std::min<std::size_t>(signature.unnamed_params, params.size()), "...");
  return fmt::format("({})", fmt::join(params, ", "));
}

// Returns " : (operand types) -> type". For a call, uses the callee's signature, which keeps the data types (e.g., s8)
// lost in value classes. If the second operand is not a call site, returns a marker as the operand types.
std::string trailing_type(const Printer &printer, const Ins &ins) {
  const auto &info = opcode_info(ins.op.opcode);
  std::vector<std::string> operands;
  std::string result = to_string(ins.cls);
  Signature signature;
  if (info.second_operand == OperandConstraint::CallSite) {
    const Ref site = ins.args[1];
    if (site.kind != RefKind::Call || !printer.fn.is_valid(site)) operands = {unknown_value};
    else {
      signature = printer.fn.calls[site.index].signature;
      operands = param_types(signature, printer.module);
      result = signature.result.type.bits ? result_text(signature.result, printer.module) : "()";
    }
  } else operands = operand_types(printer, ins);
  return fmt::format(" : {} -> {}", param_list(std::move(operands), signature), result);
}

std::string operand_list(std::span<const std::string> operands) {
  return operands.empty() ? "" : fmt::format(" {}", fmt::join(operands, ", "));
}

std::vector<std::string> operand_texts(const Printer &printer, const Ins &ins) {
  std::vector<std::string> ret;
  for (const Ref arg : ins.args) {
    // Append the argument list to the callee, as in @f(%x).
    if (arg.kind == RefKind::Call && !ret.empty()) ret.back() += to_string(printer, arg);
    else if (arg) ret.push_back(to_string(printer, arg));
  }
  return ret;
}

std::string to_string(const Printer &printer, const Ins &ins) {
  const auto result = ins.to ? to_string(printer, ins.to) + " = " : "";
  const std::vector<std::string> operands = operand_texts(printer, ins);
  return fmt::format("  {}{}{}{}{}\n", result, operation_text(printer, ins), operand_list(operands),
                     attributes(printer, ins), trailing_type(printer, ins));
}

// Returns ^name, or a marker for a Block missing from the function.
std::string block_label(const Printer &printer, const Block *block) {
  return printer.fn.is_valid(block) ? "^" + printer.block_names[block->id] : unlinked_block;
}

// Returns text such as ^loop(%x).
std::string to_string(const Printer &printer, const BlockCall &successor) {
  const auto args = successor.args.empty() ? "" : ref_list(printer, successor.args);
  return block_label(printer, successor.block) + args;
}

// Returns text such as [1: ^a, -5: ^b(%y)], with a marker in place of a missing case value or successor.
std::string case_list(const Printer &printer, const Terminator &terminator) {
  const std::size_t first_case =
      std::min<std::size_t>(terminator_info(terminator.op).successor_count, terminator.successors.size());
  const std::span<const BlockCall> cases = std::span{terminator.successors}.subspan(first_case);
  std::vector<std::string> items;
  for (std::size_t i = 0; i < std::max(cases.size(), terminator.case_values.size()); ++i) {
    const auto value = i < terminator.case_values.size() ? std::to_string(terminator.case_values[i]) : null_value;
    items.push_back(fmt::format("{}: {}", value, i < cases.size() ? to_string(printer, cases[i]) : unlinked_block));
  }
  return fmt::format("[{}]", fmt::join(items, ", "));
}

// Returns text such as cmp.slt %a, %b : (i16, i16).
std::string comparison_text(const Printer &printer, const Terminator &terminator) {
  const Ins compare = terminator.comparison_ins();
  return fmt::format("{}{} : ({})", operation_text(printer, compare), operand_list(operand_texts(printer, compare)),
                     fmt::join(operand_types(printer, compare), ", "));
}

// The parser must reject the text of a terminator with a missing or unused field.
std::string to_string(const Printer &printer, const Terminator &terminator) {
  const TerminatorInfo &info = terminator_info(terminator.op);
  std::vector<std::string> operands;
  if (terminator.has_comparison()) operands.push_back(comparison_text(printer, terminator));
  else if (terminator.arg || terminator.rhs) {
    operands.push_back(terminator.arg ? to_string(printer, terminator.arg) : null_value);
    if (terminator.rhs) operands.push_back(to_string(printer, terminator.rhs));
  }
  for (std::size_t i = 0; i < info.successor_count; ++i)
    operands.push_back(i < terminator.successors.size() ? to_string(printer, terminator.successors[i])
                                                        : unlinked_block);
  if (info.has_cases || terminator.successors.size() > info.successor_count || !terminator.case_values.empty())
    operands.push_back(case_list(printer, terminator));
  const auto location = location_entry(printer, terminator.location);
  return fmt::format("  {}{}{}\n", terminator.op == TerminatorOp::None ? null_value : info.name, operand_list(operands),
                     location.empty() ? "" : " " + dictionary(std::array{location}));
}

std::string typed_param(std::string_view name, std::string_view type) { return fmt::format("{}: {}", name, type); }

std::string to_string(const Printer &printer, const Block &block) {
  std::vector<std::string> params;
  // Omit the entry block's parameters, since the define line lists them.
  if (&block != printer.fn.entry())
    for (const TmpID param : block.params)
      params.push_back(typed_param(to_string(printer, Ref::tmp(param)), tmp_type(printer, Ref::tmp(param))));
  const auto list = params.empty() ? "" : fmt::format("({})", fmt::join(params, ", "));
  auto ret = fmt::format("{}{}:\n", block_label(printer, &block), list);
  for (const Ins &ins : block.ins) ret += to_string(printer, ins);
  return ret + to_string(printer, block.terminator);
}

// Returns the keyword and a space, or nothing for External.
std::string_view linkage_prefix(Linkage linkage) {
  switch (linkage) {
  case Linkage::Internal: return "internal ";
  case Linkage::External: break;
  case Linkage::Common: return "common ";
  case Linkage::AvailableExternally: return "available_externally ";
  }
  return "";
}

// Returns " -> type", or an empty string if there is no result.
std::string result_arrow(const AbiParam &result, const Module &module) {
  return result.type.bits ? fmt::format(" -> {}", result_text(result, module)) : "";
}

std::string declare_line(const Declaration &declaration, const Module &module) {
  const Signature &signature = declaration.signature;
  auto params = param_types(signature, module);
  const auto name = global_name(module.names.text(declaration.name));
  return fmt::format("declare {}{}{}\n", name, param_list(std::move(params), signature),
                     result_arrow(signature.result, module));
}

void section_entries(std::vector<std::string> &entries, const Section &section, const Module &module) {
  if (const auto name = module.names.text(section.name); !name.empty())
    entries.push_back(fmt::format("section = {}", string_literal(name)));
  if (const auto flags = module.names.text(section.flags); !flags.empty())
    entries.push_back(fmt::format("section_flags = {}", string_literal(flags)));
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

std::string type_line(TypeID id, const Module &module) {
  const AggregateType &type = module.types[id.value];
  std::vector<std::string> fields;
  for (const Field &field : type.fields) fields.push_back(to_string(field, module));
  const auto attributes = type.declared_alignment == 1
                              ? ""
                              : " " + dictionary(std::array{fmt::format("align = {}", type.declared_alignment)});
  return fmt::format("{} = {{ {} }}{}\n", type_name(id, module), fmt::join(fields, ", "), attributes);
}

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

// Returns text such as %x: s8 for each parameter.
std::vector<std::string> named_params(const Printer &printer) {
  const Function &fn = printer.fn;
  std::vector<std::string> ret;
  const Block *entry = fn.entry();
  const std::size_t block_param_count = entry ? entry->params.size() : 0;
  const std::size_t signature_param_count = fn.signature.params.size();
  // In a malformed function, the entry block and the signature may have different numbers of parameters.
  for (std::size_t i = 0; i < std::max(block_param_count, signature_param_count); ++i) {
    const std::string param_name = i < block_param_count ? to_string(printer, Ref::tmp(entry->params[i])) : null_value;
    const std::string param_type =
        i < signature_param_count ? to_string(fn.signature.params[i], printer.module) : null_type;
    ret.push_back(typed_param(param_name, param_type));
  }
  return ret;
}

// Returns text such as [[8, 4], [4, 4, 0]].
std::string stack_slot_list(std::span<const StackSlot> stack_slots) {
  const auto text = [](const StackSlot &slot) {
    const auto offset = slot.entry_offset ? fmt::format(", {}", *slot.entry_offset) : std::string{};
    return fmt::format("[{}, {}{}]", slot.size, slot.alignment, offset);
  };
  return fmt::format("[{}]", fmt::join(stack_slots | std::views::drop(1) | std::views::transform(text), ", "));
}

std::string define_line(const Printer &printer) {
  const Function &fn = printer.fn;
  auto params =
      is_machine_form(printer.module.form) ? param_types(fn.signature, printer.module) : named_params(printer);
  std::vector<std::string> entries;
  if (fn.is_noinline) entries.emplace_back("noinline");
  section_entries(entries, fn.section, printer.module);
  if (fn.stack_slots.size() > 1) entries.push_back(fmt::format("stack = {}", stack_slot_list(fn.stack_slots)));
  const auto function_attributes = entries.empty() ? "" : " attributes " + dictionary(entries);

  const auto name = global_name(printer.module.names.text(fn.name));
  return fmt::format("define {}{}{}{}{} {{\n", linkage_prefix(fn.linkage), name,
                     param_list(std::move(params), fn.signature), result_arrow(fn.signature.result, printer.module),
                     function_attributes);
}
} // namespace

std::string to_string(const Function &fn, const Module &module, const support::SourceFileTable &sources,
                      PrintOptions options) {
  const Printer printer{fn, module, sources, options, tmp_names(fn, module), block_names(fn, module)};
  std::vector<std::string> blocks;
  for (const Block *block : fn.blocks)
    blocks.push_back(block ? to_string(printer, *block) : fmt::format("{}\n", unlinked_block));
  return fmt::format("{}{}}}\n", define_line(printer), fmt::join(blocks, "\n"));
}

std::string module_preamble(const Module &module) {
  std::vector<std::string> items;
  std::string header;
  if (const auto target = data_layout_name(module.subtarget.layout); !target.empty())
    header = fmt::format("target {}\n", target);
  if (module.form != TACForm::NonSSA) header += fmt::format("form {}\n", to_string(module.form));
  if (!header.empty()) items.push_back(std::move(header));
  std::string types;
  for (u32 i = 1; i < module.types.size(); ++i) types += type_line(TypeID{i}, module);
  if (!types.empty()) items.push_back(std::move(types));
  std::string declarations;
  for (const Declaration &declaration : module.declarations) declarations += declare_line(declaration, module);
  if (!declarations.empty()) items.push_back(std::move(declarations));
  std::string definitions;
  for (const DataDefinition &data : module.data) definitions += data_line(data, module);
  if (!definitions.empty()) items.push_back(std::move(definitions));
  return fmt::format("{}", fmt::join(items, "\n"));
}

std::string to_string(const Module &module, const support::SourceFileTable &sources, PrintOptions options) {
  std::vector<std::string> items;
  if (auto preamble = module_preamble(module); !preamble.empty()) items.push_back(std::move(preamble));
  for (const auto &fn : module.functions) items.push_back(to_string(*fn, module, sources, options));
  return fmt::format("{}", fmt::join(items, "\n"));
}

} // namespace pepp::tc::tac
