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
#include <expected>
#include <utility>
#include "core/arch/riscv/isa/rv_instruction_list.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_linear/attr_comment.hpp"
#include "core/compile/ir_linear/attr_symbol.hpp"
#include "core/compile/ir_linear/line_comment.hpp"
#include "core/compile/ir_linear/line_dot.hpp"
#include "core/compile/ir_linear/line_empty.hpp"
#include "core/compile/ir_linear/line_macro.hpp"
#include "core/compile/ir_linear/line_symbol.hpp"
#include "core/compile/ir_value/expression.hpp"
#include "core/compile/ir_value/numeric.hpp"
#include "core/compile/ir_value/symbolic.hpp"
#include "core/compile/ir_value/text.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/langs/asmb_riscv/parser_error.hpp"
#include "core/langs/asmb_riscv/pseudo_instructions.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
namespace expr = pepp::tc::expr;

using Arguments = std::span<const expr::Argument>;
using Types = std::span<const expr::Type>;
using Category = expr::Function::Category;
constexpr std::array value_parameter{expr::Function::Parameter::Value};
constexpr std::array symbol_parameter{expr::Function::Parameter::Symbol};
constexpr std::array value_if_constant_parameter{expr::Function::Parameter::ValueIfConstant};

// The upper 20 bits shifted into the lower 20 bits. Must add +0x800.
// e.g., 0x12345FFF. Without addition, lo=0xFFF, hi=x012345000
// lo is sign extend to 0xFFFF'FFFF, so a lui/addi pair would compute 12344FFF
// So we need to round hi up when lo is negative (bit 11 / 0x800)is set.
std::expected<expr::Value, expr::NullaryError> hi20(Arguments arguments, expr::Type) {
  const auto x = std::get<expr::Value>(arguments[0]);
  return expr::Value{(((x.bits & 0xFFFF'FFFF) + 0x800) >> 12) & 0xF'FFFF, {32, expr::Signedness::Unsigned}};
}
expr::Type hi_type(Types, expr::Type) { return {32, expr::Signedness::Unsigned}; }

// Sign-extended lower 12 bits.
std::expected<expr::Value, expr::NullaryError> lo12(Arguments arguments, expr::Type) {
  const auto x = std::get<expr::Value>(arguments[0]);
  // branch-free sign extension of 12-bit quantity to 32-bits.
  const auto sign_extended = (((x.bits & 0xFFF) ^ 0x800) - 0x800);
  return expr::Value{sign_extended & 0xFFFF'FFFF, {32, expr::Signedness::Signed}};
}
expr::Type lo_type(Types, expr::Type) { return {32, expr::Signedness::Signed}; }

// 1 if the symbol has been defined before this point, else 0.
std::expected<expr::Value, expr::NullaryError> defined(Arguments arguments, expr::Type default_type) {
  const auto &symbol = std::get<expr::EvaluatedSymbol>(arguments[0]);
  const bool is_defined = symbol.state != pepp::core::symbol::DefinitionState::Undefined;
  return expr::Value{is_defined, {default_type.bits, expr::Signedness::Signed}};
}

// 1 if the expression is constant right now, else 0.
std::expected<expr::Value, expr::NullaryError> constant(Arguments arguments, expr::Type default_type) {
  const bool is_constant = std::get<std::optional<expr::Value>>(arguments[0]).has_value();
  return expr::Value{is_constant, {default_type.bits, expr::Signedness::Signed}};
}

// Bits needed to hold the value, counting a sign bit only if it is negative. e.g., 0xFFFFFFFF and -0x80000000 need 32.
std::expected<expr::Value, expr::NullaryError> bitwidth(Arguments arguments, expr::Type default_type) {
  const auto x = std::get<expr::Value>(arguments[0]);
  const bool negative = x.type.sign == expr::Signedness::Signed && x.as_signed() < 0;
  const u64 width = negative ? bits::signed_bitcount(x.as_signed()) : bits::unsigned_bitcount(x.bits);
  return expr::Value{width, {default_type.bits, expr::Signedness::Signed}};
}
expr::Type bitwidth_type(Types, expr::Type default_type) { return {default_type.bits, expr::Signedness::Signed}; }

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

// Conditionals choose which lines are parsed, so like equates they are evaluated as they are parsed.
bool condition_holds(pepp::ast::IRValue &arg, pepp::tc::support::LocationInterval location) {
  using pepp::tc::RISCVParserError;
  if (const auto value = pepp::tc::parser::equate_value(arg, location); !value)
    throw RISCVParserError(RISCVParserError::UnaryError::Expression_Invalid, value.error().message(),
                           value.error().location);
  else if (!*value) throw RISCVParserError(RISCVParserError::NullaryError::Conditional_NotConstant, location);
  else return (**value & bits::mask(4)) != 0;
}

pepp::tc::RISCVParserError conditional_error(pepp::tc::parser::Conditionals::Error error,
                                             pepp::tc::support::LocationInterval location) {
  using E = pepp::tc::parser::Conditionals::Error;
  using NE = pepp::tc::RISCVParserError::NullaryError;
  switch (error) {
  case E::UnmatchedElseif: return pepp::tc::RISCVParserError(NE::Conditional_UnmatchedElseif, location);
  case E::UnmatchedElse: return pepp::tc::RISCVParserError(NE::Conditional_UnmatchedElse, location);
  case E::MultipleElse: return pepp::tc::RISCVParserError(NE::Conditional_MultipleElse, location);
  case E::UnmatchedEndif: return pepp::tc::RISCVParserError(NE::Conditional_UnmatchedEndif, location);
  }
  PEPP_UNREACHABLE();
}

pepp::tc::RISCVParserError macro_error(const pepp::tc::parser::MacroCapture::Error &error) {
  using K = pepp::tc::parser::MacroCapture::Error::Kind;
  using RVPE = pepp::tc::RISCVParserError;
  switch (error.kind) {
  case K::MissingNewline: return RVPE(RVPE::NullaryError::Token_MissingNewline, error.location);
  case K::Unterminated: return RVPE(RVPE::NullaryError::Macro_Unterminated, error.location);
  case K::Redefinition: return RVPE(RVPE::UnaryError::Macro_Redefinition, error.macro, error.location);
  }
  PEPP_UNREACHABLE();
}

// Expansions nested deeper than this are assumed to recurse forever.
constexpr std::size_t max_expansion_depth = 4;

// RAII helper to prevent a macro expansion from sharing its host line's location counter.
struct Restore {
  std::shared_ptr<pepp::core::symbol::Entry> &slot, saved;
  ~Restore() { slot = std::move(saved); }
};

// Re-use existing location counter for this line if possible.
pepp::tc::expr::NameLocationCounter resolve_location_counter(pepp::core::symbol::LeafTable &symtab,
                                                             std::shared_ptr<pepp::core::symbol::Entry> &counter) {
  return [&symtab, &counter] {
    if (!counter) counter = symtab.location_counter();
    return std::string{counter->name};
  };
}
} // namespace

pepp::tc::parser::RISCVParser::RISCVParser(support::SeekableData &&data, std::shared_ptr<MacroRegistry> macros,
                                           support::SourceFileID file)
    : _root_lexer(std::make_shared<langs::RISCVLexer>(std::move(data), file)),
      _symtab(std::make_shared<pepp::core::symbol::LeafTable>(2)),
      _macros(macros ? std::move(macros) : std::make_shared<MacroRegistry>()) {
  riscv_insert_pseudo_instructions(*_macros);
  _lexer_stack.emplace(_root_lexer, std::make_shared<lex::AsmbCursor>(*_root_lexer));
}

std::shared_ptr<pepp::core::symbol::LeafTable> pepp::tc::parser::RISCVParser::symbol_table() const { return _symtab; }

pepp::tc::IRProgram pepp::tc::parser::RISCVParser::parse(DiagnosticTable &diag) { return do_parse(diag, std::nullopt); }

pepp::tc::IRProgram pepp::tc::parser::RISCVParser::do_parse(DiagnosticTable &diag,
                                                           std::optional<support::SourceLocation> root_loc) {
  auto &cursor = active_cursor();
  const auto &lexer = active_lexer();
  IRProgram lines;
  while (input_remains(cursor, lexer)) {
    try {
      if (auto line = statement(diag); line) lines.emplace_back(line);
    } catch (RISCVParserError &e) {
      synchronize();
      diag.add_message(root_loc.value_or(support::SourceLocation{lexer.file(), e.loc}), e.what(), Severity::Fatal);
    }
  }
  return lines;
}

std::shared_ptr<pepp::ast::IRValue> pepp::tc::parser::RISCVParser::argument() {
  auto &cursor = active_cursor();
  constexpr auto invalid = [](const expr::Error &error) {
    return RISCVParserError(RISCVParserError::UnaryError::Expression_Invalid, error.message(), error.location);
  };
  const auto location_counter = resolve_location_counter(*_symtab, _location_counter);
  const auto constant_of = pepp::ast::constants_of(_symtab, options.default_type);

  if (const auto expr =
          parse_expression(cursor, active_lexer(), _expressions, options, location_counter, constant_of);
      !expr)
    throw invalid(expr.error());
  else if (*expr) {
    if (const auto value = lower(**expr, _symtab, options.default_type, 4); !value) throw invalid(value.error());
    else return *value;
  } else if (auto maybeStr = match(cursor, lex::TokenCategory::String))
    return std::make_shared<pepp::ast::String>(std::string{maybeStr->text});
  else return nullptr;
}

std::shared_ptr<pepp::ast::IRValue> pepp::tc::parser::RISCVParser::numeric_argument() {
  auto arg = argument();
  return std::dynamic_pointer_cast<pepp::ast::Numeric>(arg);
}

std::shared_ptr<pepp::ast::IRValue> pepp::tc::parser::RISCVParser::hex_argument() {
  auto arg = argument();
  return std::dynamic_pointer_cast<pepp::ast::Hexadecimal>(arg);
}

std::shared_ptr<pepp::ast::Symbolic> pepp::tc::parser::RISCVParser::identifier_argument() {
  auto arg = argument();
  return std::dynamic_pointer_cast<pepp::ast::Symbolic>(arg);
}

namespace {
using D = riscv::Operand::Destination;
using E = pepp::tc::RISCVParserError::NullaryError;

// What error should be returned if a field is expected but not present?
E expected_error(D destination) {
  switch (destination) {
  case D::RD: return E::Argument_ExpectedRD;
  case D::RS: [[fallthrough]];
  case D::RS1: return E::Argument_ExpectedRS1;
  case D::RS2: return E::Argument_ExpectedRS2;
  case D::IMM: [[fallthrough]];
  case D::SHAMT: return E::Argument_ExpectedImm;
  case D::PRED: [[fallthrough]];
  case D::SUCC: [[fallthrough]];
  case D::Invalid: break;
  }
  return E::Argument_ExpectedIdentNumeric;
}

// N
void store_value(pepp::tc::ParsedOperands &values, D destination, u8 v) {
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
std::optional<E> mismatch(const riscv::MnemonicDescriptor &desc, std::span<const pepp::tc::parser::RISCVOperand> ops) {
  using OT = riscv::Operand::Type;
  const auto operands = desc.operands();
  std::size_t next = 0, previous = 0;
  for (std::size_t i = 0; i < operands.size(); ++i) {
    const auto &operand = operands[i];
    if (next == ops.size()) return expected_error(operand.destination);
    // Operands are comma-separated unless the descriptor says otherwise.
    if (const bool comma = ops[next].comma_before; next > 0 && comma != desc.comma_after(previous))
      return comma ? expected_error(operand.destination) : E::Token_MissingComma;
    const auto &tree = ops[next].expression->tree;
    if (operand.type == OT::Register && !register_of(tree, false)) return expected_error(operand.destination);
    else if (operand.type == OT::ParenthesizedRegister && !register_of(tree, true))
      return expected_error(operand.destination);
    else if (operand.type == OT::Fence && !fence_ordering_of(tree)) return E::Argument_ExpectedFenceOrdering;
    previous = i, next++;
  }
  if (next != ops.size()) return E::Token_MissingNewline;
  return std::nullopt;
}
} // namespace

std::vector<pepp::tc::parser::RISCVOperand> pepp::tc::parser::RISCVParser::mnemonic_operands() {
  auto &cursor = active_cursor();
  constexpr auto invalid = [](const expr::Error &error) {
    return RISCVParserError(RISCVParserError::UnaryError::Expression_Invalid, error.message(), error.location);
  };
  const auto location_counter = resolve_location_counter(*_symtab, _location_counter);
  const auto constant_of = pepp::ast::constants_of(_symtab, options.default_type);
  std::vector<RISCVOperand> ret;
  bool comma = false;
  // Try an expression before a comma, so that the lexer never lexes an operand's text. An operand may also follow the
  // previous one without a comma, as (x3) does in 0(x3).
  while (true) {
    if (const auto expr =
            parse_expression(cursor, active_lexer(), _expressions, options, location_counter, constant_of);
        !expr)
      throw invalid(expr.error());
    else if (*expr) ret.push_back({*expr, std::exchange(comma, false)});
    else if (!comma && match(cursor, lex::AsmbPunct::Comma)) comma = true;
    else break;
  }
  if (comma) throw RISCVParserError(E::Argument_ExpectedIdentNumeric, matched_interval(cursor));
  return ret;
}

std::shared_ptr<pepp::tc::IntegerInstruction>
pepp::tc::parser::RISCVParser::match_alternative(const riscv::Mnemonic &entry, std::span<const RISCVOperand> ops) {
  using RVPE = RISCVParserError;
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
    case OT::Immediate:
      if (auto value = lower(expression, _symtab, options.default_type, 4); !value)
        throw RVPE(RVPE::UnaryError::Expression_Invalid, value.error().message(), value.error().location);
      else values.imm = *value;
      break;
    default: break;
    }
  }
  // Null for INVALID.
  return make_instruction(entry.name, entry.mn, values);
}

namespace {
using DC = pepp::tc::DotCommands;
using LDC = pepp::tc::RISCVDotCommands;
static const auto dot_map = std::map<std::string, int>{
    {"ASCII", (int)DC::ASCII},
    {"ASCIZ", (int)LDC::ASCIZ},
    {"BALIGN", (int)LDC::ALIGN_BYTE},
    {"BLOCK", (int)DC::BLOCK},
    {"BYTE", (int)DC::BYTE},
    {"ELSE", (int)DC::ELSE},
    {"ELSEIF", (int)DC::ELSEIF},
    {"ENDIF", (int)DC::ENDIF},
    {"ENDM", (int)DC::END_MACRO},
    {"ERROR", (int)LDC::USER_ERROR},
    {"EQUATE", (int)DC::EQUATE},
    {"GLOBAL", (int)LDC::SYMBOL_GLOBAL},
    {"HALF", (int)DC::HALF},
    {"HIDDEN", (int)LDC::SYMBOL_HIDDEN},
    {"IF", (int)DC::IF},
    {"LOCAL", (int)LDC::SYMBOL_LOCAL},
    {"MACRO", (int)DC::INLINE_MACRO},
    {"ORG", (int)DC::ORG},
    {"P2ALIGN", (int)LDC::ALIGN_P2},
    {"SECTION", (int)DC::SECTION},
    {"WEAK", (int)LDC::SYMBOL_WEAK},
    {"WORD", (int)DC::WORD},
    // Aliases for .SECTION
    {"TEXT", (int)LDC::SECTION_TEXT},
    {"BSS", (int)LDC::SECTION_BSS},
    {"RODATA", (int)LDC::SECTION_RODATA},
    {"DATA", (int)LDC::SECTION_DATA},
    // Aliases for previous directives
    // On RISC-V targets, aligns are treated as powers-of-2 by default.
    {"ALIGN", {(int)LDC::ALIGN_P2}},
    {"EQU", (int)DC::EQUATE},
    {"GLOBL", (int)LDC::SYMBOL_GLOBAL},
    {"SET", (int)DC::EQUATE},
    {"SKIP", (int)DC::BLOCK},
    {"STRING", (int)LDC::ASCIZ},
    {"ZERO", (int)DC::BLOCK},
};
} // namespace

std::shared_ptr<pepp::tc::LinearIR> pepp::tc::parser::RISCVParser::pseudo(OptionalSymbol symbol) {
  auto &cursor = active_cursor();
  auto &lexer = active_lexer();
  using RVPE = RISCVParserError;
  auto dot = match(cursor, lex::AsmbCategory::Directive);
  if (!dot) return nullptr;
  auto dot_str = bits::to_upper(dot->text);
  auto it = dot_map.find(dot_str);
  if (it == dot_map.cend()) throw RVPE(RVPE::UnaryError::Dot_Invalid, dot_str, matched_interval(cursor));

  switch (it->second) {
  case (int)LDC::ALIGN_P2: [[fallthrough]];
  case (int)LDC::ALIGN_BYTE: {
    auto arg = numeric_argument();
    if (!arg) throw RVPE(RVPE::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
    u16 value;
    bits::span<u8> buf{(u8 *)&value, 2};
    (void)arg->serialize(buf, bits::hostOrder());
    DotAlign::Which w = (it->second == (int)LDC::ALIGN_P2) ? DotAlign::Which::Pow2 : DotAlign::Which::ByteCount;
    return std::make_shared<DotAlign>(w, Argument{arg});
  }
  case (int)LDC::SYMBOL_GLOBAL: [[fallthrough]];
  case (int)LDC::SYMBOL_HIDDEN: [[fallthrough]];
  case (int)LDC::SYMBOL_LOCAL: [[fallthrough]];
  case (int)LDC::SYMBOL_WEAK: {
    auto arg = identifier_argument();
    if (!arg) throw RVPE(RVPE::NullaryError::Argument_ExpectedIdentifier, matched_interval(cursor));
    DotSymbol::Which w;
    if (it->second == (int)LDC::SYMBOL_GLOBAL) {
      w = DotSymbol::Which::Global;
      arg->symbol()->binding = pepp::core::symbol::Binding::Global;
    } else if (it->second == (int)LDC::SYMBOL_HIDDEN) {
      w = DotSymbol::Which::Hidden;
      arg->symbol()->visibility = pepp::core::symbol::Visibility::Hidden;
    } else if (it->second == (int)LDC::SYMBOL_LOCAL) {
      w = DotSymbol::Which::Local;
      arg->symbol()->binding = pepp::core::symbol::Binding::Local;
    } else {
      w = DotSymbol::Which::Weak;
      arg->symbol()->binding = pepp::core::symbol::Binding::Weak;
    }

    return std::make_shared<DotSymbol>(w, Argument{arg});
  }

  case (int)DC::ASCII: {
    if (auto maybeStr = match(cursor, lex::TokenCategory::String); !maybeStr)
      throw RVPE(RVPE::NullaryError::Argument_ExpectedString, matched_interval(cursor));
    else {
      const auto asStr = std::string{maybeStr->text};
      Argument arg{std::make_shared<pepp::ast::String>(asStr)};
      return std::make_shared<DotLiteral>(DotLiteral::Which::ASCII, arg);
    }
  }
  case (int)LDC::ASCIZ: {
    if (auto maybeStr = match(cursor, lex::TokenCategory::String); !maybeStr)
      throw RVPE(RVPE::NullaryError::Argument_ExpectedString, matched_interval(cursor));
    else {
      const auto asStr = std::string{maybeStr->text} + '\0';
      Argument arg{std::make_shared<pepp::ast::String>(asStr)};
      return std::make_shared<DotLiteral>(DotLiteral::Which::ASCII, arg);
    }
  }
  case (int)DC::BLOCK: {
    auto arg = numeric_argument();
    if (!arg) throw RVPE(RVPE::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
    return std::make_shared<DotBlock>(Argument{arg});
  }
  case (int)DC::BYTE: {
    auto arg = argument();
    if (auto numeric = std::dynamic_pointer_cast<pepp::ast::Numeric>(arg); numeric) {
      return std::make_shared<DotLiteral>(DotLiteral::Which::Byte1, Argument{numeric});
    } else if (auto ident = std::dynamic_pointer_cast<pepp::ast::Symbolic>(arg); ident) {
      return std::make_shared<DotLiteral>(DotLiteral::Which::Byte1, Argument{ident});
    } else if (auto expression = std::dynamic_pointer_cast<pepp::ast::Expression>(arg); expression) {
      return std::make_shared<DotLiteral>(DotLiteral::Which::Byte1, Argument{expression});
    } else throw RVPE(RVPE::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
  }
  case (int)DC::HALF: {
    auto arg = argument();
    if (auto numeric = std::dynamic_pointer_cast<pepp::ast::Numeric>(arg); numeric) {
      return std::make_shared<DotLiteral>(DotLiteral::Which::Byte2, Argument{numeric});
    } else if (auto ident = std::dynamic_pointer_cast<pepp::ast::Symbolic>(arg); ident) {
      return std::make_shared<DotLiteral>(DotLiteral::Which::Byte2, Argument{ident});
    } else if (auto expression = std::dynamic_pointer_cast<pepp::ast::Expression>(arg); expression) {
      return std::make_shared<DotLiteral>(DotLiteral::Which::Byte2, Argument{expression});
    } else throw RVPE(RVPE::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
  }
  case (int)DC::WORD: {
    auto arg = argument();
    if (auto numeric = std::dynamic_pointer_cast<pepp::ast::Numeric>(arg); numeric) {
      return std::make_shared<DotLiteral>(DotLiteral::Which::Byte4, Argument{numeric});
    } else if (auto ident = std::dynamic_pointer_cast<pepp::ast::Symbolic>(arg); ident) {
      return std::make_shared<DotLiteral>(DotLiteral::Which::Byte4, Argument{ident});
    } else if (auto expression = std::dynamic_pointer_cast<pepp::ast::Expression>(arg); expression) {
      return std::make_shared<DotLiteral>(DotLiteral::Which::Byte4, Argument{expression});
    } else throw RVPE(RVPE::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
  }
  case (int)DC::EQUATE: {
    auto arg = argument();
    if (!arg) throw RVPE(RVPE::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
    else if (arg->minimum_size() > 4) throw RVPE(RVPE::NullaryError::Argument_Exceeded4Bytes, matched_interval(cursor));
    else if (!symbol) throw RVPE(RVPE::NullaryError::SymbolDeclaration_Required, matched_interval(cursor));
    // Equates are assigned values as they are parsed. s:.EQUATE y creates an alias which may be a forward reference.
    // s: .EQUATE x+y requires that x and y be previously defined constants.
    if (auto symbolic = std::dynamic_pointer_cast<pepp::ast::Symbolic>(arg)) {
      (*symbol)->value = std::make_shared<pepp::core::symbol::AliasValue>(4, symbolic->symbol());
    } else if (const auto value = equate_value(*arg, matched_interval(cursor)); !value) {
      throw RVPE(RVPE::UnaryError::Expression_Invalid, value.error().message(), value.error().location);
    } else if (!*value) {
      throw RVPE(RVPE::NullaryError::Argument_SymbolicEquate, matched_interval(cursor));
    } else {
      (*symbol)->value = std::make_shared<pepp::core::symbol::ConstantValue>(
          bits::MaskedBits{.byteCount = 4, .bitPattern = **value & bits::mask(4), .mask = bits::mask(4)});
    }
    return std::make_shared<DotEquate>(SymbolDeclaration{*symbol}, Argument{arg});
  }
  case (int)DC::IF: {
    auto arg = argument();
    if (!arg) throw RVPE(RVPE::NullaryError::Argument_Missing, matched_interval(cursor));
    else if (symbol) throw RVPE(RVPE::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    _conditionals.on_if(condition_holds(*arg, matched_interval(cursor)));
    return std::make_shared<DotConditional>(DotConditional::Behavior::IF, Argument{arg});
  }
  case (int)DC::ELSEIF: {
    auto arg = argument();
    if (!arg) throw RVPE(RVPE::NullaryError::Argument_Missing, matched_interval(cursor));
    else if (symbol) throw RVPE(RVPE::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    const auto holds = [&] { return condition_holds(*arg, matched_interval(cursor)); };
    if (const auto ok = _conditionals.on_elseif(holds); !ok)
      throw conditional_error(ok.error(), matched_interval(cursor));
    return std::make_shared<DotConditional>(DotConditional::Behavior::ELSEIF, Argument{arg});
  }
  case (int)DC::ELSE: {
    if (symbol) throw RVPE(RVPE::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    else if (const auto ok = _conditionals.on_else(); !ok)
      throw conditional_error(ok.error(), matched_interval(cursor));
    return std::make_shared<DotConditional>(DotConditional::Behavior::ELSE);
  }
  case (int)DC::ENDIF: {
    if (symbol) throw RVPE(RVPE::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    else if (const auto ok = _conditionals.on_endif(); !ok)
      throw conditional_error(ok.error(), matched_interval(cursor));
    return std::make_shared<DotConditional>(DotConditional::Behavior::ENDIF);
  }
  case (int)LDC::USER_ERROR: {
    // The message is user-provided.
    if (auto message = match(cursor, lex::TokenCategory::String); !message)
      throw RVPE(RVPE::NullaryError::Argument_ExpectedString, matched_interval(cursor));
    else throw RVPE(RVPE::UnaryError::Dot_UserError, std::string{message->text}, matched_interval(cursor));
  }
  case (int)DC::INLINE_MACRO: {
    auto name = match(cursor, lex::TokenCategory::Ident);
    if (!name) throw RVPE(RVPE::NullaryError::Argument_ExpectedIdentifier, matched_interval(cursor));
    // Token index of the start of the macro's arguments.
    lex::AsmbCursor::Checkpoint arguments(cursor);
    // Consume tokens until the EoL is reached, then attempt to split into arguments.
    skip_to_line_end(cursor, false);
    auto definition = std::make_shared<InlineMacroDefinition>(
        std::string(name->text), split_arguments(cursor.matched_after(arguments.token_index()), lexer));
    // The body follows, and is read once this line is parsed.
    _macro_capture.begin(definition);
    return definition;
  }
  case (int)DC::END_MACRO: throw RVPE(RVPE::NullaryError::Macro_UnmatchedEndm, matched_interval(cursor));
  case (int)DC::ORG: {
    auto arg = hex_argument();
    if (!arg) throw RVPE(RVPE::NullaryError::Argument_ExpectedHex, matched_interval(cursor));
    else if (symbol) throw RVPE(RVPE::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    return std::make_shared<DotOrg>(DotOrg::Behavior::ORG, Argument{arg});
  }
  case (int)DC::SECTION: {
    if (auto maybeSecName = match(cursor, lex::TokenCategory::String); !maybeSecName)
      throw RVPE(RVPE::NullaryError::Section_StringName, matched_interval(cursor));
    else if (!match(cursor, lex::AsmbPunct::Comma))
      throw RVPE(RVPE::NullaryError::Section_TwoArgs, matched_interval(cursor));
    else if (auto maybeFlags = match(cursor, lex::TokenCategory::String); !maybeFlags)
      throw RVPE(RVPE::NullaryError::Section_StringFlags, matched_interval(cursor));
    else if (symbol) throw RVPE(RVPE::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    else {
      auto flags = bits::to_lower(maybeFlags->text);
      using bits::contains;
      bool r = contains(flags, "r"), w = contains(flags, "w"), x = contains(flags, "x"), z = contains(flags, "z");
      return std::make_shared<DotSection>(Identifier(std::string(maybeSecName->text)), SectionFlags(r, w, x, z));
    }
  }
  case (int)LDC::SECTION_TEXT: {
    static const std::string name = ".text";
    SectionFlags flags(true, false, true, false);
    return std::make_shared<DotSection>(Identifier(name), flags);
  }
  case (int)LDC::SECTION_BSS: {
    static const std::string name = ".bss";
    SectionFlags flags(true, true, false, true);
    return std::make_shared<DotSection>(Identifier(name), flags);
  }
  case (int)LDC::SECTION_RODATA: {
    static const std::string name = ".rodata";
    SectionFlags flags(true, false, false, false);
    return std::make_shared<DotSection>(Identifier(name), flags);
  }
  case (int)LDC::SECTION_DATA: {
    static const std::string name = ".data";
    SectionFlags flags(true, true, false, false);
    return std::make_shared<DotSection>(Identifier(name), flags);
  }
  default: throw std::logic_error("Unreachable");
  }
  return nullptr;
}

std::shared_ptr<pepp::tc::LinearIR> pepp::tc::parser::RISCVParser::mnemonic(DiagnosticTable &diag) {
  using RVPE = RISCVParserError;
  auto &cursor = active_cursor();
  auto &lexer = active_lexer();
  lex::AsmbCursor::Checkpoint cp(cursor);
  const auto name = match(cursor, lex::TokenCategory::Ident);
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
  lex::AsmbCursor::Checkpoint after_name(cursor);

  // Parse the operands once and try to match them against any possible candidate.
  // mismatch_error is set when there is at least one candidate and the most recent alternative reports an error.
  std::optional<RVPE> mismatch_error;
  if (first != last) {
    const auto ops = mnemonic_operands();
    std::optional<E> problem;
    bool fit = false;
    for (auto candidate = first; candidate != last; ++candidate) {
      if (const auto why = mismatch(candidate->mn, ops)) problem = why;
      else if (fit = true; auto built = match_alternative(*candidate, ops)) return built;
    }
    // A pattern fit but could not be built, allow other grammar rules to try and parse the line.
    if (fit) return cp.rollback(), nullptr;
    mismatch_error.emplace(*problem, matched_interval(cursor));
    // If the mnemonic is not also a macro name, this is an unambiguous failure.
    if (!is_macro) throw *mismatch_error;
  }

  // Re-parse the arguments as a comma-separated list.
  after_name.rollback();
  skip_to_line_end(cursor, true);
  // Determine best match based on the argument count.
  auto args = split_arguments(cursor.matched_after(after_name.token_index()), lexer);
  const auto definition = _macros->find(macro_name, args.size());
  // If the macro shares a name with an instruction, prefer to return the instruction's error.
  if (!definition && mismatch_error) throw *mismatch_error;
  // Definitely not an instruction so it must be a macro. Only reason find can fail is due to arity mismatch.
  else if (!definition) throw RVPE(RVPE::UnaryError::Macro_WrongArgumentCount, text, matched_interval(cursor));

  // Parse the macro by pushing a new lexer onto the stack. If the nested parse fails, propagate the instruction's error
  // instead of the macro's. Since we prefer instruction errors to macro errors, we need to avoid reporting a macro's
  // error into the main table if the instruction's error might be taken.
  DiagnosticTable expansion;
  auto ret = expand(mismatch_error ? expansion : diag, definition, std::move(args));
  // True when macro expansion failed AND instruction parsing failed, in which case we should prefer instruction error.
  if (expansion.count() > 0) throw *mismatch_error;
  return ret;
}

std::shared_ptr<pepp::tc::LinearIR>
pepp::tc::parser::RISCVParser::expand(DiagnosticTable &diag, std::shared_ptr<const MacroDefinition> definition,
                                      std::vector<std::string> args) {
  using RVPE = RISCVParserError;
  auto &cursor = active_cursor();
  const auto file = active_lexer().file();
  if (_lexer_stack.size() > max_expansion_depth)
    throw RVPE(RVPE::NullaryError::Macro_ExcessiveRecursion, matched_interval(cursor));

  auto replacements = _counters.counters_for(definition->name);
  for (std::size_t it = 0; it < definition->arguments.size(); it++) {
    const auto &argument = definition->arguments[it];
    replacements["\\" + argument.name] = it < args.size() ? args[it] : argument.default_value.value_or("");
  }

  const auto &body =
      _expansion_text.emplace_back(bits::rtrimmed(replace_macro_arguments(definition->body, replacements)));
  // Pass no file, since positions in the body do not index the source. flatten_macros() replaces each line's location.
  auto new_lexer = std::make_shared<langs::RISCVLexer>(support::SeekableData{body});
  _lexer_stack.emplace(new_lexer, std::make_shared<lex::AsmbCursor>(*new_lexer));

  auto ret = std::make_shared<MacroInstantiation>(definition, std::move(args));
  ret->insert(std::make_unique<ExpansionComments>(definition->expansion_comments));
  const auto floor = std::exchange(_conditional_floor, _conditionals.depth());
  ret->lines = do_parse(diag, support::SourceLocation{file, matched_interval(cursor)});
  _conditional_floor = floor;
  if (!definition->list_conditionals)
    for (const auto &line : ret->lines)
      if (line->type() == DotConditional::TYPE) line->insert(std::make_unique<Hidden>(false, true));
  _lexer_stack.pop();
  return ret;
}

std::shared_ptr<pepp::tc::LinearIR> pepp::tc::parser::RISCVParser::line(DiagnosticTable &diag,
                                                                         OptionalSymbol symbol) {
  auto &cursor = active_cursor();
  // This line gets its own location counter, and a macro expanded from it does not share the line's.
  Restore restore{_location_counter, std::exchange(_location_counter, nullptr)};
  std::shared_ptr<pepp::tc::LinearIR> ret = nullptr;
  // Try both macros and instructions at the same time to avoid complex backtracking.
  if (auto instruction = mnemonic(diag); instruction) ret = instruction;
  else if (auto dot = pseudo(symbol); dot) ret = dot;
  else return nullptr;

  if (auto comment = match(cursor, lex::TokenCategory::Comment); comment)
    ret->insert(std::make_unique<Comment>(std::string(comment->text)));

  // Avoid re-attaching existing symbol declaration (e.g., .EQUATE in pseudo).
  if (symbol && !ret->has_attribute<SymbolDeclaration>()) ret->insert(std::make_unique<SymbolDeclaration>(*symbol));
  if (_location_counter) { // If the line declared a symbol, alias the location counter to it.
    if (symbol) _location_counter->value = std::make_shared<core::symbol::AliasValue>(4, *symbol);
    ret->insert(std::make_unique<LocationCounterDeclaration>(_location_counter));
  }
  return ret;
}

std::shared_ptr<pepp::tc::LinearIR> pepp::tc::parser::RISCVParser::statement(DiagnosticTable &diag) {
  const ExpressionScope expressions(_expressions);
  auto &cursor = active_cursor();
  auto &lexer = active_lexer();
  std::shared_ptr<pepp::tc::LinearIR> ret = nullptr;
  {
    // Close the checkpoint before the skip loop so the buffer can release tokens.
    lex::AsmbCursor::Checkpoint cp(cursor);

    if (const auto next = cursor.peek(); match_line_end(cursor)) {
      auto line = std::make_shared<EmptyLine>();
      line->location = next.location;
      return line;
    }

    if (auto comment = match(cursor, lex::TokenCategory::Comment); comment) {
      auto line = std::make_shared<CommentLine>(Comment(std::string(comment->text)));
      line->location = comment->location;
      ret = line;
    } else {
      auto symbol = match(cursor, lex::AsmbCategory::SymbolDeclaration);
      auto symbol_decl = symbol ? OptionalSymbol(_symtab->define(symbol->text)) : std::nullopt;
      // Lookahead for a comment or newline, which would indicate that this is a symbol-only line.
      // Symbol-only lines share a prefix with "normal" lines with symbols
      if (auto maybe_comment = match(cursor, lex::TokenCategory::Comment);
          symbol_decl && (cursor.peek().ends_line() || maybe_comment)) {
        ret = std::make_shared<SymbolLine>(SymbolDeclaration{symbol_decl.value()});
        if (maybe_comment) ret->insert(std::make_unique<Comment>(std::string(maybe_comment->text)));
      } else ret = line(diag, symbol_decl);

      if (!ret) {
        throw RISCVParserError(RISCVParserError::UnaryError::Token_Invalid, lex::token_repr(cursor.peek()),
                               matched_interval(cursor));
      } else {
        ret->location = {lexer.file(), matched_interval(cursor)};
      }
    }

    if (!match_line_end(cursor))
      throw RISCVParserError(RISCVParserError::NullaryError::Token_MissingNewline, matched_interval(cursor));
  }

  // Start skip loop _after_ parsing the statement which entered the skip loop.
  // This way we can preserve an invariant that the first token consumed by statement is a part of the returned IR line.
  // This is particularly helpful for macros definitions where we need to associate the macro IR object with its inline
  // body.
  if (_macro_capture.capturing()) {
    if (const auto ok = _macro_capture.capture(lexer, *_macros); !ok) throw macro_error(ok.error());
  }
  const auto start_depth = _conditionals.depth();
  const auto start_ival = lexer.cursor().location();
  // Do not consume a directive which may end the skip, so that it is parsed and emits its IR line.
  while (_conditionals.skipping() && input_remains(cursor, lexer) &&
         !_conditionals.resumes_at(cursor.peek(), start_depth)) {
    cursor.advance();
    cursor.release();
  }
  if (!input_remains(cursor, lexer) && _conditionals.depth() > _conditional_floor)
    throw RISCVParserError(RISCVParserError::NullaryError::Conditional_Unterminated,
                           {start_ival, lexer.cursor().location()});
  return ret;
}

void pepp::tc::parser::RISCVParser::synchronize() {
  auto &cursor = active_cursor();
  // Scan until we reach a newline.
  while (input_remains(cursor, active_lexer()) && !cursor.peek().ends_line()) {
    cursor.advance();
    cursor.release();
  }
}
