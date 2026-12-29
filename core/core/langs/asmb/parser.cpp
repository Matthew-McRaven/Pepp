/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/langs/asmb/parser.hpp"
#include <algorithm>
#include <functional>
#include <limits>
#include <utility>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/ds/unicode/utf8.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/strings.hpp"

pepp::tc::asmb::Parser::Parser(Context &ctx, support::SeekableData &&data, Options options, support::SourceFileID file)
    : _ctx(ctx), _symtab(ctx.symbol_table()), _macros(ctx.macros()), _options(std::move(options)), _streamer(ctx) {
  push_lexer(std::move(data), file);
}

pepp::tc::asmb::Parser::~Parser() = default;

std::span<pepp::tc::MachineIR *const> pepp::tc::asmb::Parser::parse(DiagnosticTable &diag) {
  const auto first = _ctx.lines().size();
  parse_statements(diag, nullptr);
  return _ctx.lines().subspan(first);
}

namespace {
using pepp::tc::asmb::NullaryError;
using pepp::tc::asmb::ParserError;
using pepp::tc::asmb::UnaryError;

NullaryError conditional_error(pepp::tc::asmb::Conditionals::Error error) {
  using E = pepp::tc::asmb::Conditionals::Error;
  switch (error) {
  case E::UnmatchedElseif: return NullaryError::Conditional_UnmatchedElseif;
  case E::UnmatchedElse: return NullaryError::Conditional_UnmatchedElse;
  case E::MultipleElse: return NullaryError::Conditional_MultipleElse;
  case E::UnmatchedEndif: return NullaryError::Conditional_UnmatchedEndif;
  }
  PEPP_UNREACHABLE();
}

ParserError macro_error(const pepp::tc::asmb::MacroCapture::Error &error, pepp::tc::support::SourceFileID file) {
  using K = pepp::tc::asmb::MacroCapture::Error::Kind;
  switch (error.kind) {
  case K::MissingNewline: return ParserError(NullaryError::Token_MissingNewline, {file, error.location});
  case K::Unterminated: return ParserError(NullaryError::Macro_Unterminated, {file, error.location});
  case K::Redefinition: return ParserError(UnaryError::Macro_Redefinition, {file, error.location}, error.macro);
  }
  PEPP_UNREACHABLE();
}

// Assume that an expansion nested deeper than this recurses forever.
constexpr std::size_t max_expansion_depth = 4;

// Restores the enclosing line's location counter on scope exit.
struct Restore {
  std::shared_ptr<pepp::core::symbol::Entry> &slot, saved;
  ~Restore() { slot = std::move(saved); }
};
} // namespace

void pepp::tc::asmb::Parser::parse_statements(DiagnosticTable &diag, std::vector<MachineIR *> *lines) {
  auto &cursor = active_cursor();
  const auto &lexer = active_lexer();
  while (input_remains(cursor, lexer)) {
    try {
      if (auto *line = parse_statement(diag); line && lines) lines->push_back(line);
      else if (line) _streamer.append_line(line);
    } catch (const ParserError &e) {
      synchronize();
      diag.add_message(_instantiation_location.value_or(e.location), e.what(), Severity::Fatal);
    }
  }
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_statement(DiagnosticTable &diag) {
  const ExpressionScope expressions(_expressions);
  auto &cursor = active_cursor();
  auto &lexer = active_lexer();
  pepp::tc::MachineIR *ret = nullptr;

  {
    // Close the checkpoint before the skip loop so the buffer can release tokens.
    Cursor::Checkpoint cp(cursor);
    if (const auto next = cursor.peek(); match_line_end(cursor) || match_line_marker(cursor, _ctx)) {
      auto line = _ctx.make_line<EmptyLine>();
      line->location = next.location;
      return line;
    }
    if (auto comment = match(cursor, lex::TokenCategory::Comment); comment) {
      auto line = _ctx.make_line<CommentLine>(Comment(_ctx.arena().copy_text(comment->text)));
      line->location = comment->location;
      ret = line;
    } else {
      auto symbol = match(cursor, Category::SymbolDeclaration);
      // The limit counts characters, so skip the continuation bytes of UTF-8.
      if (symbol && _options.max_symbol_length &&
          std::cmp_greater(std::ranges::count_if(symbol->text, std::not_fn(bts::is_continuation_byte)),
                           *_options.max_symbol_length))
        diag.add_message(
            _instantiation_location.value_or(support::SourceLocation{lexer.file(), matched_interval(cursor)}),
            to_string(NullaryError::SymbolDeclaration_TooLong), Severity::Warning);

      auto symbol_decl = symbol ? OptionalSymbol(_symtab->define(symbol->text)) : std::nullopt;
      if (auto maybe_comment = match(cursor, lex::TokenCategory::Comment);
          symbol_decl && (cursor.peek().ends_line() || maybe_comment)) {
        ret = _ctx.make_line<SymbolLine>(SymbolDeclaration{symbol_decl->get()});
        if (maybe_comment) ret->insert<Comment>(_ctx.arena(), _ctx.arena().copy_text(maybe_comment->text));
      } else ret = parse_line(diag, symbol_decl);
      if (!ret) {
        // The matched interval is invalid if the unrecognized token starts the line.
        const auto matched = matched_interval(cursor);
        throw ParserError(UnaryError::Token_Invalid,
                          {lexer.file(), matched.valid() ? matched : cursor.peek().location.span},
                          token_repr(cursor.peek()));
      } else {
        ret->location = {lexer.file(), matched_interval(cursor)};
      }
    }

    if (!match_line_end(cursor)) throw error(NullaryError::Token_MissingNewline);
  }
  // Capture or skip after parsing the statement that starts it, so that a .MACRO's line excludes the body.
  if (_macro_capture.capturing()) {
    if (const auto ok = _macro_capture.capture(cursor, lexer, _ctx); !ok) throw macro_error(ok.error(), lexer.file());
  }

  const auto start_depth = _conditionals.depth();
  const auto start_ival = lexer.cursor().location();
  // Do not consume a directive which may end the skip, so that it is parsed and emits its IR line.
  while (_conditionals.skipping() && input_remains(cursor, lexer) &&
         !_conditionals.resumes_at(cursor.peek(), start_depth)) {
    if (!match_line_marker(cursor, _ctx)) cursor.advance();
    cursor.release();
  }

  if (!input_remains(cursor, lexer) && _conditionals.depth() > _conditional_floor)
    throw ParserError(NullaryError::Conditional_Unterminated, {lexer.file(), {start_ival, lexer.cursor().location()}});

  return ret;
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_line(DiagnosticTable &diag, OptionalSymbol symbol) {
  // This line gets its own location counter, and a macro expanded from it does not share the line's.
  Restore restore{_location_counter, std::exchange(_location_counter, nullptr)};
  auto &cursor = active_cursor();
  pepp::tc::MachineIR *ret = nullptr;
  if (auto dot = parse_directive(symbol); dot) ret = dot;
  else if (auto instruction = parse_instruction(diag); instruction) ret = instruction;
  else return nullptr;

  if (auto comment = match(cursor, lex::TokenCategory::Comment); comment)
    ret->insert<Comment>(_ctx.arena(), _ctx.arena().copy_text(comment->text));

  // Avoid re-attaching existing symbol declaration (e.g., .EQUATE in parse_directive).
  if (symbol && !ret->has_attribute<SymbolDeclaration>()) ret->insert<SymbolDeclaration>(_ctx.arena(), symbol->get());

  if (_location_counter) { // If the line declared a symbol, alias the location counter to it.
    if (symbol) _location_counter->value = std::make_shared<core::symbol::AliasValue>(address_size(), symbol->get());
    ret->insert<LocationCounterDeclaration>(_ctx.arena(), _location_counter.get());
  }
  return ret;
}

pepp::tc::asmb::ExpressionResult pepp::tc::asmb::Parser::parse_expression() {
  const auto &options = _options.expressions;
  auto expression = asmb::parse_expression(
      active_cursor(), active_lexer(), _expressions, options, [this] { return location_counter(); },
      constants_of(*_symtab, options.default_type));
  if (!expression) throw error(expression.error());
  return *std::move(expression);
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::lower(const expr::Parsed &expression) {
  const auto operand =
      asmb::lower(_ctx.arena(), expression, *_symtab, _options.expressions.default_type, address_size());
  if (!operand) throw error(operand.error());
  return *operand;
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_argument() {
  // Must try expression first, otherwise we might lex part of the expression searching for a string constant.
  if (const auto expression = parse_expression(); expression) return lower(*expression);
  else if (const auto string = match(active_cursor(), lex::TokenCategory::StringLiteral); string)
    return string_operand(_ctx.arena(), string->text);
  return {};
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_numeric_argument() {
  const auto arg = parse_argument();
  if (!is_integer(arg)) throw error(NullaryError::Argument_ExpectedInteger);
  return arg;
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_literal_argument() {
  const auto arg = parse_argument();
  if (is_empty(arg) || std::holds_alternative<String>(arg)) throw error(NullaryError::Argument_ExpectedInteger);
  return arg;
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_hex_argument() {
  const auto arg = parse_argument();
  if (!is_hexadecimal(arg)) throw error(NullaryError::Argument_ExpectedHex);
  return arg;
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_identifier_argument() {
  const auto arg = parse_argument();
  if (!is_symbol(arg)) throw error(NullaryError::Argument_ExpectedIdentifier);
  return arg;
}

std::shared_ptr<pepp::core::symbol::Entry> pepp::tc::asmb::Parser::entry_of(const Operand &identifier) {
  return _symtab->reference(std::get<SymbolReference>(identifier).target.symbol->name);
}

std::string_view pepp::tc::asmb::Parser::parse_string_argument() {
  const auto string = match(active_cursor(), lex::TokenCategory::StringLiteral);
  if (!string) throw error(NullaryError::Argument_ExpectedString);
  return string->text;
}

std::string pepp::tc::asmb::Parser::location_counter() {
  if (!_location_counter) _location_counter = _symtab->location_counter();
  return std::string{_location_counter->name};
}

pepp::tc::asmb::ParserError pepp::tc::asmb::Parser::error(ParserErrorCode code, std::string_view argument) {
  return ParserError(code, {active_lexer().file(), matched_interval(active_cursor())}, argument);
}

pepp::tc::asmb::ParserError pepp::tc::asmb::Parser::error(const expr::Error &err) {
  return ParserError(UnaryError::Expression_Invalid, {active_lexer().file(), err.location}, err.message());
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_ascii() {
  const Argument arg{string_operand(_ctx.arena(), parse_string_argument())};
  return _ctx.make_line<LiteralDirective>(LiteralDirective::Which::ASCII, arg);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_literal(LiteralDirective::Which width) {
  return _ctx.make_line<LiteralDirective>(width, Argument{parse_literal_argument()});
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_block() {
  return _ctx.make_line<BlockDirective>(Argument{parse_numeric_argument()});
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_org(OptionalSymbol symbol) {
  auto arg = parse_hex_argument();
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  return _ctx.make_line<OrgDirective>(OrgDirective::Behavior::ORG, Argument{arg});
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_section(OptionalSymbol symbol) {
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

u32 pepp::tc::asmb::Parser::parse_integer_constant() {
  const auto number = match(active_cursor(), lex::TokenCategory::IntegerConstant);
  if (!number) throw error(NullaryError::Argument_ExpectedInteger);
  else if (number->value > std::numeric_limits<u32>::max()) throw error(NullaryError::Argument_Exceeded4Bytes);
  return static_cast<u32>(number->value);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_file(OptionalSymbol symbol) {
  const u32 number = parse_integer_constant();
  if (number == 0) throw error(NullaryError::File_NumberZero);
  const auto name = string_operand(_ctx.arena(), parse_string_argument());
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  else if (!_ctx.loc_directives().add_file(number, _ctx.sources().find_or_add(std::string(name.bytes))))
    throw error(NullaryError::File_NumberReassigned);
  return _ctx.make_line<FileDirective>(number, Argument{name});
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_loc(OptionalSymbol symbol) {
  const u32 number = parse_integer_constant();
  const auto file = _ctx.loc_directives().file(number);
  if (!file) throw error(NullaryError::Loc_UnassignedFile);
  const u32 line = parse_integer_constant();
  std::optional<u32> column;
  if (active_cursor().peek().category == lex::TokenCategory::IntegerConstant) column = parse_integer_constant();
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  // Every line of an expansion has the location of its instantiation.
  else if (_instantiation_location) throw error(NullaryError::Loc_InMacro);
  const support::SourceLocation location{active_lexer().file(), matched_interval(active_cursor())};
  _ctx.loc_directives().add_loc(location.file, location.physical_line() + 1, {file, line});
  return _ctx.make_line<LocDirective>(number, line, column);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_size(OptionalSymbol symbol) {
  const auto name = parse_identifier_argument();
  if (!match_punct(active_cursor(), lex::Punct::Comma)) throw error(NullaryError::Token_MissingComma);
  const auto size = parse_literal_argument();
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  return _ctx.make_line<SizeDirective>(entry_of(name).get(), Argument{size});
}

u64 pepp::tc::asmb::Parser::constant_value(const Operand &arg, NullaryError not_constant) {
  const auto value = equate_value(arg, *_symtab, matched_interval(active_cursor()));
  if (!value) throw error(value.error());
  else if (!*value) throw error(not_constant);
  return **value;
}

bool pepp::tc::asmb::Parser::condition_holds(const Operand &arg) {
  return (constant_value(arg, NullaryError::Conditional_NotConstant) & bits::mask(address_size())) != 0;
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_if(OptionalSymbol symbol) {
  auto arg = parse_argument();
  if (is_empty(arg)) throw error(NullaryError::Argument_Missing);
  else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  _conditionals.on_if(condition_holds(arg));
  return _ctx.make_line<ConditionalDirective>(ConditionalDirective::Behavior::IF, Argument{arg});
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_elseif(OptionalSymbol symbol) {
  auto arg = parse_argument();
  if (is_empty(arg)) throw error(NullaryError::Argument_Missing);
  else if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  if (const auto ok = _conditionals.on_elseif([&] { return condition_holds(arg); }); !ok)
    throw error(conditional_error(ok.error()));
  return _ctx.make_line<ConditionalDirective>(ConditionalDirective::Behavior::ELSEIF, Argument{arg});
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_else(OptionalSymbol symbol) {
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  else if (const auto ok = _conditionals.on_else(); !ok) throw error(conditional_error(ok.error()));
  return _ctx.make_line<ConditionalDirective>(ConditionalDirective::Behavior::ELSE);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_endif(OptionalSymbol symbol) {
  if (symbol) throw error(NullaryError::SymbolDeclaration_Forbidden);
  else if (const auto ok = _conditionals.on_endif(); !ok) throw error(conditional_error(ok.error()));
  return _ctx.make_line<ConditionalDirective>(ConditionalDirective::Behavior::ENDIF);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_macro_definition() {
  auto &cursor = active_cursor();
  // A macro's name is not a symbol, and may use characters which expressions cannot (e.g., @TEST).
  auto name = match(cursor, lex::TokenCategory::Identifier);
  if (!name) throw error(NullaryError::Argument_ExpectedIdentifier);
  Cursor::Checkpoint parameters(cursor);
  skip_to_line_end(cursor, false);
  auto *definition = _ctx.make_line<InlineMacroDefinition>(
      _ctx.arena().copy_text(name->text),
      _ctx.arena().copy_texts(split_arguments(cursor.matched_after(parameters.token_index()), active_lexer())));
  _macro_capture.begin(definition);
  return definition;
}

pepp::tc::MachineIR *
pepp::tc::asmb::Parser::parse_macro_instantiation(DiagnosticTable &diag, const std::string &macro,
                                                  std::string_view written_name,
                                                  const std::optional<ParserError> &operand_error) {
  auto &cursor = active_cursor();
  Cursor::Checkpoint arguments(cursor);
  skip_to_line_end(cursor, true);
  const auto args = split_arguments(cursor.matched_after(arguments.token_index()), active_lexer());
  // A name may have one definition per number of parameters.
  const auto definition = _macros->find(macro, args.size());
  if (!definition && operand_error) throw *operand_error;
  else if (!definition) throw error(UnaryError::Macro_WrongArgumentCount, written_name);

  // Collect the expansion's diagnostics apart, so that the instruction's error can replace them.
  DiagnosticTable expansion;
  auto *ret = expand(operand_error ? expansion : diag, definition.get(), args);
  // Both parses failed, so report the instruction's error.
  if (expansion.count(Severity::Error) > 0) throw *operand_error;
  diag.merge(std::move(expansion));
  return ret;
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::expand(DiagnosticTable &diag, const MacroDefinition *definition,
                                                    std::span<const std::string> args) {
  auto &cursor = active_cursor();
  if (_lexer_stack.size() > max_expansion_depth) throw error(NullaryError::Macro_ExcessiveRecursion);
  const auto enclosing = _instantiation_location;
  if (!_instantiation_location) _instantiation_location = {active_lexer().file(), matched_interval(cursor)};
  auto replacements = _counters.counters_for(definition->name);
  for (std::size_t it = 0; it < definition->parameters.size(); it++) {
    const auto &parameter = definition->parameters[it];
    replacements["\\" + parameter.name] = it < args.size() ? args[it] : parameter.default_value.value_or("");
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
      if (line->type() == ConditionalDirective::TYPE) line->line_flags |= MachineIR::Flags::HiddenFromListing;
  _lexer_stack.pop();
  return ret;
}

void pepp::tc::asmb::Parser::synchronize() {
  auto &cursor = active_cursor();
  while (input_remains(cursor, active_lexer()) && !cursor.peek().ends_line()) {
    cursor.advance();
    cursor.release();
  }
}

void pepp::tc::asmb::Parser::push_lexer(support::SeekableData &&data, support::SourceFileID file) {
  auto lexer = std::make_shared<Lexer>(std::move(data), _options.lexer, file);
  _lexer_stack.emplace(lexer, std::make_shared<Cursor>(*lexer));
}
