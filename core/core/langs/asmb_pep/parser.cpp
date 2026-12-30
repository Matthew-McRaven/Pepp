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

#include "core/langs/asmb_pep/parser.hpp"
#include <bit>
#include <optional>
#include <utility>
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/types.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/lexer.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using pepp::tc::asmb::NullaryError;
using pepp::tc::asmb::ParserError;
using pepp::tc::asmb::UnaryError;
using pepp::tc::expr::Options;
constexpr Options expression_options{.default_type = {16, pepp::tc::expr::Signedness::Unsigned},
                                     .identifiers = Options::Identifiers::Gas};
// The largest power of two in a 16-bit address space.
constexpr u64 maximum_alignment = 0x8000;
} // namespace

pepp::tc::asmb_pep::Parser::Parser(asmb::Context &ctx, support::SeekableData &&data, const pep::Dialect &dialect,
                                   support::SourceFileID file)
    : asmb::Parser(ctx, std::move(data),
                   {.lexer = lexer_options(), .expressions = expression_options, .max_symbol_length = 8}, file),
      _dialect(&dialect) {}

namespace {
using OT = pep::MnemonicDescriptor::OperandType;

// If an expression is a lone identifier, return that identifier's name. Otherwise return nullopt.
std::optional<std::string> identifier_of(const pepp::tc::asmb::ExpressionResult &op) {
  namespace expr = pepp::tc::expr;
  if (op->tree.kinds().size() != 1) return std::nullopt;
  else if (const auto *identifier = std::get_if<expr::Identifier>(&op->tree[0])) return identifier->name;
  return std::nullopt;
}

// Why the written operands do not fit an alternative, or nullopt if they do. Nothing is lowered, so trying an
// alternative has no effect on the symbol table.
std::optional<ParserError> mismatch(const pep::Dialect &dialect, const pep::MnemonicDescriptor &mn,
                                    std::span<const pepp::tc::asmb::ExpressionResult> ops,
                                    const pepp::tc::support::SourceLocation &location) {
  const auto operands = mn.operands();
  for (std::size_t it = 0; it < operands.size(); it++) {
    const bool present = it < ops.size();
    switch (operands[it]) {
    case OT::Value:
      if (!present) return ParserError(NullaryError::Operand_Missing, location);
      break;
    case OT::AddressingMode: {
      if (!present) return ParserError(NullaryError::AddressingMode_Required, location);
      const auto name = identifier_of(ops[it]);
      if (!name) return ParserError(NullaryError::AddressingMode_Missing, location);
      else if (const auto mode = dialect.parse_addressing_mode(*name); !mode)
        return ParserError(NullaryError::AddressingMode_Invalid, location);
      else if (!mn.allows(*mode))
        return ParserError(UnaryError::AddressingMode_InvalidForMnemonic, location, bits::to_upper(*name));
      break;
    }
    case OT::None: break;
    }
  }
  if (ops.size() > operands.size()) return ParserError(NullaryError::Token_MissingNewline, location);
  return std::nullopt;
}
} // namespace

std::vector<pepp::tc::asmb::ExpressionResult> pepp::tc::asmb_pep::Parser::parse_operands() {
  std::vector<asmb::ExpressionResult> ret;
  // Operands are comma-separated, and only an addressing mode follows a comma.
  while (ret.empty() || match_punct(active_cursor(), lex::Punct::Comma)) {
    if (auto expression = parse_expression(); expression) ret.push_back(std::move(expression));
    else if (ret.empty()) break;
    else throw error(NullaryError::AddressingMode_Missing);
  }
  return ret;
}

pepp::tc::MachineIR *pepp::tc::asmb_pep::Parser::match_alternative(const pep::MnemonicMap::value_type &entry,
                                                                   std::span<const asmb::ExpressionResult> ops) {
  const auto &mn = entry.second;
  Instruction instruction{.row = mn.row, .mode = mn.default_addr};
  std::size_t next = 0;
  for (const auto operand : mn.operands()) {
    const auto &op = ops[next++];
    switch (operand) {
    case OT::Value: instruction.operand = lower(*op); break;
    case OT::AddressingMode: instruction.mode = *_dialect->parse_addressing_mode(*identifier_of(op)); break;
    case OT::None: break;
    }
  }
  return _ctx.make_line<InstructionLine>(instruction);
}

pepp::tc::MachineIR *pepp::tc::asmb_pep::Parser::parse_instruction(DiagnosticTable &diag) {
  auto &cursor = active_cursor();
  auto &lexer = active_lexer();
  asmb::Cursor::Checkpoint cp(cursor);
  const auto name = match(cursor, lex::TokenCategory::Identifier);
  if (!name) return cp.rollback(), nullptr;

  // Determine if this matches an instruction and/or a macro. Names containing @ are never instructions.
  const auto text = std::string(name->text);
  const auto none = std::pair{_dialect->mnemonics.end(), _dialect->mnemonics.end()};
  const auto [first, last] = text.contains('@') ? none : _dialect->alternatives(text);
  const bool is_macro = _macros->contains(text);
  if (first == last && !is_macro) throw error(UnaryError::Mnemonic_Invalid, text);
  // Instructions and macros parse arguments differently, so we may need to backtrack to this marker.
  asmb::Cursor::Checkpoint after_name(cursor);

  // Parse the operands once and try to match them against each alternative. On failure, keep the error of the
  // alternative with the most operands, since it is the most general.
  std::optional<ParserError> mismatch_error;
  if (first != last) {
    const auto ops = parse_operands();
    std::size_t problem_arity = 0;
    for (auto candidate = first; candidate != last; ++candidate) {
      const auto arity = candidate->second.operands().size();
      if (auto why = mismatch(*_dialect, candidate->second, ops, {lexer.file(), matched_interval(cursor)}); !why)
        return match_alternative(*candidate, ops);
      else if (!mismatch_error || arity >= problem_arity)
        mismatch_error.emplace(std::move(*why)), problem_arity = arity;
    }
    // If the mnemonic is not also a macro name, this is an unambiguous failure.
    if (!is_macro) throw *mismatch_error;
  }

  after_name.rollback();
  return parse_macro_instantiation(diag, text, text, mismatch_error);
}

pepp::tc::MachineIR *pepp::tc::asmb_pep::Parser::parse_directive(OptionalSymbol symbol) {
  auto &cursor = active_cursor();
  auto dot = match(cursor, asmb::Category::Directive);
  if (!dot) return nullptr;
  auto dot_str = bits::to_upper(dot->text);
  const auto directive = _dialect->parse_directive(dot_str);
  if (!directive) throw error(UnaryError::Directive_Invalid, dot_str);

  using D = pep::Directive;
  switch (*directive) {
  case D::ALIGN: {
    auto arg = parse_numeric_argument();
    // Read the full value, since a u16 would truncate 0x10002 to 2.
    const auto value = value_as<u64>(arg, *_symtab);
    if (!std::has_single_bit(value) || value > maximum_alignment)
      throw error(NullaryError::Argument_ExpectedPowerOfTwo);
    return _ctx.make_line<AlignDirective>(AlignDirective::Which::ByteCount, Argument{arg});
  }
  case D::ASCII: return parse_ascii();
  case D::BLOCK: return parse_block();
  case D::BYTE: return parse_literal(LiteralDirective::Which::Byte1);
  case D::EQUATE: {
    auto arg = parse_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedInteger);
    else if (!symbol) throw error(NullaryError::SymbolDeclaration_Required);
    // Equates are assigned values as they are parsed. Their symbolic arguments must already be defined.
    const auto value = constant_value(arg, NullaryError::Argument_SymbolicEquate);
    if (minimum_size(arg, *_symtab) > 2) throw error(NullaryError::Argument_Exceeded2Bytes);
    (*symbol)->value = std::make_shared<pepp::core::symbol::ConstantValue>(value, 2);
    return _ctx.make_line<EquateDirective>(SymbolDeclaration{symbol->get()}, Argument{arg});
  }
  case D::END: {
    if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    return _ctx.make_line<AnnotateDirective>(AnnotateDirective::Which::END, Argument{});
  }
  case D::EXPORT: {
    auto arg = parse_identifier_argument();
    if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    entry_of(arg)->binding = pepp::core::symbol::Binding::Global;
    return _ctx.make_line<AnnotateDirective>(AnnotateDirective::Which::EXPORT, Argument{arg});
  }
  case D::INPUT: {
    auto arg = parse_identifier_argument();
    if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    return _ctx.make_line<AnnotateDirective>(AnnotateDirective::Which::INPUT, Argument{arg});
  }
  case D::ORG: return parse_org(symbol);
  case D::OUTPUT: {
    auto arg = parse_identifier_argument();
    if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    return _ctx.make_line<AnnotateDirective>(AnnotateDirective::Which::OUTPUT, Argument{arg});
  }
  case D::SCALL: {
    auto arg = parse_identifier_argument();
    if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    return _ctx.make_line<AnnotateDirective>(AnnotateDirective::Which::SCALL, Argument{arg});
  }
  case D::SECTION: return parse_section(symbol);
  case D::FILE: return parse_file(symbol);
  case D::LOC: return parse_loc(symbol);
  case D::SIZE: return parse_size(symbol);
  case D::WORD: return parse_literal(LiteralDirective::Which::Byte2);
  case D::IF: return parse_if(symbol);
  case D::ELSEIF: return parse_elseif(symbol);
  case D::ELSE: return parse_else(symbol);
  case D::ENDIF: return parse_endif(symbol);
  case D::MACRO: return parse_macro_definition();
  case D::ENDM: throw error(NullaryError::Macro_UnmatchedEndm);
  case D::ADDRSS: {
    auto ident = parse_identifier_argument();
    return _ctx.make_line<LiteralDirective>(LiteralDirective::Which::Address2, Argument{ident});
  }
  case D::BURN: {
    auto arg = parse_hex_argument();
    if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    // Define a global symbol which is not possible to write in source, assigning it the value of the BURN argument.
    // This will allow the linker access to the value.
    auto burn = _symtab->define(".BURN");
    burn->value = std::make_shared<pepp::core::symbol::ConstantValue>(value_as<u16>(arg, *_symtab), 2);
    burn->binding = pepp::core::symbol::Binding::Global;
    return _ctx.make_line<OrgDirective>(OrgDirective::Behavior::BURN, Argument{arg});
  }
  }
  PEPP_UNREACHABLE();
}

std::vector<pepp::tc::MachineIR *> pepp::tc::asmb_pep::flatten_macros(asmb::Context &ctx,
                                                                      std::span<MachineIR *const> program,
                                                                      bool macro_comments, bool definitions) {
  const auto comments =
      macro_comments ? std::optional(asmb::MacroComments{format_as_columns, ';', ",", definitions}) : std::nullopt;
  return asmb::flatten_macros(ctx, program, comments);
}

pepp::tc::MachineIR *pepp::tc::asmb_pep::Parser::parse_section(OptionalSymbol symbol) {
  auto &cursor = active_cursor();
  if (auto maybeSecName = match(cursor, lex::TokenCategory::StringLiteral); !maybeSecName)
    throw error(NullaryError::Section_StringName);
  else if (!match_punct(cursor, lex::Punct::Comma)) throw error(NullaryError::Section_TwoArgs);
  else if (auto maybeFlags = match(cursor, lex::TokenCategory::StringLiteral); !maybeFlags)
    throw error(NullaryError::Section_StringFlags);
  else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  else {
    auto flags = bits::to_lower(maybeFlags->text);
    using bits::contains;
    bool r = contains(flags, "r"), w = contains(flags, "w"), x = contains(flags, "x"), z = contains(flags, "z");
    return _ctx.make_line<SectionDirective>(Identifier(_ctx.arena().copy_text(maybeSecName->text)),
                                            SectionFlags({.r = r, .w = w, .x = x, .z = z}));
  }
}
