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
#include <array>
#include <bit>
#include <expected>
#include <utility>
#include "core/arch/riscv/asmb/rv_directives.hpp"
#include "core/arch/riscv/isa/rv_instruction_list.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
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

// Why the written operands do not fit a pattern, or nullopt if they do. Nothing is lowered, so trying a pattern has no
// effect on the symbol table.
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
} // namespace

std::vector<pepp::tc::asmb_riscv::Operand> pepp::tc::asmb_riscv::Parser::parse_operands() {
  std::vector<Operand> ret;
  bool comma = false;
  // Try an expression before a comma, so that the lexer never lexes an operand's text. An operand may also follow the
  // previous one without a comma, as (x3) does in 0(x3).
  while (true) {
    if (auto expression = parse_expression(); expression)
      ret.push_back({std::move(expression), std::exchange(comma, false)});
    else if (!comma && match_punct(active_cursor(), lex::Punct::Comma)) comma = true;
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
    const Argument arg{asmb::string_operand(_ctx.arena(), text)};
    return _ctx.make_line<LiteralDirective>(LiteralDirective::Which::ASCII, arg);
  }
  case D::BLOCK: return parse_block();
  case D::BYTE: return parse_literal(LiteralDirective::Which::Byte1);
  case D::HALF: return parse_literal(LiteralDirective::Which::Byte2);
  case D::WORD: return parse_literal(LiteralDirective::Which::Byte4);
  case D::EQUATE: {
    auto arg = parse_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedInteger);
    else if (minimum_size(arg, *_symtab) > 4) throw error(NullaryError::Argument_Exceeded4Bytes);
    else if (!symbol) throw error(NullaryError::SymbolDeclaration_Required);
    // Equates are assigned values as they are parsed. s:.EQUATE y creates an alias which may be a forward reference.
    // s: .EQUATE x+y requires that x and y be previously defined constants.
    if (const auto *reference = std::get_if<asmb::SymbolReference>(&arg)) {
      (*symbol)->value = std::make_shared<pepp::core::symbol::AliasValue>(4, reference->target.symbol);
    } else {
      const auto value = constant_value(arg, NullaryError::Argument_SymbolicEquate);
      (*symbol)->value = std::make_shared<pepp::core::symbol::ConstantValue>(value, 4);
    }
    return _ctx.make_line<EquateDirective>(SymbolDeclaration{symbol->get()}, Argument{arg});
  }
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
  case D::TEXT: return _ctx.make_line<SectionDirective>(Identifier(text_section.name), text_section.flags);
  case D::BSS: {
    static const std::string name = ".bss";
    SectionFlags flags({.r = true, .w = true, .z = true});
    return _ctx.make_line<SectionDirective>(Identifier(name), flags);
  }
  case D::RODATA: {
    static const std::string name = ".rodata";
    SectionFlags flags({.r = true});
    return _ctx.make_line<SectionDirective>(Identifier(name), flags);
  }
  case D::DATA: {
    static const std::string name = ".data";
    SectionFlags flags({.r = true, .w = true});
    return _ctx.make_line<SectionDirective>(Identifier(name), flags);
  }
  }
  throw std::logic_error("parse_directive: unhandled directive");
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
