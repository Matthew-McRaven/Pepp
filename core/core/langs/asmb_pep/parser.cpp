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
#include <optional>
#include <utility>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line_dot.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/macro/macro_replacement.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/types.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/lexer.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/macros.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using pepp::tc::asmb::NullaryError;
using pepp::tc::asmb::ParserError;
using pepp::tc::asmb::UnaryError;
using pepp::tc::expr::Options;
constexpr Options expression_options{.default_type = {16, pepp::tc::expr::Signedness::Unsigned},
                                     .identifiers = Options::Identifiers::Gas};
} // namespace

pepp::tc::parser::PepParser::PepParser(AsmbContext &ctx, support::SeekableData &&data, const pep::Dialect &dialect,
                                       support::SourceFileID file)
    : Parser(ctx, std::move(data),
             {.lexer = lex::PepLexer::options(), .expressions = expression_options, .max_symbol_length = 8}, file),
      _dialect(&dialect) {}

pepp::tc::Operand pepp::tc::parser::PepParser::parse_argument() {
  auto &cursor = active_cursor();
  const auto counter = [this] { return location_counter(); };
  // Must try expression first, otherwise we might lex part of the expression searching for a string constant.
  if (const auto expr = parse_expression(cursor, active_lexer(), _expressions, expression_options, counter); !expr)
    throw error(expr.error());
  else if (*expr) {
    if (const auto value = lower(_ctx.arena(), **expr, *_symtab, expression_options.default_type, 2); !value)
      throw error(value.error());
    else return *value;
  } else if (auto maybeStr = match(cursor, lex::TokenCategory::String))
    return string_operand(_ctx.arena(), maybeStr->text);
  else return {};
}

pepp::tc::Operand pepp::tc::parser::PepParser::parse_numeric_argument() {
  auto arg = parse_argument();
  return is_integer(arg) ? arg : Operand{};
}

pepp::tc::Operand pepp::tc::parser::PepParser::parse_literal_argument() {
  auto arg = parse_argument();
  return std::holds_alternative<Immediate>(arg) || is_symbol(arg) || std::holds_alternative<Expression>(arg)
             ? arg
             : Operand{};
}

pepp::tc::Operand pepp::tc::parser::PepParser::parse_hex_argument() {
  auto arg = parse_argument();
  return is_hexadecimal(arg) ? arg : Operand{};
}

pepp::tc::Operand pepp::tc::parser::PepParser::parse_identifier_argument() {
  auto arg = parse_argument();
  return is_symbol(arg) ? arg : Operand{};
}

namespace {
// Conditionals choose which lines are parsed, so like equates they are evaluated as they are parsed.
bool condition_holds(const pepp::tc::Operand &arg, const pepp::core::symbol::LeafTable &symtab,
                     pepp::tc::support::LocationInterval location) {
  if (const auto value = pepp::tc::parser::equate_value(arg, symtab, location); !value)
    throw ParserError(UnaryError::Expression_Invalid, {{}, value.error().location}, value.error().message());
  else if (!*value) throw ParserError(NullaryError::Conditional_NotConstant, {{}, location});
  else return (**value & bits::mask(2)) != 0;
}

NullaryError conditional_error(pepp::tc::parser::Conditionals::Error error) {
  using E = pepp::tc::parser::Conditionals::Error;
  switch (error) {
  case E::UnmatchedElseif: return NullaryError::Conditional_UnmatchedElseif;
  case E::UnmatchedElse: return NullaryError::Conditional_UnmatchedElse;
  case E::MultipleElse: return NullaryError::Conditional_MultipleElse;
  case E::UnmatchedEndif: return NullaryError::Conditional_UnmatchedEndif;
  }
  PEPP_UNREACHABLE();
}

// Assume that an expansion nested deeper than this recurses forever.
constexpr std::size_t max_expansion_depth = 4;
} // namespace

pepp::tc::MachineIR *pepp::tc::parser::PepParser::expand(DiagnosticTable &diag, const MacroDefinition *definition,
                                                        std::span<const std::string> args) {
  auto &cursor = active_cursor();
  if (_lexer_stack.size() > max_expansion_depth) throw error(NullaryError::Macro_ExcessiveRecursion);
  const auto enclosing = _instantiation_location;
  if (!_instantiation_location) _instantiation_location = {active_lexer().file(), matched_interval(cursor)};
  auto replacements = _counters.counters_for(definition->name);
  for (std::size_t it = 0; it < definition->arguments.size(); it++) {
    const auto &argument = definition->arguments[it];
    replacements["\\" + argument.name] = it < args.size() ? args[it] : argument.default_value.value_or("");
  }

  const auto &body =
      _expansion_text.emplace_back(bits::rtrimmed(replace_macro_arguments(definition->body, replacements)));
  // Pass no file, since positions in the body do not index the source. flatten_macros() replaces each line's location.
  push_lexer(support::SeekableData{body});

  auto *ret = _ctx.make_line<MacroInstantiation>(definition, _ctx.arena().copy_texts(args));
  using namespace bits;
  if (!definition->expansion_comments) ret->line_flags |= MachineIR::Flags::ExpansionCommentsSuppressed;
  const auto floor = std::exchange(_conditional_floor, _conditionals.depth());
  std::vector<MachineIR *> lines;
  parse_statements(diag, &lines);
  ret->lines = _ctx.arena().copy_array<MachineIR *>(lines);
  _conditional_floor = floor;
  _instantiation_location = enclosing;
  if (!definition->list_conditionals)
    for (const auto &line : ret->lines)
      if (line->type() == DotConditional::TYPE) line->line_flags |= MachineIR::Flags::HiddenFromListing;
  _lexer_stack.pop();
  return ret;
}

namespace {
using OT = pep::MnemonicDescriptor::OperandType;

// If an expression is a lone identifier, return that identifier's name. Otherwise return nullopt.
std::optional<std::string> identifier_of(const pepp::tc::parser::ExpressionResult &op) {
  namespace expr = pepp::tc::expr;
  if (op->tree.kinds().size() != 1) return std::nullopt;
  else if (const auto *identifier = std::get_if<expr::Identifier>(&op->tree[0])) return identifier->name;
  return std::nullopt;
}

// Why the written operands do not fit an alternative, or nullopt if they do. Nothing is lowered, so trying an
// alternative has no effect on the symbol table.
std::optional<ParserError> mismatch(const pep::Dialect &dialect, const pep::MnemonicDescriptor &mn,
                                    std::span<const pepp::tc::parser::ExpressionResult> ops,
                                    const pepp::tc::support::SourceLocation &location) {
  const auto operands = mn.operands();
  for (std::size_t it = 0; it < operands.size(); it++) {
    const bool present = it < ops.size();
    switch (operands[it]) {
    case OT::Value:
      if (!present) return ParserError(NullaryError::Argument_Missing, location);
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

std::vector<pepp::tc::parser::ExpressionResult> pepp::tc::parser::PepParser::parse_operands() {
  auto &cursor = active_cursor();
  const auto counter = [this] { return location_counter(); };
  std::vector<ExpressionResult> ret;
  // Operands are comma-separated, and only an addressing mode follows a comma.
  while (ret.empty() || match_punct(cursor, lex::Punct::Comma)) {
    if (const auto expr = parse_expression(cursor, active_lexer(), _expressions, expression_options, counter); !expr)
      throw error(expr.error());
    else if (*expr) ret.push_back(*expr);
    else if (ret.empty()) break;
    else throw error(NullaryError::AddressingMode_Missing);
  }
  return ret;
}

pepp::tc::MachineIR *pepp::tc::parser::PepParser::match_alternative(const pep::MnemonicMap::value_type &entry,
                                                                   std::span<const ExpressionResult> ops) {
  const auto &mn = entry.second;
  PepInstruction instruction{.row = mn.row, .mode = mn.default_addr};
  std::size_t next = 0;
  for (const auto operand : mn.operands()) {
    const auto &op = ops[next++];
    switch (operand) {
    case OT::Value:
      if (auto value = lower(_ctx.arena(), *op, *_symtab, expression_options.default_type, 2); !value)
        throw error(value.error());
      else instruction.operand = *value;
      break;
    case OT::AddressingMode: instruction.mode = *_dialect->parse_addressing_mode(*identifier_of(op)); break;
    case OT::None: break;
    }
  }
  return _ctx.make_line<PepInstructionLine>(instruction);
}

pepp::tc::MachineIR *pepp::tc::parser::PepParser::parse_instruction(DiagnosticTable &diag) {
  auto &cursor = active_cursor();
  auto &lexer = active_lexer();
  lex::AsmbCursor::Checkpoint cp(cursor);
  const auto name = match(cursor, lex::TokenCategory::Ident);
  if (!name) return cp.rollback(), nullptr;

  // Determine if this matches an instruction and/or a macro. Names containing @ are never instructions.
  const auto text = std::string(name->text);
  const auto none = std::pair{_dialect->mnemonics.end(), _dialect->mnemonics.end()};
  const auto [first, last] = text.contains('@') ? none : _dialect->alternatives(text);
  const bool is_macro = _macros->contains(text);
  if (first == last && !is_macro) throw error(UnaryError::Mnemonic_Invalid, text);
  // Instructions and macros parse arguments differently, so we may need to backtrack to this marker.
  lex::AsmbCursor::Checkpoint after_name(cursor);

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

  // Re-parse the arguments as a comma-separated list.
  after_name.rollback();
  skip_to_line_end(cursor, true);
  auto args = split_arguments(cursor.matched_after(after_name.token_index()), lexer);
  // A name may have one definition per number of arguments.
  const auto definition = _macros->find(text, args.size());
  // If the macro shares a name with an instruction, prefer to return the instruction's error.
  if (!definition && mismatch_error) throw *mismatch_error;
  else if (!definition) throw error(UnaryError::Macro_WrongArgumentCount, text);

  // Collect the expansion's diagnostics apart, so that the instruction's error can replace them.
  DiagnosticTable expansion;
  auto ret = expand(mismatch_error ? expansion : diag, definition.get(), args);
  // Both parses failed, so report the instruction's error.
  if (expansion.count(Severity::Error) > 0) throw *mismatch_error;
  diag.merge(std::move(expansion));
  return ret;
}

pepp::tc::MachineIR *pepp::tc::parser::PepParser::parse_directive(OptionalSymbol symbol) {
  auto &cursor = active_cursor();
  auto &lexer = active_lexer();
  auto dot = match(cursor, lex::AsmbCategory::Directive);
  if (!dot) return nullptr;
  auto dot_str = bits::to_upper(dot->text);
  const auto directive = _dialect->parse_directive(dot_str);
  if (!directive) throw error(UnaryError::Dot_Invalid, dot_str);

  using D = pep::Directive;
  switch (*directive) {
  case D::ALIGN: {
    auto arg = parse_numeric_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedInteger);
    const auto value = value_as<u16>(arg, *_symtab);
    if (!(value == 1 || value == 2 || value == 4 || value == 8)) throw error(NullaryError::Argument_ExpectedPowerOfTwo);
    return _ctx.make_line<DotAlign>(DotAlign::Which::ByteCount, Argument{arg});
  }
  case D::ASCII: {
    if (auto maybeStr = match(cursor, lex::TokenCategory::String); !maybeStr)
      throw error(NullaryError::Argument_ExpectedString);
    else {
      const Argument arg{string_operand(_ctx.arena(), maybeStr->text)};
      return _ctx.make_line<DotLiteral>(DotLiteral::Which::ASCII, arg);
    }
  }
  case D::BLOCK: {
    auto arg = parse_numeric_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedInteger);
    return _ctx.make_line<DotBlock>(Argument{arg});
  }
  case D::BYTE: {
    if (auto arg = parse_literal_argument(); is_empty(arg)) throw error(NullaryError::Argument_ExpectedInteger);
    else return _ctx.make_line<DotLiteral>(DotLiteral::Which::Byte1, Argument{arg});
  }
  case D::EQUATE: {
    auto arg = parse_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedInteger);
    else if (!symbol) throw error(NullaryError::SymbolDeclaration_Required);
    // Equates are assigned values as they are parsed. Their symbolic arguments must already be defined.
    const auto value = equate_value(arg, *_symtab, matched_interval(cursor));
    if (!value) throw error(value.error());
    else if (!*value) throw error(NullaryError::Argument_SymbolicEquate);
    else if (minimum_size(arg, *_symtab) > 2) throw error(NullaryError::Argument_Exceeded2Bytes);
    (*symbol)->value = std::make_shared<pepp::core::symbol::ConstantValue>(**value, 2);
    return _ctx.make_line<DotEquate>(SymbolDeclaration{symbol->get()}, Argument{arg});
  }
  case D::END: {
    if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::END, Argument{});
  }
  case D::EXPORT: {
    auto arg = parse_identifier_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedIdentifier);
    else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    const auto entry = _symtab->reference(std::get<SymbolReference>(arg).target.symbol->name);
    entry->binding = pepp::core::symbol::Binding::Global;
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::EXPORT, Argument{arg});
  }
  case D::INPUT: {
    auto arg = parse_identifier_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedIdentifier);
    else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::INPUT, Argument{arg});
  }
  case D::ORG: {
    auto arg = parse_hex_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedHex);
    else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    return _ctx.make_line<DotOrg>(DotOrg::Behavior::ORG, Argument{arg});
  }
  case D::OUTPUT: {
    auto arg = parse_identifier_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedIdentifier);
    else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::OUTPUT, Argument{arg});
  }
  case D::SCALL: {
    auto arg = parse_identifier_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedIdentifier);
    else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::SCALL, Argument{arg});
  }
  case D::SECTION: {
    if (auto maybeSecName = match(cursor, lex::TokenCategory::String); !maybeSecName)
      throw error(NullaryError::Section_StringName);
    else if (!match_punct(cursor, lex::Punct::Comma)) throw error(NullaryError::Section_TwoArgs);
    else if (auto maybeFlags = match(cursor, lex::TokenCategory::String); !maybeFlags)
      throw error(NullaryError::Section_StringFlags);
    else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    else {
      auto flags = bits::to_lower(maybeFlags->text);
      using bits::contains;
      bool r = contains(flags, "r"), w = contains(flags, "w"), x = contains(flags, "x"), z = contains(flags, "z");
      return _ctx.make_line<DotSection>(Identifier(_ctx.arena().copy_text(maybeSecName->text)),
                                        SectionFlags({.r = r, .w = w, .x = x, .z = z}));
    }
  }
  case D::WORD: {
    if (auto arg = parse_literal_argument(); is_empty(arg)) throw error(NullaryError::Argument_ExpectedInteger);
    else return _ctx.make_line<DotLiteral>(DotLiteral::Which::Byte2, Argument{arg});
  }
  case D::IF: {
    auto arg = parse_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_Missing);
    else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    _conditionals.on_if(condition_holds(arg, *_symtab, matched_interval(cursor)));
    return _ctx.make_line<DotConditional>(DotConditional::Behavior::IF, Argument{arg});
  }
  case D::ELSEIF: {
    auto arg = parse_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_Missing);
    else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    const auto holds = [&] { return condition_holds(arg, *_symtab, matched_interval(cursor)); };
    if (const auto ok = _conditionals.on_elseif(holds); !ok) throw error(conditional_error(ok.error()));
    return _ctx.make_line<DotConditional>(DotConditional::Behavior::ELSEIF, Argument{arg});
  }
  case D::ELSE: {
    if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    else if (const auto ok = _conditionals.on_else(); !ok) throw error(conditional_error(ok.error()));
    return _ctx.make_line<DotConditional>(DotConditional::Behavior::ELSE);
  }
  case D::ENDIF: {
    if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    else if (const auto ok = _conditionals.on_endif(); !ok) throw error(conditional_error(ok.error()));
    return _ctx.make_line<DotConditional>(DotConditional::Behavior::ENDIF);
  }
  case D::MACRO: {
    // A macro's name is not a symbol, and may use characters which expressions cannot (e.g., @TEST).
    auto name = match(cursor, lex::TokenCategory::Ident);
    if (!name) throw error(NullaryError::Argument_ExpectedIdentifier);
    // Token index of the start of the macro's arguments.
    lex::AsmbCursor::Checkpoint arguments(cursor);
    // Consume tokens until the EoL is reached, then attempt to split into arguments.
    skip_to_line_end(cursor, false);
    auto *definition = _ctx.make_line<InlineMacroDefinition>(
        _ctx.arena().copy_text(name->text),
        _ctx.arena().copy_texts(split_arguments(cursor.matched_after(arguments.token_index()), lexer)));
    // The body follows, and is read once this line is parsed.
    _macro_capture.begin(definition);
    return definition;
  }
  case D::ENDM: {
    throw error(NullaryError::Macro_UnmatchedEndm);
  }
  case D::ADDRSS: {
    auto ident = parse_identifier_argument();
    if (is_empty(ident)) throw error(NullaryError::Argument_ExpectedIdentifier);
    return _ctx.make_line<DotLiteral>(DotLiteral::Which::Address2, Argument{ident});
  }
  case D::BURN: {
    auto arg = parse_hex_argument();
    if (is_empty(arg)) throw error(NullaryError::Argument_ExpectedHex);
    else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
    // Declare a local symbol which is not possible to write in source, assigning it the value of the BURN argument.
    // This will allow the linker access to the value.
    auto burn = _symtab->define(".BURN");
    burn->value = std::make_shared<pepp::core::symbol::ConstantValue>(value_as<u16>(arg, *_symtab), 2);
    burn->binding = pepp::core::symbol::Binding::Global;
    return _ctx.make_line<DotOrg>(DotOrg::Behavior::BURN, Argument{arg});
  }
  }
  PEPP_UNREACHABLE();
}

std::vector<pepp::tc::MachineIR *> pepp::tc::parser::flatten_macros(AsmbContext &ctx,
                                                                    std::span<MachineIR *const> program,
                                                                    bool macro_comments, bool definitions) {
  const auto comments =
      macro_comments ? std::optional(MacroComments{format_as_columns, ';', ",", definitions}) : std::nullopt;
  return flatten_macros(ctx, program, comments);
}
