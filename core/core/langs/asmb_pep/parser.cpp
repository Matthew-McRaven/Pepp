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
#include <algorithm>
#include <functional>
#include <optional>
#include <stdexcept>
#include <utility>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_dot.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/compile/macro/macro_replacement.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/types.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/ds/unicode/utf8.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/lexer.hpp"
#include "core/langs/asmb_pep/parser_error.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/macros.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/strings.hpp"

pepp::tc::parser::PepParser::PepParser(AsmbContext &ctx, pepp::tc::support::SeekableData &&data,
                                       const pep::Dialect &dialect, support::SourceFileID file)
    : _symtab(ctx.symbol_table()), _ctx(ctx), _streamer(ctx), _macros(ctx.macros()), _dialect(&dialect) {
  auto root_lexer = std::make_shared<lex::PepLexer>(std::move(data), file);
  _lexer_stack.emplace(root_lexer, std::make_shared<lex::AsmbCursor>(*root_lexer));
}

std::span<pepp::tc::MachineIR *const> pepp::tc::parser::PepParser::parse(DiagnosticTable &diag) {
  const auto first = _ctx.lines().size();
  do_parse(diag, nullptr);
  return _ctx.lines().subspan(first);
}

namespace {
using pepp::tc::expr::Options;
constexpr Options expression_options{.default_type = {16, pepp::tc::expr::Signedness::Unsigned},
                                     .identifiers = Options::Identifiers::Gas};

pepp::tc::PepParserError expression_error(const pepp::tc::expr::Error &error) {
  return pepp::tc::PepParserError(pepp::tc::PepParserError::UnaryError::Expression_Invalid, error.message(),
                                  error.location);
}
} // namespace

std::string pepp::tc::parser::PepParser::location_counter() {
  // Re-use existing location counter for this line if possible.
  if (!_location_counter) _location_counter = _symtab->location_counter();
  return std::string{_location_counter->name};
}

pepp::tc::Operand pepp::tc::parser::PepParser::argument() {
  auto &cursor = active_cursor();
  const auto counter = [this] { return location_counter(); };
  // Must try expression first, otherwise we might lex part of the expression searching for a string constant.
  if (const auto expr = parse_expression(cursor, active_lexer(), _expressions, expression_options, counter); !expr)
    throw expression_error(expr.error());
  else if (*expr) {
    if (const auto value = lower(_ctx.arena(), **expr, *_symtab, expression_options.default_type, 2); !value)
      throw expression_error(value.error());
    else return *value;
  } else if (auto maybeStr = match(cursor, lex::TokenCategory::String))
    return string_operand(_ctx.arena(), maybeStr->text);
  else return {};
}

pepp::tc::Operand pepp::tc::parser::PepParser::numeric_argument() {
  auto arg = argument();
  return is_integer(arg) ? arg : Operand{};
}

pepp::tc::Operand pepp::tc::parser::PepParser::literal_argument() {
  auto arg = argument();
  return std::holds_alternative<Immediate>(arg) || is_symbol(arg) || std::holds_alternative<Expression>(arg)
             ? arg
             : Operand{};
}

pepp::tc::Operand pepp::tc::parser::PepParser::hex_argument() {
  auto arg = argument();
  return is_hexadecimal(arg) ? arg : Operand{};
}

pepp::tc::Operand pepp::tc::parser::PepParser::identifier_argument() {
  auto arg = argument();
  return is_symbol(arg) ? arg : Operand{};
}

namespace {
// Conditionals choose which lines are parsed, so like equates they are evaluated as they are parsed.
bool condition_holds(const pepp::tc::Operand &arg, const pepp::core::symbol::LeafTable &symtab,
                     pepp::tc::support::LocationInterval location) {
  using pepp::tc::PepParserError;

  if (const auto value = pepp::tc::parser::equate_value(arg, symtab, location); !value)
    throw PepParserError(PepParserError::UnaryError::Expression_Invalid, value.error().message(), value.error().location);
  else if (!*value) throw PepParserError(PepParserError::NullaryError::Conditional_NotConstant, location);
  else return (**value & bits::mask(2)) != 0;
}

pepp::tc::PepParserError conditional_error(pepp::tc::parser::Conditionals::Error error,
                                           pepp::tc::support::LocationInterval location) {
  using E = pepp::tc::parser::Conditionals::Error;
  using NE = pepp::tc::PepParserError::NullaryError;
  switch (error) {
  case E::UnmatchedElseif: return pepp::tc::PepParserError(NE::Conditional_UnmatchedElseif, location);
  case E::UnmatchedElse: return pepp::tc::PepParserError(NE::Conditional_UnmatchedElse, location);
  case E::MultipleElse: return pepp::tc::PepParserError(NE::Conditional_MultipleElse, location);
  case E::UnmatchedEndif: return pepp::tc::PepParserError(NE::Conditional_UnmatchedEndif, location);
  }
  PEPP_UNREACHABLE();
}

pepp::tc::PepParserError macro_error(const pepp::tc::parser::MacroCapture::Error &error) {
  using K = pepp::tc::parser::MacroCapture::Error::Kind;
  using PE = pepp::tc::PepParserError;
  switch (error.kind) {
  case K::MissingNewline: return PE(PE::NullaryError::Token_MissingNewline, error.location);
  case K::Unterminated: return PE(PE::NullaryError::Macro_Unterminated, error.location);
  case K::Redefinition: return PE(PE::UnaryError::Macro_Redefinition, error.macro, error.location);
  }
  PEPP_UNREACHABLE();
}

// Consume a line marker (e.g., # 7 "a.c" 1) and renumber later lines of its file, or return false, consuming nothing.
bool match_line_marker(pepp::tc::lex::AsmbCursor &cursor, pepp::tc::AsmbContext &ctx) {
  using pepp::tc::lex::TokenCategory;
  pepp::tc::lex::AsmbCursor::Checkpoint cp(cursor);
  const auto hash = match(cursor, TokenCategory::Invalid);
  if (!hash || hash->text != "#" || hash->location.span.lower().column != 0) return cp.rollback(), false;
  const auto number = match(cursor, TokenCategory::Int);
  if (!number) return cp.rollback(), false;
  const auto name = match(cursor, TokenCategory::String);
  if (!name) return cp.rollback(), false;
  while (match(cursor, TokenCategory::Int)) {
  }
  if (!match_line_end(cursor)) return cp.rollback(), false;
  // A macro expansion has no file to renumber.
  if (!hash->location.file) return true;
  const auto presumed_name = pepp::tc::parser::string_operand(ctx.arena(), name->text).bytes;
  const auto presumed_file = ctx.sources().find_or_add(std::string(presumed_name));
  const u32 next_line = hash->location.physical_line() + 1;
  ctx.line_directives().add(hash->location.file, next_line, static_cast<i64>(number->value) - next_line, presumed_file);
  return true;
}
} // namespace

static const u8 MAX_PARSE_DEPTH = 4;
void pepp::tc::parser::PepParser::do_parse(DiagnosticTable &diag, Expansion *expansion) {
  const auto root_loc = expansion ? std::optional(expansion->root) : std::nullopt;
  // Prevent infinite recursion of macro expansions by arbitrarily bounding parse depth.
  if (_lexer_stack.size() > MAX_PARSE_DEPTH) {
    // We've only entered the loop n-1 times, but we need to pop n lexers.
    // Pop an extra one here for that sake.
    _lexer_stack.pop();
    throw PepRecursionError(root_loc ? root_loc->span : support::LocationInterval());
  }
  auto &cursor = active_cursor();
  const auto &lexer = active_lexer();
  while (input_remains(cursor, lexer)) {
    try {
      if (auto *line = statement(diag, root_loc); line && expansion) expansion->lines.push_back(line);
      else if (line) _streamer.append_line(line);
    } catch (PepRecursionError &e) {
      if (_lexer_stack.size() == 2) {
        // About to re-enter the root context, convert to a normal parser error so we can use the normal logging
        _lexer_stack.pop();
        throw PepParserError(PepParserError::NullaryError::Macro_ExcessiveRecursion, root_loc ? root_loc->span : e.loc);
      } else {
        // Bubble up error until we reach the root context.
        _lexer_stack.pop();
        throw;
      }
    } catch (PepParserError &e) {
      synchronize();
      diag.add_message(root_loc.value_or(support::SourceLocation{lexer.file(), e.loc}), e.what(), Severity::Fatal);
    }
  }
  // Pop the lexer for this context before returning to caller.
  // Don't pop root context, we probably want it for later.
  if (_lexer_stack.size() > 1) _lexer_stack.pop();
}

pepp::tc::MachineIR *pepp::tc::parser::PepParser::expand(DiagnosticTable &diag, const MacroDefinition *definition,
                                                        std::span<const std::string> args) {
  auto &cursor = active_cursor();
  const auto file = active_lexer().file();
  auto replacements = _counters.counters_for(definition->name);
  for (std::size_t it = 0; it < definition->arguments.size(); it++) {
    const auto &argument = definition->arguments[it];
    replacements["\\" + argument.name] = it < args.size() ? args[it] : argument.default_value.value_or("");
  }

  const auto &body =
      _expansion_text.emplace_back(bits::rtrimmed(replace_macro_arguments(definition->body, replacements)));
  // Pass no file, since positions in the body do not index the source. flatten_macros() replaces each line's location.
  auto new_lexer = std::make_shared<lex::PepLexer>(support::SeekableData{body});
  _lexer_stack.emplace(new_lexer, std::make_shared<lex::AsmbCursor>(*new_lexer));

  auto *ret = _ctx.make_line<MacroInstantiation>(definition, _ctx.arena().copy_texts(args));
  using namespace bits;
  if (!definition->expansion_comments) ret->line_flags |= MachineIR::Flags::ExpansionCommentsSuppressed;
  const auto floor = std::exchange(_conditional_floor, _conditionals.depth());
  // do_parse pops the expansion's lexer.
  Expansion expansion{.root = {file, matched_interval(cursor)}};
  do_parse(diag, &expansion);
  ret->lines = _ctx.arena().copy_array<MachineIR *>(expansion.lines);
  _conditional_floor = floor;
  return ret;
}

namespace {
using pepp::tc::PepParserError;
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
std::optional<PepParserError> mismatch(const pep::Dialect &dialect, const pep::MnemonicDescriptor &mn,
                                       std::span<const pepp::tc::parser::ExpressionResult> ops,
                                       pepp::tc::support::LocationInterval location) {
  using NE = PepParserError::NullaryError;
  const auto operands = mn.operands();
  for (std::size_t it = 0; it < operands.size(); it++) {
    const bool present = it < ops.size();
    switch (operands[it]) {
    case OT::Value:
      if (!present) return PepParserError(NE::Argument_Missing, location);
      break;
    case OT::AddressingMode: {
      if (!present) return PepParserError(NE::AddressingMode_Required, location);
      const auto name = identifier_of(ops[it]);
      if (!name) return PepParserError(NE::AddressingMode_Missing, location);
      else if (const auto mode = dialect.parse_addressing_mode(*name); !mode)
        return PepParserError(NE::AddressingMode_Invalid, location);
      else if (!mn.allows(*mode))
        return PepParserError(PepParserError::UnaryError::AddressingMode_InvalidForMnemonic, bits::to_upper(*name),
                              location);
      break;
    }
    case OT::None: break;
    }
  }
  if (ops.size() > operands.size()) return PepParserError(NE::Token_MissingNewline, location);
  return std::nullopt;
}
} // namespace

std::vector<pepp::tc::parser::ExpressionResult> pepp::tc::parser::PepParser::mnemonic_operands() {
  auto &cursor = active_cursor();
  const auto counter = [this] { return location_counter(); };
  std::vector<ExpressionResult> ret;
  // Operands are comma-separated, and only an addressing mode follows a comma.
  while (ret.empty() || match(cursor, lex::AsmbPunct::Comma)) {
    if (const auto expr = parse_expression(cursor, active_lexer(), _expressions, expression_options, counter); !expr)
      throw expression_error(expr.error());
    else if (*expr) ret.push_back(*expr);
    else if (ret.empty()) break;
    else throw PepParserError(PepParserError::NullaryError::AddressingMode_Missing, matched_interval(cursor));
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
        throw expression_error(value.error());
      else instruction.operand = *value;
      break;
    case OT::AddressingMode: instruction.mode = *_dialect->parse_addressing_mode(*identifier_of(op)); break;
    case OT::None: break;
    }
  }
  return _ctx.make_line<PepInstructionLine>(instruction);
}

pepp::tc::MachineIR *pepp::tc::parser::PepParser::mnemonic(DiagnosticTable &diag) {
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
  if (first == last && !is_macro)
    throw PepParserError(PepParserError::UnaryError::Mnemonic_Invalid, text, matched_interval(cursor));
  // Instructions and macros parse arguments differently, so we may need to backtrack to this marker.
  lex::AsmbCursor::Checkpoint after_name(cursor);

  // Parse the operands once and try to match them against each alternative. On failure, keep the error of the
  // alternative with the most operands, since it is the most general.
  std::optional<PepParserError> mismatch_error;
  if (first != last) {
    const auto ops = mnemonic_operands();
    std::size_t problem_arity = 0;
    for (auto candidate = first; candidate != last; ++candidate) {
      const auto arity = candidate->second.operands().size();
      if (auto why = mismatch(*_dialect, candidate->second, ops, matched_interval(cursor)); !why)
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
  else if (!definition)
    throw PepParserError(PepParserError::UnaryError::Macro_WrongArgumentCount, text, matched_interval(cursor));

  // Since we prefer instruction errors to macro errors, keep the expansion's errors out of the main table while the
  // instruction's error might still be taken.
  DiagnosticTable expansion;
  auto ret = expand(mismatch_error ? expansion : diag, definition.get(), args);
  // True when macro expansion failed AND instruction parsing failed, in which case we should prefer instruction error.
  if (expansion.count(Severity::Error) > 0) throw *mismatch_error;
  diag.merge(std::move(expansion));
  return ret;
}

pepp::tc::MachineIR *pepp::tc::parser::PepParser::pseudo(OptionalSymbol symbol) {
  auto &cursor = active_cursor();
  auto &lexer = active_lexer();
  auto dot = match(cursor, lex::AsmbCategory::Directive);
  if (!dot) return nullptr;
  auto dot_str = bits::to_upper(dot->text);
  const auto directive = _dialect->parse_directive(dot_str);
  if (!directive) throw PepParserError(PepParserError::UnaryError::Dot_Invalid, dot_str, matched_interval(cursor));

  using D = pep::Directive;
  switch (*directive) {
  case D::ALIGN: {
    auto arg = numeric_argument();
    if (is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
    const auto value = value_as<u16>(arg, *_symtab);
    if (!(value == 1 || value == 2 || value == 4 || value == 8))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedPowerOfTwo, matched_interval(cursor));
    return _ctx.make_line<DotAlign>(DotAlign::Which::ByteCount, Argument{arg});
  }
  case D::ASCII: {
    if (auto maybeStr = match(cursor, lex::TokenCategory::String); !maybeStr)
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedString, matched_interval(cursor));
    else {
      const Argument arg{string_operand(_ctx.arena(), maybeStr->text)};
      return _ctx.make_line<DotLiteral>(DotLiteral::Which::ASCII, arg);
    }
  }
  case D::BLOCK: {
    auto arg = numeric_argument();
    if (is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
    return _ctx.make_line<DotBlock>(Argument{arg});
  }
  case D::BYTE: {
    if (auto arg = literal_argument(); is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
    else return _ctx.make_line<DotLiteral>(DotLiteral::Which::Byte1, Argument{arg});
  }
  case D::EQUATE: {
    auto arg = argument();
    if (is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
    else if (!symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Required, matched_interval(cursor));
    // Equates are assigned values as they are parsed. Their symbolic arguments must already be defined.
    const auto value = equate_value(arg, *_symtab, matched_interval(cursor));
    if (!value)
      throw PepParserError(PepParserError::UnaryError::Expression_Invalid, value.error().message(), value.error().location);
    else if (!*value)
      throw PepParserError(PepParserError::NullaryError::Argument_SymbolicEquate, matched_interval(cursor));
    else if (minimum_size(arg, *_symtab) > 2)
      throw PepParserError(PepParserError::NullaryError::Argument_Exceeded2Bytes, matched_interval(cursor));
    (*symbol)->value = std::make_shared<pepp::core::symbol::ConstantValue>(**value, 2);
    return _ctx.make_line<DotEquate>(SymbolDeclaration{symbol->get()}, Argument{arg});
  }
  case D::END: {
    if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::END, Argument{});
  }
  case D::EXPORT: {
    auto arg = identifier_argument();
    if (is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedIdentifier, matched_interval(cursor));
    else if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    const auto entry = _symtab->reference(std::get<SymbolReference>(arg).target.symbol->name);
    entry->binding = pepp::core::symbol::Binding::Global;
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::EXPORT, Argument{arg});
  }
  case D::INPUT: {
    auto arg = identifier_argument();
    if (is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedIdentifier, matched_interval(cursor));
    else if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::INPUT, Argument{arg});
  }
  case D::ORG: {
    auto arg = hex_argument();
    if (is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedHex, matched_interval(cursor));
    else if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    return _ctx.make_line<DotOrg>(DotOrg::Behavior::ORG, Argument{arg});
  }
  case D::OUTPUT: {
    auto arg = identifier_argument();
    if (is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedIdentifier, matched_interval(cursor));
    else if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::OUTPUT, Argument{arg});
  }
  case D::SCALL: {
    auto arg = identifier_argument();
    if (is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedIdentifier, matched_interval(cursor));
    else if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    return _ctx.make_line<DotAnnotate>(DotAnnotate::Which::SCALL, Argument{arg});
  }
  case D::SECTION: {
    if (auto maybeSecName = match(cursor, lex::TokenCategory::String); !maybeSecName)
      throw PepParserError(PepParserError::NullaryError::Section_StringName, matched_interval(cursor));
    else if (!match(cursor, lex::AsmbPunct::Comma))
      throw PepParserError(PepParserError::NullaryError::Section_TwoArgs, matched_interval(cursor));
    else if (auto maybeFlags = match(cursor, lex::TokenCategory::String); !maybeFlags)
      throw PepParserError(PepParserError::NullaryError::Section_StringFlags, matched_interval(cursor));
    else if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    else {
      auto flags = bits::to_lower(maybeFlags->text);
      using bits::contains;
      bool r = contains(flags, "r"), w = contains(flags, "w"), x = contains(flags, "x"), z = contains(flags, "z");
      return _ctx.make_line<DotSection>(Identifier(_ctx.arena().copy_text(maybeSecName->text)),
                                        SectionFlags(r, w, x, z));
    }
  }
  case D::WORD: {
    if (auto arg = literal_argument(); is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedInteger, matched_interval(cursor));
    else return _ctx.make_line<DotLiteral>(DotLiteral::Which::Byte2, Argument{arg});
  }
  case D::IF: {
    auto arg = argument();
    if (is_empty(arg)) throw PepParserError(PepParserError::NullaryError::Argument_Missing, matched_interval(cursor));
    else if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    _conditionals.on_if(condition_holds(arg, *_symtab, matched_interval(cursor)));
    return _ctx.make_line<DotConditional>(DotConditional::Behavior::IF, Argument{arg});
  }
  case D::ELSEIF: {
    auto arg = argument();
    if (is_empty(arg)) throw PepParserError(PepParserError::NullaryError::Argument_Missing, matched_interval(cursor));
    else if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    const auto holds = [&] { return condition_holds(arg, *_symtab, matched_interval(cursor)); };
    if (const auto ok = _conditionals.on_elseif(holds); !ok)
      throw conditional_error(ok.error(), matched_interval(cursor));
    return _ctx.make_line<DotConditional>(DotConditional::Behavior::ELSEIF, Argument{arg});
  }
  case D::ELSE: {
    if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    else if (const auto ok = _conditionals.on_else(); !ok)
      throw conditional_error(ok.error(), matched_interval(cursor));
    return _ctx.make_line<DotConditional>(DotConditional::Behavior::ELSE);
  }
  case D::ENDIF: {
    if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
    else if (const auto ok = _conditionals.on_endif(); !ok)
      throw conditional_error(ok.error(), matched_interval(cursor));
    return _ctx.make_line<DotConditional>(DotConditional::Behavior::ENDIF);
  }
  case D::MACRO: {
    // A macro's name is not a symbol, and may use characters which expressions cannot (e.g., @TEST).
    auto name = match(cursor, lex::TokenCategory::Ident);
    if (!name)
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedIdentifier, matched_interval(cursor));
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
    throw PepParserError(PepParserError::NullaryError::Macro_UnmatchedEndm, matched_interval(cursor));
  }
  case D::ADDRSS: {
    auto ident = identifier_argument();
    if (is_empty(ident))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedIdentifier, matched_interval(cursor));
    return _ctx.make_line<DotLiteral>(DotLiteral::Which::Address2, Argument{ident});
  }
  case D::BURN: {
    auto arg = hex_argument();
    if (is_empty(arg))
      throw PepParserError(PepParserError::NullaryError::Argument_ExpectedHex, matched_interval(cursor));
    else if (symbol)
      throw PepParserError(PepParserError::NullaryError::SymbolDeclaration_Forbidden, matched_interval(cursor));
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

namespace {
// RAII helper to prevent a macro expansion for sharing its host line's location counter.
struct Restore {
  std::shared_ptr<pepp::core::symbol::Entry> &slot, saved;
  ~Restore() { slot = std::move(saved); }
};
} // namespace

pepp::tc::MachineIR *pepp::tc::parser::PepParser::line(DiagnosticTable &diag, OptionalSymbol symbol) {
  // This line gets its own location counter, and a macro expanded from it does not share the line's.
  Restore restore{_location_counter, std::exchange(_location_counter, nullptr)};
  auto &cursor = active_cursor();
  pepp::tc::MachineIR *ret = nullptr;
  if (auto dot = pseudo(symbol); dot) ret = dot;
  else if (auto instruction = mnemonic(diag); instruction) ret = instruction;

  else return nullptr;

  if (auto comment = match(cursor, lex::TokenCategory::Comment); comment)
    ret->insert<Comment>(_ctx.arena(), _ctx.arena().copy_text(comment->text));

  // Avoid re-attaching existing symbol declaration (e.g., .EQUATE in pseudo).
  if (symbol && !ret->has_attribute<SymbolDeclaration>()) ret->insert<SymbolDeclaration>(_ctx.arena(), symbol->get());

  if (_location_counter) { // If the line declared a symbol, alias the location counter to it.
    if (symbol) _location_counter->value = std::make_shared<core::symbol::AliasValue>(2, symbol->get());
    ret->insert<LocationCounterDeclaration>(_ctx.arena(), _location_counter.get());
  }
  return ret;
}

pepp::tc::MachineIR *pepp::tc::parser::PepParser::statement(DiagnosticTable &diag,
                                                           std::optional<support::SourceLocation> root_loc) {
  const ExpressionScope expressions(_expressions);
  auto &cursor = active_cursor();
  auto &lexer = active_lexer();
  pepp::tc::MachineIR *ret = nullptr;

  {
    // Close the checkpoint before the skip loop so the buffer can release tokens.
    lex::AsmbCursor::Checkpoint cp(cursor);
    if (const auto next = cursor.peek(); match_line_end(cursor) || match_line_marker(cursor, _ctx)) {
      auto line = _ctx.make_line<EmptyLine>();
      line->location = next.location;
      return line;
    }
    if (auto comment = match(cursor, lex::TokenCategory::Comment); comment) {
      auto line = _ctx.make_line<CommentLine>(Comment(_ctx.arena().copy_text(comment->text)));
      line->location = comment->location;
      ret = line;
    }
    // Avoid line() if no input remains (e.g., due to unterminated macro or conditional).
    else if (input_remains(cursor, lexer)) {
      auto symbol = match(cursor, lex::AsmbCategory::SymbolDeclaration);
      // The limit counts characters, so skip the continuation bytes of UTF-8.
      if (symbol && std::ranges::count_if(symbol->text, std::not_fn(bts::is_continuation_byte)) > 8)
        diag.add_message(root_loc.value_or(support::SourceLocation{lexer.file(), matched_interval(cursor)}),
                         PepParserError::to_string(PepParserError::NullaryError::SymbolDeclaration_TooLong),
                         Severity::Warning);

      auto symbol_decl = symbol ? OptionalSymbol(_symtab->define(symbol->text)) : std::nullopt;
      // Lookahead for a comment or newline, which would indicate that this is a symbol-only line.
      // Symbol-only lines share a prefix with "normal" lines with symbols
      if (auto maybe_comment = match(cursor, lex::TokenCategory::Comment);
          symbol_decl && (cursor.peek().ends_line() || maybe_comment)) {
        ret = _ctx.make_line<SymbolLine>(SymbolDeclaration{symbol_decl->get()});
        if (maybe_comment) ret->insert<Comment>(_ctx.arena(), _ctx.arena().copy_text(maybe_comment->text));
      } else ret = line(diag, symbol_decl);
      if (!ret) {
        // The matched interval is invalid if the unrecognized token starts the line.
        const auto matched = matched_interval(cursor);
        throw PepParserError(PepParserError::UnaryError::Token_Invalid, lex::token_repr(cursor.peek()),
                             matched.valid() ? matched : cursor.peek().location.span);
      } else {
        ret->location = {lexer.file(), matched_interval(cursor)};
      }
    }

    if (!match_line_end(cursor))
      throw PepParserError(PepParserError::NullaryError::Token_MissingNewline, matched_interval(cursor));
  }
  // Start skip loop _after_ parsing the statement which entered the skip loop.
  // This way we can preserve an invariant that the first token consumed by statement is a part of the returned IR line.
  // This is particularly helpful for macros definitions where we need to associate the macro IR object with its inline
  // body.
  if (_macro_capture.capturing()) {
    if (const auto ok = _macro_capture.capture(lexer, _ctx); !ok) throw macro_error(ok.error());
  }

  const auto start_depth = _conditionals.depth();
  const auto start_ival = lexer.cursor().location();
  // Do not consume a directive which may end the skip, so that it is parsed and emits its IR line.
  while (_conditionals.skipping() && input_remains(cursor, lexer) &&
         !_conditionals.resumes_at(cursor.peek(), start_depth)) {
    if (!match_line_marker(cursor, _ctx)) cursor.advance();
    cursor.release();
  }

  if (!input_remains(cursor, lexer) && _conditionals.depth() > _conditional_floor) {
    const auto end_ival = lexer.cursor().location();
    support::LocationInterval ival{start_ival, end_ival};
    throw PepParserError(PepParserError::NullaryError::Conditional_Unterminated, ival);
  }

  return ret;
}

void pepp::tc::parser::PepParser::synchronize() {
  auto &cursor = active_cursor();
  // Scan until we reach a newline.
  while (input_remains(cursor, active_lexer()) && !cursor.peek().ends_line()) {
    cursor.advance();
    cursor.release();
  }
}

pepp::tc::IRProgram pepp::tc::parser::flatten_macros(AsmbContext &ctx, std::span<MachineIR *const> program,
                                                     bool macro_comments, bool definitions) {
  const auto comments =
      macro_comments ? std::optional(MacroComments{format_as_columns, ';', ",", definitions}) : std::nullopt;
  return flatten_macros(ctx, program, comments);
}
