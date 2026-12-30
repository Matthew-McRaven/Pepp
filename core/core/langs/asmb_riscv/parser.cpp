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

#include "core/langs/asmb_riscv/parser.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <expected>
#include <fmt/ranges.h>
#include <optional>
#include <utility>
#include "core/arch/riscv/asmb/rv_directives.hpp"
#include "core/arch/riscv/isa/rv_extensions.hpp"
#include "core/arch/riscv/isa/rv_instruction_list.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/formats/elf/riscv_attributes.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/langs/asmb_riscv/lexer.hpp"
#include "core/langs/asmb_riscv/object_code.hpp"
#include "core/langs/asmb_riscv/pseudo_instructions.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
namespace expr = pepp::tc::expr;
using pepp::tc::asmb::NullaryError;
using pepp::tc::asmb::ParserError;
using pepp::tc::asmb::UnaryError;

using Category = expr::Function::Category;
constexpr std::array value_parameter{expr::Function::Parameter::Value};
constexpr std::array symbol_parameter{expr::Function::Parameter::Symbol};
constexpr std::array value_if_constant_parameter{expr::Function::Parameter::ValueIfConstant};

// The upper 20 bits shifted into the lower 20 bits. Must add +0x800.
// e.g., 0x12345FFF. Without addition, lo=0xFFF, hi=x012345000
// lo is sign extend to 0xFFFF'FFFF, so a lui/addi pair would compute 12344FFF
// So we need to round hi up when lo is negative (bit 11 / 0x800)is set.
std::expected<expr::Value, expr::NullaryError> hi20(std::span<const expr::Argument> arguments, expr::Type) {
  const auto x = std::get<expr::Value>(arguments[0]);
  return expr::Value{(((x.bits & 0xFFFF'FFFF) + 0x800) >> 12) & 0xF'FFFF, {32, expr::Signedness::Unsigned}};
}
expr::Type hi_type(std::span<const expr::Type>, expr::Type) { return {32, expr::Signedness::Unsigned}; }

// Sign-extended lower 12 bits.
std::expected<expr::Value, expr::NullaryError> lo12(std::span<const expr::Argument> arguments, expr::Type) {
  const auto x = std::get<expr::Value>(arguments[0]);
  // branch-free sign extension of 12-bit quantity to 32-bits.
  const auto sign_extended = (((x.bits & 0xFFF) ^ 0x800) - 0x800);
  return expr::Value{sign_extended & 0xFFFF'FFFF, {32, expr::Signedness::Signed}};
}
expr::Type lo_type(std::span<const expr::Type>, expr::Type) { return {32, expr::Signedness::Signed}; }

// 1 if the symbol has been defined before this point, else 0.
std::expected<expr::Value, expr::NullaryError> defined(std::span<const expr::Argument> arguments,
                                                       expr::Type default_type) {
  const auto &symbol = std::get<expr::EvaluatedSymbol>(arguments[0]);
  const bool is_defined = symbol.state != pepp::core::symbol::DefinitionState::Undefined;
  return expr::Value{is_defined, {default_type.bits, expr::Signedness::Signed}};
}

// 1 if the expression is constant right now, else 0.
std::expected<expr::Value, expr::NullaryError> constant(std::span<const expr::Argument> arguments,
                                                        expr::Type default_type) {
  const bool is_constant = std::get<std::optional<expr::Value>>(arguments[0]).has_value();
  return expr::Value{is_constant, {default_type.bits, expr::Signedness::Signed}};
}

// Bits needed to hold the value, counting a sign bit only if it is negative. e.g., 0xFFFFFFFF and -0x80000000 need 32.
std::expected<expr::Value, expr::NullaryError> bitwidth(std::span<const expr::Argument> arguments,
                                                        expr::Type default_type) {
  const auto x = std::get<expr::Value>(arguments[0]);
  const bool negative = x.type.sign == expr::Signedness::Signed && x.as_signed() < 0;
  const u64 width = negative ? bits::signed_bitcount(x.as_signed()) : bits::unsigned_bitcount(x.bits);
  return expr::Value{width, {default_type.bits, expr::Signedness::Signed}};
}
expr::Type bitwidth_type(std::span<const expr::Type>, expr::Type default_type) {
  return {default_type.bits, expr::Signedness::Signed};
}

const std::array<expr::Function, 8> functions{{
    // Relocation modifiers
    {"%hi", Category::ConstExpr, value_parameter, hi20, hi_type},
    {"%lo", Category::ConstExpr, value_parameter, lo12, lo_type},
    {"%pcrel_hi", Category::NonConstExpr, value_parameter, nullptr, hi_type},
    {"%pcrel_lo", Category::NonConstExpr, value_parameter, nullptr, lo_type},
    {"%call_plt", Category::NonConstExpr, value_parameter, nullptr, hi_type},
    // Constant-evaluated functions needed to implement pseudo-instructions as macros.
    {"%defined", Category::ConstEval, symbol_parameter, defined, nullptr},
    {"%constant", Category::ConstEval, value_if_constant_parameter, constant, nullptr},
    {"%bitwidth", Category::ConstExpr, value_parameter, bitwidth, bitwidth_type},
}};

// `.` is the location counter, .L<name> a local label, and %name a relocation modifier.
const expr::Options options{.default_type = {32, expr::Signedness::Signed},
                            .identifiers = expr::Options::Identifiers::Gas,
                            .percent_identifiers = true,
                            .functions = functions};

} // namespace

pepp::tc::asmb_riscv::Parser::Parser(asmb::Context &ctx, support::SeekableData &&data, support::SourceFileID file)
    : asmb::Parser(ctx, std::move(data), {.lexer = lexer_options(), .expressions = options}, file) {
  insert_pseudo_instructions(*_macros);
}

namespace {
using D = riscv::Operand::Destination;

// What error should be returned if a field is expected but not present?
NullaryError expected_error(D destination) {
  switch (destination) {
  case D::RD: return NullaryError::Operand_ExpectedRD;
  case D::RS: [[fallthrough]];
  case D::RS1: return NullaryError::Operand_ExpectedRS1;
  case D::RS2: return NullaryError::Operand_ExpectedRS2;
  case D::IMM: [[fallthrough]];
  case D::SHAMT: return NullaryError::Operand_ExpectedImm;
  case D::PRED: [[fallthrough]];
  case D::SUCC: [[fallthrough]];
  case D::Invalid: break;
  }
  return NullaryError::Operand_ExpectedIdentNumeric;
}

// N
void store_value(pepp::tc::asmb_riscv::ParsedOperands &values, D destination, u8 v) {
  switch (destination) {
  case D::RD: values.rd = v; break;
  // RS is the lone source of a two-operand pseudo, occupying the RS1 position.
  case D::RS: [[fallthrough]];
  case D::RS1: values.rs1 = v; break;
  case D::RS2: values.rs2 = v; break;
  case D::PRED: values.pred = v; break;
  case D::SUCC: values.succ = v; break;
  case D::IMM: [[fallthrough]];
  case D::SHAMT: [[fallthrough]];
  case D::Invalid: throw std::logic_error("Unreachable path on store_value");
  }
}

} // namespace

namespace {
// A register written as an identifier, or in parentheses for loads and stores. Do not reference identifier in symtab.
std::optional<u8> register_of(const pepp::tc::expr::Tree &tree, bool parenthesized) {
  namespace expr = pepp::tc::expr;
  const auto &kinds = tree.kinds();
  const bool shaped = parenthesized ? kinds.size() == 2 && kinds[1] == expr::Kind::Parens : kinds.size() == 1;
  if (const auto *identifier = std::get_if<expr::Identifier>(&tree[0]); shaped && identifier)
    return riscv::parse_register(identifier->name);
  return std::nullopt;
}

// A fence's predecessor or successor set, written as e.g. iorw, or as 0.
std::optional<u8> fence_ordering_of(const pepp::tc::expr::Tree &tree) {
  namespace expr = pepp::tc::expr;
  if (tree.kinds().size() != 1) return std::nullopt;
  else if (const auto *identifier = std::get_if<expr::Identifier>(&tree[0]))
    return riscv::parse_fence_ordering(bits::to_lower(identifier->name));
  else if (const auto *integer = std::get_if<expr::Integer>(&tree[0]); integer && integer->value == 0) return 0;
  return std::nullopt;
}

// Why the operands do not fit a pattern, or nullopt if they do. Lowers nothing, so the symbol table is unchanged.
std::optional<NullaryError> mismatch(const riscv::MnemonicDescriptor &desc,
                                     std::span<const pepp::tc::asmb_riscv::Operand> ops) {
  using OT = riscv::Operand::Type;
  const auto operands = desc.operands();
  std::size_t next = 0, previous = 0;
  for (std::size_t i = 0; i < operands.size(); ++i) {
    const auto &operand = operands[i];
    if (next == ops.size()) return expected_error(operand.destination);
    // Operands are comma-separated unless the descriptor says otherwise.
    if (const bool comma = ops[next].comma_before; next > 0 && comma != desc.comma_after(previous))
      return comma ? expected_error(operand.destination) : NullaryError::Token_MissingComma;
    const auto &tree = ops[next].expression->tree;
    if (operand.type == OT::Register && !register_of(tree, false)) return expected_error(operand.destination);
    else if (operand.type == OT::ParenthesizedRegister && !register_of(tree, true))
      return expected_error(operand.destination);
    else if (operand.type == OT::Fence && !fence_ordering_of(tree)) return NullaryError::Operand_ExpectedFenceOrdering;
    previous = i, next++;
  }
  if (next != ops.size()) return NullaryError::Token_MissingNewline;
  return std::nullopt;
}

// Returns the expression `0`.
std::shared_ptr<const expr::Parsed> make_zero() {
  expr::Parsed ret{.locations = {{}}};
  ret.tree.add(expr::Integer{});
  return std::make_shared<const expr::Parsed>(std::move(ret));
}
} // namespace

std::vector<pepp::tc::asmb_riscv::Operand> pepp::tc::asmb_riscv::Parser::parse_operands() {
  std::vector<Operand> ret;
  bool comma = false;
  // Try an expression before a comma, so that the lexer never lexes an operand's text. An operand may also follow the
  // previous one without a comma, as (x3) does in 0(x3).
  while (true) {
    if (auto expression = parse_expression(); expression) {
      // An omitted offset is zero (e.g., `lw a0, (a1)`).
      if (comma && register_of(expression->tree, true)) ret.push_back({make_zero(), std::exchange(comma, false)});
      ret.push_back({std::move(expression), std::exchange(comma, false)});
    } else if (!comma && match_punct(active_cursor(), lex::Punct::Comma)) comma = true;
    else break;
  }
  if (comma) throw error(NullaryError::Operand_ExpectedIdentNumeric);
  return ret;
}

pepp::tc::asmb_riscv::IntegerInstruction *
pepp::tc::asmb_riscv::Parser::match_alternative(const riscv::Mnemonic &entry, std::span<const Operand> ops) {
  using OT = riscv::Operand::Type;
  ParsedOperands values;
  std::size_t next = 0;
  for (const auto &operand : entry.mn.operands()) {
    const auto &expression = *ops[next++].expression;
    switch (operand.type) {
    case OT::Register: [[fallthrough]];
    case OT::ParenthesizedRegister: {
      const bool parenthesized = operand.type == OT::ParenthesizedRegister;
      store_value(values, operand.destination, *register_of(expression.tree, parenthesized));
      break;
    }
    case OT::Fence: store_value(values, operand.destination, *fence_ordering_of(expression.tree)); break;
    case OT::Immediate: values.imm = lower(expression); break;
    default: break;
    }
  }
  // Returns nullptr for an INVALID mnemonic.
  return make_instruction(_ctx, entry.name, entry.mn, values);
}

namespace {
// The largest exponent accepted by GNU as.
constexpr u64 max_alignment_exponent = 31;
} // namespace

pepp::tc::MachineIR *pepp::tc::asmb_riscv::Parser::parse_directive(OptionalSymbol symbol) {
  auto &cursor = active_cursor();
  auto dot = match(cursor, asmb::Category::Directive);
  if (!dot) return nullptr;
  auto dot_str = bits::to_upper(dot->text);
  const auto directive = riscv::parse_directive(dot_str);
  if (!directive) throw error(UnaryError::Directive_Invalid, dot_str);

  using D = riscv::Directive;
  switch (*directive) {
  case D::P2ALIGN: {
    const Argument exponent{parse_numeric_argument()};
    if (exponent.immediate_value() > max_alignment_exponent) throw error(NullaryError::Alignment_TooLarge);
    return _ctx.make_line<AlignDirective>(AlignDirective::Which::Pow2, exponent);
  }
  case D::BALIGN: {
    const Argument alignment{parse_numeric_argument()};
    const u64 bytes = alignment.immediate_value();
    if (bytes != 0 && !std::has_single_bit(bytes)) throw error(NullaryError::Alignment_NotPowerOfTwo);
    return _ctx.make_line<AlignDirective>(AlignDirective::Which::ByteCount, alignment);
  }
  case D::GLOBAL: [[fallthrough]];
  case D::HIDDEN: [[fallthrough]];
  case D::LOCAL: [[fallthrough]];
  case D::WEAK: {
    auto arg = parse_identifier_argument();
    const auto entry = entry_of(arg);
    SymbolDirective::Which w;
    if (*directive == D::GLOBAL) {
      w = SymbolDirective::Which::Global;
      entry->binding = pepp::core::symbol::Binding::Global;
    } else if (*directive == D::HIDDEN) {
      w = SymbolDirective::Which::Hidden;
      entry->visibility = pepp::core::symbol::Visibility::Hidden;
    } else if (*directive == D::LOCAL) {
      w = SymbolDirective::Which::Local;
      entry->binding = pepp::core::symbol::Binding::Local;
    } else {
      w = SymbolDirective::Which::Weak;
      entry->binding = pepp::core::symbol::Binding::Weak;
    }

    return _ctx.make_line<SymbolDirective>(w, Argument{arg});
  }

  case D::ASCII: return parse_ascii();
  case D::ASCIZ: {
    const auto text = std::string{parse_string_argument()} + '\0';
    const Argument arg{decode_string(text)};
    return _ctx.make_line<LiteralDirective>(LiteralDirective::Which::ASCII, arg);
  }
  case D::BLOCK: return parse_block();
  case D::BYTE: return parse_literal(LiteralDirective::Which::Byte1);
  case D::HALF: return parse_literal(LiteralDirective::Which::Byte2);
  case D::WORD: return parse_literal(LiteralDirective::Which::Byte4);
  case D::EQUATE: return parse_equate(symbol);
  case D::IF: return parse_if(symbol);
  case D::ELSEIF: return parse_elseif(symbol);
  case D::ELSE: return parse_else(symbol);
  case D::ENDIF: return parse_endif(symbol);
  case D::USER_ERROR: throw error(UnaryError::Directive_UserError, parse_string_argument());
  case D::MACRO: return parse_macro_definition();
  case D::ENDM: throw error(NullaryError::Macro_UnmatchedEndm);
  case D::ORG: return parse_org(symbol);
  case D::SECTION: return parse_section(symbol);
  case D::FILE: return parse_file(symbol);
  case D::LOC: return parse_loc(symbol);
  case D::SIZE: return parse_size(symbol);
  case D::TEXT: return select_section(".text");
  case D::OPTION: return parse_option(symbol);
  case D::ATTRIBUTE: return parse_attribute(symbol);
  case D::IDENT: return parse_ident(symbol);
  case D::COMM: return parse_common(symbol);
  case D::TYPE: return parse_type(symbol);
  case D::BSS: return select_section(".bss");
  case D::RODATA: return select_section(".rodata");
  case D::DATA: return select_section(".data");
  }
  throw std::logic_error("parse_directive: unhandled directive");
}

namespace {
// Returns the text without any enclosing quotes.
std::string_view unquoted(std::string_view text) {
  const bool quoted = text.size() >= 2 && text.front() == '"' && text.back() == '"';
  return quoted ? text.substr(1, text.size() - 2) : text;
}

// Returns nullopt for an unknown letter. Also accepts r and z, which GNU as lacks.
std::optional<pepp::tc::SectionFlags::Flags> read_section_flags(std::string_view letters) {
  pepp::tc::SectionFlags::Flags ret{.alloc = false};
  for (const char letter : letters) {
    switch (letter) {
    case 'a': [[fallthrough]];
    case 'r': ret.r = ret.alloc = true; break;
    case 'w': ret.w = true; break;
    case 'x': ret.x = true; break;
    case 'z': ret.z = true; break;
    // A linker may merge the entries of the section, but need not.
    case 'M': [[fallthrough]];
    case 'S': break;
    default: return std::nullopt;
    }
  }
  return ret;
}

// Returns the name in a section or symbol type, written as @name, %name or "name".
std::string_view read_type_name(std::string_view type) {
  if (type.starts_with('@') || type.starts_with('%')) return type.substr(1);
  return unquoted(type);
}

// Returns true for @nobits, false for @progbits, and nullopt for any other type.
std::optional<bool> read_nobits(std::string_view type) {
  type = read_type_name(type);
  if (type == "nobits") return true;
  return type == "progbits" ? std::optional(false) : std::nullopt;
}
} // namespace

pepp::tc::SectionDirective *pepp::tc::asmb_riscv::Parser::select_section(std::string_view name) {
  // As in GNU as, a section with an ordinary name has no flags by default.
  const auto flags = special_section_flags(name).value_or(SectionFlags({.alloc = false}));
  const auto section = _section_flags.try_emplace(std::string(name), flags).first;
  return _ctx.make_line<SectionDirective>(Identifier(_ctx.arena().copy_text(name)), section->second);
}

pepp::tc::MachineIR *pepp::tc::asmb_riscv::Parser::parse_section(OptionalSymbol symbol) {
  const auto arguments = split_remaining_arguments();
  const auto name = arguments.empty() ? std::string_view{} : unquoted(arguments[0]);
  if (name.empty()) throw error(NullaryError::Section_MissingName);
  else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  else if (arguments.size() == 1) return select_section(name);

  auto flags = read_section_flags(unquoted(arguments[1]));
  if (!flags) throw error(UnaryError::Section_UnknownFlag, arguments[1]);
  if (arguments.size() > 2) {
    const auto nobits = read_nobits(arguments[2]);
    if (!nobits) throw error(UnaryError::Section_UnknownType, arguments[2]);
    flags->z = *nobits;
  } else if (const auto special = special_section_flags(name); special) flags->z |= special->z;
  _section_flags.try_emplace(std::string(name), *flags);
  return _ctx.make_line<SectionDirective>(Identifier(_ctx.arena().copy_text(name)), *flags);
}

namespace {
struct TypeArgument {
  std::string_view name;
  pepp::tc::asmb_riscv::SymbolDirective::Which which;
  pepp::core::symbol::Type type;
};
constexpr auto symbol_types = std::to_array<TypeArgument>({
    {"function", pepp::tc::asmb_riscv::SymbolDirective::Which::Function, pepp::core::symbol::Type::Code},
    {"object", pepp::tc::asmb_riscv::SymbolDirective::Which::Object, pepp::core::symbol::Type::Object},
    {"notype", pepp::tc::asmb_riscv::SymbolDirective::Which::NoType, pepp::core::symbol::Type::Empty},
    {"STT_FUNC", pepp::tc::asmb_riscv::SymbolDirective::Which::Function, pepp::core::symbol::Type::Code},
    {"STT_OBJECT", pepp::tc::asmb_riscv::SymbolDirective::Which::Object, pepp::core::symbol::Type::Object},
    {"STT_NOTYPE", pepp::tc::asmb_riscv::SymbolDirective::Which::NoType, pepp::core::symbol::Type::Empty},
});
} // namespace

pepp::tc::MachineIR *pepp::tc::asmb_riscv::Parser::parse_type(OptionalSymbol symbol) {
  const auto name = parse_identifier_argument();
  if (!match_punct(active_cursor(), lex::Punct::Comma)) throw error(NullaryError::Token_MissingComma);
  else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  const auto arguments = split_remaining_arguments();
  const auto written = arguments.size() == 1 ? std::string_view(arguments[0]) : std::string_view{};
  const auto it = std::ranges::find(symbol_types, read_type_name(written), &TypeArgument::name);
  if (it == symbol_types.end()) throw error(UnaryError::Symbol_UnknownType, written);
  entry_of(name)->type = it->type;
  return _ctx.make_line<SymbolDirective>(it->which, Argument{name});
}

namespace {
// Options which cannot change the output, since the assembler writes no compressed, PIC or relaxable code.
constexpr auto accepted_options =
    std::to_array<std::string_view>({"nopic", "norelax", "norvc", "pop", "push", "relax"});
} // namespace

pepp::tc::MachineIR *pepp::tc::asmb_riscv::Parser::parse_option(OptionalSymbol symbol) {
  const auto arguments = split_remaining_arguments();
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  const auto option = fmt::format("{}", fmt::join(arguments, ", "));
  const auto it = std::ranges::find(accepted_options, option);
  if (it == accepted_options.end()) throw error(UnaryError::Option_Unsupported, option);
  return _ctx.make_line<OptionDirective>(*it);
}

namespace {
// The attribute names of GNU as, each with or without the prefix.
constexpr std::string_view attribute_prefix = "Tag_RISCV_";
constexpr auto attribute_names = std::to_array<std::pair<std::string_view, pepp::bts::RISCVAttributeTag>>({
    {"arch", pepp::bts::RISCVAttributeTag::Arch},
    {"priv_spec", pepp::bts::RISCVAttributeTag::PrivSpec},
    {"priv_spec_minor", pepp::bts::RISCVAttributeTag::PrivSpecMinor},
    {"priv_spec_revision", pepp::bts::RISCVAttributeTag::PrivSpecRevision},
    {"stack_align", pepp::bts::RISCVAttributeTag::StackAlign},
    {"unaligned_access", pepp::bts::RISCVAttributeTag::UnalignedAccess},
});

// Returns nullopt for an unknown name.
std::optional<u64> attribute_tag(std::string_view name) {
  if (name.starts_with(attribute_prefix)) name.remove_prefix(attribute_prefix.size());
  const auto it =
      std::ranges::find(attribute_names, name, &std::pair<std::string_view, pepp::bts::RISCVAttributeTag>::first);
  return it == attribute_names.end() ? std::nullopt : std::optional(bits::to_underlying(it->second));
}
} // namespace

pepp::tc::asmb_riscv::Parser::AttributeTag pepp::tc::asmb_riscv::Parser::parse_attribute_tag() {
  if (const auto word = match(active_cursor(), lex::TokenCategory::Identifier); word) {
    const auto tag = attribute_tag(word->text);
    if (!tag) throw error(UnaryError::Attribute_UnknownName, word->text);
    return {_ctx.arena().copy_text(word->text), *tag};
  }
  const u64 tag = parse_integer_constant();
  return {_ctx.arena().copy_text(std::to_string(tag)), tag};
}

pepp::tc::MachineIR *pepp::tc::asmb_riscv::Parser::parse_attribute(OptionalSymbol symbol) {
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  const auto [name, tag] = parse_attribute_tag();
  if (!match_punct(active_cursor(), lex::Punct::Comma)) throw error(NullaryError::Token_MissingComma);
  else if (tag % 2 == 0)
    return _ctx.make_line<AttributeDirective>(name, tag, asmb::Immediate{parse_integer_constant(), 4});

  const auto value = decode_string(parse_string_argument());
  if (tag == bits::to_underlying(bts::RISCVAttributeTag::Arch)) {
    if (const auto extensions = riscv::parse_isa_string(value.bytes); !extensions)
      throw error(UnaryError::Attribute_InvalidArch, riscv::to_string(extensions.error()));
  }
  return _ctx.make_line<AttributeDirective>(name, tag, value);
}

namespace {
// Returns GNU as's default alignment for a common symbol.
u32 default_common_alignment(u32 size) {
  static constexpr u32 maximum = 16;
  return size >= maximum ? maximum : std::bit_ceil(size);
}
} // namespace

pepp::tc::MachineIR *pepp::tc::asmb_riscv::Parser::parse_common(OptionalSymbol symbol) {
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  const auto name = parse_identifier_argument();
  if (!match_punct(active_cursor(), lex::Punct::Comma)) throw error(NullaryError::Token_MissingComma);
  const u32 size = parse_integer_constant();
  const bool aligned = match_punct(active_cursor(), lex::Punct::Comma) != nullptr;
  const u32 alignment = aligned ? parse_integer_constant() : default_common_alignment(size);
  if (alignment != 0 && !std::has_single_bit(alignment)) throw error(NullaryError::Alignment_NotPowerOfTwo);
  const auto entry = _symtab->define(entry_of(name)->name);
  return _ctx.make_line<CommonDirective>(entry.get(), size, std::max(alignment, 1u));
}

pepp::tc::MachineIR *pepp::tc::asmb_riscv::Parser::parse_equate(OptionalSymbol symbol) {
  using namespace pepp::core::symbol;
  if (!symbol) {
    symbol = _symtab->define(entry_of(parse_identifier_argument())->name);
    if (!match_punct(active_cursor(), lex::Punct::Comma)) throw error(NullaryError::Token_MissingComma);
  }
  auto &entry = **symbol;
  const auto arg = parse_argument();
  if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedInteger);
  else if (minimum_size(arg, *_symtab) > 4) throw error(NullaryError::Argument_Exceeded4Bytes);

  std::shared_ptr<AbstractValue> value;
  // A symbol may be a forward reference, but any other argument must be constant.
  if (const auto target = asmb::symbol_offset(arg, *_symtab); !target)
    value = std::make_shared<ConstantValue>(constant_value(arg, NullaryError::Argument_SymbolicEquate), 4);
  else if (&aliased_symbol(*target->symbol) == &entry) throw error(UnaryError::Equate_DefinitionLoop, entry.name);
  else value = std::make_shared<AliasValue>(4, target->symbol, target->addend);
  // A redefinition could close a loop of aliases, so leave it for split_to_sections() to reject.
  if (entry.is_singly_defined()) entry.value = value;
  return _ctx.make_line<EquateDirective>(SymbolDeclaration{&entry}, Argument{arg});
}

pepp::tc::MachineIR *pepp::tc::asmb_riscv::Parser::parse_ident(OptionalSymbol symbol) {
  const auto text = decode_string(parse_string_argument());
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  return _ctx.make_line<IdentDirective>(text);
}

pepp::tc::MachineIR *pepp::tc::asmb_riscv::Parser::parse_instruction(DiagnosticTable &diag) {
  auto &cursor = active_cursor();
  asmb::Cursor::Checkpoint cp(cursor);
  const auto name = match(cursor, lex::TokenCategory::Identifier);
  if (!name) return cp.rollback(), nullptr;

  // Determine if this matches an instruction and/or a macro.
  const auto text = std::string(name->text);
  auto lowered = text;
  bits::to_lower_inplace(lowered);
  const auto [first, last] = riscv::string_to_mnemonic.equal_range(lowered);
  // If there's an exact match for the macro name, prefer it over the lowercase of instructions.
  const auto macro_name = _macros->contains(text) ? text : lowered;
  const bool is_macro = _macros->contains(macro_name);
  if (first == last && !is_macro) return cp.rollback(), nullptr;
  // Argument parsing behaves slightly differently for instructions vs macros, so we may need to backtrack to this marker.
  asmb::Cursor::Checkpoint after_name(cursor);

  // Parse the operands once and try to match them against any possible candidate.
  // mismatch_error is set when there is at least one candidate and the most recent alternative reports an error.
  std::optional<ParserError> mismatch_error;
  if (first != last) {
    const auto ops = parse_operands();
    std::optional<NullaryError> problem;
    bool fit = false;
    for (auto candidate = first; candidate != last; ++candidate) {
      if (const auto why = mismatch(candidate->mn, ops)) problem = why;
      else if (fit = true; auto built = match_alternative(*candidate, ops)) return built;
    }
    // A pattern fit but could not be built, so report the name as an unrecognized token.
    if (fit) return cp.rollback(), nullptr;
    mismatch_error = error(*problem);
    // If the mnemonic is not also a macro name, this is an unambiguous failure.
    if (!is_macro) throw *mismatch_error;
  }

  after_name.rollback();
  return parse_macro_instantiation(diag, macro_name, text, mismatch_error);
}
